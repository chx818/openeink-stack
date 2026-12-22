"""Back up the XL3N's SPI NOR through a read-only SRAM helper."""
import argparse
import hashlib
from pathlib import Path
import subprocess
import sys
import time

FW = Path(__file__).resolve().parents[1]
ROOT = FW.parent
sys.path[:0] = [str(ROOT), str(ROOT / "target-firmware/python-deps")]
from cjtag_diagnose import Probe
from cjtag_flash import read_bytes
from cjtag_target import RawDap, Tap

MAILBOX = 0x20002000


def attach(probe):
    probe.ok([0x11, *int(100_000).to_bytes(4, "little")])
    probe.ok([0x15, 1, 6])
    if probe.command([2, 3]) != b"\x03":
        raise RuntimeError("Probe rejected cJTAG")
    tap = Tap(probe)
    if tap.scan(False, 32) & 0xfffffff != 0xb99a02f:
        raise RuntimeError("Wrong ICEPick ID")
    tap.connect_icepick()
    tap.select_cpu()
    tap.scan(True, 10, 0x3fe)
    if tap.scan(False, 33) & 0xffffffff != 0x4ba00477:
        raise RuntimeError("Wrong CPU DAP ID")
    target = RawDap(tap)
    target.power_up()
    if target.read32(0xe000ed00) != 0x412fc231:
        raise RuntimeError("MEM-AP cannot access the CPU")
    return target


def reset(probe):
    probe.command([0x10, 0, 0x80, 0, 0, 0, 0])
    time.sleep(.15)
    probe.command([0x10, 0x80, 0x80, 0, 0, 0, 0])
    time.sleep(.15)


def helper():
    elf = FW / "build/xl3n_flash_reader.elf"
    binary = elf.with_suffix(".bin")
    zig = ROOT / "target-firmware/python-deps/ziglang/zig.exe"
    linker = ROOT / "target-firmware/nfc-research/ram_nfc_probe.ld"
    subprocess.run([str(zig), "cc", "-target", "thumb-freestanding-eabi", "-mcpu=cortex_m3",
                    "-mthumb", "-Oz", "-ffreestanding", "-fno-builtin", "-nostdlib",
                    f"-Wl,-T,{linker}", "-Wl,-e,entry", "-Wl,--build-id=none",
                    str(FW / "tools/xl3n_flash_reader.c"), "-o", str(elf)], check=True)
    subprocess.run([str(zig), "objcopy", "-O", "binary", str(elf), str(binary)], check=True)
    return binary.read_bytes()


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("address")
    parser.add_argument("--dump", type=Path)
    parser.add_argument("--offset", type=lambda value: int(value, 0), default=0)
    parser.add_argument("--length", type=lambda value: int(value, 0))
    parser.add_argument("--clock", type=int, choices=(100_000, 300_000, 1_000_000), default=100_000)
    args = parser.parse_args()
    code = helper()
    with Probe() as probe:
        reset(probe)
        try:
            target = attach(probe)
            target.halt()
            mac = read_bytes(target, 0x500012e8, 8)[:6][::-1].hex(":").upper()
            if mac != args.address.upper():
                raise RuntimeError(f"Wrong target {mac}")
            target.write_bytes(0x20000000, code)
            if read_bytes(target, 0x20000000, len(code)) != code:
                raise RuntimeError("SRAM helper readback mismatch")
            target.write32(MAILBOX, 0)
            target.write32(0x40082138, 1)
            if not target.read32(0x4008214c) & 1:
                raise RuntimeError("GPIO domain unavailable")
            target.write32(0x40082048, target.read32(0x40082048) | 1)
            target.write32(0x40082028, 1)
            target.run(0x20000000, 0x20004f00)
            time.sleep(.1)
            if target.read32(MAILBOX) != 0x584c5350:
                raise RuntimeError("SRAM reader not ready")

            def read(opcode, offset, count):
                target.write_words(MAILBOX + 8, [offset, count])
                target.write32(MAILBOX + 4, opcode)
                until = time.monotonic() + 3
                while target.read32(MAILBOX + 4):
                    if time.monotonic() > until:
                        raise TimeoutError("SPI reader")
                checksum, error = target.read_words(MAILBOX + 16, 2)
                data = b"\xff" * count if error == 2 else read_bytes(target, MAILBOX + 24, count)
                expected = 2166136261
                for byte in data:
                    expected = ((expected ^ byte) * 16777619) & 0xffffffff
                if error not in (0, 2) or checksum != expected:
                    raise RuntimeError(f"SPI read verification failed at {offset:#x}")
                return data

            identity = read(0x9f, 0, 3)
            print("JEDEC", identity.hex(), "SFDP", read(0x5a, 0, 128).hex(), flush=True)
            if identity != read(0x9f, 0, 3) or identity[2] not in (0x13, 0x14, 0x15):
                raise RuntimeError("Invalid or unsupported JEDEC density")
            if args.dump:
                size = args.length if args.length is not None else (1 << identity[2]) - args.offset
                if args.offset < 0 or args.offset % 1024 or size <= 0 or size % 1024 or args.offset + size > 1 << identity[2]:
                    raise ValueError("Dump range must fit the chip and be aligned to 1 KiB")
                if args.dump.exists():
                    raise FileExistsError(args.dump)
                probe.ok([0x11, *args.clock.to_bytes(4, "little")])
                image = bytearray()
                resume = args.dump.with_suffix(f".{mac.replace(':', '')}-{args.offset:x}-{size:x}.part")
                with resume.open("ab+") as stream:
                    stream.seek(0)
                    image.extend(stream.read())
                    if len(image) % 1024 or len(image) > size:
                        raise RuntimeError("Invalid partial dump length")
                    for offset in range(len(image), size, 1024):
                        block = read(3, args.offset + offset, 1024)
                        stream.write(block)
                        stream.flush()
                        image.extend(block)
                        if len(image) % 65536 == 0:
                            print("NOR read", len(image), flush=True)
                resume.rename(args.dump)
                used = [hex(i) for i in range(0, len(image), 4096) if image[i:i+4096] != b"\xff" * 4096]
                print("Nonblank sectors:", used, flush=True)
                print("SHA256:", hashlib.sha256(image).hexdigest(), flush=True)
        finally:
            reset(probe)


if __name__ == "__main__":
    main()
