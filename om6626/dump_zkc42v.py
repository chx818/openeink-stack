from __future__ import annotations

import argparse
import hashlib
import json
import re
import shutil
import struct
import sys
import tempfile
import time
from datetime import datetime
from pathlib import Path

SCRIPT_DIR = Path(__file__).resolve().parent
if str(SCRIPT_DIR) not in sys.path:
    sys.path.insert(0, str(SCRIPT_DIR))

import flash_swd as swd
import flash_zkc21v as zkc21

DEFAULT_SPEED_KHZ = 500
DEFAULT_POLL_INTERVAL_S = 1.5
DEFAULT_SIZE_KB = 1024
DEFAULT_BACKUP_DIR = SCRIPT_DIR / "backups"

PIN_NAMES = ("CS", "BS", "RST", "SCLK", "MOSI", "DC", "BUSY", "EN")


def safe_tag(text: str) -> str:
    cleaned = re.sub(r"[^A-Za-z0-9_-]+", "", text).strip("_-")
    return cleaned.lower() or "zkc42v"


def extract_ascii_model(cfg_sector: bytes) -> str | None:
    if len(cfg_sector) >= 0x20:
        raw = cfg_sector[20:32].split(b"\xff", 1)[0].split(b"\x00", 1)[0]
        if raw and all(0x20 <= b <= 0x7E for b in raw):
            return raw.decode("ascii")
    m = re.search(rb"ZKC[0-9A-Za-z_-]{2,16}", cfg_sector)
    return m.group(0).decode("ascii") if m else None


def parse_mbr_entries(mbr_128: bytes) -> tuple[bool, list[dict[str, object]]]:
    if len(mbr_128) < 0x80:
        return False, []
    sig = struct.unpack_from("<H", mbr_128, 0x7E)[0]
    active = sig == 0xAA55
    entries: list[dict[str, object]] = []
    for slot_off in (0x00, 0x20, 0x40):
        slot = mbr_128[slot_off : slot_off + 16]
        if all(b == 0xFF for b in slot):
            continue
        part_type = slot[2]
        crc, start4k = struct.unpack_from("<HB", slot, 4)
        length = struct.unpack_from("<I", slot, 10)[0]
        entries.append(
            {
                "slot_offset": f"0x{slot_off:02X}",
                "type": f"0x{part_type:02X}",
                "crc16": f"0x{crc:04X}",
                "crc16_int": crc,
                "start": f"0x{start4k << 12:06X}",
                "start_int": start4k << 12,
                "length": length,
                "raw_hex": slot.hex(),
            }
        )
    return active, entries


def find_non_blank_ranges(image: bytes, step: int = 4096) -> list[dict[str, object]]:
    ranges: list[list[int]] = []
    for off in range(0, len(image), step):
        chunk = image[off : off + step]
        if any(b != 0xFF for b in chunk):
            if ranges and ranges[-1][1] == off:
                ranges[-1][1] = off + len(chunk)
            else:
                ranges.append([off, off + len(chunk)])
    return [
        {
            "start": f"0x{a:06X}",
            "end": f"0x{b - 1:06X}",
            "size_bytes": b - a,
            "size_kib": round((b - a) / 1024, 2),
        }
        for a, b in ranges
    ]


def scan_markers(image: bytes) -> dict[str, object]:
    zkc_hits: list[dict[str, str]] = []
    for m in re.finditer(rb"ZKC[0-9A-Za-z_-]{2,16}", image):
        zkc_hits.append({"offset": f"0x{m.start():06X}", "text": m.group(0).decode("ascii", errors="replace")})
        if len(zkc_hits) >= 20:
            break

    magic_hits: list[dict[str, str]] = []
    for off in range(0, len(image), 0x1000):
        hdr = image[off : off + 4]
        if hdr in (b"CPFT", b"NVDS", b"BKUP", b"CONF"):
            magic_hits.append({"offset": f"0x{off:06X}", "magic": hdr.decode("ascii")})

    return {"zkc_strings": zkc_hits, "sector_headers": magic_hits}


def format_pin_table(pins: bytes) -> str:
    parts: list[str] = []
    for name, val in zip(PIN_NAMES, pins):
        if val == 0xFF:
            parts.append(f"{name}=NC")
        else:
            parts.append(f"{name}=GPIO{val}(0x{val:02X})")
    return ", ".join(parts)


def read_chip_info(ocd: swd.OpenOCDTcl) -> dict[str, int]:
    ocd.halt()
    cpuid = int(ocd.cmd("read_memory 0xE000ED00 32 1"), 16)
    sys_reg = int(ocd.cmd("read_memory 0x40000000 32 1"), 16)
    chip_id = int(ocd.cmd("read_memory 0x40000004 32 1"), 16)
    return {"cpuid": cpuid, "sys": sys_reg, "chip_id": chip_id}


def read_metadata_generic(ocd: swd.OpenOCDTcl, tmp_dir: Path, total_size: int) -> dict[str, bytes]:
    items = {
        "MBR0_1180": swd.flash_read(ocd, tmp_dir, 0x001180, 0x80),
        "MBR1_2180": swd.flash_read(ocd, tmp_dir, 0x002180, 0x80),
        "CPFT_3000": zkc21.read_flash_chunked(ocd, tmp_dir, 0x003000, swd.SECTOR_SIZE),
    }
    if total_size >= 0x0A8000:
        items["CFG_A7000"] = zkc21.read_flash_chunked(ocd, tmp_dir, 0x0A7000, swd.SECTOR_SIZE)
    if total_size >= 0x0FF000:
        items["NVDS_FC000"] = zkc21.read_flash_chunked(ocd, tmp_dir, zkc21.NVDS_BASE, zkc21.NVDS_TOTAL_SIZE)
    return items


def dump_full_flash(
    ocd: swd.OpenOCDTcl, tmp_dir: Path, total_size: int, pre: dict[str, bytes]
) -> tuple[bytes, int, float]:
    block_size = zkc21.BACKUP_BLOCK_SIZE
    assert total_size % block_size == 0
    total_blocks = total_size // block_size
    blank_blocks = 0
    parts: list[bytes] = []
    t0 = time.time()

    print(f"正在只读备份全片 {total_size // 1024} KiB Flash（共 {total_blocks} 个 16 KiB 区块，空块自动跳过）...")
    for idx in range(total_blocks):
        off = idx * block_size
        adr = swd.FLASH_XIP_BASE + off
        is_non_blank = ocd.call(zkc21.FN_BLANK_CHECK, adr, block_size, 0xFF, timeout_ms=10000)
        if is_non_blank == 0:
            parts.append(b"\xFF" * block_size)
            blank_blocks += 1
        elif is_non_blank == 1:
            parts.append(swd.flash_read(ocd, tmp_dir, off, block_size))
        else:
            raise RuntimeError(f"BlankCheck(0x{off:06X}) 返回异常值 {is_non_blank}")

        done = idx + 1
        if done == total_blocks or done % 8 == 0:
            elapsed = time.time() - t0
            print(f"  读取进度 {done}/{total_blocks} ({done * 100 // total_blocks}%)  空块={blank_blocks}  耗时={elapsed:.1f}s")

    full_image = b"".join(parts)
    if len(full_image) != total_size:
        raise RuntimeError(f"读取长度异常: {len(full_image)} != {total_size}")

    checks = [
        ("MBR0_1180", 0x001180),
        ("MBR1_2180", 0x002180),
        ("CPFT_3000", 0x003000),
        ("CFG_A7000", 0x0A7000),
        ("NVDS_FC000", zkc21.NVDS_BASE),
    ]
    for name, off in checks:
        if name in pre:
            expected = pre[name]
            if full_image[off : off + len(expected)] != expected:
                raise RuntimeError(f"全片镜像与预读元数据不一致 ({name} @ 0x{off:06X})")

    return full_image, blank_blocks, time.time() - t0


def print_summary(
    chip: dict[str, int],
    full_image: bytes,
    pre: dict[str, bytes],
    sha256: str,
    blank_blocks: int,
    elapsed_s: float,
) -> dict[str, object]:
    mbr0_active, mbr0_entries = parse_mbr_entries(pre["MBR0_1180"])
    mbr1_active, mbr1_entries = parse_mbr_entries(pre["MBR1_2180"])

    active_name = "MBR1" if mbr1_active else ("MBR0" if mbr0_active else "NONE")
    active_entries = mbr1_entries if mbr1_active else (mbr0_entries if mbr0_active else [])

    app_checks: list[dict[str, object]] = []
    for entry in active_entries:
        if entry["type"] == "0x60":
            st = int(entry["start_int"])  # type: ignore[arg-type]
            ln = int(entry["length"])  # type: ignore[arg-type]
            expected_crc = int(entry["crc16_int"])  # type: ignore[arg-type]
            if 0 <= st and st + ln <= len(full_image) and ln >= 8:
                app_blob = full_image[st : st + ln]
                calc_crc = swd.crc16_ccitt_om(app_blob, 0)
                sp, rst = struct.unpack_from("<II", app_blob, 0)
                app_checks.append(
                    {
                        "start": f"0x{st:06X}",
                        "length": ln,
                        "mbr_crc16": f"0x{expected_crc:04X}",
                        "calc_crc16": f"0x{calc_crc:04X}",
                        "crc_match": calc_crc == expected_crc,
                        "initial_sp": f"0x{sp:08X}",
                        "reset_handler": f"0x{rst:08X}",
                    }
                )

    cfg = pre.get("CFG_A7000", b"")
    model = extract_ascii_model(cfg) if cfg else None
    pins_hex = cfg[8:16].hex() if len(cfg) >= 16 else None
    driver_id = f"0x{cfg[0]:02X}" if len(cfg) >= 1 and cfg[0] != 0xFF else None
    bd_le = zkc21.parse_conf_bd_address(pre["NVDS_FC000"]) if "NVDS_FC000" in pre else None
    bd_str = zkc21.fmt_mac_le(bd_le) if bd_le else None
    non_blank_ranges = find_non_blank_ranges(full_image)
    markers = scan_markers(full_image)

    print("\n" + "=" * 68)
    print("  只读抓取完成！（未执行任何擦除或写入操作）")
    print("=" * 68)
    print(f"芯片标识 : CPUID=0x{chip['cpuid']:08X}  SYS=0x{chip['sys']:08X}  CHIP=0x{chip['chip_id']:08X}")
    print(f"镜像大小 : {len(full_image):,} 字节  (空 16K 块: {blank_blocks}, 耗时: {elapsed_s:.2f}s)")
    print(f"SHA-256  : {sha256}")
    print(f"活跃 MBR : {active_name}")
    for e in active_entries:
        print(f"  - [{e['slot_offset']}] type={e['type']} start={e['start']} len={e['length']:,} crc={e['crc16']}")
    for ac in app_checks:
        ok_tag = "OK" if ac["crc_match"] else "MISMATCH!"
        print(
            f"APP 校验 : {ac['start']} len={ac['length']:,} "
            f"MBR={ac['mbr_crc16']} CALC={ac['calc_crc16']} [{ok_tag}] "
            f"SP={ac['initial_sp']} Reset={ac['reset_handler']}"
        )
    if cfg:
        print(f"CFG@A7000: model={model or '未知'}  driver={driver_id or '未知'}  pins={pins_hex}")
        if pins_hex and cfg[8:16] != b"\xff" * 8:
            print(f"  引脚表 : {format_pin_table(cfg[8:16])}")
    print(f"原厂蓝牙 : {bd_str or '未在 0x0FE100 解析到'}")
    print(f"CPFT 头  : {pre['CPFT_3000'][:4]!r}")
    if "NVDS_FC000" in pre:
        print(f"NVDS 头  : {pre['NVDS_FC000'][:4]!r}")
    print("非空 4K 区间:")
    for r in non_blank_ranges:
        print(f"  {r['start']}..{r['end']} ({r['size_kib']:g} KiB)")
    if markers["zkc_strings"]:
        hits = ", ".join(f"{h['offset']}:{h['text']}" for h in markers["zkc_strings"])  # type: ignore[union-attr]
        print(f"ZKC 字符串: {hits}")
    print("=" * 68)

    return {
        "model": model,
        "driver_id": driver_id,
        "pin_table_hex": pins_hex,
        "factory_bd_addr": bd_str,
        "chip": {k: f"0x{v:08X}" for k, v in chip.items()},
        "active_mbr": active_name,
        "mbr0_active": mbr0_active,
        "mbr0_entries": mbr0_entries,
        "mbr1_active": mbr1_active,
        "mbr1_entries": mbr1_entries,
        "app_checks": app_checks,
        "non_blank_ranges": non_blank_ranges,
        "markers": markers,
    }


def save_dump(
    backup_dir: Path,
    full_image: bytes,
    pre: dict[str, bytes],
    sha256: str,
    blank_blocks: int,
    elapsed_s: float,
    summary: dict[str, object],
) -> tuple[Path, Path]:
    ts = datetime.now().strftime("%Y%m%d-%H%M%S")
    model_tag = safe_tag(str(summary.get("model") or "zkc42v"))
    mac_raw = str(summary.get("factory_bd_addr") or "unknown").replace(":", "")
    out_dir = backup_dir / f"{model_tag}-{mac_raw}-{ts}"
    out_dir.mkdir(parents=True, exist_ok=True)

    size_kb = len(full_image) // 1024
    size_label = "1mb" if size_kb == 1024 else f"{size_kb}kb"
    full_path = out_dir / f"full-{size_label}-{sha256[:12]}.bin"
    full_path.write_bytes(full_image)

    for name, blob in pre.items():
        (out_dir / f"{name.lower()}.bin").write_bytes(blob)

    meta = {
        "timestamp": ts,
        "read_only_dump": True,
        "full_backup_file": full_path.name,
        "full_backup_bytes": len(full_image),
        "full_backup_sha256": sha256,
        "full_backup_blank_16k_blocks": blank_blocks,
        "full_backup_elapsed_s": round(elapsed_s, 2),
        "regions_sha256": {k: hashlib.sha256(v).hexdigest() for k, v in pre.items()},
        **summary,
    }
    (out_dir / "meta.json").write_text(json.dumps(meta, ensure_ascii=False, indent=2) + "\n", encoding="utf-8")
    return out_dir, full_path


FN_ERASE_SECTOR = swd.FN_ERASE_SECTOR
# Hard safety bounds for APP erase (never touch MBR0/1/CPFT below 0x004000 or CFG/NVDS at >= 0x0A6000)
ERASE_HARD_MIN = 0x004000
ERASE_HARD_MAX = 0x0A6000


def align_up(value: int, align: int = swd.SECTOR_SIZE) -> int:
    return (value + align - 1) & ~(align - 1)


def is_valid_app_header(image: bytes, offset: int) -> bool:
    if offset < 0 or offset + 8 > len(image):
        return False
    sp, rst = struct.unpack_from("<II", image, offset)
    base = swd.FLASH_XIP_BASE + offset
    return (
        0x20000000 < sp <= 0x20014000
        and (sp % 8) == 0
        and (rst & 1) == 1
        and base <= (rst & ~1) < base + 0x050000
    )


def compute_safe_app_erase_ranges(
    full_image: bytes, summary: dict[str, object]
) -> tuple[list[tuple[int, int, str]], list[tuple[int, int]]]:
    """Compute (erase_ranges, protected_ranges) from MBR & image structure."""
    protected: list[tuple[int, int]] = [
        (0x000000, 0x004000),  # Boot / MBR0 / MBR1 / CPFT
        (0x0A6000, len(full_image)),  # Default upper protection (CFG / NVDS / BKUP / CONF)
    ]

    active_entries: list[dict[str, object]] = (
        summary.get("mbr1_entries", []) if summary.get("mbr1_active") else summary.get("mbr0_entries", [])  # type: ignore[assignment]
    )
    all_entries: list[dict[str, object]] = list(summary.get("mbr0_entries", [])) + list(summary.get("mbr1_entries", []))  # type: ignore[arg-type]

    for e in all_entries:
        if e.get("type") != "0x60":
            st = int(e["start_int"])  # type: ignore[arg-type]
            ln = max(int(e["length"]), 1)  # type: ignore[arg-type]
            protected.append((st & ~(swd.SECTOR_SIZE - 1), align_up(st + ln)))

    markers = summary.get("markers", {})
    for hit in markers.get("sector_headers", []):  # type: ignore[union-attr]
        off = int(hit["offset"], 16)
        protected.append((off, off + swd.SECTOR_SIZE))
    for hit in markers.get("zkc_strings", []):  # type: ignore[union-attr]
        off = int(hit["offset"], 16)
        if off >= ERASE_HARD_MAX:
            sec = off & ~(swd.SECTOR_SIZE - 1)
            protected.append((sec, sec + swd.SECTOR_SIZE))

    candidates: list[tuple[int, int, str]] = []
    seen: set[tuple[int, int]] = set()

    for label, entries in (("MBR0", summary.get("mbr0_entries", [])), ("MBR1", summary.get("mbr1_entries", []))):
        for e in entries:  # type: ignore[union-attr]
            if e.get("type") != "0x60":
                continue
            st = int(e["start_int"])  # type: ignore[arg-type]
            ln = int(e["length"])  # type: ignore[arg-type]
            if ln < 0x100 or st < ERASE_HARD_MIN or st + ln > len(full_image):
                continue
            end = align_up(st + ln)
            # Also include tail non-blank sectors inside the same contiguous block only up to mbr end
            key = (st, end)
            if key not in seen:
                seen.add(key)
                candidates.append((st, end, f"{label} APP (0x60)"))

    # If primary APP is valid and a second slot matches the same length/header at 0x055000, include it too
    if candidates:
        p_st, p_end, _ = candidates[0]
        p_len = p_end - p_st
        sec_off = 0x055000
        if (
            sec_off + p_len <= ERASE_HARD_MAX
            and (sec_off, sec_off + p_len) not in seen
            and is_valid_app_header(full_image, sec_off)
            and any(b != 0xFF for b in full_image[sec_off : sec_off + p_len])
        ):
            candidates.append((sec_off, sec_off + p_len, "Secondary/OTA APP @ 0x055000"))

    # Also ensure active APP check passed CRC if present
    _ = active_entries

    # Validate zero overlap with protected regions and hard bounds
    safe_ranges: list[tuple[int, int, str]] = []
    for st, end, desc in sorted(candidates, key=lambda x: x[0]):
        if st % swd.SECTOR_SIZE != 0 or end % swd.SECTOR_SIZE != 0 or st >= end:
            raise RuntimeError(f"拒绝擦除：APP 区间未按 4 KiB 对齐 (0x{st:06X}..0x{end:06X})")
        if st < ERASE_HARD_MIN or end > ERASE_HARD_MAX:
            raise RuntimeError(
                f"拒绝擦除：APP 区间 0x{st:06X}..0x{end - 1:06X} 超出安全边界 "
                f"(0x{ERASE_HARD_MIN:06X}..0x{ERASE_HARD_MAX - 1:06X})"
            )
        for p_st, p_end in protected:
            if max(st, p_st) < min(end, p_end):
                raise RuntimeError(
                    f"拒绝擦除：APP 区间 0x{st:06X}..0x{end - 1:06X} 与保护区 "
                    f"0x{p_st:06X}..0x{p_end - 1:06X} 重叠！"
                )
        safe_ranges.append((st, end, desc))

    return safe_ranges, protected


def erase_app_regions_and_verify(
    ocd: swd.OpenOCDTcl,
    tmp_dir: Path,
    total_size: int,
    pre: dict[str, bytes],
    full_path: Path,
    expected_sha256: str,
    full_image: bytes,
    summary: dict[str, object],
) -> dict[str, object]:
    """Verify saved backup on disk, erase only APP sectors, BlankCheck, verify protected regions."""
    # 1. Verify backup file on disk before erasing a single byte
    saved = full_path.read_bytes()
    saved_sha = hashlib.sha256(saved).hexdigest()
    if len(saved) != total_size or saved_sha != expected_sha256:
        raise RuntimeError(f"磁盘备份校验失败，已中止擦除！(len={len(saved)}, sha={saved_sha})")

    app_checks = summary.get("app_checks", [])
    if not app_checks:
        raise RuntimeError("未在活跃 MBR 中发现 APP (0x60) 条目，为安全起见已中止擦除（备份已完整保存）。")
    for ac in app_checks:  # type: ignore[union-attr]
        if not ac.get("crc_match"):
            raise RuntimeError(
                f"活跃 MBR APP CRC 校验失败 ({ac['mbr_crc16']} != {ac['calc_crc16']})，"
                "已中止擦除（备份已完整保存）。"
            )

    # 2. Compute non-overlapping APP erase ranges
    erase_ranges, _protected = compute_safe_app_erase_ranges(full_image, summary)
    if not erase_ranges:
        raise RuntimeError("未能确定安全的 APP 擦除区间，已中止擦除（备份已完整保存）。")

    print("\n" + "-" * 68)
    print("磁盘备份已校验通过，准备仅擦除 APP 应用区（绝不整片全擦）：")
    total_sectors = 0
    for st, end, desc in erase_ranges:
        n = (end - st) // swd.SECTOR_SIZE
        total_sectors += n
        print(f"  - {desc}: 0x{st:06X}..0x{end - 1:06X} ({n} 个 4 KiB 扇区, {(end - st) // 1024} KiB)")
    print("  - 绝对保留: MBR0/MBR1/CPFT(0x000000..0x003FFF), CFG/NVDS/CONF(>=0x0A6000)")
    print("-" * 68)

    t0 = time.time()
    done_sectors = 0
    for st, end, _desc in erase_ranges:
        for addr in range(st, end, swd.SECTOR_SIZE):
            rc = ocd.call(FN_ERASE_SECTOR, swd.FLASH_XIP_BASE + addr)
            if rc != 0:
                raise RuntimeError(f"EraseSector(0x{addr:06X}) 返回错误码 {rc}")
            done_sectors += 1
            if done_sectors == total_sectors or done_sectors % 16 == 0:
                print(f"  擦除进度 {done_sectors}/{total_sectors}")

    # 3. BlankCheck every erased sector
    print("正在校验已擦除区间为全空 (0xFF)...")
    for st, end, desc in erase_ranges:
        for addr in range(st, end, swd.SECTOR_SIZE):
            is_non_blank = ocd.call(zkc21.FN_BLANK_CHECK, swd.FLASH_XIP_BASE + addr, swd.SECTOR_SIZE, 0xFF, timeout_ms=10000)
            if is_non_blank != 0:
                raise RuntimeError(f"BlankCheck 失败：{desc} 扇区 0x{addr:06X} 返回 {is_non_blank}")

    # 4. Re-read protected metadata regions and verify byte-for-byte unchanged
    print("正在回读保护区核对未受影响...")
    post = read_metadata_generic(ocd, tmp_dir, total_size)
    for name, before in pre.items():
        if post.get(name) != before:
            raise RuntimeError(f"严重异常：保护区 {name} 内容在擦除后发生变化！")

    elapsed = time.time() - t0
    print("=" * 68)
    print(f"APP 应用区安全擦除并双重校验完成！耗时 {elapsed:.1f}s")
    print("  - 已擦除区已通过 BlankCheck(..., 0xFF) 全空校验")
    print("  - MBR0 / MBR1 / CPFT / CFG@A7000 / NVDS+BKUP+CONF 均逐字节未变")
    print("=" * 68)

    return {
        "erased_app": True,
        "erase_elapsed_s": round(elapsed, 2),
        "erased_ranges": [
            {"start": f"0x{st:06X}", "end": f"0x{end - 1:06X}", "size_bytes": end - st, "desc": desc}
            for st, end, desc in erase_ranges
        ],
        "blank_check_passed": True,
        "protected_regions_unchanged": True,
    }


def run_once(args: argparse.Namespace) -> tuple[bool, bool]:
    """Return (done, fatal_non_om6626)."""
    total_size = args.size_kb * 1024
    with tempfile.TemporaryDirectory(prefix="zkc42v_dump_", ignore_cleanup_errors=True) as tmp:
        tmp_dir = Path(tmp)
        ocd: swd.OpenOCDTcl | None = None
        try:
            ocd = swd.OpenOCDTcl(tmp_dir / "openocd.log", speed_khz=args.speed)
            chip = read_chip_info(ocd)
            if chip["chip_id"] != zkc21.EXPECTED_CHIP_ID:
                print("\n" + "!" * 68)
                print(
                    f"已连接 SWD，但芯片 ID 不是 OM6626B (0x00A16626):\n"
                    f"  CPUID=0x{chip['cpuid']:08X}  SYS=0x{chip['sys']:08X}  CHIP=0x{chip['chip_id']:08X}"
                )
                print("为安全起见未加载 OM662XX Flash 算法，请确认主控型号后再读取。")
                print("!" * 68)
                zkc21.try_release_without_reset(ocd)
                return False, True

            swd.load_flm(ocd, tmp_dir)
            rc = ocd.call(swd.FN_INIT, swd.FLASH_XIP_BASE, 0, 2)
            if rc != 0:
                raise RuntimeError(f"FLM Init returned {rc}")

            pre = read_metadata_generic(ocd, tmp_dir, total_size)
            full_image, blank_blocks, elapsed_s = dump_full_flash(ocd, tmp_dir, total_size, pre)
            sha256 = hashlib.sha256(full_image).hexdigest()
            summary = print_summary(chip, full_image, pre, sha256, blank_blocks, elapsed_s)
            out_dir, full_path = save_dump(
                args.backup_dir, full_image, pre, sha256, blank_blocks, elapsed_s, summary
            )
            print(f"\n已保存到: {full_path}")
            print(f"元数据目录: {out_dir}")

            if args.erase_app:
                try:
                    erase_info = erase_app_regions_and_verify(
                        ocd=ocd,
                        tmp_dir=tmp_dir,
                        total_size=total_size,
                        pre=pre,
                        full_path=full_path,
                        expected_sha256=sha256,
                        full_image=full_image,
                        summary=summary,
                    )
                except Exception as erase_exc:
                    print("\n" + "!" * 68)
                    print(f"备份已完整保存，但擦除 APP 区中止/失败: {erase_exc}")
                    print(f"备份文件: {full_path}")
                    print("!" * 68)
                    zkc21.try_release_without_reset(ocd)
                    return False, True
                meta_path = out_dir / "meta.json"
                meta = json.loads(meta_path.read_text(encoding="utf-8"))
                meta.update(erase_info)
                meta_path.write_text(json.dumps(meta, ensure_ascii=False, indent=2) + "\n", encoding="utf-8")

            zkc21.try_release_without_reset(ocd)
            return True, False
        except Exception as exc:
            hint = zkc21.classify_connect_error(exc)
            ts = datetime.now().strftime("%H:%M:%S")
            print(f"[{ts}] {hint}")
            return False, False
        finally:
            if ocd is not None:
                ocd.close()


def main() -> int:
    ap = argparse.ArgumentParser(description="智控 ZKC42V (OM6626B) 纯只读全片固件抓取工具")
    ap.add_argument("--speed", type=int, default=DEFAULT_SPEED_KHZ, help="SWD 速率 kHz（默认 500）")
    ap.add_argument("--size-kb", type=int, default=DEFAULT_SIZE_KB, help="抓取 Flash 大小 KiB（默认 1024）")
    ap.add_argument("--poll-interval", type=float, default=DEFAULT_POLL_INTERVAL_S, help="轮询间隔秒数（默认 1.5）")
    ap.add_argument("--once", action="store_true", help="仅尝试连接一次，不循环轮询")
    ap.add_argument("--erase-app", action="store_true", help="全片备份校验通过后立即仅擦除 APP 应用区（绝不整片全擦）")
    ap.add_argument("--backup-dir", type=Path, default=DEFAULT_BACKUP_DIR, help="备份输出目录")
    args = ap.parse_args()

    if args.size_kb <= 0 or (args.size_kb * 1024) % zkc21.BACKUP_BLOCK_SIZE != 0:
        print("错误: --size-kb 必须是 16 的正整数倍（例如 512 或 1024）。")
        return 1
    if shutil.which("openocd") is None:
        print("错误: 未在 PATH 中找到 openocd。")
        return 1
    if not swd.FLM_ELF.exists():
        print(f"错误: 找不到 OM6626 Flash 算法文件: {swd.FLM_ELF}")
        return 1

    print("=" * 68)
    print("  智控 ZKC42V (OM6626B) · DAPLink SWD 纯只读固件抓取工具")
    print("=" * 68)
    if args.erase_app:
        print("操作模式 : 全片备份 + 磁盘/CRC 双重校验通过后立即擦除 APP 区（保留 MBR/CPFT/CFG/NVDS）")
    else:
        print("操作模式 : 纯只读抓取（不擦除、不写入、不校验机型限制）")
    print(f"Flash大小: {args.size_kb} KiB  |  SWD 速率: {args.speed} kHz")
    print(f"输出目录 : {args.backup_dir}")
    print("接线提醒 : SWDIO->GPIO1, SWCLK->GPIO0, GND->GND, 3V3->供电")
    print("ROM ISP  : 原厂固件需在上电/复位前将 GPIO4(BOOT) 持续接 GND")
    print("=" * 68)

    try:
        attempt = 0
        while True:
            attempt += 1
            if not args.once:
                print(f"\n等待目标板连接... (尝试 #{attempt}，按 Ctrl+C 取消)")
            done, fatal = run_once(args)
            if done:
                return 0
            if fatal or args.once:
                return 2
            time.sleep(max(0.2, args.poll_interval))
    except KeyboardInterrupt:
        print("\n已手动退出。")
        return 130


if __name__ == "__main__":
    raise SystemExit(main())
