from __future__ import annotations

import hashlib
import json
import os
import shutil
import struct
import subprocess
import tempfile
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent.parent
OM_DIR = ROOT / "om6626"
SDK_DIR = OM_DIR / "OM6626.SDK"
FW_DIR = OM_DIR / "firmware"
LAB_DIR = OM_DIR / "lut_lab"
OUT_DIR = LAB_DIR / "dist"

GCC = Path(os.environ.get("ARM_GCC") or shutil.which("arm-none-eabi-gcc") or
           (Path.home() / "Downloads/toolchain/bin/arm-none-eabi-gcc.exe"))
OBJCOPY = GCC.with_name("arm-none-eabi-objcopy.exe")
NM_TOOL = GCC.with_name("arm-none-eabi-nm.exe")
SIZE_TOOL = GCC.with_name("arm-none-eabi-size.exe")

APP_FLASH_BASE = 0x00004000
MAX_APP_BYTES = 0x00049000 - APP_FLASH_BASE


def crc16_ccitt_om(data: bytes, init: int = 0) -> int:
    crc = init & 0xFFFF
    for b in data:
        crc ^= b << 8
        for _ in range(8):
            crc = (((crc << 1) ^ 0x1021) if (crc & 0x8000) else (crc << 1)) & 0xFFFF
    return crc


def run(cmd: list[str]) -> str:
    res = subprocess.run(cmd, text=True, encoding="utf-8", errors="replace", capture_output=True)
    if res.returncode != 0:
        raise RuntimeError(f"command failed ({res.returncode}): {' '.join(cmd)}\n{res.stdout}\n{res.stderr}")
    return res.stdout


def sdk_sources() -> list[Path]:
    return [
        SDK_DIR / "hal/device/om6626/GCC/startup.S",
        SDK_DIR / "hal/device/om6626/GCC/system_asm.S",
        SDK_DIR / "hal/device/om6626/system.c",
        SDK_DIR / "hal/driver/common/drv_24g.c",
        SDK_DIR / "hal/driver/common/drv_aes_hw.c",
        SDK_DIR / "hal/driver/common/drv_cortex.c",
        SDK_DIR / "hal/driver/common/drv_dma.c",
        SDK_DIR / "hal/driver/common/drv_efuse.c",
        SDK_DIR / "hal/driver/common/drv_gpio.c",
        SDK_DIR / "hal/driver/common/drv_i2c.c",
        SDK_DIR / "hal/driver/common/drv_isr.c",
        SDK_DIR / "hal/driver/common/drv_lp_tim.c",
        SDK_DIR / "hal/driver/common/drv_pmu_timer.c",
        SDK_DIR / "hal/driver/common/drv_radio.c",
        SDK_DIR / "hal/driver/common/drv_rng.c",
        SDK_DIR / "hal/driver/common/drv_rtc.c",
        SDK_DIR / "hal/driver/common/drv_sf.c",
        SDK_DIR / "hal/driver/common/drv_sf_base.c",
        SDK_DIR / "hal/driver/common/drv_sf_sys.c",
        SDK_DIR / "hal/driver/common/drv_spi.c",
        SDK_DIR / "hal/driver/common/drv_tim.c",
        SDK_DIR / "hal/driver/common/drv_usart.c",
        SDK_DIR / "hal/driver/common/drv_usart_ex.c",
        SDK_DIR / "hal/driver/common/drv_wdt.c",
        SDK_DIR / "hal/driver/om6626/drv_adc.c",
        SDK_DIR / "hal/driver/om6626/drv_calib.c",
        SDK_DIR / "hal/driver/om6626/drv_calib_repair.c",
        SDK_DIR / "hal/driver/om6626/drv_pinmux.c",
        SDK_DIR / "hal/driver/om6626/drv_pmu.c",
        SDK_DIR / "hal/driver/om6626/drv_rcc.c",
        SDK_DIR / "common/om_fifo.c",
        SDK_DIR / "common/om_libc_retarget.c",
        SDK_DIR / "common/om_list.c",
        SDK_DIR / "common/om_log.c",
        SDK_DIR / "common/om_mem.c",
        SDK_DIR / "common/om_printf.c",
        SDK_DIR / "common/om_utils.c",
        SDK_DIR / "components/evt/evt.c",
        SDK_DIR / "components/evt/evt_timer.c",
        SDK_DIR / "components/mbr/mbr.c",
        SDK_DIR / "components/pm/pm.c",
        SDK_DIR / "components/trace/trc_io.c",
        SDK_DIR / "components/ble/common/ob_mem_heap.c",
    ]


def sdk_includes() -> list[Path]:
    return [
        SDK_DIR / "include",
        SDK_DIR / "common",
        SDK_DIR / "bsp/include",
        SDK_DIR / "hal/CMSIS/Core/Include",
        SDK_DIR / "hal/device/include",
        SDK_DIR / "hal/device/common",
        SDK_DIR / "hal/device/om6626",
        SDK_DIR / "hal/device/om6626/GCC",
        SDK_DIR / "hal/device/om6626/rom_lib/current/config",
        SDK_DIR / "hal/driver/include",
        SDK_DIR / "hal/driver/common",
        SDK_DIR / "hal/driver/om6626",
        SDK_DIR / "components/evt",
        SDK_DIR / "components/eeprom",
        SDK_DIR / "components/mbr",
        SDK_DIR / "components/nvds",
        SDK_DIR / "components/pm",
        SDK_DIR / "components/shell",
        SDK_DIR / "components/trace",
        SDK_DIR / "components/ble/include",
        SDK_DIR / "components/ble/common",
        SDK_DIR / "components/ble/host/include",
        SDK_DIR / "components/ble/controller/include",
    ]


def main() -> None:
    OUT_DIR.mkdir(parents=True, exist_ok=True)
    autoconf = SDK_DIR / "hal/device/om6626/rom_lib/current/config/autoconf_preset_ble_1peripheral.h"
    linker_ld = SDK_DIR / "hal/device/om6626/rom_lib/current/GCC/linker_flash.ld"
    rom_lib = SDK_DIR / "hal/device/om6626/rom_lib/current/GCC/rom_lib_ble_1peripheral.a"

    with tempfile.TemporaryDirectory(prefix="om6626_lab_") as tmp:
        stage = Path(tmp) / "stage"
        obj_dir = Path(tmp) / "obj"
        stage.mkdir(parents=True, exist_ok=True)
        obj_dir.mkdir(parents=True, exist_ok=True)

        app_linker = stage / "linker_flash.ld"
        script = linker_ld.read_text(encoding="utf-8")
        script = script.replace("*(.ram_code)", "*(.ram_code .ram_code.*)")
        script = script.replace("*(.ram_rodata)", "*(.ram_rodata .ram_rodata.*)")
        app_linker.write_text(script, encoding="utf-8")
        (stage / "autoconf.h").write_text(
            f'#include "{autoconf.name}"\n#undef CONFIG_SHELL\n', encoding="utf-8"
        )

        common_defs = [
            "-DCONFIG_OM6626A",
            "-DCONFIG_OM6626A_ASIC",
            "-DCONFIG_USE_ROM_SYMBOL",
            "-DRTE_BLE=1",
            "-DOM_LOG_LEVEL=0",
        ]
        inc_flags = [f"-I{stage}", f"-I{FW_DIR}"] + [f"-I{p}" for p in sdk_includes()]
        cflags = [
            "-mcpu=cortex-m4", "-mthumb", "-mabi=aapcs", "-Os", "-g3",
            "-Wall", "-Wextra", "-Wno-unused-parameter", "-Wno-sign-compare",
            "-ffunction-sections", "-fdata-sections", "-fno-common",
        ] + common_defs + inc_flags
        asm_flags = ["-mcpu=cortex-m4", "-mthumb", "-x", "assembler-with-cpp"] + common_defs + inc_flags

        srcs = [LAB_DIR / "lut_lab.c"] + sdk_sources()
        startup = SDK_DIR / "hal/device/om6626/GCC/startup.S"
        st_txt = startup.read_text(encoding="utf-8")
        staged_startup = stage / "startup.S"
        staged_startup.write_text(st_txt.replace("bl       SystemInitPost", "bl       SystemInitPostLib"), encoding="utf-8")
        srcs[srcs.index(startup)] = staged_startup

        objs: list[str] = []
        for idx, src in enumerate(srcs):
            obj = obj_dir / f"{idx:03d}_{src.stem}.o"
            if src.suffix == ".S":
                cmd = [str(GCC)] + asm_flags + ["-c", str(src), "-o", str(obj)]
            else:
                extra = ["-Werror"] if src == LAB_DIR / "lut_lab.c" else []
                cmd = [str(GCC)] + cflags + extra + ["-c", str(src), "-o", str(obj)]
            run(cmd)
            objs.append(str(obj))

        elf = OUT_DIR / "lut_lab.elf"
        bin_file = OUT_DIR / "lut_lab.bin"
        link_cmd = (
            [
                str(GCC), "-mcpu=cortex-m4", "-mthumb", "-mabi=aapcs", "-Os",
                "-T", str(app_linker), f"-L{linker_ld.parent}",
                "-Wl,--gc-sections",
                "-Wl,--defsym=__bss_start__=__ram_bss_start__",
                "-Wl,--defsym=__bss_end__=__ram_bss_start__",
                "--specs=nano.specs", "--specs=nosys.specs",
                "-Wl,--start-group",
            ]
            + objs
            + [str(rom_lib), "-lm", "-lc", "-lgcc", "-Wl,--end-group", "-o", str(elf)]
        )
        run(link_cmd)
        run([str(OBJCOPY), "-O", "binary", str(elf), str(bin_file)])
        print(run([str(SIZE_TOOL), str(elf)]).strip())

        nm_out = run([str(NM_TOOL), "-n", str(elf)])
        g_lab_addr = None
        for line in nm_out.splitlines():
            parts = line.split()
            if len(parts) == 3 and parts[2] == "g_lab":
                g_lab_addr = int(parts[0], 16)
                break
        if g_lab_addr is None:
            raise RuntimeError("Could not find g_lab symbol")

        app = bin_file.read_bytes()
        if len(app) > MAX_APP_BYTES:
            raise RuntimeError(f"Lab bin too big: {len(app)}")
        sp, entry = struct.unpack_from("<II", app, 0)
        crc16 = crc16_ccitt_om(app, 0)
        sha = hashlib.sha256(app).hexdigest()
        info = {
            "bin": str(bin_file),
            "bytes": len(app),
            "crc16": f"0x{crc16:04X}",
            "sha256": sha,
            "initial_sp": f"0x{sp:08X}",
            "reset_handler": f"0x{entry:08X}",
            "g_lab_addr": g_lab_addr,
            "g_lab_addr_hex": f"0x{g_lab_addr:08X}",
        }
        (OUT_DIR / "symbols.json").write_text(json.dumps(info, indent=2) + "\n", encoding="utf-8")
        print(f"Built {bin_file} ({len(app)} B, crc16=0x{crc16:04X}, g_lab=0x{g_lab_addr:08X})")


if __name__ == "__main__":
    main()
