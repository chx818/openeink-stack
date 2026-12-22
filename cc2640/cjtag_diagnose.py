"""Read-only cJTAG diagnostics through USB bulk, without opening a COM port.

The default releases the probe pins and samples their digital levels. --read-id
also performs cJTAG activation and scans the reset-default data register. No
memory, flash, unlock, or erase commands are implemented here.
"""

import argparse
import struct
import time

import libusb_package
import usb.core
import usb.util


class Probe:
    def __enter__(self):
        self.dev = usb.core.find(
            idVendor=0x0D28, idProduct=0x0204,
            backend=libusb_package.get_libusb1_backend(),
        )
        if self.dev is None:
            raise RuntimeError("CherryDAP USB interface is not present")
        intf = self.dev.get_active_configuration()[(0, 0)]
        self.tx = next(e for e in intf if not e.bEndpointAddress & 0x80)
        self.rx = next(e for e in intf if e.bEndpointAddress & 0x80)
        usb.util.claim_interface(self.dev, 0)
        return self

    def command(self, payload):
        self.tx.write(bytes(payload), timeout=5000)
        reply = bytes(self.rx.read(512, timeout=5000))
        if not reply or reply[0] != payload[0]:
            raise RuntimeError(f"Unexpected DAP reply: {reply.hex()}")
        return reply[1:]

    def info(self, info_id):
        data = self.command([0, info_id])
        if not data or len(data) < 1 + data[0]:
            raise RuntimeError("Truncated DAP_Info response")
        return data[1:1 + data[0]]

    def idle(self):
        self.command([0x10, 0x80, 0x80, 0, 0, 0, 0])
        self.ok([3])

    def pins(self):
        reply = self.command([0x10, 0, 0, 0, 0, 0, 0])
        if len(reply) != 1:
            raise RuntimeError("Invalid pin response")
        return reply[0]

    def snapshot(self):
        data = self.command([0x9F])
        if len(data) != 52 or data[0] != 1:
            print("GPIO register snapshot is unavailable in this firmware")
            return
        names = ("input", "output_latch", "output_enable", "iomux_nrst",
                 "iomux_tms", "iomux_tck", "matrix_nrst", "matrix_tms",
                 "matrix_tck", "clock_delay", "fast_clock", "cpu_hz")
        values = dict(zip(names, struct.unpack("<12I", data[4:])))
        print("Probe GPIO registers:", {k: hex(v) for k, v in values.items()})
        for pin, label in zip(data[1:4], ("NRST", "TMS", "TCK")):
            enabled = bool(values["output_enable"] & (1 << pin))
            print(f"{label} GPIO{pin}: output_enable={enabled}")

    def ok(self, payload):
        reply = self.command(payload)
        if reply != b"\x00":
            raise RuntimeError(f"Command {payload[0]:02x} failed: {reply.hex()}")

    def sequence(self, items):
        payload = bytearray([0x14, len(items)])
        for clocks, tms, capture in items:
            payload.append((clocks & 63) | (tms << 6) | (capture << 7))
            payload.extend(bytes((clocks + 7) // 8))
        reply = self.command(payload)
        if not reply or reply[0] != 0:
            raise RuntimeError(f"JTAG sequence failed: {reply.hex()}")
        return reply[1:]

    def reset_default_id(self):
        # Run-Test/Idle -> Capture-DR -> Shift-DR -> Update-DR -> Idle.
        data = self.sequence([
            (1, 1, False), (2, 0, False), (31, 0, True),
            (1, 1, True), (1, 1, False), (1, 0, False),
        ])
        if len(data) != 5:
            raise RuntimeError(f"Unexpected scan response: {data.hex()}")
        return (int.from_bytes(data[:4], "little") & 0x7FFFFFFF) | ((data[4] & 1) << 31)

    def __exit__(self, exc_type, exc, tb):
        try:
            self.idle()
        finally:
            usb.util.release_interface(self.dev, 0)
            usb.util.dispose_resources(self.dev)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--read-id", action="store_true")
    parser.add_argument("--clock", type=int, default=10000)
    args = parser.parse_args()
    if not 1000 <= args.clock <= 1000000:
        parser.error("clock must be between 1000 and 1000000 Hz")
    with Probe() as probe:
        print("Protocol:", probe.info(4).rstrip(b"\0").decode(errors="replace"))
        print("Firmware:", probe.info(9).rstrip(b"\0").decode(errors="replace"))
        print("Capabilities:", probe.info(0xF0).hex())
        probe.idle()
        probe.snapshot()
        for _ in range(10):
            time.sleep(0.1)
            pins = probe.pins()
            print(f"idle NRST={(pins >> 7) & 1} TCK={pins & 1} TMS={(pins >> 1) & 1}")
        if args.read_id:
            probe.ok([0x11, *args.clock.to_bytes(4, "little")])
            probe.ok([0x15, 1, 6])
            reply = probe.command([2, 3])
            if reply != b"\x03":
                raise RuntimeError(f"cJTAG port rejected: {reply.hex()}")
            ident = probe.reset_default_id()
            known = (ident & 0x0FFFFFFF) == 0x0B99A02F or ident == 0x4BA00477
            print(f"Reset-default ID: 0x{ident:08X}; known CC26xx ID: {known}")
            return 0 if known else 2


if __name__ == "__main__":
    raise SystemExit(main())
