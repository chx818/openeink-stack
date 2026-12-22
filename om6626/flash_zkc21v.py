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

# Support running from repo root, om6626/, or via double-clicked .bat
SCRIPT_DIR = Path(__file__).resolve().parent
if str(SCRIPT_DIR) not in sys.path:
    sys.path.insert(0, str(SCRIPT_DIR))

import flash_swd as swd

DEFAULT_SPEED_KHZ = 500
DEFAULT_POLL_INTERVAL_S = 1.5
DEFAULT_BACKUP_DIR = SCRIPT_DIR / "backups"

EXPECTED_CHIP_ID = 0x00A16626
EXPECTED_PIN_TABLE = bytes.fromhex("16ff100f15140307")
EXPECTED_MODEL = b"ZKC21V-N"

FN_BLANK_CHECK = 0x200030A0  # OM662XX.elf BlankCheck(adr, sz, pat) -> 0 blank, 1 non-blank
FULL_FLASH_SIZE = 0x100000  # 1 MiB
BACKUP_BLOCK_SIZE = 0x4000  # 16 KiB (BUF_ADDR 0x20008000..0x2000BFFF, well below STACK_TOP 0x2000FE00)

NVDS_BASE = 0x0FC000
NVDS_TOTAL_SIZE = 0x3000  # 0x0FC000..0x0FEFFF: NVDS + BKUP + CONF
CONF_REL_OFFSET = 0x2000  # 0x0FE000
CONF_TAG_START = 0x100    # 0x0FE100
NVDS_TAG_BD_ADDRESS = 0x01
CLOCK_DATA_START = 0x0F0000
CLOCK_DATA_END = 0x0F5000
APP_ERASE_SLOTS = (
    ("APP0", 0x004000, 0x049000),  # 69 * 4 KiB (primary APP slot)
    ("APP1", 0x055000, 0x09A000),  # 69 * 4 KiB (secondary/OTA APP slot)
)


def fmt_mac_le(raw6: bytes) -> str:
    return ":".join(f"{b:02X}" for b in reversed(raw6))


def parse_conf_bd_address(nvds_blob: bytes) -> bytes | None:
    """Parse NVDS_TAG_BD_ADDRESS (6 bytes, LE) from the CONF sector @ 0x0FE100."""
    if len(nvds_blob) < CONF_REL_OFFSET + CONF_TAG_START + 9:
        return None
    conf = nvds_blob[CONF_REL_OFFSET : CONF_REL_OFFSET + swd.SECTOR_SIZE]
    if conf[:4] != b"CONF":
        return None
    off = CONF_TAG_START
    while off + 3 <= len(conf):
        tag = conf[off]
        if tag == 0xFF:
            break
        length = conf[off + 1]
        status = conf[off + 2]
        data_start = off + 3
        data_end = data_start + length
        if data_end > len(conf):
            break
        # status == 0x00 marks an active entry in CONF
        if tag == NVDS_TAG_BD_ADDRESS and length == 6 and status == 0x00:
            raw = conf[data_start:data_end]
            if any(b != 0x00 for b in raw) and any(b != 0xFF for b in raw):
                return raw
        off = data_end
    return None


def detect_name_prefix(app: bytes) -> str:
    """Detect the BLE advertised name prefix baked into the firmware binary."""
    m = re.search(rb"([A-Za-z0-9_-]{1,9}-)%02X%02X%02X\x00", app)
    if m:
        return m.group(1).decode("ascii")
    return "M3-CLK-"


def derive_m3c_identity(bd_le: bytes, name_prefix: str = "ZKC21V-") -> tuple[str, str, bool]:
    """Mirror om6626/firmware/radio.c: top two MSB bits forced to 11 (Static Random)."""
    m3_bytes = bytearray(bd_le)
    m3_bytes[5] = (m3_bytes[5] & 0x3F) | 0xC0
    changed_msb = m3_bytes[5] != bd_le[5]
    m3_mac = fmt_mac_le(bytes(m3_bytes))
    m3_name = f"{name_prefix}{m3_bytes[2]:02X}{m3_bytes[1]:02X}{m3_bytes[0]:02X}"
    return m3_mac, m3_name, changed_msb


def read_flash_chunked(ocd: swd.OpenOCDTcl, tmp_dir: Path, offset: int, size: int) -> bytes:
    chunks: list[bytes] = []
    for off in range(0, size, swd.SECTOR_SIZE):
        sz = min(swd.SECTOR_SIZE, size - off)
        chunks.append(swd.flash_read(ocd, tmp_dir, offset + off, sz))
    return b"".join(chunks)


def read_board_metadata(ocd: swd.OpenOCDTcl, tmp_dir: Path) -> dict[str, bytes]:
    items = {
        "MBR0_1180": swd.flash_read(ocd, tmp_dir, 0x001180, 0x80),
        "MBR1_2180": swd.flash_read(ocd, tmp_dir, 0x002180, 0x80),
        "CPFT_3000": read_flash_chunked(ocd, tmp_dir, 0x003000, swd.SECTOR_SIZE),
        "CFG_A7000": read_flash_chunked(ocd, tmp_dir, 0x0A7000, swd.SECTOR_SIZE),
        "NVDS_FC000": read_flash_chunked(ocd, tmp_dir, NVDS_BASE, NVDS_TOTAL_SIZE),
    }
    if items["CPFT_3000"][:4] != b"CPFT":
        raise RuntimeError(f"0x003000 处 CPFT 头异常: {items['CPFT_3000'][:4]!r}")
    if items["NVDS_FC000"][:4] != b"NVDS":
        raise RuntimeError(f"0x0FC000 处 NVDS 头异常: {items['NVDS_FC000'][:4]!r}")
    cfg = items["CFG_A7000"]
    if cfg[20:28] != EXPECTED_MODEL or cfg[8:16] != EXPECTED_PIN_TABLE:
        raise RuntimeError(
            f"目标板配置与 ZKC21V-N 不符: model={cfg[20:28]!r}, pins={cfg[8:16].hex()}"
        )
    return items


def parse_active_mbr(meta: dict[str, bytes]) -> tuple[str, int, int, int] | None:
    sig0 = struct.unpack_from("<H", meta["MBR0_1180"], 0x7E)[0]
    sig1 = struct.unpack_from("<H", meta["MBR1_2180"], 0x7E)[0]
    if sig1 == 0xAA55:
        name, mbr = "MBR1", meta["MBR1_2180"]
    elif sig0 == 0xAA55:
        name, mbr = "MBR0", meta["MBR0_1180"]
    else:
        return None
    crc, start4k = struct.unpack_from("<HB", mbr, 4)
    length = struct.unpack_from("<I", mbr, 10)[0]
    return name, start4k, length, crc


def validate_firmware(bin_path: Path) -> tuple[bytes, int, str, dict | None]:
    if not bin_path.exists():
        raise FileNotFoundError(f"找不到固件文件: {bin_path}")
    app = bin_path.read_bytes()
    max_len = swd.SAFE_END_OFFSET - swd.APP_OFFSET
    if not 0x100 <= len(app) <= max_len:
        raise RuntimeError(f"固件长度 {len(app)} 字节超出主 APP 分区范围 (0x100..{max_len})")
    sp, entry = struct.unpack_from("<II", app)
    start = swd.FLASH_XIP_BASE + swd.APP_OFFSET
    if (
        not 0x20000000 < sp <= 0x20014000
        or sp % 8
        or not (entry & 1)
        or not start <= (entry & ~1) < start + len(app)
    ):
        raise RuntimeError("该文件不是链接在 0x00404000 的可启动 OM6626 APP 镜像")

    crc = swd.crc16_ccitt_om(app, 0)
    sha256 = hashlib.sha256(app).hexdigest()

    manifest: dict | None = None
    manifest_path = bin_path.parent / "manifest.json"
    if manifest_path.exists():
        try:
            m = json.loads(manifest_path.read_text(encoding="utf-8"))
            if m.get("sha256") and m["sha256"].lower() != sha256.lower():
                raise RuntimeError(
                    f"固件 SHA-256 与同目录 manifest.json 不一致！\n"
                    f"  实际: {sha256}\n  清单: {m['sha256']}"
                )
            manifest = m
        except json.JSONDecodeError:
            manifest = None
    return app, crc, sha256, manifest


def classify_connect_error(err: Exception) -> str:
    msg = str(err)
    low = msg.lower()
    if "unable to find a matching cmsis-dap" in low or "no cmsis-dap" in low:
        return "未检测到 DAPLink (CMSIS-DAP USB 设备)，请检查 USB 线与驱动"
    if "error connecting to the target" in low or "invalid idr" in low or "swd" in low and ("ack" in low or "fault" in low or "wait" in low):
        return "已检测到 DAPLink，但未连接上目标板 (检查供电/SWD接线，原厂或休眠板需将 GPIO4/BOOT 接 GND 后重新上电)"
    if "unable to halt" in low or "timeout" in low or "did not respond" in low:
        return "已检测到 DAPLink，但目标板无响应 (检查 3.3V、GND、SWCLK/SWDIO 及 BOOT->GND)"
    if "unexpected chip id" in low:
        return "SWD 已连接，但读到的芯片 ID 不是 OM6626B (0x00A16626)"
    if "flm init returned" in low:
        return "已连接芯片，但 Flash 算法初始化失败 (请确认供电稳定并保持 BOOT->GND)"
    if "sram verification failed" in low:
        return "SRAM 校验失败 (杜邦线可能有干扰，可尝试加 --speed 200 或缩短接线)"
    first_line = next((ln.strip() for ln in msg.splitlines() if ln.strip()), msg)
    return f"连接失败: {first_line}"


def detach_and_reset(ocd: swd.OpenOCDTcl) -> None:
    ocd.cmd("reset run")
    state = int(ocd.cmd("set dhcsr [read_memory 0xe000edf0 32 1]"), 0)
    if state & (1 << 17):
        raise RuntimeError("已发送复位，但 CPU 仍处于 halted 状态")
    if state & 1:
        ocd.cmd("write_memory 0xe000edf0 32 {0xa05f0000}")
        if int(ocd.cmd("set dhcsr [read_memory 0xe000edf0 32 1]"), 0) & 1:
            raise RuntimeError("刷写已完成校验，但调试器未能断开 C_DEBUGEN")


def try_release_without_reset(ocd: swd.OpenOCDTcl) -> None:
    try:
        ocd.cmd("write_memory 0xe000edf0 32 {0xa05f0000}")
    except Exception:
        pass


def check_target_alive(ocd: swd.OpenOCDTcl) -> bool:
    try:
        chip_id = int(ocd.cmd("read_memory 0x40000004 32 1"), 16)
        return chip_id == EXPECTED_CHIP_ID
    except Exception:
        return False


def read_full_flash_once(ocd: swd.OpenOCDTcl, tmp_dir: Path, label: str) -> tuple[bytes, int, float]:
    """Read the full 1 MiB Flash once using BlankCheck to skip empty 16 KiB blocks."""
    assert FULL_FLASH_SIZE % BACKUP_BLOCK_SIZE == 0
    total_blocks = FULL_FLASH_SIZE // BACKUP_BLOCK_SIZE
    blank_blocks = 0
    parts: list[bytes] = []
    t0 = time.time()

    print(f"正在读取全片 1 MiB Flash（{label}，共 {total_blocks} 个 16 KiB 区块，空块自动跳过）...")
    for idx in range(total_blocks):
        off = idx * BACKUP_BLOCK_SIZE
        adr = swd.FLASH_XIP_BASE + off
        is_non_blank = ocd.call(FN_BLANK_CHECK, adr, BACKUP_BLOCK_SIZE, 0xFF, timeout_ms=10000)
        if is_non_blank == 0:
            parts.append(b"\xFF" * BACKUP_BLOCK_SIZE)
            blank_blocks += 1
        elif is_non_blank == 1:
            parts.append(swd.flash_read(ocd, tmp_dir, off, BACKUP_BLOCK_SIZE))
        else:
            raise RuntimeError(f"BlankCheck(0x{off:06X}) 返回异常值 {is_non_blank}")

        done = idx + 1
        if done == total_blocks or done % 16 == 0:
            elapsed = time.time() - t0
            print(f"  {label}进度 {done}/{total_blocks} ({done * 100 // total_blocks}%)  跳过空块={blank_blocks}  耗时={elapsed:.1f}s")

    full_image = b"".join(parts)
    if len(full_image) != FULL_FLASH_SIZE:
        raise RuntimeError(f"全片备份长度异常: {len(full_image)} (期望 {FULL_FLASH_SIZE})")
    return full_image, blank_blocks, time.time() - t0


def backup_full_flash(ocd: swd.OpenOCDTcl, tmp_dir: Path, pre: dict[str, bytes]) -> tuple[bytes, int, float]:
    """Read the full 1 MiB Flash twice and verify identical SHA-256 plus metadata slices."""
    t_total = time.time()
    pass1, blank1, _ = read_full_flash_once(ocd, tmp_dir, "第 1/2 轮")
    pass2, blank2, _ = read_full_flash_once(ocd, tmp_dir, "第 2/2 轮")
    sha1 = hashlib.sha256(pass1).hexdigest()
    sha2 = hashlib.sha256(pass2).hexdigest()
    if sha1 != sha2 or blank1 != blank2:
        raise RuntimeError(
            f"全片两轮读取不一致！\n  第1轮: {sha1} (空块={blank1})\n  第2轮: {sha2} (空块={blank2})\n已中止擦写！"
        )

    # Cross-check key metadata slices against earlier pre-flash reads before allowing any erase
    checks = [
        ("MBR0_1180", 0x001180),
        ("MBR1_2180", 0x002180),
        ("CPFT_3000", 0x003000),
        ("CFG_A7000", 0x0A7000),
        ("NVDS_FC000", NVDS_BASE),
    ]
    for name, off in checks:
        expected = pre[name]
        if pass1[off : off + len(expected)] != expected:
            raise RuntimeError(f"全片备份与预读元数据不一致 ({name} @ 0x{off:06X})，已中止擦写！")

    return pass1, blank1, time.time() - t_total


def save_metadata_backup(
    backup_dir: Path,
    meta: dict[str, bytes],
    bd_le: bytes | None,
    full_image: bytes | None = None,
    blank_blocks: int = 0,
    backup_elapsed_s: float = 0.0,
    name_prefix: str = "ZKC21V-",
) -> tuple[Path, Path | None]:
    ts = datetime.now().strftime("%Y%m%d-%H%M%S")
    tag = fmt_mac_le(bd_le).replace(":", "") if bd_le else "unknown"
    out_dir = backup_dir / f"zkc21v-{tag}-{ts}"
    out_dir.mkdir(parents=True, exist_ok=True)
    for name, blob in meta.items():
        (out_dir / f"{name.lower()}.bin").write_bytes(blob)
    info: dict[str, object] = {
        "timestamp": ts,
        "model": "ZKC21V-N",
        "regions_sha256": {k: hashlib.sha256(v).hexdigest() for k, v in meta.items()},
    }
    if bd_le is not None:
        m3_mac, m3_name, changed_msb = derive_m3c_identity(bd_le, name_prefix)
        info["factory_bd_addr"] = fmt_mac_le(bd_le)
        info["fw_adv_addr"] = m3_mac
        info["fw_dev_name"] = m3_name
        info["fw_msb_masked_c0"] = changed_msb
    full_path: Path | None = None
    if full_image is not None:
        full_sha = hashlib.sha256(full_image).hexdigest()
        full_path = out_dir / f"full-1mb-{full_sha[:12]}.bin"
        full_path.write_bytes(full_image)
        info["full_backup_file"] = full_path.name
        info["full_backup_bytes"] = len(full_image)
        info["full_backup_sha256"] = full_sha
        info["full_backup_blank_16k_blocks"] = blank_blocks
        info["full_backup_double_read_match"] = True
        info["full_backup_elapsed_s"] = round(backup_elapsed_s, 2)
    (out_dir / "meta.json").write_text(
        json.dumps(info, ensure_ascii=False, indent=2) + "\n", encoding="utf-8"
    )
    return out_dir, full_path


def print_banner(bin_path: Path, app_len: int, app_crc: int, sha256: str, args: argparse.Namespace) -> None:
    end_aligned = (swd.APP_OFFSET + app_len + swd.SECTOR_SIZE - 1) & ~(swd.SECTOR_SIZE - 1)
    print("=" * 66)
    print("  智控 ZKC21V-N (OM6626B) · DAPLink SWD 安全刷机工具")
    print("=" * 66)
    print(f"固件文件 : {bin_path}")
    print(f"固件大小 : {app_len:,} 字节 (写入 APP0: 0x{swd.APP_OFFSET:06X}..0x{end_aligned - 1:06X})")
    slot_desc = " + ".join(f"{name} 0x{s:06X}..0x{e - 1:06X}" for name, s, e in APP_ERASE_SLOTS)
    total_sectors = sum((e - s) // swd.SECTOR_SIZE for _, s, e in APP_ERASE_SLOTS)
    print(f"擦除范围 : {slot_desc}（共 {total_sectors} 扇区，已空跳过）")
    print(f"固件校验 : CRC16=0x{app_crc:04X}  SHA-256={sha256[:16]}...{sha256[-8:]}")
    print(f"SWD 速率 : {args.speed} kHz  (接口: DAPLink / CMSIS-DAP)")
    print(f"模式     : {'仅检测 (不写入)' if args.probe_only else ('循环批量刷机' if args.loop else '单板确认刷机')}")
    print(
        "保留区域 : CPFT(0x003000) / 板级配置(0x0A6000..0x0A9FFF) / "
        "NVDS+BKUP+CONF(0x0FC000..0x0FEFFF，含原厂蓝牙地址)"
    )
    if args.no_backup:
        print(f"备份策略 : [!] 已禁用备份 (--no-backup)")
    elif args.no_full_backup:
        print(f"备份策略 : 仅备份单板元数据 -> {args.backup_dir} (已跳过全片)")
    else:
        print(f"备份策略 : 刷写前自动备份 1 MiB 全片 + 元数据 -> {args.backup_dir}")
    if args.clear_clock_data:
        print("时钟数据 : [!] 将清空 0x0F0000..0x0F4FFF 卡片与画布")
    else:
        print("时钟数据 : 保留 0x0F0000..0x0F4FFF 卡片与画布")
    print("-" * 66)
    print("DAPLink 接线提醒:")
    print("  SWDIO -> GPIO1   |   SWCLK -> GPIO0   |   GND -> GND   |   3V3 -> 板子供电")
    print("  若板子运行原厂固件或已过 330 秒休眠窗口: 先将 GPIO4/BOOT 接 GND 再上电")
    print("  注意: 若采用无外接 3.3V 的 4 线法，切勿在该模式下启动新固件或刷新墨水屏")
    print("=" * 66)


def print_board_info(
    meta: dict[str, bytes], target_len: int, target_crc: int, name_prefix: str
) -> bytes | None:
    bd_le = parse_conf_bd_address(meta["NVDS_FC000"])
    mbr = parse_active_mbr(meta)
    print("\n" + "-" * 66)
    print("已检测到目标板: ZKC21V-N (OM6626B, CHIP_ID=0x00A16626)")
    if mbr is None:
        print("当前 MBR : 未发现有效 0xAA55 分区表")
    else:
        name, start4k, cur_len, cur_crc = mbr
        hint = ""
        if cur_crc == 0xE686:
            hint = "  (与备份的原厂固件 CRC 一致)"
        elif cur_crc == target_crc and cur_len == target_len:
            hint = "  (与本次待刷固件完全一致)"
        print(f"当前 MBR : {name}  起始=0x{start4k << 12:06X}  长度={cur_len:,}  CRC16=0x{cur_crc:04X}{hint}")

    if bd_le is not None:
        orig_mac = fmt_mac_le(bd_le)
        m3_mac, m3_name, changed_msb = derive_m3c_identity(bd_le, name_prefix)
        print(f"原厂蓝牙 : {orig_mac}  (位于 CONF 0x0FE100，刷写过程绝对保留)")
        if changed_msb:
            print(f"刷后广播 : {m3_mac}  /  名称 {m3_name}")
            print("           提示: 新固件使用 Static Random 地址，最高字节高 2 位按规范置 11 (| 0xC0)，")
            print("                 原厂字节在 Flash 中原样不动，刷回原厂固件即可恢复原地址。")
        else:
            print(f"刷后广播 : {m3_mac}  /  名称 {m3_name}  (与原厂地址完全一致)")
    else:
        print("原厂蓝牙 : 未在 CONF 0x0FE100 解析到 NVDS_TAG_BD_ADDRESS (0x0FC000..0x0FEFFF 仍会原样保留)")
        print("           新固件若读不到该标签，将基于 Flash UID 生成固定的 Static Random 地址。")
    print("-" * 66)
    return bd_le


def flash_connected_target(
    ocd: swd.OpenOCDTcl,
    tmp_dir: Path,
    app: bytes,
    app_crc: int,
    pre: dict[str, bytes],
    bd_le: bytes | None,
    clear_clock_data: bool,
    reset_after: bool,
    backup_dir: Path | None,
    full_backup: bool,
    name_prefix: str = "ZKC21V-",
) -> None:
    bdir: Path | None = None
    if backup_dir is not None:
        full_image: bytes | None = None
        blank_blocks = 0
        backup_elapsed_s = 0.0
        if full_backup:
            full_image, blank_blocks, backup_elapsed_s = backup_full_flash(ocd, tmp_dir, pre)
        bdir, full_path = save_metadata_backup(
            backup_dir, pre, bd_le, full_image, blank_blocks, backup_elapsed_s, name_prefix
        )
        if full_path is not None:
            full_sha = hashlib.sha256(full_image or b"").hexdigest()
            print(f"全片双读备份完成: {full_path} ({len(full_image or b''):,} 字节, SHA-256={full_sha[:16]}...)")
        else:
            print(f"已备份单板元数据: {bdir}")

    app_len = len(app)
    t0 = time.time()

    erased_sectors = 0
    skipped_blank_sectors = 0
    total_erase_sectors = sum((e - s) // swd.SECTOR_SIZE for _, s, e in APP_ERASE_SLOTS)
    checked_sectors = 0
    print(f"正在清理并全空校验双 APP 槽位（共 {total_erase_sectors} 个 4 KiB 扇区，已空跳过）...")
    for slot_name, slot_start, slot_end in APP_ERASE_SLOTS:
        for addr in range(slot_start, slot_end, swd.SECTOR_SIZE):
            is_non_blank = ocd.call(
                FN_BLANK_CHECK, swd.FLASH_XIP_BASE + addr, swd.SECTOR_SIZE, 0xFF, timeout_ms=5000
            )
            if is_non_blank == 0:
                skipped_blank_sectors += 1
            elif is_non_blank == 1:
                rc = ocd.call(swd.FN_ERASE_SECTOR, swd.FLASH_XIP_BASE + addr)
                if rc != 0:
                    raise RuntimeError(f"EraseSector(0x{addr:06X}) 返回错误码 {rc}")
                erased_sectors += 1
            else:
                raise RuntimeError(f"BlankCheck(0x{addr:06X}) 返回异常值 {is_non_blank}")
            checked_sectors += 1
            if checked_sectors == total_erase_sectors or checked_sectors % 23 == 0:
                print(
                    f"  清理进度 {checked_sectors}/{total_erase_sectors}  "
                    f"实际擦除={erased_sectors}  跳过空扇区={skipped_blank_sectors}"
                )
        slot_check = ocd.call(
            FN_BLANK_CHECK,
            swd.FLASH_XIP_BASE + slot_start,
            slot_end - slot_start,
            0xFF,
            timeout_ms=15000,
        )
        if slot_check != 0:
            raise RuntimeError(f"{slot_name} (0x{slot_start:06X}..0x{slot_end - 1:06X}) 擦后全空校验失败: {slot_check}")

    if bdir is not None:
        erase_info = {
            "verified_at": datetime.now().isoformat(),
            "sectors": total_erase_sectors,
            "erased_sectors": erased_sectors,
            "skipped_blank_sectors": skipped_blank_sectors,
            "ranges_inclusive": [[hex(s), hex(e - 1)] for _, s, e in APP_ERASE_SLOTS],
            "blank_verified": True,
        }
        (bdir / "erase-verification.json").write_text(
            json.dumps(erase_info, ensure_ascii=False, indent=2) + "\n", encoding="utf-8"
        )

    if clear_clock_data:
        print(f"正在清空时钟数据区 (0x{CLOCK_DATA_START:06X}..0x{CLOCK_DATA_END - 1:06X})...")
        for addr in range(CLOCK_DATA_START, CLOCK_DATA_END, swd.SECTOR_SIZE):
            rc = ocd.call(swd.FN_ERASE_SECTOR, swd.FLASH_XIP_BASE + addr)
            if rc != 0:
                raise RuntimeError(f"EraseSector(0x{addr:06X}) 返回错误码 {rc}")

    total_chunks = (app_len + swd.SECTOR_SIZE - 1) // swd.SECTOR_SIZE
    print(f"正在写入并逐扇区校验 {app_len:,} 字节 (CRC16=0x{app_crc:04X})...")
    for idx, off in enumerate(range(0, app_len, swd.SECTOR_SIZE), start=1):
        chunk = app[off : off + swd.SECTOR_SIZE]
        addr = swd.APP_OFFSET + off
        ocd.write_bytes(swd.BUF_ADDR, chunk, tmp_dir, "page")
        rc = ocd.call(swd.FN_PROGRAM_PAGE, swd.FLASH_XIP_BASE + addr, len(chunk), swd.BUF_ADDR)
        if rc != 0:
            raise RuntimeError(f"ProgramPage(0x{addr:06X}, {len(chunk)}) 返回错误码 {rc}")
        vrc = ocd.call(swd.FN_VERIFY, swd.FLASH_XIP_BASE + addr, len(chunk), swd.BUF_ADDR)
        expected = (swd.FLASH_XIP_BASE + addr + len(chunk)) & 0xFFFFFFFF
        if vrc != expected:
            raise RuntimeError(f"扇区 0x{addr:06X} 校验失败: got 0x{vrc:08X}, expect 0x{expected:08X}")
        if idx == total_chunks or idx % 8 == 0:
            print(f"  写入进度 {idx}/{total_chunks}")

    print("正在全量回读校验 APP（确认无误后才提交 MBR）...")
    rb_app = read_flash_chunked(ocd, tmp_dir, swd.APP_OFFSET, app_len)
    if rb_app != app:
        raise RuntimeError("异常: 写后全量回读与待刷固件不一致（尚未更新 MBR）！")

    print("APP 回读一致，正在提交 MBR 分区表入口...")
    rc = ocd.call(swd.FN_MBR_WRITE_PART, 0x60, swd.APP_OFFSET, app_len, app_crc)
    if rc != 0:
        raise RuntimeError(f"mbr_write_part 返回错误码 {rc}")

    print("正在复核保护区与活跃 MBR...")
    post = read_board_metadata(ocd, tmp_dir)
    if post["CPFT_3000"] != pre["CPFT_3000"]:
        raise RuntimeError("异常: CPFT (0x003000, 4 KiB) 内容发生变化！")
    if post["CFG_A7000"] != pre["CFG_A7000"]:
        raise RuntimeError("异常: 板级配置区 (0x0A7000, 4 KiB) 内容发生变化！")
    if post["NVDS_FC000"] != pre["NVDS_FC000"]:
        raise RuntimeError("异常: NVDS/BKUP/CONF (0x0FC000..0x0FEFFF, 12 KiB) 内容发生变化！")

    mbr = parse_active_mbr(post)
    if mbr is None:
        raise RuntimeError("异常: 写后未找到有效 0xAA55 MBR")
    mbr_name, mbr_start4k, mbr_len, mbr_crc = mbr
    if mbr_crc != app_crc or mbr_start4k != (swd.APP_OFFSET >> 12) or mbr_len != app_len:
        raise RuntimeError(
            f"异常: {mbr_name} 不匹配 start4k=0x{mbr_start4k:02X} len={mbr_len} crc=0x{mbr_crc:04X}"
        )

    if bdir is not None:
        verify_info = {
            "time": datetime.now().isoformat(),
            "app_sha256": hashlib.sha256(app).hexdigest(),
            "app_crc16": f"0x{app_crc:04X}",
            "active_mbr": [mbr_name, mbr_start4k, mbr_len, mbr_crc],
            "verified_bytes": app_len,
            "erased_sectors": erased_sectors,
            "skipped_blank_sectors": skipped_blank_sectors,
            "full_backup_double_read_match": full_backup,
            "protected_regions_unchanged": True,
        }
        (bdir / "program-verification.json").write_text(
            json.dumps(verify_info, ensure_ascii=False, indent=2) + "\n", encoding="utf-8"
        )

    elapsed = time.time() - t0
    print("\n" + "=" * 66)
    print(f"刷写与全量校验通过！耗时 {elapsed:.1f}s")
    print(f"  活跃 MBR : {mbr_name}  长度={mbr_len:,}  CRC16=0x{mbr_crc:04X}")
    print("  保护校验 : CPFT(4K) / 板级配置(4K) / NVDS+BKUP+CONF(12K) 均逐字节未变")
    if bd_le is not None:
        m3_mac, m3_name, changed_msb = derive_m3c_identity(bd_le, name_prefix)
        if changed_msb:
            print(f"  蓝牙地址 : 原厂存储 {fmt_mac_le(bd_le)} 已保留；刷后广播 {m3_mac} ({m3_name})")
        else:
            print(f"  蓝牙地址 : {fmt_mac_le(bd_le)} ({m3_name}) 已原样保留")

    if reset_after:
        detach_and_reset(ocd)
        print("  复位状态 : 已触发 reset run 并断开调试器（保留 SWD 复用）")
        print("  收尾提醒 : 若之前短接了 GPIO4/BOOT->GND，请松开后再重新上电/点按 RST 启动新固件。")
    else:
        print("  复位状态 : 按 --no-reset 要求未触发复位。")
    print("  时间提醒 : 断电/换电池/复位后需重新校时。")
    print("=" * 66)


def poll_and_flash_one(
    app: bytes,
    app_crc: int,
    args: argparse.Namespace,
) -> bool:
    """Poll until a board is detected, wait for bare Enter, then flash.

    Returns True when completed (or probe-only succeeded), False when user cancelled.
    """
    attempt = 0
    last_hint = ""
    while True:
        attempt += 1
        with tempfile.TemporaryDirectory(prefix="zkc21v_dap_", ignore_cleanup_errors=True) as tmp:
            tmp_dir = Path(tmp)
            ocd: swd.OpenOCDTcl | None = None
            try:
                ocd = swd.OpenOCDTcl(tmp_dir / "openocd.log", speed_khz=args.speed)
                swd.load_flm(ocd, tmp_dir)
                rc = ocd.call(swd.FN_INIT, swd.FLASH_XIP_BASE, 0, 2)
                if rc != 0:
                    raise RuntimeError(f"FLM Init returned {rc}")
                pre = read_board_metadata(ocd, tmp_dir)
            except Exception as exc:
                if ocd is not None:
                    ocd.close()
                hint = classify_connect_error(exc)
                ts = datetime.now().strftime("%H:%M:%S")
                if hint != last_hint:
                    print(f"[{ts}] 轮询 #{attempt}: {hint}")
                    last_hint = hint
                else:
                    print(f"[{ts}] 轮询 #{attempt}: 仍未就绪，{args.poll_interval:g}s 后重试...")
                time.sleep(args.poll_interval)
                continue

            # Board detected and metadata read!
            try:
                last_hint = ""
                name_prefix = detect_name_prefix(app)
                bd_le = print_board_info(pre, len(app), app_crc, name_prefix)
                if args.probe_only:
                    print("仅检测模式已完成，未做任何擦写。")
                    try_release_without_reset(ocd)
                    return True

                action_desc = (
                    "自动备份 1 MiB 全片并刷写"
                    if (not args.no_backup and not args.no_full_backup)
                    else "刷写"
                )
                try:
                    answer = input(f"确认对以上目标板{action_desc}？按 [回车 Enter] 开始，输入 q/n 后回车取消: ")
                except EOFError:
                    print("\n未检测到交互输入，已安全取消（未做任何擦写）。")
                    try_release_without_reset(ocd)
                    return False

                if answer.strip() != "":
                    print("已取消本次刷写（未做任何擦写）。")
                    try_release_without_reset(ocd)
                    return False

                if not check_target_alive(ocd):
                    print("\n[!] 等待确认期间目标板连接已断开，未开始擦写，正在重新轮询...")
                    continue

                backup_dir = None if args.no_backup else args.backup_dir
                flash_connected_target(
                    ocd=ocd,
                    tmp_dir=tmp_dir,
                    app=app,
                    app_crc=app_crc,
                    pre=pre,
                    bd_le=bd_le,
                    clear_clock_data=args.clear_clock_data,
                    reset_after=not args.no_reset,
                    backup_dir=backup_dir,
                    full_backup=(not args.no_backup and not args.no_full_backup),
                    name_prefix=name_prefix,
                )
                return True
            finally:
                ocd.close()


def main() -> int:
    ap = argparse.ArgumentParser(
        description="智控 ZKC21V-N (OM6626B) DAPLink 轮询 + 回车确认刷机脚本"
    )
    ap.add_argument("--bin", type=Path, default=swd.DEFAULT_BIN, help="待刷固件 .bin 路径")
    ap.add_argument("--speed", type=int, default=DEFAULT_SPEED_KHZ, help="SWD 速率 kHz（默认 500）")
    ap.add_argument("--poll-interval", type=float, default=DEFAULT_POLL_INTERVAL_S, help="未检测到板子时的轮询间隔秒数（默认 1.5）")
    ap.add_argument("--probe-only", action="store_true", help="仅轮询检测并显示板子与蓝牙地址，不刷写")
    ap.add_argument("--clear-clock-data", action="store_true", help="同时清空 0x0F0000..0x0F4FFF 时钟卡片与画布")
    ap.add_argument("--no-reset", action="store_true", help="刷完校验后不触发复位")
    ap.add_argument("--no-full-backup", action="store_true", help="跳过 1 MiB 全片备份（仍备份元数据）")
    ap.add_argument("--no-backup", action="store_true", help="不自动备份全片与单板元数据")
    ap.add_argument("--backup-dir", type=Path, default=DEFAULT_BACKUP_DIR, help="元数据备份目录")
    ap.add_argument("--loop", action="store_true", help="刷完一块板后继续等待下一块（批量刷机模式）")
    args = ap.parse_args()

    if args.poll_interval < 0.2:
        args.poll_interval = 0.2

    if shutil.which("openocd") is None:
        print("错误: 未在 PATH 中找到 openocd，请确认已安装 OpenOCD。")
        return 1
    if not swd.FLM_ELF.exists():
        print(f"错误: 找不到 OM6626 Flash 算法文件: {swd.FLM_ELF}")
        return 1

    try:
        app, app_crc, sha256, _manifest = validate_firmware(args.bin)
    except Exception as exc:
        print(f"错误: {exc}")
        return 1

    print_banner(args.bin.resolve(), len(app), app_crc, sha256, args)

    done_count = 0
    try:
        while True:
            print("\n开始通过 DAPLink 轮询目标板...（按 Ctrl+C 可随时退出）")
            ok = poll_and_flash_one(app, app_crc, args)
            if ok and not args.probe_only:
                done_count += 1
            if not args.loop:
                return 0 if ok else 2
            print(f"\n已完成 {done_count} 块。请更换下一块板子，按 [回车 Enter] 继续轮询，输入 q 后回车退出: ", end="", flush=True)
            nxt = input()
            if nxt.strip().lower() in ("q", "quit", "exit", "n"):
                print(f"批量刷机结束，共成功刷写 {done_count} 块。")
                return 0
    except KeyboardInterrupt:
        print(f"\n\n已手动退出（已完成 {done_count} 块）。")
        return 130


if __name__ == "__main__":
    raise SystemExit(main())
