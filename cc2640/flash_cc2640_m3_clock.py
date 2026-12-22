"""Fast one-click cJTAG flasher for the CC2640R2F M3 standalone clock firmware.

Uses batched CMSIS-DAP DAP_Transfer (0x05) over the ESP32-S3 CherryDAP probe,
falls back cleanly from libusb_package to usb.backend.libusb1 on Python 3.14+,
and locates or extracts the TI cc26x0 SRAM flash loader automatically.
"""

import argparse
from datetime import datetime
import hashlib
import json
from pathlib import Path
import re
import struct
import sys
import time

import usb.backend.libusb1
import usb.core
import usb.util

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

SCRIPT_DIR = Path(__file__).resolve().parent
DEFAULT_IMAGE = SCRIPT_DIR / "firmware/dist/m3-clock/firmware.bin"
DEFAULT_MANIFEST = SCRIPT_DIR / "firmware/dist/m3-clock/manifest.json"
LOADER_CANDIDATES = (
    Path(r"C:\esp\openocd\contrib\loaders\flash\cc26xx\cc26x0_algo.inc"),
    Path.home() / "Tools" / "openocd" / "bin" / "openocd.exe",
)

# Flash sectors reserved for M3 user cards, custom canvas, and BLE NV.
PRESERVED_SECTORS = range(0x1A000, 0x1F000, 4096)


def _usb_backend():
    try:
        import libusb_package
        return libusb_package.get_libusb1_backend()
    except ImportError:
        backend = usb.backend.libusb1.get_backend()
        if backend is None:
            raise RuntimeError("libusb-1.0 backend unavailable; install libusb or libusb-package")
        return backend


class Probe:
    """CMSIS-DAP v2 USB bulk wrapper with stale-packet drain on open."""

    def __enter__(self):
        self.dev = usb.core.find(
            idVendor=0x0D28, idProduct=0x0204, backend=_usb_backend()
        )
        if self.dev is None:
            raise RuntimeError("CherryDAP USB probe (0D28:0204) not found")
        intf = self.dev.get_active_configuration()[(0, 0)]
        self.tx = next(e for e in intf if not e.bEndpointAddress & 0x80)
        self.rx = next(e for e in intf if e.bEndpointAddress & 0x80)
        usb.util.claim_interface(self.dev, 0)
        self._drain_rx()
        return self

    def _drain_rx(self):
        while True:
            try:
                self.rx.read(512, timeout=20)
            except usb.core.USBTimeoutError:
                return

    def command(self, payload):
        self.tx.write(bytes(payload), timeout=5000)
        reply = bytes(self.rx.read(512, timeout=5000))
        if not reply or reply[0] != payload[0]:
            raise RuntimeError(f"Unexpected DAP reply for 0x{payload[0]:02X}: {reply.hex()}")
        return reply[1:]

    def ok(self, payload):
        reply = self.command(payload)
        if reply != b"\x00":
            raise RuntimeError(f"DAP command 0x{payload[0]:02X} failed: {reply.hex()}")

    def idle(self):
        self.command([0x10, 0x80, 0x80, 0, 0, 0, 0])
        self.ok([3])

    def reset_pulse(self, low_s=0.12, high_s=0.12):
        self.command([0x10, 0, 0x80, 0, 0, 0, 0])
        time.sleep(low_s)
        self.command([0x10, 0x80, 0x80, 0, 0, 0, 0])
        time.sleep(high_s)

    def __exit__(self, exc_type, exc, tb):
        try:
            self.idle()
        except Exception:
            pass
        finally:
            usb.util.release_interface(self.dev, 0)
            usb.util.dispose_resources(self.dev)


class PackedTap:
    """IEEE 1149.1/1149.7 TAP driver packing TMS=0 runs into DAP_JTAG_Sequence."""

    def __init__(self, probe):
        self.probe = probe
        self.state = "IDLE"

    def bits(self, items):
        groups = []
        offset = 0
        state = self.state
        while offset < len(items):
            tms, tdi = items[offset]
            count, value = 1, int(tdi)
            if not tms and state in ("DRSHIFT", "IRSHIFT", "IDLE"):
                while offset + count < len(items) and count < 64 and not items[offset + count][0]:
                    value |= int(items[offset + count][1]) << count
                    count += 1
            groups.append((int(tms), count, value))
            state = TRANSITIONS[state][int(tms)]
            offset += count
        payload = bytearray([0x14, len(groups)])
        for tms, count, value in groups:
            payload.append(0x80 | (tms << 6) | (count & 63))
            payload.extend(value.to_bytes((count + 7) // 8, "little"))
        reply = self.probe.command(payload)
        expected_bytes = 1 + sum((count + 7) // 8 for _, count, _ in groups)
        if len(reply) != expected_bytes or reply[0]:
            raise RuntimeError("Invalid packed TAP reply")
        output = []
        cursor = 1
        for _, count, _ in groups:
            size = (count + 7) // 8
            value = int.from_bytes(reply[cursor:cursor + size], "little")
            output.extend((value >> bit) & 1 for bit in range(count))
            cursor += size
        self.state = state
        return output

    def move(self, target):
        from collections import deque
        queue = deque([(self.state, [])])
        seen = {self.state}
        while queue:
            state, path = queue.popleft()
            if state == target:
                if path:
                    self.bits([(bit, 0) for bit in path])
                return
            for bit, next_state in enumerate(TRANSITIONS[state]):
                if next_state not in seen:
                    seen.add(next_state)
                    queue.append((next_state, path + [bit]))
        raise RuntimeError(f"No TAP path to {target}")

    def scan(self, ir, count, value=0, end="IDLE"):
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

    def router_write(self, block, register, value):
        self.scan(True, 6, 2, "IRPAUSE")
        request = 0x80000000 | (block << 28) | (register << 24) | value
        self.scan(False, 32, request, "DRPAUSE")

    def router_read(self, block, register):
        self.scan(True, 6, 2, "IRPAUSE")
        address = (block << 28) | (register << 24)
        self.scan(False, 32, address, "DRPAUSE")
        return self.scan(False, 32, address, "DRPAUSE")

    def select_cpu(self):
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


class FastDap:
    """ARM ADIv5 access over batched CMSIS-DAP DAP_Transfer (0x05)."""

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
            raise RuntimeError(f"DAP_Transfer req=0x{request:02X} failed: {reply.hex()}")
        return int.from_bytes(reply[2:6], "little") if request & 2 else None

    def power_up(self):
        self.transfer(8, 0)
        self.transfer(4, 0x50000000)
        deadline = time.monotonic() + 3.0
        status = 0
        while time.monotonic() < deadline:
            status = self.transfer(6)
            if status & 0xA0000000 == 0xA0000000:
                return status
            time.sleep(0.01)
        raise RuntimeError(f"DAP power-up timeout: 0x{status:08X}")

    def read32(self, address):
        self.transfer(8, 0)
        self.transfer(1, 0x23000052)
        self.transfer(5, address)
        return self.transfer(15)

    def write32(self, address, value):
        self.transfer(8, 0)
        self.transfer(1, 0x23000052)
        self.transfer(5, address)
        self.transfer(13, value)

    def halt(self):
        self.write32(0xE000EDF0, 0xA05F0003)
        deadline = time.monotonic() + 2.0
        while time.monotonic() < deadline:
            if self.read32(0xE000EDF0) & (1 << 17):
                return
        raise RuntimeError("CPU halt timeout")

    def core_write(self, register, value):
        self.write32(0xE000EDF8, value)
        self.write32(0xE000EDF4, 0x10000 | register)
        if not self.read32(0xE000EDF0) & (1 << 16):
            raise RuntimeError("Core register write did not complete")

    def run(self, entry, stack):
        self.core_write(20, 1)
        self.core_write(13, stack)
        self.core_write(16, 0x01000000)
        self.core_write(15, entry | 1)
        self.write32(0xE000EDF0, 0xA05F0001)

    def read_words(self, address, count):
        if address & 3 or count < 1 or (address & 1023) + 4 * count > 1024:
            raise ValueError("Read must fit an aligned 1 KiB MEM-AP window")
        self.transfer(8, 0)
        self.transfer(1, 0x23000052)
        self.transfer(5, address)
        words = []
        remaining = count
        while remaining:
            n = min(15, remaining)
            req = bytearray([0x05, 0, n])
            req.extend([0x0F] * n)
            rep = self.probe.command(req)
            if len(rep) != 2 + 4 * n or rep[0] != n or rep[1] != 1:
                raise RuntimeError(f"Batched read failed at 0x{address:08X}: {rep.hex()}")
            words.extend(struct.unpack(f"<{n}I", rep[2:]))
            remaining -= n
        return words

    def read_bytes(self, address, count):
        data = bytearray()
        while len(data) < count:
            cursor = address + len(data)
            length = min(count - len(data), 1024 - (cursor & 1023))
            words = self.read_words(cursor, (length + 3) // 4)
            data.extend(struct.pack(f"<{len(words)}I", *words)[:length])
        return bytes(data)

    def write_words(self, address, words):
        if address & 3 or not words or (address & 1023) + 4 * len(words) > 1024:
            raise ValueError("Write must fit an aligned 1 KiB MEM-AP window")
        self.transfer(8, 0)
        self.transfer(1, 0x23000052)
        self.transfer(5, address)
        idx = 0
        while idx < len(words):
            batch = words[idx:idx + 12]
            req = bytearray([0x05, 0, len(batch)])
            for w in batch:
                req.append(0x0D)
                req.extend(struct.pack("<I", w))
            rep = self.probe.command(req)
            if rep[:2] != bytes([len(batch), 1]):
                raise RuntimeError(f"Batched write failed at 0x{address + 4 * idx:08X}: {rep.hex()}")
            idx += len(batch)

    def write_bytes(self, address, data):
        if len(data) & 3:
            data += bytes(4 - (len(data) & 3))
        offset = 0
        while offset < len(data):
            cursor = address + offset
            chunk = data[offset:offset + min(1024 - (cursor & 1023), len(data) - offset)]
            self.write_words(cursor, struct.unpack(f"<{len(chunk) // 4}I", chunk))
            offset += len(chunk)


def load_flash_algo(explicit_path=None):
    """Load cc26x0_algo bytes from .inc file or extract from local openocd.exe."""
    candidates = [explicit_path] if explicit_path else list(LOADER_CANDIDATES)
    for path in candidates:
        if path is None or not path.exists():
            continue
        if path.suffix.lower() == ".exe":
            raw = path.read_bytes()
            idx = 0
            while True:
                idx = raw.find(b"\x08\xb5", idx)
                if idx < 0 or idx + 0x4C00 > len(raw):
                    break
                chunk = raw[idx:idx + 0x4C00]
                if (
                    chunk[0x1C00:] == b"\x00" * (0x4C00 - 0x1C00)
                    and b"\xd8\x1b\x00\x20" in chunk
                    and b"\x00\x1c\x00\x20" in chunk
                    and b"\x00\x2c\x00\x20" in chunk
                ):
                    return chunk.rstrip(b"\x00")
                idx += 2
        else:
            loader = bytes(
                int(s, 16)
                for s in re.findall(r"0x([0-9a-fA-F]{2})(?=,|\s|$)", path.read_text(encoding="utf-8", errors="ignore"))
            )
            if 512 < len(loader) <= 0x4C00 and loader[:2] == b"\x08\xb5":
                return loader.rstrip(b"\x00")
    raise FileNotFoundError("Could not find cc26x0_algo.inc or openocd.exe with CC26x0 loader")


def verify_image(image_path, manifest_path):
    image = image_path.read_bytes()
    if len(image) != 0x20000:
        raise RuntimeError(f"Expected 128 KiB image, got {len(image)} bytes")
    sha = hashlib.sha256(image).hexdigest()
    if manifest_path and manifest_path.exists():
        meta = json.loads(manifest_path.read_text(encoding="utf-8"))
        if meta.get("full_link_complete") is not True or meta.get("panel") != "m3":
            raise RuntimeError("Manifest does not describe a complete M3 build")
        if meta.get("sha256") != sha:
            raise RuntimeError(f"Image SHA256 mismatch: {sha} != {meta.get('sha256')}")
    if image[0x1FFD0:0x1FFD8] != b"\xff" * 8:
        raise RuntimeError("Image overrides factory BLE address")
    stack, entry = struct.unpack_from("<2I", image)
    if not 0x20000000 < stack <= 0x20005000 or not entry & 1 or entry >= 0x20000:
        raise RuntimeError("Invalid Cortex-M3 reset vectors")
    erase_conf, _, dap0 = struct.unpack_from("<3I", image, 0x1FFDC)
    if not erase_conf & 0x100 or (dap0 >> 16) & 0xFF != 0xC5:
        raise RuntimeError("Image disables chip erase or CPU debug access")
    return image, sha


def attach_cpu(probe, clock):
    probe.reset_pulse()
    probe.ok([0x11, *clock.to_bytes(4, "little")])
    probe.ok([0x15, 1, 6])
    if probe.command([2, 3]) != b"\x03":
        raise RuntimeError("Probe rejected cJTAG")
    tap = PackedTap(probe)
    icepick_id = tap.scan(False, 32)
    if icepick_id & 0x0FFFFFFF != 0x0B99A02F:
        raise RuntimeError(f"Unexpected ICEPick ID: 0x{icepick_id:08X}")
    tap.connect_icepick()
    tap.select_cpu()
    tap.scan(True, 10, 0x3FE)
    cpu_id = tap.scan(False, 33) & 0xFFFFFFFF
    if cpu_id != 0x4BA00477:
        raise RuntimeError(f"Unexpected CPU DAP ID: 0x{cpu_id:08X}")
    dap = FastDap(probe)
    dap.power_up()
    if dap.read32(0xE000ED00) != 0x412FC231:
        raise RuntimeError("Target is not a CC2640 Cortex-M3")
    dap.halt()
    mac = dap.read_bytes(0x500012E8, 8)[:6][::-1].hex(":").upper()
    return dap, mac


def wuc_chip_erase(probe):
    probe.reset_pulse()
    probe.ok([0x11, *int(100_000).to_bytes(4, "little")])
    probe.ok([0x15, 1, 6])
    if probe.command([2, 3]) != b"\x03":
        raise RuntimeError("Probe rejected cJTAG")
    tap = PackedTap(probe)
    if tap.scan(False, 32) & 0x0FFFFFFF != 0x0B99A02F:
        raise RuntimeError("Unexpected ICEPick ID before WUC erase")
    tap.connect_icepick()
    tap.select_wuc()
    if tap.scan(True, 10, 0x3FF) & 0x3F != 0x11:
        raise RuntimeError("Unexpected WUC IR capture")
    marker = 0xA5A5A5A5
    if tap.scan(False, 40, marker) >> 2 != marker:
        raise RuntimeError("Unexpected WUC bypass length")
    for request in (0x02, 0x20):
        tap.scan(True, 10, 0x3F1, "IRPAUSE")
        tap.scan(False, 9, request, "DRPAUSE")
        tap.idle(20)
    print("  WUC chip erase issued, waiting 5s...", flush=True)
    time.sleep(5.0)


class LoaderWriteProtectError(RuntimeError):
    """Raised when the TI Flash loader reports FAPI_STATUS_FSM_ERROR (0x00040102)."""


def wait_loader(dap, params, timeout=10.0):
    deadline = time.monotonic() + timeout
    while time.monotonic() < deadline:
        status = dap.read32(params + 12)
        if status == 0:
            return
        if status == 0x00040102:
            raise LoaderWriteProtectError("TI Flash loader error: 0x00040102")
        if status != 0xFFFFFFFF:
            raise RuntimeError(f"TI Flash loader error: 0x{status:08X}")
        time.sleep(0.005)
    raise RuntimeError("TI Flash loader timed out")


def read_full_flash(dap, label):
    t0 = time.monotonic()
    data = bytearray()
    for addr in range(0, 0x20000, 4096):
        data.extend(dap.read_bytes(addr, 4096))
        if len(data) % 32768 == 0:
            print(f"  {label}: {len(data) // 1024}/128 KiB ({time.monotonic() - t0:.1f}s)", flush=True)
    return bytes(data)


def flash_one_board(image, image_sha, loader_code, clock, do_backup, full_erase):
    t_total = time.monotonic()
    today = datetime.now().strftime("%Y%m%d")

    with Probe() as probe:
        dap, mac = attach_cpu(probe, clock)
        mac_key = mac.replace(":", "")
        suffix = mac_key[-6:]
        backup_dir = SCRIPT_DIR / "backups" / mac_key / today
        backup_dir.mkdir(parents=True, exist_ok=True)
        print(f"Connected: {mac} (BLE name: M3-CLK-{suffix})", flush=True)

        head = dap.read_bytes(0, 8)
        image_valid = dap.read32(0x1FFEC)
        is_blank = head == b"\xff" * 8
        # Stock Hanshow firmware uses a non-zero CCFG IMAGE_VALID_CONF (0x1E000)
        # and/or SP=0x20004C00, and applies sector write-protection at boot.
        is_stock = (not is_blank) and (image_valid != 0 or head[:4] == b"\x00\x4c\x00\x20")

        existing_backups = list((SCRIPT_DIR / "backups" / mac_key).rglob("*.bin"))
        has_stock_backup = any(
            p.stat().st_size == 0x20000 and "readback" not in p.name
            for p in existing_backups
        )
        if do_backup and not has_stock_backup and not is_blank:
            stock = read_full_flash(dap, "Backup stock")
            stock_sha = hashlib.sha256(stock).hexdigest()
            stock_path = backup_dir / f"{stock_sha}.bin"
            stock_path.write_bytes(stock)
            print(f"  Saved stock backup: {stock_path}", flush=True)
        elif has_stock_backup:
            print("  Stock backup already exists on disk; skipping backup read.", flush=True)

        # Do not automatically chip-erase a connected M3. The upper flash
        # sectors contain user cards and BLE NV, so a protected-sector error
        # must stop this install instead of erasing those records.
        need_wuc_erase = full_erase

    if need_wuc_erase:
        with Probe() as probe:
            wuc_chip_erase(probe)
        target_sectors = list(range(0, 0x20000, 4096))
    elif is_blank:
        print("  Blank Flash detected; programming all 32 sectors.", flush=True)
        target_sectors = list(range(0, 0x20000, 4096))
    else:
        print("  Existing custom firmware detected; preserving 0x1A000-0x1EFFF user data.", flush=True)
        target_sectors = [a for a in range(0, 0x20000, 4096) if a not in PRESERVED_SECTORS]

    def program_and_verify(sectors):
        with Probe() as probe:
            dap, mac_check = attach_cpu(probe, clock)
            if mac_check != mac:
                raise RuntimeError(f"Target changed during erase: {mac_check} != {mac}")

            dap.write_bytes(0x20000000, loader_code)
            if dap.read_bytes(0x20000000, len(loader_code)) != loader_code:
                raise RuntimeError("SRAM loader verification failed")
            dap.run(0x20000000, 0x20004F00)
            time.sleep(0.05)
            ready = tuple(dap.read_words(0x20001BD8, 10))
            if ready != (0, 0, 0, 0, 0x20001C00, 0, 0, 0, 0, 0x20002C00):
                raise RuntimeError(f"SRAM loader init failed: {[hex(v) for v in ready]}")

            t_prog = time.monotonic()
            pending = None
            for idx, addr in enumerate(sectors):
                buf, params = ((0x20001C00, 0x20001BD8), (0x20002C00, 0x20001BEC))[idx & 1]
                # Upload into the idle SRAM buffer while the previous sector flashes.
                dap.write_bytes(buf, image[addr:addr + 4096])
                if pending is not None:
                    wait_loader(dap, pending[0])
                    print(f"  Programmed 0x{pending[1]:05X} ({time.monotonic() - t_prog:.1f}s)", flush=True)
                dap.write_words(params, [addr, 4096, 3, 0xFFFFFFFF])
                pending = (params, addr)
            if pending is not None:
                wait_loader(dap, pending[0])
                print(f"  Programmed 0x{pending[1]:05X} ({time.monotonic() - t_prog:.1f}s)", flush=True)

            dap.halt()
            readback = read_full_flash(dap, "Verify Flash")
            for addr in sectors:
                if readback[addr:addr + 4096] != image[addr:addr + 4096]:
                    raise RuntimeError(f"Flash verification mismatch at sector 0x{addr:05X}")
            rb_path = backup_dir / "m3-clock-readback.bin"
            rb_path.write_bytes(readback)
            rb_sha = hashlib.sha256(readback).hexdigest()
            if len(sectors) == 32 and rb_sha != image_sha:
                raise RuntimeError(f"Full readback SHA256 mismatch: {rb_sha}")

            dap.write32(0xE000EDFC, 0)
            dap.write32(0xE000ED0C, 0x05FA0004)
            probe.reset_pulse(0.1, 0.1)
            return rb_sha

    try:
        rb_sha = program_and_verify(target_sectors)
    except LoaderWriteProtectError:
        raise RuntimeError(
            "Flash write-protected. Stopped without chip erase so the reserved "
            "0x1A000-0x1EFFF user-data sectors remain intact."
        )

    print(
        f"DONE in {time.monotonic() - t_total:.1f}s! "
        f"Verified SHA256={rb_sha[:16]}... -> BLE: M3-CLK-{suffix}",
        flush=True,
    )


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--image", type=Path, default=DEFAULT_IMAGE)
    parser.add_argument("--manifest", type=Path, default=DEFAULT_MANIFEST)
    parser.add_argument("--loader", type=Path, default=None)
    parser.add_argument("--clock", type=int, default=1_000_000)
    parser.add_argument("--no-backup", action="store_true", help="skip reading stock backup before WUC erase")
    parser.add_argument("--full-erase", action="store_true", help="force WUC chip erase even on non-stock firmware")
    parser.add_argument("--loop", action="store_true", help="flash boards repeatedly in a loop")
    args = parser.parse_args()

    image, image_sha = verify_image(args.image, args.manifest)
    loader_code = load_flash_algo(args.loader)
    print(f"Firmware ready: {args.image.name} ({image_sha[:16]}...), loader {len(loader_code)}B", flush=True)

    while True:
        try:
            flash_one_board(
                image=image,
                image_sha=image_sha,
                loader_code=loader_code,
                clock=args.clock,
                do_backup=not args.no_backup,
                full_erase=args.full_erase,
            )
        except Exception as exc:
            print(f"ERROR: {exc}", file=sys.stderr, flush=True)
            if not args.loop:
                return 1
        if not args.loop:
            return 0
        ans = input("\n换好下一块板子后按 Enter 继续刷写（输入 q 回车退出）: ").strip().lower()
        if ans == "q":
            return 0


if __name__ == "__main__":
    raise SystemExit(main())
