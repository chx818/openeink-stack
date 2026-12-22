from __future__ import annotations

import argparse
import json
import struct
import sys
import tempfile
import time
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent.parent
sys.path.insert(0, str(ROOT / "om6626"))
from flash_swd import OpenOCDTcl  # noqa: E402

LAB_DIR = Path(__file__).resolve().parent
SYM_FILE = LAB_DIR / "dist" / "symbols.json"

# Must match lab_mailbox_t in lut_lab.c
OFF_MAGIC = 0
OFF_SEQ = 4
OFF_DONE_SEQ = 8
OFF_OP = 12
OFF_FLAGS = 16
OFF_TIMEOUT_MS = 20
OFF_OLD_PAT = 24
OFF_NEW_PAT = 28
OFF_CTRL2 = 32
OFF_LUT_LEN = 36

OFF_BORDER = 40
OFF_DISP1_0 = 41
OFF_DISP1_1 = 42
OFF_DUMMY_LINE = 43
OFF_GATE_TIME = 44
OFF_TEMP_MSB = 45
OFF_TEMP_LSB = 46
OFF_VGH_VGL = 47
OFF_VSH1 = 48
OFF_VSH2 = 49
OFF_VSL = 50
OFF_VCOM = 51
OFF_EOPT = 52
OFF_WIN_X0 = 53
OFF_WIN_X1 = 54
OFF_WIN_Y0 = 55
OFF_WIN_Y1 = 56
OFF_RED_EN = 57
OFF_READ_PHASE = 58
OFF_DISP_OPT = 60
OFF_LUT = 72

OFF_OUT_BASE = 232  # rc (int32)
OFF_RC = 232
OFF_STATUS = 236
OFF_OTP_MS = 240
OFF_BUSY_HI_MS = 244
OFF_BUSY_MS = 248
OFF_TOTAL_MS = 252
OFF_DIE_TEMP = 256
OFF_VBAT_MV = 260
OFF_HEARTBEAT = 264

OFF_REG_2F = 268
OFF_REG_1B = 270
OFF_REG_2D = 272
OFF_REG_03 = 284
OFF_REG_04 = 286
OFF_REG_2C = 290
OFF_REG_3C = 292
OFF_REG_3F = 294
OFF_ECHO_MATCH = 296
OFF_ECHO_0 = 298
OFF_ECHO_1 = 454
OFF_OTP_LUT = 610
OFF_OTP_LUT_P1 = 766
OFF_REG_2F_POST = 922
DUMP_END = 928

LAB_OP_PROBE = 1
LAB_OP_REFRESH = 2
LAB_OP_READ_SENS = 3

LAB_FLAG_WRITE_LUT = 1 << 0
LAB_FLAG_BORDER = 1 << 1
LAB_FLAG_DISP1 = 1 << 2
LAB_FLAG_DUMMY_GATE = 1 << 3
LAB_FLAG_TEMP_OVR = 1 << 4
LAB_FLAG_VOLT_OVR = 1 << 5
LAB_FLAG_EOPT_OVR = 1 << 6
LAB_FLAG_SKIP_B1 = 1 << 7
LAB_FLAG_NO_SLEEP = 1 << 8
LAB_FLAG_DIFF_MODE = 1 << 10
LAB_FLAG_USE_CUSTOM_RAM = 1 << 11
LAB_FLAG_READ_AFTER_B1 = 1 << 12
LAB_FLAG_PARTIAL_WIN = 1 << 13
LAB_FLAG_DISP_OPT = 1 << 14


def make_single_phase_lut(frames: int = 16, fr: int = 0x22, rp0: int = 0, bw_vs: int = 0x80, wb_vs: int = 0x40) -> bytes:
    lut = bytearray(153)
    lut[12] = bw_vs
    lut[24] = wb_vs
    lut[60] = frames & 0xFF
    lut[66] = rp0 & 0xFF
    for i in range(144, 150):
        lut[i] = fr & 0xFF
    return bytes(lut)


class LabClient:
    def __init__(self, speed_khz: int = 1000) -> None:
        sym = json.loads(SYM_FILE.read_text(encoding="utf-8"))
        self.base = int(sym["g_lab_addr"])
        self.tmp = tempfile.TemporaryDirectory(prefix="om6626_labrun_", ignore_cleanup_errors=True)
        self.tmp_dir = Path(self.tmp.name)
        self.ocd = OpenOCDTcl(self.tmp_dir / "openocd.log", speed_khz=speed_khz)
        self.check_magic()

    def close(self) -> None:
        self.ocd.close()
        self.tmp.cleanup()

    def check_magic(self) -> None:
        self.ocd.halt()
        hdr = self.ocd.read_bytes(self.base, 16, self.tmp_dir, "hdr")
        magic, seq, done_seq, _ = struct.unpack("<IIII", hdr)
        self.ocd.cmd("resume")
        if magic != 0x4C555431:
            raise RuntimeError(f"Unexpected g_lab magic 0x{magic:08X} at 0x{self.base:08X}")
        self.seq = seq
        self.done_seq = done_seq

    def submit(
        self,
        op: int,
        flags: int = 0,
        old_pat: int = 0,
        new_pat: int = 0,
        ctrl2: int = 0xC7,
        timeout_ms: int = 20000,
        lut: bytes | None = None,
        border: int = 0xC0,
        dummy_line: int = 0x30,
        gate_time: int = 0x0A,
        red_enable: int = 1,
        read_phase: int = 0,
        disp1: tuple[int, int] = (0x00, 0x80),
        temp_raw: tuple[int, int] = (0x19, 0x00),
        volts: tuple[int, int, int, int, int] | None = None,
        eopt: int = 0x00,
        disp_opt: bytes | None = None,
        win: tuple[int, int, int, int] | None = None,
        wait_s: float = 45.0,
    ) -> dict:
        self.ocd.halt()
        hdr = self.ocd.read_bytes(self.base, 12, self.tmp_dir, "hdr")
        _, cur_seq, _ = struct.unpack("<III", hdr)
        next_seq = cur_seq + 1

        # Build parameter region [12..232)
        params = bytearray(220)
        struct.pack_into("<IIIIIII", params, 0, op, flags, timeout_ms, old_pat, new_pat, ctrl2, len(lut) if lut else 0)
        params[OFF_BORDER - 12] = border
        params[OFF_DISP1_0 - 12] = disp1[0]
        params[OFF_DISP1_1 - 12] = disp1[1]
        params[OFF_DUMMY_LINE - 12] = dummy_line
        params[OFF_GATE_TIME - 12] = gate_time
        params[OFF_TEMP_MSB - 12] = temp_raw[0]
        params[OFF_TEMP_LSB - 12] = temp_raw[1]
        if volts:
            g, s1, s2, sl, vc = volts
            params[OFF_VGH_VGL - 12] = g
            params[OFF_VSH1 - 12] = s1
            params[OFF_VSH2 - 12] = s2
            params[OFF_VSL - 12] = sl
            params[OFF_VCOM - 12] = vc
        params[OFF_EOPT - 12] = eopt
        if win:
            params[OFF_WIN_X0 - 12 : OFF_WIN_Y1 - 12 + 1] = bytes(win)
        params[OFF_RED_EN - 12] = red_enable
        params[OFF_READ_PHASE - 12] = read_phase
        if disp_opt:
            params[OFF_DISP_OPT - 12 : OFF_DISP_OPT - 12 + len(disp_opt)] = disp_opt
        if lut:
            params[OFF_LUT - 12 : OFF_LUT - 12 + len(lut)] = lut

        self.ocd.write_bytes(self.base + 12, bytes(params), self.tmp_dir, "params")
        self.ocd.write_bytes(self.base + OFF_SEQ, struct.pack("<I", next_seq), self.tmp_dir, "seq")
        self.ocd.cmd("resume")

        t0 = time.time()
        poll_s = 0.8 if (op == LAB_OP_REFRESH and not (flags & LAB_FLAG_WRITE_LUT)) else 0.35
        while True:
            time.sleep(poll_s)
            self.ocd.halt()
            out = self.ocd.read_bytes(self.base + OFF_DONE_SEQ, 4, self.tmp_dir, "done")
            if len(out) != 4:
                self.ocd.cmd("resume")
                continue
            done = struct.unpack("<I", out)[0]
            if done == next_seq:
                blob = self.ocd.read_bytes(self.base + OFF_OUT_BASE, DUMP_END - OFF_OUT_BASE, self.tmp_dir, "out")
                self.ocd.cmd("resume")
                if len(blob) != DUMP_END - OFF_OUT_BASE:
                    continue
                break
            self.ocd.cmd("resume")
            if time.time() - t0 > wait_s:
                raise RuntimeError(f"Timeout waiting for lab op={op} seq={next_seq} (last done={done})")

        rc, status, otp_ms, busy_hi, busy_ms, total_ms, die_temp, vbat, hb = struct.unpack_from("<iIIIIIIiI", blob, 0)
        # Fix signedness of die_temp / vbat
        die_temp = struct.unpack_from("<i", blob, OFF_DIE_TEMP - OFF_OUT_BASE)[0]
        vbat = struct.unpack_from("<I", blob, OFF_VBAT_MV - OFF_OUT_BASE)[0]
        res = {
            "rc": rc,
            "status": status,
            "otp_ms": otp_ms,
            "busy_high_ms": busy_hi,
            "busy_ms": busy_ms,
            "total_ms": total_ms,
            "die_temp_c": die_temp,
            "vbat_mv": vbat,
            "reg_2f": blob[OFF_REG_2F - OFF_OUT_BASE : OFF_REG_2F - OFF_OUT_BASE + 2].hex(),
            "reg_2f_post": blob[OFF_REG_2F_POST - OFF_OUT_BASE : OFF_REG_2F_POST - OFF_OUT_BASE + 2].hex(),
            "reg_1b": blob[OFF_REG_1B - OFF_OUT_BASE : OFF_REG_1B - OFF_OUT_BASE + 2].hex(),
            "reg_2d": blob[OFF_REG_2D - OFF_OUT_BASE : OFF_REG_2D - OFF_OUT_BASE + 11].hex(),
            "reg_03": blob[OFF_REG_03 - OFF_OUT_BASE],
            "reg_04": blob[OFF_REG_04 - OFF_OUT_BASE : OFF_REG_04 - OFF_OUT_BASE + 3].hex(),
            "reg_2c": blob[OFF_REG_2C - OFF_OUT_BASE],
            "reg_3c": blob[OFF_REG_3C - OFF_OUT_BASE],
            "reg_3f": blob[OFF_REG_3F - OFF_OUT_BASE],
            "echo_match": [blob[OFF_ECHO_MATCH - OFF_OUT_BASE], blob[OFF_ECHO_MATCH - OFF_OUT_BASE + 1]],
            "echo_0": blob[OFF_ECHO_0 - OFF_OUT_BASE : OFF_ECHO_0 - OFF_OUT_BASE + 153].hex(),
            "echo_1": blob[OFF_ECHO_1 - OFF_OUT_BASE : OFF_ECHO_1 - OFF_OUT_BASE + 153].hex(),
            "otp_lut": blob[OFF_OTP_LUT - OFF_OUT_BASE : OFF_OTP_LUT - OFF_OUT_BASE + 153].hex(),
            "otp_lut_p1": blob[OFF_OTP_LUT_P1 - OFF_OUT_BASE : OFF_OTP_LUT_P1 - OFF_OUT_BASE + 153].hex(),
        }
        return res


def cmd_probe(args: argparse.Namespace) -> None:
    lab = LabClient(args.speed)
    try:
        res = lab.submit(LAB_OP_PROBE, read_phase=args.phase)
        out_path = LAB_DIR / "dist" / "probe.json"
        out_path.write_text(json.dumps(res, indent=2) + "\n", encoding="utf-8")
        print(f"rc={res['rc']} status={res['status']} die_temp={res['die_temp_c']}C vbat={res['vbat_mv']}mV otp_ms={res['otp_ms']}ms")
        print(f"0x2F pre={res['reg_2f']} post={res['reg_2f_post']} | 0x1B={res['reg_1b']} | 0x2D={res['reg_2d']}")
        print(f"0x03=0x{res['reg_03']:02X} 0x04={res['reg_04']} 0x2C=0x{res['reg_2c']:02X} 0x3C=0x{res['reg_3c']:02X} 0x3F=0x{res['reg_3f']:02X}")
        print(f"0x32->0x33 echo matches (ph0, ph1): {res['echo_match']}")
        print(f"Saved full dump to {out_path}")
    finally:
        lab.close()


def cmd_sweep_timing(args: argparse.Namespace) -> None:
    lab = LabClient(args.speed)
    try:
        print("=== Baseline full refresh? Skipping unless --full ===")
        if args.full:
            r = lab.submit(LAB_OP_REFRESH, flags=0, new_pat=147, ctrl2=0xC7, timeout_ms=60000, wait_s=75.0)
            print(f"FULL(0xC7, 147): rc={r['rc']} st={r['status']} otp={r['otp_ms']}ms busy_hi={r['busy_high_ms']}ms busy={r['busy_ms']}ms T={r['die_temp_c']}C V={r['vbat_mv']}mV")

        tests = [
            ("TP=8 FR=0x22 RP=0", make_single_phase_lut(8, 0x22, 0), LAB_FLAG_WRITE_LUT | LAB_FLAG_BORDER | LAB_FLAG_DIFF_MODE, 0xC7, 0x30, 0x0A),
            ("TP=16 FR=0x22 RP=0 (base)", make_single_phase_lut(16, 0x22, 0), LAB_FLAG_WRITE_LUT | LAB_FLAG_BORDER | LAB_FLAG_DIFF_MODE, 0xC7, 0x30, 0x0A),
            ("TP=16 FR=0x11 RP=0", make_single_phase_lut(16, 0x11, 0), LAB_FLAG_WRITE_LUT | LAB_FLAG_BORDER | LAB_FLAG_DIFF_MODE, 0xC7, 0x30, 0x0A),
            ("TP=16 FR=0x00 RP=0", make_single_phase_lut(16, 0x00, 0), LAB_FLAG_WRITE_LUT | LAB_FLAG_BORDER | LAB_FLAG_DIFF_MODE, 0xC7, 0x30, 0x0A),
            ("TP=16 FR=0x33 RP=0", make_single_phase_lut(16, 0x33, 0), LAB_FLAG_WRITE_LUT | LAB_FLAG_BORDER | LAB_FLAG_DIFF_MODE, 0xC7, 0x30, 0x0A),
            ("TP=16 FR=0x44 RP=0", make_single_phase_lut(16, 0x44, 0), LAB_FLAG_WRITE_LUT | LAB_FLAG_BORDER | LAB_FLAG_DIFF_MODE, 0xC7, 0x30, 0x0A),
            ("TP=16 FR=0x55 RP=0", make_single_phase_lut(16, 0x55, 0), LAB_FLAG_WRITE_LUT | LAB_FLAG_BORDER | LAB_FLAG_DIFF_MODE, 0xC7, 0x30, 0x0A),
            ("TP=16 FR=0x66 RP=0", make_single_phase_lut(16, 0x66, 0), LAB_FLAG_WRITE_LUT | LAB_FLAG_BORDER | LAB_FLAG_DIFF_MODE, 0xC7, 0x30, 0x0A),
            ("TP=16 FR=0x77 RP=0", make_single_phase_lut(16, 0x77, 0), LAB_FLAG_WRITE_LUT | LAB_FLAG_BORDER | LAB_FLAG_DIFF_MODE, 0xC7, 0x30, 0x0A),
            ("TP=16 FR=0x22 RP=5", make_single_phase_lut(16, 0x22, 5), LAB_FLAG_WRITE_LUT | LAB_FLAG_BORDER | LAB_FLAG_DIFF_MODE, 0xC7, 0x30, 0x0A),
            ("TP=16 FR=0x22 + 0x3A=7F 0x3B=0F", make_single_phase_lut(16, 0x22, 0), LAB_FLAG_WRITE_LUT | LAB_FLAG_BORDER | LAB_FLAG_DIFF_MODE | LAB_FLAG_DUMMY_GATE, 0xC7, 0x7F, 0x0F),
            ("OTP Mode2 ctrl2=0xCF (no 0x32)", None, LAB_FLAG_DIFF_MODE, 0xCF, 0x30, 0x0A),
            ("OTP Mode2 ctrl2=0xFF (no 0x32)", None, LAB_FLAG_DIFF_MODE, 0xFF, 0x30, 0x0A),
            ("OTP Mode2 ctrl2=0xDF (no 0x32)", None, LAB_FLAG_DIFF_MODE, 0xDF, 0x30, 0x0A),
        ]
        # Use identical old/new patterns (pat 147) so we measure BUSY without piling up ghosting / red bleed during timing sweep
        for name, lut, flags, ctrl2, dl, gt in tests:
            r = lab.submit(
                LAB_OP_REFRESH, flags=flags, old_pat=147, new_pat=147,
                ctrl2=ctrl2, lut=lut, border=0xC0, dummy_line=dl, gate_time=gt,
                timeout_ms=15000 if lut is not None else 12000, wait_s=30.0,
            )
            print(f"{name:34s} -> rc={r['rc']:2d} st={r['status']} otp={r['otp_ms']:4d}ms hi={r['busy_high_ms']:3d}ms busy={r['busy_ms']:5d}ms")
    finally:
        lab.close()


def cmd_digits(args: argparse.Namespace) -> None:
    lab = LabClient(args.speed)
    try:
        seq = [int(x) for x in args.seq.split(",")]
        lut = None
        if args.lut_hex:
            lut = bytes.fromhex(args.lut_hex)
            assert len(lut) == 153
        else:
            lut = make_single_phase_lut(args.frames, args.fr, args.rp)
        flags = LAB_FLAG_WRITE_LUT | LAB_FLAG_BORDER | LAB_FLAG_DIFF_MODE
        if args.full_first:
            r = lab.submit(LAB_OP_REFRESH, flags=0, new_pat=100 + seq[0], ctrl2=0xC7, timeout_ms=60000, wait_s=75.0)
            print(f"FULL {seq[0]:02d}: rc={r['rc']} st={r['status']} busy={r['busy_ms']}ms T={r['die_temp_c']}C V={r['vbat_mv']}mV")
        for a, b in zip(seq, seq[1:]):
            r = lab.submit(LAB_OP_REFRESH, flags=flags, old_pat=100 + a, new_pat=100 + b,
                           ctrl2=args.ctrl2, lut=lut, border=args.border, timeout_ms=20000, wait_s=35.0)
            print(f"PART {a:02d}->{b:02d}: rc={r['rc']} st={r['status']} busy={r['busy_ms']}ms total={r['total_ms']}ms")
            if args.delay > 0:
                time.sleep(args.delay)
    finally:
        lab.close()


def cmd_full(args: argparse.Namespace) -> None:
    lab = LabClient(args.speed)
    try:
        flags = 0
        lut = bytes.fromhex(args.lut_hex) if args.lut_hex else None
        if lut:
            flags |= LAB_FLAG_WRITE_LUT
        if args.diff:
            flags |= LAB_FLAG_DIFF_MODE
        if args.border is not None:
            flags |= LAB_FLAG_BORDER
        r = lab.submit(
            LAB_OP_REFRESH, flags=flags, old_pat=args.old_pat, new_pat=args.new_pat,
            ctrl2=args.ctrl2, lut=lut, border=args.border if args.border is not None else 0x05,
            red_enable=args.red, timeout_ms=args.timeout_ms, wait_s=args.timeout_ms / 1000.0 + 15.0,
        )
        print(f"REFRESH: rc={r['rc']} st={r['status']} otp={r['otp_ms']}ms hi={r['busy_high_ms']}ms busy={r['busy_ms']}ms total={r['total_ms']}ms T={r['die_temp_c']}C V={r['vbat_mv']}mV")
    finally:
        lab.close()


def main() -> None:
    ap = argparse.ArgumentParser()
    ap.add_argument("--speed", type=int, default=1000)
    sub = ap.add_subparsers(dest="cmd", required=True)

    p = sub.add_parser("probe")
    p.add_argument("--phase", type=int, default=0)
    p.set_defaults(fn=cmd_probe)

    p = sub.add_parser("sweep")
    p.add_argument("--full", action="store_true")
    p.set_defaults(fn=cmd_sweep_timing)

    p = sub.add_parser("digits")
    p.add_argument("--seq", default="47,48,49,50,51,52")
    p.add_argument("--frames", type=int, default=16)
    p.add_argument("--fr", type=lambda s: int(s, 0), default=0x22)
    p.add_argument("--rp", type=int, default=0)
    p.add_argument("--ctrl2", type=lambda s: int(s, 0), default=0xC7)
    p.add_argument("--border", type=lambda s: int(s, 0), default=0xC0)
    p.add_argument("--lut-hex", default="")
    p.add_argument("--full-first", action="store_true")
    p.add_argument("--delay", type=float, default=0.3)
    p.set_defaults(fn=cmd_digits)

    p = sub.add_parser("full")
    p.add_argument("--old-pat", type=int, default=147)
    p.add_argument("--new-pat", type=int, default=147)
    p.add_argument("--ctrl2", type=lambda s: int(s, 0), default=0xC7)
    p.add_argument("--border", type=lambda s: int(s, 0), default=None)
    p.add_argument("--lut-hex", default="")
    p.add_argument("--diff", action="store_true")
    p.add_argument("--red", type=int, default=1)
    p.add_argument("--timeout-ms", type=int, default=60000)
    p.set_defaults(fn=cmd_full)

    args = ap.parse_args()
    args.fn(args)


if __name__ == "__main__":
    main()
