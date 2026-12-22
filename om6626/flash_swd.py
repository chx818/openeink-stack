from __future__ import annotations

import argparse
import json
import socket
import struct
import subprocess
import sys
import tempfile
import time
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
OM_DIR = ROOT / "om6626"
SDK_DIR = OM_DIR / "OM6626.SDK"
FLM_ELF = SDK_DIR / "tools/plugins/jlink/Devices/Onmicro/OM662XX.elf"
DEFAULT_BIN = OM_DIR / "dist/zkc21v-m3c-swd/zkc21v-m3c-app.bin"

FLASH_XIP_BASE = 0x00400000
APP_OFFSET = 0x004000
SAFE_END_OFFSET = 0x049000  # end of primary APP slot
SECTOR_SIZE = 4096

# Fixed entry addresses inside OM662XX.elf (verified with arm-none-eabi-nm / objdump)
PRGCODE_OFF = 0x0000A0
PRGCODE_ADDR = 0x20000000
PRGCODE_SIZE = 0x00318C

PRGDATA_ADDR = 0x2000318C
PRGDATA_SIZE = 0x001284

DEVDSCR_OFF = 0x00322C
DEVDSCR_ADDR = 0x20004410
DEVDSCR_SIZE = 0x0010A0

BKPT_ADDR = 0x20007F00
BUF_ADDR = 0x20008000
STACK_TOP = 0x2000FE00

FN_INIT = 0x20002EC4
FN_MBR_WRITE_PART = 0x200007B0
FN_ERASE_SECTOR = 0x20002F8C
FN_PROGRAM_PAGE = 0x20002FB4
FN_VERIFY = 0x20003014
FN_SEGGER_READ = 0x20003134


def crc16_ccitt_om(data: bytes, init: int = 0) -> int:
    crc = init & 0xFFFF
    for b in data:
        crc ^= b << 8
        for _ in range(8):
            crc = (((crc << 1) ^ 0x1021) if (crc & 0x8000) else (crc << 1)) & 0xFFFF
    return crc


class OpenOCDTcl:
    def __init__(self, log_path: Path, speed_khz: int = 2000, port: int = 6666) -> None:
        self.port = port
        self.log_path = log_path
        self.log_file = open(log_path, "w+", encoding="utf-8", errors="replace")
        self.proc = subprocess.Popen(
            [
                "openocd",
                "-f", "interface/cmsis-dap.cfg",
                "-c", "transport select swd",
                "-c", f"adapter speed {speed_khz}",
                "-c", "swd newdap om6626 cpu -irlen 4 -expected-id 0x2ba01477",
                "-c", "dap create om6626.dap -chain-position om6626.cpu",
                "-c", "target create om6626.cpu cortex_m -dap om6626.dap",
                "-c", "gdb_port disabled",
                "-c", "telnet_port disabled",
                "-c", f"tcl_port {port}",
                "-c", "init",
            ],
            stdout=self.log_file,
            stderr=subprocess.STDOUT,
        )
        self.sock: socket.socket | None = None
        deadline = time.time() + 10.0
        while time.time() < deadline:
            if self.proc.poll() is not None:
                self.log_file.flush()
                self.log_file.seek(0)
                raise RuntimeError(f"OpenOCD exited early:\n{self.log_file.read()}")
            try:
                s = socket.create_connection(("127.0.0.1", port), timeout=15.0)
                self.sock = s
                break
            except OSError:
                time.sleep(0.05)
        if not self.sock:
            self.close()
            raise RuntimeError("Timed out connecting to OpenOCD Tcl port")

    def cmd(self, text: str) -> str:
        assert self.sock is not None
        self.sock.sendall(text.encode("utf-8") + b"\x1a")
        chunks: list[bytes] = []
        while True:
            b = self.sock.recv(4096)
            if not b:
                raise RuntimeError("OpenOCD Tcl connection closed")
            idx = b.find(b"\x1a")
            if idx != -1:
                chunks.append(b[:idx])
                break
            chunks.append(b)
        return b"".join(chunks).decode("utf-8", errors="replace").strip()

    def close(self) -> None:
        if self.sock:
            try:
                self.cmd("shutdown")
            except Exception:
                pass
            try:
                self.sock.close()
            except Exception:
                pass
            self.sock = None
        if self.proc.poll() is None:
            self.proc.terminate()
            try:
                self.proc.wait(timeout=3)
            except subprocess.TimeoutExpired:
                self.proc.kill()
        try:
            self.log_file.close()
        except Exception:
            pass

    def halt(self) -> None:
        self.cmd("halt 1000")

    def write_bytes(self, addr: int, data: bytes, tmp_dir: Path, tag: str = "chunk") -> None:
        p = tmp_dir / f"{tag}.bin"
        p.write_bytes(data)
        p_posix = p.resolve().as_posix()
        self.cmd(f'load_image "{p_posix}" 0x{addr:08x} bin')

    def read_bytes(self, addr: int, size: int, tmp_dir: Path, tag: str = "read") -> bytes:
        p = tmp_dir / f"{tag}.bin"
        p_posix = p.resolve().as_posix()
        self.cmd(f'dump_image "{p_posix}" 0x{addr:08x} {size}')
        return p.read_bytes()

    def call(self, fn_addr: int, r0: int = 0, r1: int = 0, r2: int = 0, r3: int = 0, timeout_ms: int = 5000) -> int:
        for reg_cmd in (
            # The loader temporarily replaces application RAM. Keep BLE and
            # timer interrupts masked until the final system reset.
            "reg primask 1",
            f"reg sp 0x{STACK_TOP:08x}",
            f"reg lr 0x{BKPT_ADDR | 1:08x}",
            f"reg r0 0x{r0 & 0xFFFFFFFF:08x}",
            f"reg r1 0x{r1 & 0xFFFFFFFF:08x}",
            f"reg r2 0x{r2 & 0xFFFFFFFF:08x}",
            f"reg r3 0x{r3 & 0xFFFFFFFF:08x}",
            f"reg pc 0x{fn_addr & ~1:08x}",
            "reg xpsr 0x01000000",
        ):
            res = self.cmd(reg_cmd)
            if "error" in res.lower() or "invalid" in res.lower():
                raise RuntimeError(f"Register setup failed ({reg_cmd}): {res}")
        self.cmd("resume")
        deadline = time.time() + (timeout_ms / 1000.0)
        while True:
            self.cmd("poll")
            state = self.cmd("om6626.cpu curstate").strip().lower()
            if state == "halted":
                break
            if time.time() > deadline:
                try:
                    self.cmd("halt 500")
                    pc_dbg = self.cmd("reg pc")
                except Exception as exc:
                    pc_dbg = str(exc)
                raise RuntimeError(f"Timeout calling 0x{fn_addr:08x} (state={state}, {pc_dbg})")
            time.sleep(0.005)
        pc_out = self.cmd("reg pc")
        pc_val = int(pc_out.split()[-1], 16)
        if (pc_val & ~1) != BKPT_ADDR:
            raise RuntimeError(f"Target halted at unexpected PC 0x{pc_val:08x} (expected 0x{BKPT_ADDR:08x}) after calling 0x{fn_addr:08x}")
        out = self.cmd("reg r0")
        return int(out.split()[-1], 16)


def load_flm(ocd: OpenOCDTcl, tmp_dir: Path) -> None:
    elf_bytes = FLM_ELF.read_bytes()
    prg_code = elf_bytes[PRGCODE_OFF : PRGCODE_OFF + PRGCODE_SIZE]
    dev_dscr = elf_bytes[DEVDSCR_OFF : DEVDSCR_OFF + DEVDSCR_SIZE]
    zeros = b"\x00" * PRGDATA_SIZE

    ocd.halt()
    if int(ocd.cmd("read_memory 0x40000004 32 1"), 16) != 0x00A16626:
        ocd.cmd("resume")
        raise RuntimeError("Unexpected chip ID")
    ocd.write_bytes(PRGCODE_ADDR, prg_code, tmp_dir, "prgcode")
    ocd.write_bytes(PRGDATA_ADDR, zeros, tmp_dir, "prgdata")
    ocd.write_bytes(DEVDSCR_ADDR, dev_dscr, tmp_dir, "devdscr")
    # BKPT #0; B . (Thumb: 0xBE00, 0xE7FE) at BKPT_ADDR
    ocd.write_bytes(BKPT_ADDR, struct.pack("<HH", 0xBE00, 0xE7FE), tmp_dir, "bkpt")

    # Verify PrgCode integrity in SRAM against SWD line noise
    rb = ocd.read_bytes(PRGCODE_ADDR, len(prg_code), tmp_dir, "prgcode_rb")
    if rb != prg_code:
        raise RuntimeError("SRAM verification failed for OM662XX PrgCode (try lower SWD speed)")


def flash_read(ocd: OpenOCDTcl, tmp_dir: Path, offset: int, size: int) -> bytes:
    assert size <= 0x8000
    rc = ocd.call(FN_SEGGER_READ, FLASH_XIP_BASE + offset, size, BUF_ADDR)
    if rc != size:
        raise RuntimeError(f"SEGGER_OPEN_Read(0x{offset:06x}, {size}) returned {rc} (expected {size})")
    return ocd.read_bytes(BUF_ADDR, size, tmp_dir, "flash_rb")


def inspect_metadata(ocd: OpenOCDTcl, tmp_dir: Path) -> dict[str, bytes]:
    items = {
        "MBR0_1180": flash_read(ocd, tmp_dir, 0x001180, 0x80),
        "MBR1_2180": flash_read(ocd, tmp_dir, 0x002180, 0x80),
        "CPFT_3000": flash_read(ocd, tmp_dir, 0x003000, 16),
        "CFG_A7000": flash_read(ocd, tmp_dir, 0x0A7000, 32),
        "NVDS_FC000": flash_read(ocd, tmp_dir, 0x0FC000, 16),
    }
    for name, b in items.items():
        print(f"  {name:10s}: {b[:16].hex() if name.startswith('MBR') else len(b)}")
    if items["CPFT_3000"][:4] != b"CPFT":
        raise RuntimeError(f"Unexpected CPFT header at 0x003000: {items['CPFT_3000'][:4]!r}")
    if items["NVDS_FC000"][:4] != b"NVDS":
        raise RuntimeError(f"Unexpected NVDS header at 0x0FC000: {items['NVDS_FC000'][:4]!r}")
    if items["CFG_A7000"][20:28] != b"ZKC21V-N" or items["CFG_A7000"][8:16] != bytes.fromhex("16ff100f15140307"):
        raise RuntimeError("Target board configuration does not match ZKC21V-N")
    return items


def run_probe_and_flash(bin_path: Path | None, speed_khz: int, reset_after: bool,
                        verify_only: bool = False, clear_clock_data: bool = False) -> None:
    app = None
    if bin_path is not None:
        app = bin_path.read_bytes()
        if not 0x100 <= len(app) <= SAFE_END_OFFSET - APP_OFFSET:
            raise RuntimeError("Image length is outside the primary APP slot")
        sp, entry = struct.unpack_from("<II", app)
        start = FLASH_XIP_BASE + APP_OFFSET
        if (not 0x20000000 < sp <= 0x20014000 or sp % 8 or
                not entry & 1 or not start <= (entry & ~1) < start + len(app)):
            raise RuntimeError("Not a bootable OM6626 APP image linked at 0x00404000")
    if not FLM_ELF.exists():
        raise FileNotFoundError(f"Missing flash loader ELF: {FLM_ELF}")

    with tempfile.TemporaryDirectory(prefix="om6626_swd_", ignore_cleanup_errors=True) as tmp:
        tmp_dir = Path(tmp)
        ocd = OpenOCDTcl(tmp_dir / "openocd.log", speed_khz=speed_khz)
        try:
            print(f"Loading OM662XX.elf into SRAM at {speed_khz} kHz...")
            load_flm(ocd, tmp_dir)

            rc = ocd.call(FN_INIT, FLASH_XIP_BASE, 0, 2)
            if rc != 0:
                raise RuntimeError(f"FLM Init returned {rc} (check BOOT->GND strap / power)")

            print("Pre-flash target metadata:")
            pre = inspect_metadata(ocd, tmp_dir)

            if app is None:
                print("Probe-only succeeded cleanly.")
                return

            app_len = len(app)
            app_crc = crc16_ccitt_om(app, 0)
            if APP_OFFSET + app_len > SAFE_END_OFFSET:
                raise RuntimeError(f"Firmware too large ({app_len} bytes); crosses 0x{SAFE_END_OFFSET:06x}")

            t0 = time.time()
            if not verify_only:
                end_aligned = (APP_OFFSET + app_len + SECTOR_SIZE - 1) & ~(SECTOR_SIZE - 1)
                sectors = (end_aligned - APP_OFFSET) // SECTOR_SIZE
                print(f"Erasing {sectors} sectors (0x{APP_OFFSET:06X}..0x{end_aligned:06X})...")
                for addr in range(APP_OFFSET, end_aligned, SECTOR_SIZE):
                    rc = ocd.call(FN_ERASE_SECTOR, FLASH_XIP_BASE + addr)
                    if rc != 0:
                        raise RuntimeError(f"EraseSector(0x{addr:06x}) returned {rc}")
                if clear_clock_data:
                    for addr in range(0x0F0000, 0x0F5000, SECTOR_SIZE):
                        rc = ocd.call(FN_ERASE_SECTOR, FLASH_XIP_BASE + addr)
                        if rc != 0:
                            raise RuntimeError(f"EraseSector(0x{addr:06x}) returned {rc}")

                print(f"Programming & verifying {app_len} bytes (crc16=0x{app_crc:04X})...")
                for off in range(0, app_len, SECTOR_SIZE):
                    chunk = app[off : off + SECTOR_SIZE]
                    addr = APP_OFFSET + off
                    ocd.write_bytes(BUF_ADDR, chunk, tmp_dir, "page")
                    rc = ocd.call(FN_PROGRAM_PAGE, FLASH_XIP_BASE + addr, len(chunk), BUF_ADDR)
                    if rc != 0:
                        raise RuntimeError(f"ProgramPage(0x{addr:06x}, {len(chunk)}) returned {rc}")
                    vrc = ocd.call(FN_VERIFY, FLASH_XIP_BASE + addr, len(chunk), BUF_ADDR)
                    expected = (FLASH_XIP_BASE + addr + len(chunk)) & 0xFFFFFFFF
                    if vrc != expected:
                        raise RuntimeError(f"Verify(0x{addr:06x}) mismatch: got 0x{vrc:08x}, expect 0x{expected:08x}")

                # Update MBR0 (0x001000) & MBR1 (0x002000) directly without hanging on ICACHE UnInit
                rc = ocd.call(FN_MBR_WRITE_PART, 0x60, APP_OFFSET, app_len, app_crc)
                if rc != 0:
                    raise RuntimeError(f"mbr_write_part(0x60, 0x{APP_OFFSET:06x}, {app_len}, 0x{app_crc:04x}) returned {rc}")

            print("Post-flash target metadata:")
            post = inspect_metadata(ocd, tmp_dir)
            if post["CPFT_3000"] != pre["CPFT_3000"]:
                raise RuntimeError("CPFT changed after flash!")
            if post["CFG_A7000"] != pre["CFG_A7000"]:
                raise RuntimeError("ZKC Config @ 0x0A7000 changed after flash!")
            if post["NVDS_FC000"] != pre["NVDS_FC000"]:
                raise RuntimeError("NVDS @ 0x0FC000 changed after flash!")

            # Verify whichever MBR (0x1000 or 0x2000) holds the active 0xAA55 (bytes 55 AA) signature has our APP entry
            sig0 = struct.unpack_from("<H", post["MBR0_1180"], 0x7E)[0]
            sig1 = struct.unpack_from("<H", post["MBR1_2180"], 0x7E)[0]
            active_name, active_mbr = (("MBR1", post["MBR1_2180"]) if sig1 == 0xAA55 else ("MBR0", post["MBR0_1180"]))
            if sig0 != 0xAA55 and sig1 != 0xAA55:
                raise RuntimeError(f"Neither MBR0 (0x{sig0:04x}) nor MBR1 (0x{sig1:04x}) has active 0xAA55 signature!")
            mbr_crc, mbr_start4k = struct.unpack_from("<HB", active_mbr, 4)
            mbr_len = struct.unpack_from("<I", active_mbr, 10)[0]
            if mbr_crc != app_crc or mbr_start4k != (APP_OFFSET >> 12) or mbr_len != app_len:
                raise RuntimeError(
                    f"{active_name} mismatch: start4k=0x{mbr_start4k:02x} len={mbr_len} crc=0x{mbr_crc:04x} "
                    f"(expected start4k=0x{APP_OFFSET>>12:02x} len={app_len} crc=0x{app_crc:04x})"
                )

            # Full readback verification of written app
            rb_chunks: list[bytes] = []
            for off in range(0, app_len, SECTOR_SIZE):
                sz = min(SECTOR_SIZE, app_len - off)
                rb_chunks.append(flash_read(ocd, tmp_dir, APP_OFFSET + off, sz))
            rb_app = b"".join(rb_chunks)
            if rb_app != app:
                raise RuntimeError("Full app readback mismatch!")

            elapsed = time.time() - t0
            print(f"FLASH & FULL READBACK VERIFIED OK in {elapsed:.1f}s ({active_name} 0x55AA, crc=0x{mbr_crc:04x}, len={mbr_len})")

            if reset_after:
                # Reboot chip to run newly flashed firmware (if BOOT is released, ROM boots APP)
                ocd.cmd("reset run")
                # OpenOCD can leave DHCSR.C_DEBUGEN asserted after shutdown.
                # Detach only our own running session. Do not change the SWD
                # pin mux or any nonvolatile debug settings.
                state = int(ocd.cmd("set dhcsr [read_memory 0xe000edf0 32 1]"), 0)
                if state & (1 << 17):
                    raise RuntimeError("Reset issued but CPU is still halted")
                if state & 1:
                    ocd.cmd("write_memory 0xe000edf0 32 {0xa05f0000}")
                    if int(ocd.cmd("set dhcsr [read_memory 0xe000edf0 32 1]"), 0) & 1:
                        raise RuntimeError("Flash verified but debugger did not detach")
                print("Target reset issued; debugger detached, SWD retained.")
        finally:
            ocd.close()


def main() -> None:
    ap = argparse.ArgumentParser(description="OM6626B ZKC21V SWD Flasher via OpenOCD + OM662XX.elf")
    ap.add_argument("--probe-only", action="store_true", help="Read metadata without erasing/writing")
    ap.add_argument("--verify-only", action="store_true", help="Verify written flash image & MBR against --bin without writing")
    ap.add_argument("--bin", type=Path, default=DEFAULT_BIN, help="Application binary path")
    ap.add_argument("--speed", type=int, default=1000, help="SWD clock kHz (default 1000)")
    ap.add_argument("--clear-clock-data", action="store_true", help="Also erase the five clock data sectors")
    ap.add_argument("--reset", action="store_true", help="Issue reset run after verification")
    args = ap.parse_args()

    run_probe_and_flash(None if args.probe_only else args.bin, args.speed, args.reset, verify_only=args.verify_only,
                        clear_clock_data=args.clear_clock_data)


if __name__ == "__main__":
    main()
