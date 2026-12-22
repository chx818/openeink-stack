"""TI CC26xx TAP access over CherryDAP cJTAG. Default operation is inspection.

Register definitions: TI SWCU117I, sections 5.3 and 5.8.
No undocumented TAP instructions or eFuse operations are used.
"""

import argparse
from collections import deque
import hashlib
from pathlib import Path
import struct
import time

from cjtag_diagnose import Probe


TRANSITIONS = {
    "RESET": ("IDLE", "RESET"),
    "IDLE": ("IDLE", "DRSELECT"),
    "DRSELECT": ("DRCAPTURE", "IRSELECT"),
    "DRCAPTURE": ("DRSHIFT", "DREXIT1"),
    "DRSHIFT": ("DRSHIFT", "DREXIT1"),
    "DREXIT1": ("DRPAUSE", "DRUPDATE"),
    "DRPAUSE": ("DRPAUSE", "DREXIT2"),
    "DREXIT2": ("DRSHIFT", "DRUPDATE"),
    "DRUPDATE": ("IDLE", "DRSELECT"),
    "IRSELECT": ("IRCAPTURE", "RESET"),
    "IRCAPTURE": ("IRSHIFT", "IREXIT1"),
    "IRSHIFT": ("IRSHIFT", "IREXIT1"),
    "IREXIT1": ("IRPAUSE", "IRUPDATE"),
    "IRPAUSE": ("IRPAUSE", "IREXIT2"),
    "IREXIT2": ("IRSHIFT", "IRUPDATE"),
    "IRUPDATE": ("IDLE", "DRSELECT"),
}


class Tap:
    def __init__(self, probe):
        self.probe = probe
        self.state = "IDLE"  # PORT_CJTAG_SETUP leaves the TAP here.

    def bits(self, items):
        """Clock (tms, tdi) pairs; return captured bits in matching order."""
        output = []
        for offset in range(0, len(items), 24):
            packet = items[offset:offset + 24]
            payload = bytearray([0x14, len(packet)])
            # One-bit sequences keep host/firmware TAP-state tracking aligned.
            for tms, tdi in packet:
                payload.extend([0x81 | (int(tms) << 6), int(tdi)])
            reply = self.probe.command(payload)
            if len(reply) != len(packet) + 1 or reply[0] != 0:
                raise RuntimeError(f"Bad TAP response {reply.hex()}")
            output.extend(b & 1 for b in reply[1:])
            for tms, _ in packet:
                self.state = TRANSITIONS[self.state][int(tms)]
        return output

    def move(self, target):
        queue = deque([(self.state, [])])
        seen = {self.state}
        while queue:
            state, path = queue.popleft()
            if state == target:
                self.bits([(bit, 0) for bit in path])
                return
            for bit, next_state in enumerate(TRANSITIONS[state]):
                if next_state not in seen:
                    seen.add(next_state)
                    queue.append((next_state, path + [bit]))
        raise RuntimeError(f"No TAP path to {target}")

    def scan(self, ir, count, value=0, end="IDLE"):
        # Every new scan must commit the preceding paused scan, then Capture.
        # The shortest Pause -> Shift path otherwise skips both Update/Capture.
        if self.state == "DRPAUSE":
            self.move("DRUPDATE")
        elif self.state == "IRPAUSE":
            self.move("IRUPDATE")
        self.move("IRSHIFT" if ir else "DRSHIFT")
        bits = self.bits([(j == count - 1, (value >> j) & 1) for j in range(count)])
        self.move(end)
        return sum(bit << j for j, bit in enumerate(bits))

    def idle(self, count=10):
        self.move("IDLE")
        self.bits([(0, 0)] * count)

    def connect_icepick(self):
        self.scan(True, 6, 7, "IRPAUSE")
        self.scan(False, 8, 0x89, "DRPAUSE")
        key = self.scan(False, 8, 0, "DRPAUSE")
        if key & 0xF != 9:
            raise RuntimeError(f"ICEPick connect key mismatch: {key:02x}")
        return key

    def router_read(self, block, register):
        self.scan(True, 6, 2, "IRPAUSE")
        address = (block << 28) | (register << 24)
        self.scan(False, 32, address, "DRPAUSE")
        return self.scan(False, 32, address, "DRPAUSE")

    def router_write(self, block, register, value):
        self.scan(True, 6, 2, "IRPAUSE")
        request = 0x80000000 | (block << 28) | (register << 24) | value
        self.scan(False, 32, request, "DRPAUSE")

    def select_cpu(self):
        # Same power/clock/debug setup as OpenOCD target/ti/icepick.cfg.
        for value in (0x110048, 0x112048, 0x112148):
            self.router_write(2, 0, value)
        self.scan(True, 6, 0, "IDLE")
        self.idle(10)

    def select_wuc(self):
        status = self.router_read(1, 5)
        if status & 3 != 3:
            raise RuntimeError(f"WUC absent or inaccessible: {status:08x}")
        self.router_write(1, 5, 0x100)
        self.scan(True, 6, 0, "IDLE")
        self.idle(10)


class Dap:
    def __init__(self, probe):
        self.probe = probe
        probe.ok([0x15, 2, 4, 6])
        probe.ok([4, 0, 100, 0, 0, 0])

    def transfer(self, request, value=None):
        payload = bytearray([5, 0, 1, request])
        if not request & 2:
            payload.extend(struct.pack("<I", value))
        reply = self.probe.command(payload)
        if len(reply) < 2 or reply[:2] != b"\x01\x01":
            raise RuntimeError(f"DAP transfer req={request:02x}: {reply.hex()}")
        return int.from_bytes(reply[2:6], "little") if request & 2 else None

    def power_up(self):
        self.transfer(8, 0)  # DP SELECT
        self.transfer(4, 0x50000000)  # debug/system power requests
        deadline = time.monotonic() + 3
        while time.monotonic() < deadline:
            status = self.transfer(6)
            if status & 0xA0000000 == 0xA0000000:
                return status
            time.sleep(0.01)
        raise RuntimeError(f"DAP power-up timeout: {status:08x}")

    def read32(self, address):
        self.transfer(8, 0)
        self.transfer(1, 0x23000052)  # MEM-AP CSW: word, single increment
        self.transfer(5, address)
        return self.transfer(15)


class RawDap:
    """ADIv5 JTAG-DP transactions using generic scan commands.

    Avoids the probe's accelerated CJTAG_Transfer path, which is independently
    under investigation. Both TAPs are in the chain: CPU closest to TDO.
    """

    def __init__(self, tap):
        self.tap = tap

    def instruction(self, ap=False):
        self.tap.scan(True, 10, (0x3F << 4) | (0xB if ap else 0xA))

    def exchange(self, address, read=True, value=0):
        request = (value << 3) | ((address >> 2) << 1) | int(read)
        response = self.tap.scan(False, 36, request)
        ack = response & 7
        if ack != 2:
            raise RuntimeError(f"Raw JTAG-DP acknowledgement {ack}, value={response:09x}")
        return (response >> 3) & 0xFFFFFFFF

    def write(self, address, value, ap=False):
        self.instruction(ap)
        self.exchange(address, False, value)
        self.tap.idle(8)

    def read(self, address, ap=False):
        self.instruction(ap)
        self.exchange(address)
        self.tap.idle(8)
        return self.exchange(address)

    def power_up(self):
        self.write(8, 0)
        self.write(4, 0x50000000)
        status = self.read(4)
        if status & 0xA0000000 != 0xA0000000:
            raise RuntimeError(f"Raw DAP power acknowledgement missing: {status:08x}")
        return status

    def read32(self, address):
        self.write(8, 0)
        self.write(0, 0x23000052, ap=True)
        self.write(4, address, ap=True)
        return self.read(12, ap=True)

    def write32(self, address, value):
        self.write(8, 0)
        self.write(0, 0x23000052, ap=True)
        self.write(4, address, ap=True)
        self.write(12, value, ap=True)

    def write_words(self, address, words):
        if address & 3 or not words or (address & 1023) + 4 * len(words) > 1024:
            raise ValueError("Write must fit an aligned MEM-AP increment window")
        self.write(8, 0)
        self.write(0, 0x23000052, ap=True)
        self.write(4, address, ap=True)
        self.instruction(True)
        for word in words:
            self.exchange(12, False, word)
        self.tap.idle(8)

    def write_bytes(self, address, data):
        if len(data) & 3:
            data += bytes(4 - (len(data) & 3))
        offset = 0
        while offset < len(data):
            chunk = data[offset:offset + min(1024 - ((address + offset) & 1023), len(data) - offset)]
            self.write_words(address + offset, list(struct.unpack(f"<{len(chunk)//4}I", chunk)))
            offset += len(chunk)

    def halt(self):
        self.write32(0xE000EDF0, 0xA05F0003)
        deadline = time.monotonic() + 2
        while time.monotonic() < deadline:
            if self.read32(0xE000EDF0) & (1 << 17):
                return
        raise RuntimeError("CPU halt timeout")

    def core_write(self, register, value):
        self.write32(0xE000EDF8, value)
        self.write32(0xE000EDF4, 0x10000 | register)
        if not self.read32(0xE000EDF0) & (1 << 16):
            raise RuntimeError("Core register write did not complete")

    def core_read(self, register):
        self.write32(0xE000EDF4, register)
        if not self.read32(0xE000EDF0) & (1 << 16):
            raise RuntimeError("Core register read did not complete")
        return self.read32(0xE000EDF8)

    def run(self, entry, stack):
        # Select privileged thread/MSP before writing SP: the BLE RTOS normally
        # runs on PSP, so writing r13 first would configure the wrong stack.
        self.core_write(20, 1)  # PRIMASK=1, no inherited interrupts.
        self.core_write(13, stack)
        self.core_write(16, 0x01000000)
        self.core_write(15, entry | 1)
        self.write32(0xE000EDF0, 0xA05F0001)

    def read_words(self, address, count):
        # MEM-AP auto-increment wraps at 1 KiB; callers split on that boundary.
        if address & 3 or count < 1 or (address & 1023) + 4 * count > 1024:
            raise ValueError("Read must fit an aligned MEM-AP increment window")
        self.write(8, 0)
        self.write(0, 0x23000052, ap=True)
        self.write(4, address, ap=True)
        self.instruction(True)
        self.exchange(12)
        return [self.exchange(12) for _ in range(count)]


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--clock", type=int, default=10000)
    parser.add_argument("--cpu", action="store_true", help="link CPU DAP and read its ID")
    parser.add_argument("--wuc", action="store_true", help="link WUC and verify bypass length")
    parser.add_argument("--memory", action="store_true", help="read flash vectors and erase configuration")
    parser.add_argument("--erase", action="store_true", help="request destructive chip erase via WUC")
    parser.add_argument("--raw-memory", action="store_true", help="read memory using generic JTAG scans")
    parser.add_argument("--verify-flash", type=Path, help="read all 128 KiB and save verification artifact")
    args = parser.parse_args()
    if not 1000 <= args.clock <= 1000000:
        parser.error("clock must be 1000..1000000")
    with Probe() as probe:
        probe.idle()
        probe.ok([0x11, *args.clock.to_bytes(4, "little")])
        probe.ok([0x15, 1, 6])
        if probe.command([2, 3]) != b"\x03":
            raise RuntimeError("cJTAG connection rejected")
        tap = Tap(probe)
        ident = tap.scan(False, 32)
        print(f"ICEPick ID: 0x{ident:08X}", flush=True)
        if ident & 0x0FFFFFFF != 0x0B99A02F:
            raise RuntimeError("Unexpected target ID")
        print(f"CONNECT: 0x{tap.connect_icepick():02X}", flush=True)
        for block, register, label in [
            (0, 1, "control"), (0, 2, "linking"),
            *[(1, j, f"test{j}") for j in range(6)], (2, 0, "debug0"),
        ]:
            value = tap.router_read(block, register)
            print(f"ROUTER {label}: 0x{value:08X}", flush=True)
        if args.cpu and args.wuc:
            parser.error("select one secondary TAP at a time")
        if args.cpu or args.memory or args.raw_memory or args.verify_flash:
            tap.select_cpu()
            capture = tap.scan(True, 10, (0x3F << 4) | 0xE)
            print(f"CPU+JRC IR capture: 0x{capture:03X}", flush=True)
            value = tap.scan(False, 33)
            print(f"CPU DAP ID: 0x{value & 0xFFFFFFFF:08X}", flush=True)
            if value & 0xFFFFFFFF != 0x4BA00477:
                raise RuntimeError("Unexpected CPU DAP ID")
            if args.memory or args.raw_memory or args.verify_flash:
                dap = RawDap(tap) if args.raw_memory or args.verify_flash else Dap(probe)
                print(f"DP CTRL/STAT: 0x{dap.power_up():08X}", flush=True)
                for address in (0xE000ED00, 0x10000000, 0, 4, 8, 12, 0x50003FDC, 0x50003FE4, 0x50003FE8):
                    print(f"MEM[{address:08X}]: 0x{dap.read32(address):08X}", flush=True)
                if args.verify_flash:
                    # Validate the pipelined read against different real ROM words.
                    rom = dap.read_words(0x10000000, 8)
                    independent = [dap.read32(0x10000000 + 4 * j) for j in range(8)]
                    if rom != independent or len(set(rom)) < 2:
                        raise RuntimeError("Pipelined ROM control comparison failed")
                    data = bytearray()
                    started = time.monotonic()
                    for address in range(0, 0x20000, 1024):
                        data.extend(struct.pack("<256I", *dap.read_words(address, 256)))
                        if len(data) % 8192 == 0:
                            print(f"Readback {len(data)}/{0x20000} bytes; {time.monotonic()-started:.1f}s", flush=True)
                    args.verify_flash.parent.mkdir(parents=True, exist_ok=True)
                    args.verify_flash.write_bytes(data)
                    # The top 88 bytes are CCFG. Boot ROM restores access defaults
                    # there after chip erase, so do not require all-FF in CCFG.
                    dirty = [j for j, value in enumerate(data[:0x1FFA8]) if value != 0xFF]
                    print(f"Readback SHA256: {hashlib.sha256(data).hexdigest()}", flush=True)
                    print(f"Application region non-FF bytes: {len(dirty)}", flush=True)
                    print(f"CCFG: {data[0x1FFA8:].hex()}", flush=True)
                    if dirty:
                        raise RuntimeError(f"Application flash not blank; first offset {dirty[0]:08x}")
                    print("VERIFIED: application flash blank; CCFG retained separately in artifact", flush=True)
        elif args.wuc or args.erase:
            tap.select_wuc()
            capture = tap.scan(True, 10, 0x3FF)
            print(f"WUC+JRC IR capture: 0x{capture:03X}", flush=True)
            marker = 0xA5A5A5A5
            value = tap.scan(False, 40, marker)
            print(f"BYPASS capture: 0x{value:010X}; expected marker delay=2", flush=True)
            if value >> 2 != marker:
                raise RuntimeError("Secondary TAP bypass chain length mismatch")
            if capture & 0x3F != 0x11:
                raise RuntimeError("Unexpected WUC/JRC IR capture")
            if args.erase:
                # WUC is closest to TDO: WUC IR[3:0], then ICEPick IR[5:0].
                # WUC DR[7:0] is followed by ICEPick's one-bit BYPASS.
                for name, request in (("CHIP_ERASE_REQ", 0x02), ("MCU_VD_RESET_REQ", 0x20)):
                    tap.scan(True, 10, (0x3F << 4) | 1, "IRPAUSE")
                    previous = tap.scan(False, 9, request, "DRPAUSE")
                    tap.idle(20)
                    print(f"Issued WUC {name}=0x{request:02X}; captured 0x{previous:03X}", flush=True)
                print("Waiting 5 seconds for ROM erase; verification is still required", flush=True)
                time.sleep(5)


if __name__ == "__main__":
    main()
