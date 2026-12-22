from __future__ import annotations

import hashlib
import html
import json
import os
import re
import shutil
import struct
import subprocess
import tempfile
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
OM_DIR = ROOT / "om6626"
SDK_DIR = OM_DIR / "OM6626.SDK"
FW_DIR = OM_DIR / "firmware"
SHARED_DIR = ROOT / "cc2640" / "firmware"
TLSR_DIR = ROOT / "tlsr8359"
OUT_DIR = OM_DIR / "dist" / "zkc21v-m3c-swd"

GCC = Path(os.environ.get("ARM_GCC") or shutil.which("arm-none-eabi-gcc") or
           (Path.home() / "Downloads/toolchain/bin/arm-none-eabi-gcc.exe"))
OBJCOPY = Path(os.environ.get("ARM_OBJCOPY", str(GCC.with_name("arm-none-eabi-objcopy.exe"))))
SIZE_TOOL = Path(os.environ.get("ARM_SIZE", str(GCC.with_name("arm-none-eabi-size.exe"))))

APP_FLASH_BASE = 0x00004000
MAX_APP_BYTES = 0x00049000 - APP_FLASH_BASE  # primary factory APP slot only


def crc16_ccitt_om(data: bytes, init: int = 0) -> int:
    crc = init & 0xFFFF
    for b in data:
        crc ^= b << 8
        for _ in range(8):
            if crc & 0x8000:
                crc = ((crc << 1) ^ 0x1021) & 0xFFFF
            else:
                crc = (crc << 1) & 0xFFFF
    return crc


def run(cmd: list[str], cwd: Path | None = None) -> str:
    res = subprocess.run(cmd, cwd=cwd, text=True, encoding="utf-8", errors="replace", capture_output=True)
    if res.returncode != 0:
        raise RuntimeError(
            f"command failed ({res.returncode}): {' '.join(cmd)}\n{res.stdout}\n{res.stderr}"
        )
    return res.stdout


def sdk_sources() -> list[Path]:
    srcs = [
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
    for p in srcs:
        if not p.exists():
            raise FileNotFoundError(f"Missing SDK source: {p}")
    return srcs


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


def stage_shared_m3c(stage_dir: Path) -> tuple[Path, Path]:
    clock_h = (SHARED_DIR / "include" / "m3_clock.h").read_text(encoding="utf-8")
    clock_h_big = clock_h.replace("#define CARD_SIZE 1264u", "#define CARD_SIZE 1728u")
    if clock_h_big == clock_h:
        raise RuntimeError("CARD_SIZE 1264u replacement failed")
    (stage_dir / "m3_clock.h").write_text(clock_h_big, encoding="utf-8")

    clock_c = (SHARED_DIR / "src" / "m3_clock.c").read_text(encoding="utf-8")
    clock_c_big = clock_c.replace("0x3143334d", "0x3243334d")
    if clock_c_big == clock_c:
        raise RuntimeError("MAGIC 0x3143334d replacement failed")
    m3_clock_c = stage_dir / "m3_clock.c"
    m3_clock_c.write_text("#define OM26_PROFILES 1\n"+clock_c_big, encoding="utf-8")

    (stage_dir / "clock_assets.h").write_text(
        (TLSR_DIR / "native_assets.h").read_text(encoding="utf-8"), encoding="utf-8"
    )
    eink_c = stage_dir / "eink.c"
    eink_c.write_text((SHARED_DIR / "src" / "eink.c").read_text(encoding="utf-8"), encoding="utf-8")
    return m3_clock_c, eink_c


def build_web_companion() -> None:
    html_src = (SHARED_DIR / "tools" / "m3-clock.html").read_text(encoding="utf-8")
    # Keep the shared editor identical for templates, cards and image uploads.
    out_html = html_src.replace("<title>我的小钟 · M3</title>", "<title>我的小钟 · 智控 ZKC21V-N</title>")
    out_html = out_html.replace("M3-CLK-", "ZKC21V-")
    if "namePrefix:'ZKC21V-'" not in out_html:
        raise RuntimeError("ZKC21V Web Bluetooth filter missing")
    anchor = '<canvas width="212"'
    controls = """<details id="om-lamp" hidden>
<summary>智控指示灯</summary>
<div class="actions">
<label>颜色<input type="color" id="lamp-color" value="#3186ff"></label>
<label>持续秒数<input type="number" id="lamp-seconds" min="0.1" max="10" step="0.1" value="3"></label>
</div>
<div class="actions"><button id="lamp-on">点亮</button><button class="minor" id="lamp-off">熄灭</button></div>
<small id="lamp-state" role="status"></small>
</details>
"""
    if anchor not in out_html:
        raise RuntimeError("Cannot locate clock preview")
    out_html = out_html.replace(anchor, controls + anchor, 1)
    out_html = out_html.replace("</style>", """#om-lamp{margin:12px 0;background:white;padding:12px;border-radius:12px}
#om-lamp label{flex:1;min-width:0}
#om-lamp input{height:44px}
#lamp-color{padding:3px;cursor:pointer}
#om-lamp .actions{margin-top:9px}
</style>""", 1)
    out_html = out_html.replace("  characteristic=null;active=null;", "  $('#om-lamp').hidden=true;characteristic=null;active=null;")
    out_html = out_html.replace("  active=layout;clearArt();", """  if(layout===layouts[1]){
    const diag=await request(0x46,[],true);
    $('#om-lamp').hidden=diag.getUint8(1)!==0 || diag.getUint32(5,false)!==0x4f4d3236;
  }
  active=layout;clearArt();""")
    out_html = out_html.replace("const label=active===layouts[0]?", "const label=active===layouts[0]||!$('#om-lamp').hidden?")
    out_html = out_html.replace("  $('#connect').disabled=busy;", """  $('#connect').disabled=busy;
  $('#lamp-on').disabled=$('#lamp-off').disabled=busy||!active;""")
    out_html = out_html.replace("</script>\n</html>", """async function setLamp(on){
  if(busy||!active||$('#om-lamp').hidden)return;
  const duration=$('#lamp-seconds'),status=$('#lamp-state');
  if(on&&(!duration.checkValidity()||!Number.isFinite(duration.valueAsNumber))){
    status.textContent='请输入 0.1 至 10 秒';return;
  }
  const rgb=$('#lamp-color').value.slice(1).match(/../g).map(x=>parseInt(x,16));
  const ms=Math.round(duration.valueAsNumber*1000);
  busy=true;controls();
  try{
    await request(0x37,on?[...rgb,ms&255,ms>>8]:[0]);
    status.textContent=on?'已发送，'+duration.value+' 秒后自动熄灭':'已发送熄灯命令';
  }catch(e){status.textContent=e.message}
  finally{busy=false;controls()}
}
$('#lamp-on').onclick=()=>setLamp(true);
$('#lamp-off').onclick=()=>setLamp(false);
</script>
</html>""")
    if "async function setLamp" not in out_html or "diag.getUint32" not in out_html:
        raise RuntimeError("Clock editor hooks changed")
    (OUT_DIR / "m3-clock.html").write_text(out_html, encoding="utf-8")
    (OUT_DIR / "FONT-LICENSES.txt").write_text(
        (SHARED_DIR / "tools" / "FONT-LICENSES.txt").read_text(encoding="utf-8"), encoding="utf-8"
    )


def write_readme(app_size: int, app_crc16: int, flash_start: int, ram_used: int) -> None:
    readme = f"""# Clock Firmware for Zkong ZKC21V-N (OnMicro OM6626B 2.13" BWR)

SWD-enabled M3C firmware for the 2.13-inch **ZKC21V-N** (`OM6626B` + `122x250` SSD1680-compatible BWR display), compatible with the `eink-mcp-gateway` ESP32-S3 gateway and Web Bluetooth M3 Clock UI (`250x122` landscape / `BIG` layout, `CARD_SIZE = 1728`, `0x20` capability flag).

Open `m3-clock.html` and select the matching ZKC21V device. Each battery change requires a fresh time sync. The RGB controls appear when the device reports OM26. Use the clock panel for the five text lines, calendar, combined clock/calendar, photo and live widgets. The gateway can read voltage, die temperature and display counters and configure the refresh policy.

## Hardware Map (ZKC21V-N panel record at `0x0A7000`)

| Signal | GPIO | Notes |
| --- | --- | --- |
| EPD_CS | GPIO22 (`0x16`) | Manual active-low SPI CS |
| EPD_RST | GPIO16 (`0x10`) | Active-low hardware reset |
| EPD_SCLK | GPIO15 (`0x0F`) | `SPI1_SCK` when powered on, output low at idle |
| EPD_MOSI | GPIO21 (`0x15`) | `SPI1_DO` when powered on, output low at idle |
| EPD_DC | GPIO20 (`0x14`) | `0 = command`, `1 = data` |
| EPD_BUSY | GPIO3 (`0x03`) | Active-high (`1 = busy`, `0 = idle`) |
| EPD_EN | GPIO7 (`0x07`) | Active-high panel power switch (`1 = on`, `0 = off`) |
| LED R / G / B | GPIO4 / 18 / 17 | Active-low RGB PWM, PAD4 idle as input-PU (BOOT strap) |
| NFC EN | GPIO19 | Held low (disabled) |

## Internal 1 MiB Flash Layout

| Address Range | Purpose | Status |
| --- | --- | --- |
| `0x001000..0x002FFF` | MBR0 / MBR1 | Update app entry only (`start=0x004000`, `len={app_size}`, `crc16=0x{app_crc16:04x}`) |
| `0x003000..0x003FFF` | CPFT calibration data | **Untouched** |
| `0x004000..0x{0x4000 + app_size - 1:06X}` | `zkc21v-m3c-app.bin` | Application (`{app_size}` bytes, limit `{MAX_APP_BYTES}`) |
| `0x0A6000..0x0A9FFF` | Stock ZKC pin config & image | **Untouched** |
| `0x0F0000..0x0F4FFF` | M3C persistent storage (5 x 4 KiB) | Slot 0 (`0x0F0000`), Slot 1 (`0x0F1000`), Canvas (`0x0F2000..0x0F3FFF`), Prev (`0x0F4000`) |
| `0x0FC000..0x0FFFFF` | NVDS / BKUP / CONF | **Untouched** |

## Build Summary

- Flash base: `0x{flash_start:08X}`
- App image size: `{app_size}` bytes (`{app_size / 1024:.1f} KiB`)
- App `om_crc16_ccitt(0)`: `0x{app_crc16:04X}`
- SWD pins stay configured. Each boot reserves 330 seconds before timed sleep is allowed. An active debugger, BLE connection, display update or PWM holds the MCU awake.
- Timed sleep keeps the 32 kHz clock. GPIO-only deep sleep is never selected. BLE command 0x57 reports uptime, timed sleep returns, last sleep duration (three little-endian uint32 values at offsets 4/8/12) and flags at byte 16 (bit 0 window elapsed, bit 1 debugger enabled).
- RAM allocation including RAM code, stack and heap: `{ram_used}` bytes (`{ram_used / 1024:.1f} KiB` of `80 KiB`)

## Rebuilding & Verifying

```powershell
python om6626/build.py
python om6626/test_native.py
```
"""
    (OUT_DIR / "README.md").write_text(readme, encoding="utf-8")


def main(test42=False, partial42=False) -> None:
    global OUT_DIR
    if test42:
        OUT_DIR = OM_DIR / "dist" / ("zkc42v-partial" if partial42 else "zkc42v-test")
    if not GCC.exists():
        raise FileNotFoundError(f"arm-none-eabi-gcc not found at {GCC}")
    if not SDK_DIR.exists():
        raise FileNotFoundError(f"OM6626.SDK not found at {SDK_DIR}")

    OUT_DIR.mkdir(parents=True, exist_ok=True)
    autoconf = SDK_DIR / "hal/device/om6626/rom_lib/current/config/autoconf_preset_ble_1peripheral.h"
    linker_ld = SDK_DIR / "hal/device/om6626/rom_lib/current/GCC/linker_flash.ld"
    rom_lib = SDK_DIR / "hal/device/om6626/rom_lib/current/GCC/rom_lib_ble_1peripheral.a"

    with tempfile.TemporaryDirectory(prefix="om6626_build_") as tmp:
        stage = Path(tmp) / "stage"
        obj_dir = Path(tmp) / "obj"
        stage.mkdir(parents=True, exist_ok=True)
        obj_dir.mkdir(parents=True, exist_ok=True)

        if test42:
            m3_clock_c = None
            eink_c = SHARED_DIR / "src" / "eink.c"
            from pattern42 import generate
            generate(stage, OUT_DIR)
        else:
            m3_clock_c, eink_c = stage_shared_m3c(stage)
        # The SDK uses .ram_code.<module> for PM and BLE routines. Include them
        # in the startup copy table along with the base .ram_code section.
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
        if test42:
            common_defs.append("-DZKC42_TEST")
            if partial42:
                common_defs.append("-DZKC42_PARTIAL")
        inc_flags = [
            f"-I{stage}",
            f"-I{FW_DIR}",
            f"-I{SHARED_DIR / 'include'}",
        ] + [f"-I{p}" for p in sdk_includes()]

        base_cflags = [
            "-mcpu=cortex-m4",
            "-mthumb",
            "-mabi=aapcs",
            "-Os",
            "-g3",
            "-Wall",
            "-Wextra",
            "-Wno-unused-parameter",
            "-Wno-sign-compare",
            "-ffunction-sections",
            "-fdata-sections",
            "-fno-common",
        ] + common_defs + inc_flags

        asm_flags = [
            "-mcpu=cortex-m4",
            "-mthumb",
            "-x",
            "assembler-with-cpp",
        ] + common_defs + inc_flags

        strict_srcs = {
            FW_DIR / "panel.c",
            FW_DIR / "radio.c",
            FW_DIR / "clock_main.c",
        }
        app_srcs = [
            FW_DIR / "panel.c",
            FW_DIR / "radio.c",
            FW_DIR / "clock_main.c",
            m3_clock_c,
            eink_c,
        ]
        if test42:
            app_srcs = [FW_DIR / s for s in ("panel.c","radio.c","test42.c")]
            strict_srcs = set(app_srcs)
            app_srcs.append(eink_c)
        all_srcs = app_srcs + sdk_sources()

        # The supplied SDK system.c skips CPFT. Use the vendor's startup hook
        # (CPFT -> SystemConfig -> cleanup), as in the stock ZKC application.
        # The SDK startup already clears BSS before this hook. Avoid clearing
        # the resulting calibration and PM state again in newlib _start.
        startup = SDK_DIR / "hal/device/om6626/GCC/startup.S"
        startup_text = startup.read_text(encoding="utf8")
        if startup_text.count("bl       SystemInitPost") < 1:
            raise RuntimeError("Cannot identify SDK post-init hook")
        staged_startup = stage / "startup.S"
        staged_startup.write_text(startup_text.replace("bl       SystemInitPost", "bl       SystemInitPostLib"), encoding="utf8")
        all_srcs[all_srcs.index(startup)] = staged_startup

        objs: list[str] = []
        for idx, src in enumerate(all_srcs):
            obj = obj_dir / f"{idx:03d}_{src.stem}.o"
            if src.suffix == ".S":
                cmd = [str(GCC)] + asm_flags + ["-c", str(src), "-o", str(obj)]
            else:
                flags = list(base_cflags)
                if src in strict_srcs:
                    flags.append("-Werror")
                elif src in (m3_clock_c, eink_c):
                    flags.extend(["-Wno-misleading-indentation", "-Wno-array-parameter"])
                cmd = [str(GCC)] + flags + ["-c", str(src), "-o", str(obj)]
            run(cmd)
            objs.append(str(obj))

        stem = "zkc42v-test" if test42 else "zkc21v-m3c-app"
        elf = OUT_DIR / (stem + ".elf")
        map_file = OUT_DIR / (stem + ".map")
        bin_file = OUT_DIR / (stem + ".bin")
        hex_file = OUT_DIR / (stem + ".hex")

        link_cmd = (
            [
                str(GCC),
                "-mcpu=cortex-m4",
                "-mthumb",
                "-mabi=aapcs",
                "-Os",
                "-T",
                str(app_linker),
                f"-L{linker_ld.parent}",
                "-Wl,--gc-sections",
                "-Wl,--defsym=__bss_start__=__ram_bss_start__",
                "-Wl,--defsym=__bss_end__=__ram_bss_start__",
                f"-Wl,-Map={map_file}",
                "--specs=nano.specs",
                "--specs=nosys.specs",
                "-Wl,--start-group",
            ]
            + objs
            + [
                str(rom_lib),
                "-lm",
                "-lc",
                "-lgcc",
                "-Wl,--end-group",
                "-o",
                str(elf),
            ]
        )
        run(link_cmd)

        run([str(OBJCOPY), "-O", "binary", str(elf), str(bin_file)])
        run([str(OBJCOPY), "-O", "ihex", str(elf), str(hex_file)])
        size_out = run([str(SIZE_TOOL), str(elf)])
        print(size_out.strip())

        app_bytes = bin_file.read_bytes()
        app_size = len(app_bytes)
        if app_size > MAX_APP_BYTES:
            raise RuntimeError(f"App size {app_size} exceeds safe budget {MAX_APP_BYTES}")

        # Verify OM6626 Reset vectors & chip ID header inside startup vector table
        sp, reset_vec = struct.unpack_from("<II", app_bytes, 0)
        chip_sig = struct.unpack_from("<I", app_bytes, 0x3C)[0] if len(app_bytes) >= 0x40 else 0
        if (not 0x20000000 < sp <= 0x20013EA0 or sp % 8 or
            not reset_vec & 1 or not 0x00404000 <= (reset_vec & ~1) < 0x00404000 + app_size):
            raise RuntimeError("Invalid OM6626 application vectors")
        # Parse text/data/bss from arm-none-eabi-size Berkeley output
        lines = [ln.strip() for ln in size_out.strip().splitlines() if ln.strip()]
        parts = lines[-1].split()
        text_sz, data_sz, bss_sz = int(parts[0]), int(parts[1]), int(parts[2])
        ram_used = data_sz + bss_sz

        app_crc16 = crc16_ccitt_om(app_bytes, 0)
        app_sha256 = hashlib.sha256(app_bytes).hexdigest()

        if test42:
            assert app_size <= 0x3e000
            # Keep verification evidence tied to the actual programmed image.
            proof = OUT_DIR / "verification.json"
            if proof.exists():
                old = json.loads(proof.read_text(encoding="utf-8"))["app_sha256"]
                if old != app_sha256:
                    proof.rename(OUT_DIR / f"verified-{old}.json")
            (OUT_DIR / "manifest.json").write_text(json.dumps(dict(board="ZKC42VM-NA", mode="ble-partial-experimental" if partial42 else "ble-full", bin_bytes=app_size, sha256=app_sha256, crc16=hex(app_crc16),ram=ram_used),indent=2))
            print("ZKC42V", app_size,hex(app_crc16),app_sha256)
            return
        build_web_companion()
        write_readme(app_size, app_crc16, APP_FLASH_BASE, ram_used)

        mbr_entry = {
            "part_id": "APP",
            "flash_addr": f"0x{APP_FLASH_BASE:08X}",
            "length": app_size,
            "crc16_ccitt_om": f"0x{app_crc16:04X}",
            "crc16_int": app_crc16,
            "sha256": app_sha256,
            "initial_sp": f"0x{sp:08X}",
            "reset_handler": f"0x{reset_vec:08X}",
            "reserved_word_0x3c": f"0x{chip_sig:08X}",
        }
        (OUT_DIR / "mbr-app-entry.json").write_text(
            json.dumps(mbr_entry, indent=2) + "\n", encoding="utf-8"
        )

        manifest = {
            "board": "Zkong ZKC21V-N (OM6626B 2.13\" BWR)",
            "layout": "250x122 BIG (CARD_SIZE=1728, flag=0x20)",
            "service_uuid": "f000fff0-0451-4000-b000-000000000000",
            "char_uuid": "f000fff1-0451-4000-b000-000000000000",
            "text_bytes": text_sz,
            "data_bytes": data_sz,
            "bss_bytes": bss_sz,
            "ram_used_bytes": ram_used,
            "bin_bytes": app_size,
            "sha256": app_sha256,
            "crc16_ccitt_om": f"0x{app_crc16:04X}",
        }
        (OUT_DIR / "manifest.json").write_text(
            json.dumps(manifest, indent=2) + "\n", encoding="utf-8"
        )
        print(f"Built {bin_file} ({app_size} bytes, crc16=0x{app_crc16:04x}, sha256={app_sha256[:12]})")


if __name__ == "__main__":
    import argparse
    parser=argparse.ArgumentParser()
    parser.add_argument("--test42",action="store_true")
    parser.add_argument("--partial42",action="store_true")
    args=parser.parse_args()
    main(args.test42 or args.partial42,args.partial42)
