from __future__ import annotations

import json
import os
import re
import shutil
import struct
import subprocess
import sys
import tempfile
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
OM_DIR = ROOT / "om6626"
FW_DIR = OM_DIR / "firmware"
SHARED_DIR = ROOT / "cc2640" / "firmware"
TLSR_DIR = ROOT / "tlsr8359"
DIST_DIR = OM_DIR / "dist" / "zkc21v-m3c-swd"
GATEWAY_REPLAY = ROOT / "eink-mcp-gateway" / "gateway" / "test" / "replay_tlsr8359.py"


def find_host_cc() -> list[str]:
    candidates = [
        shutil.which("gcc"),
        shutil.which("clang"),
        shutil.which("cc"),
        r"C:\msys64\ucrt64\bin\gcc.exe",
        r"C:\msys64\mingw64\bin\gcc.exe",
    ]
    for c in candidates:
        if c and Path(c).exists():
            return [c]
    raise RuntimeError("No host C compiler (gcc/clang) found on PATH")


def crc16_ccitt_om(data: bytes, init: int = 0) -> int:
    crc = init & 0xFFFF
    for b in data:
        crc ^= b << 8
        for _ in range(8):
            crc = (((crc << 1) ^ 0x1021) if (crc & 0x8000) else (crc << 1)) & 0xFFFF
    return crc


def test_build_artifacts() -> None:
    bin_path = DIST_DIR / "zkc21v-m3c-app.bin"
    elf_path = DIST_DIR / "zkc21v-m3c-app.elf"
    map_path = DIST_DIR / "zkc21v-m3c-app.map"
    mbr_path = DIST_DIR / "mbr-app-entry.json"
    man_path = DIST_DIR / "manifest.json"
    for p in (bin_path, elf_path, map_path, mbr_path, man_path):
        assert p.exists(), f"Missing artifact: {p}"

    app = bin_path.read_bytes()
    assert b"ZKC21V-%02X%02X%02X" in app
    editor = (DIST_DIR / "m3-clock.html").read_text(encoding="utf8")
    assert "namePrefix:'ZKC21V-'" in editor and "M3-CLK-" not in editor
    mbr = json.loads(mbr_path.read_text(encoding="utf-8"))
    assert mbr["length"] == len(app)
    assert crc16_ccitt_om(app, 0) == mbr["crc16_int"]

    sp, reset_vec = struct.unpack_from("<II", app, 0)
    assert 0x20000000 <= sp <= 0x20014000, f"Unexpected SP: 0x{sp:08X}"
    assert (reset_vec & 1) == 1, f"Reset vector missing Thumb bit: 0x{reset_vec:08X}"
    assert len(app) <= 0x49000-0x4000
    assert 0x404000 <= (reset_vec & ~1) < 0x404000 + len(app)

    # Cross-verify om_crc16_ccitt against stock om6626b MBR0 APP record @ 0x1180 (expect 0xE686)
    stock = OM_DIR / "om6626b-1mb-16de153a5b2b.bin"
    if stock.exists():
        raw = stock.read_bytes()
        crc_stock, start_4k, _, app_len = struct.unpack_from("<HBB I", raw, 0x1184)
        # Note 0x1184: [crc16:2][start_4k:1][flags:1][reserved:2?][len:4] -> check exact offset 0x1184..0x118E
        crc_stock = struct.unpack_from("<H", raw, 0x1184)[0]
        app_len = struct.unpack_from("<I", raw, 0x118A)[0]
        assert start_4k == 0x04 and app_len == 0x0449E0
        assert raw[0x11fe:0x1200] == b"\x55\xaa" and raw[0x21fe:0x2200] == bytes(2)
        slot = raw[0x4000 : 0x4000 + app_len]
        assert crc16_ccitt_om(slot, 0) == crc_stock
        assert slot == raw[0x55000 : 0x55000 + app_len]

    # Verify linker map stays strictly below ZKC factory flash @ 0x0A6000
    map_txt = map_path.read_text(encoding="utf-8", errors="ignore")
    assert "0x004a6000" not in map_txt.lower() and "0x004f0000" not in map_txt.lower()
    print(f"[PASS] build artifacts: {len(app)} bytes, crc16=0x{mbr['crc16_int']:04X}, sp=0x{sp:08X}")


PANEL_MOCK_HAL_H = r"""
#ifndef PANEL_MOCK_HAL_H
#define PANEL_MOCK_HAL_H

#include <stdint.h>
#include <stddef.h>
#include <string.h>

typedef uint32_t gpio_mask_t;
typedef enum { GPIO_LEVEL_LOW = 0, GPIO_LEVEL_HIGH = 0xFFFFFFFFu } gpio_level_t;
typedef enum { GPIO_DIR_OUTPUT = 0u, GPIO_DIR_INPUT = 1u } gpio_dir_t;

typedef enum {
    PINMUX_GPIO_MODE_CFG = 28,
    PINMUX_SPI1_DO_CFG   = 24,
    PINMUX_SPI1_SCK_CFG  = 26,
} pinmux_t;

#define PINMUX_PAD3_GPIO_MODE_CFG   PINMUX_GPIO_MODE_CFG
#define PINMUX_PAD7_GPIO_MODE_CFG   PINMUX_GPIO_MODE_CFG
#define PINMUX_PAD15_GPIO_MODE_CFG  PINMUX_GPIO_MODE_CFG
#define PINMUX_PAD15_SPI1_SCK_CFG   PINMUX_SPI1_SCK_CFG
#define PINMUX_PAD16_GPIO_MODE_CFG  PINMUX_GPIO_MODE_CFG
#define PINMUX_PAD20_GPIO_MODE_CFG  PINMUX_GPIO_MODE_CFG
#define PINMUX_PAD21_GPIO_MODE_CFG  PINMUX_GPIO_MODE_CFG
#define PINMUX_PAD21_SPI1_DO_CFG    PINMUX_SPI1_DO_CFG
#define PINMUX_PAD22_GPIO_MODE_CFG  PINMUX_GPIO_MODE_CFG

typedef union { uint8_t pin_func; } pin_func_t;
typedef enum { PMU_PIN_MODE_PP = 0, PMU_PIN_MODE_PD = 1 } pmu_pin_mode_t;
typedef enum { PMU_PIN_DRIVER_CURRENT_NORMAL = 0 } pmu_pin_driver_current_t;
typedef struct {
    uint8_t dig_pad;
    pin_func_t func;
    pmu_pin_mode_t mode;
    pmu_pin_driver_current_t drv;
} pin_config_t;

typedef enum { SPI_ROLE_MASTER = 1 } spi_role_t;
typedef enum { SPI_CS_LOW = 0 } spi_cs_t;
typedef enum { SPI_MODE_0 = 0 } spi_mode_t;
typedef enum { SPI_WIRE_4 = 1 } spi_wire_t;
typedef enum { SPI_MSB_FIRST = 1 } spi_first_t;
typedef enum { SPI_CONTROL_CLK_DISABLE = 0 } spi_control_t;
typedef struct {
    uint32_t freq;
    spi_mode_t mode;
    spi_role_t role;
    spi_wire_t wire;
    spi_first_t first_bit;
    spi_cs_t cs_valid;
} spi_config_t;

typedef struct { int dummy; } OM_GPIO_Type;
typedef struct { int dummy; } OM_SPI_Type;
typedef enum { PM_ID_USER0 = 1 } pm_id_t;
typedef int om_error_t;
#define OM_ERROR_OK 0

extern OM_GPIO_Type mock_gpio0;
extern OM_SPI_Type mock_spi1;
#define OM_GPIO0 (&mock_gpio0)
#define OM_SPI1  (&mock_spi1)

void drv_pin_init(const pin_config_t *cfg, uint32_t n);
void drv_gpio_set_dir(OM_GPIO_Type *g, gpio_mask_t mask, gpio_dir_t dir);
void drv_gpio_write(OM_GPIO_Type *g, gpio_mask_t mask, gpio_level_t val);
uint32_t drv_gpio_read(OM_GPIO_Type *g, gpio_mask_t mask);
om_error_t drv_spi_init(OM_SPI_Type *s, spi_config_t *cfg);
om_error_t drv_spi_transfer(OM_SPI_Type *s, const uint8_t *tx, uint16_t txn, uint8_t *rx, uint16_t rxn, uint32_t to);
void *drv_spi_control(OM_SPI_Type *s, spi_control_t ctrl, void *arg);
uint32_t drv_pmu_timer_cnt_get(void);
uint32_t PMU_TIMER_TICK2MS(uint32_t t);
void drv_wdt_keep_alive(void);
void DRV_DELAY_US(uint32_t us);
void pm_sleep_prevent(pm_id_t id);
void pm_sleep_allow(pm_id_t id);

#endif
"""

PANEL_TEST_HARNESS_C = r"""
#include <assert.h>
#include <stdio.h>
#include <string.h>
#include "panel_mock_hal.h"
#include "panel.h"
#include "board.h"

OM_GPIO_Type mock_gpio0;
OM_SPI_Type mock_spi1;

static uint32_t gpio_out;
static uint32_t gpio_dir;
static uint8_t pin_func[26];
static uint32_t mock_ms;
static int sleep_locks;
static int spi_clk_on;
static int wdt_kicks;
static int busy_polls_before_drop;
static int busy_stuck;

typedef struct {
    uint8_t cmd;
    uint16_t len;
    uint8_t data[4096];
} epd_cmd_log_t;

static epd_cmd_log_t logs[64];
static int log_n;

void drv_pin_init(const pin_config_t *cfg, uint32_t n) {
    for (uint32_t i = 0; i < n; i++) {
        pin_func[cfg[i].dig_pad] = cfg[i].func.pin_func;
    }
}
void drv_gpio_set_dir(OM_GPIO_Type *g, gpio_mask_t mask, gpio_dir_t dir) {
    (void)g;
    if (dir == GPIO_DIR_OUTPUT) gpio_dir |= mask;
    else gpio_dir &= ~mask;
}
void drv_gpio_write(OM_GPIO_Type *g, gpio_mask_t mask, gpio_level_t val) {
    (void)g;
    if (val == GPIO_LEVEL_HIGH) gpio_out |= mask;
    else gpio_out &= ~mask;
}
uint32_t drv_gpio_read(OM_GPIO_Type *g, gpio_mask_t mask) {
    (void)g;
    if (mask & (1u << PIN_EPD_BUSY)) {
        if (busy_stuck) return mask;
        if (busy_polls_before_drop > 0) {
            busy_polls_before_drop--;
            return mask;
        }
        return 0;
    }
    return gpio_out & mask;
}
om_error_t drv_spi_init(OM_SPI_Type *s, spi_config_t *cfg) {
    (void)s; (void)cfg;
    assert(cfg->freq == 4000000u);
    assert(cfg->wire == SPI_WIRE_4);
    spi_clk_on = 1;
    return OM_ERROR_OK;
}
void *drv_spi_control(OM_SPI_Type *s, spi_control_t ctrl, void *arg) {
    (void)s; (void)arg;
    if (ctrl == SPI_CONTROL_CLK_DISABLE) spi_clk_on = 0;
    return NULL;
}
om_error_t drv_spi_transfer(OM_SPI_Type *s, const uint8_t *tx, uint16_t txn, uint8_t *rx, uint16_t rxn, uint32_t to) {
    (void)s; (void)rx; (void)rxn; (void)to;
    assert(spi_clk_on);
    assert((gpio_out & (1u << PIN_EPD_CS)) == 0); /* CS low during transfer */
    assert((gpio_out & (1u << PIN_EPD_EN)) != 0); /* Power enabled */
    uint8_t is_data = (gpio_out & (1u << PIN_EPD_DC)) != 0;
    if (!is_data) {
        assert(txn == 1 && log_n < 64);
        logs[log_n].cmd = tx[0];
        logs[log_n].len = 0;
        log_n++;
        if (tx[0] == 0x20) {
            busy_polls_before_drop = 3; /* simulate BUSY=1 for 3 polls then BUSY=0 */
        }
    } else {
        assert(log_n > 0);
        epd_cmd_log_t *cur = &logs[log_n - 1];
        assert(cur->len + txn <= sizeof(cur->data));
        memcpy(cur->data + cur->len, tx, txn);
        cur->len += txn;
    }
    return OM_ERROR_OK;
}
uint32_t drv_pmu_timer_cnt_get(void) { return mock_ms * 32; }
uint32_t PMU_TIMER_TICK2MS(uint32_t t) { return t / 32; }
void drv_wdt_keep_alive(void) { wdt_kicks++; }
void DRV_DELAY_US(uint32_t us) { (void)us; mock_ms += 1; }
void pm_sleep_prevent(pm_id_t id) { (void)id; sleep_locks++; }
void pm_sleep_allow(pm_id_t id) { (void)id; if (sleep_locks > 0) sleep_locks--; }

static uint32_t mock_now_ms(void) { return mock_ms; }
static void mock_pump(void) { mock_ms += 1; }

static const epd_cmd_log_t *find_cmd(uint8_t cmd) {
    for (int i = 0; i < log_n; i++) {
        if (logs[i].cmd == cmd) return &logs[i];
    }
    return NULL;
}

int main(void) {
    uint8_t plane[4000];
    panel_init_pins();
    assert((gpio_out & (1u << PIN_EPD_EN)) == 0);
    assert(pin_func[PIN_EPD_SCLK] == PINMUX_GPIO_MODE_CFG);
    assert(pin_func[PIN_EPD_MOSI] == PINMUX_GPIO_MODE_CFG);

    panel_bind_hooks(mock_now_ms, mock_pump);

    /* 1. Full BWR refresh */
    log_n = 0;
    busy_stuck = 0;
    assert(panel_prepare(NULL, 0) == 0);
    assert(sleep_locks == 1);
    assert(pin_func[PIN_EPD_SCLK] == PINMUX_SPI1_SCK_CFG);
    assert(pin_func[PIN_EPD_MOSI] == PINMUX_SPI1_DO_CFG);
    assert(find_cmd(0x12) != NULL);
    const epd_cmd_log_t *c01 = find_cmd(0x01);
    assert(c01 && c01->len == 3 && c01->data[0] == 0xF9 && c01->data[1] == 0x00);
    const epd_cmd_log_t *c3c = find_cmd(0x3C);
    assert(c3c && c3c->len == 1 && c3c->data[0] == 0x05);
    const epd_cmd_log_t *c18 = find_cmd(0x18);
    assert(c18 && c18->len == 1 && c18->data[0] == 0x80);

    for (unsigned i = 0; i < sizeof(plane); i++) plane[i] = (uint8_t)(i ^ 0xA5);
    for (unsigned off = 0; off < sizeof(plane); off += 16) {
        assert(panel_write(NULL, 0x24, (uint16_t)off, plane + off, 16) == 0);
    }
    for (unsigned off = 0; off < sizeof(plane); off += 16) {
        assert(panel_write(NULL, 0x26, (uint16_t)off, plane + off, 16) == 0);
    }
    const epd_cmd_log_t *bw = find_cmd(0x24);
    const epd_cmd_log_t *red = find_cmd(0x26);
    assert(bw && bw->len == 4000 && red && red->len == 4000);
    for (unsigned x = 0; x < 250; x++) {
        for (unsigned y = 0; y < 122; y++) {
            int bit = !!(plane[x*16+y/8] & (128u >> (y%8)));
            unsigned dst = (249-x)*16+(121-y)/8;
            unsigned mask = 128u >> ((121-y)%8);
            assert(!!(bw->data[dst]&mask) == bit);
            assert(!!(red->data[dst]&mask) == bit);
        }
        assert((bw->data[x*16+15] & 63) == 63);
        assert((red->data[x*16+15] & 63) == 0);
    }

    assert(panel_refresh(NULL, 0) == 0);
    const epd_cmd_log_t *c22 = find_cmd(0x22);
    assert(c22 && c22 < bw && c22->len == 1 && c22->data[0] == 0xB1);
    assert(logs[log_n-2].cmd == 0x22 && logs[log_n-2].data[0] == 0xC7);
    panel_off(NULL);
    assert(sleep_locks == 0);
    assert(spi_clk_on == 0);
    assert((gpio_out & (1u << PIN_EPD_EN)) == 0);
    assert(pin_func[PIN_EPD_SCLK] == PINMUX_GPIO_MODE_CFG);

    /* 2. Partial differential refresh + 153-byte LUT */
    log_n = 0;
    assert(panel_prepare(NULL, 1) == 0);
    const epd_cmd_log_t *lut = find_cmd(0x32);
    assert(lut && lut->len == 153);
    assert(lut->data[12] == 0x80 && lut->data[24] == 0x40 && lut->data[60] == 16);
    assert(lut->data[144] == 0x22 && lut->data[149] == 0x22);
    assert(find_cmd(0x22) < lut && find_cmd(0x22)->data[0] == 0xB1);
    assert(panel_refresh(NULL, 1) != 0);
    for (unsigned off = 0; off < 4000; off += 16)
        assert(!panel_write(NULL, 0x24, off, plane+off, 16));
    for (unsigned off = 0; off < 4000; off += 16)
        assert(!panel_write(NULL, 0x26, off, plane+off, 16));
    assert(!memcmp(find_cmd(0x24)->data, find_cmd(0x26)->data, 4000));
    assert(panel_refresh(NULL, 1) == 0);
    c22 = &logs[log_n-2];
    assert(c22 && c22->len == 1 && c22->data[0] == 0xC7);
    panel_off(NULL);
    assert(sleep_locks == 0);

    for (int id=1; id<=2; ++id) {
        panel_set_profile(id);
        log_n=0;
        assert(!panel_prepare(NULL,1));
        lut=find_cmd(0x32);
        assert(lut && lut->len==153 && lut->data[12]==0x66 && lut->data[24]==0x99);
        assert(lut->data[74]==(id==1?40:50));
        panel_off(NULL);
    }
    /* 3. BUSY timeout releases lock and powers down panel */
    log_n = 0;
    busy_stuck = 1;
    assert(panel_prepare(NULL, 0) != 0);
    assert(sleep_locks == 0);
    assert((gpio_out & (1u << PIN_EPD_EN)) == 0);
    assert(wdt_kicks > 0);

    puts("ZKC21V panel driver mock tests passed");
    return 0;
}
"""


def test_panel_mock(cc: list[str]) -> None:
    with tempfile.TemporaryDirectory(prefix="om6626_panel_test_", ignore_cleanup_errors=True) as tmp:
        d = Path(tmp)
        (d / "panel_mock_hal.h").write_text(PANEL_MOCK_HAL_H, encoding="utf-8")
        (d / "harness.c").write_text(PANEL_TEST_HARNESS_C, encoding="utf-8")
        exe = d / "panel_test.exe"
        cmd = cc + [
            "-std=c11",
            "-O2",
            "-Wall",
            "-Wextra",
            "-Werror",
            "-DPANEL_HOST_MOCK=1",
            f"-I{d}",
            f"-I{FW_DIR}",
            str(FW_DIR / "panel.c"),
            str(d / "harness.c"),
            "-o",
            str(exe),
        ]
        subprocess.check_call(cmd)
        out = subprocess.check_output([str(exe)], text=True)
        print("[PASS]", out.strip())


OM6626_E2E_HARNESS_C = r"""
#include <assert.h>
#include <stdio.h>
#include <string.h>
#include "panel_mock_hal.h"
#include "panel.h"
#include "board.h"
#include "m3_clock.h"

OM_GPIO_Type mock_gpio0;
OM_SPI_Type mock_spi1;

static uint32_t gpio_out;
static uint32_t gpio_dir;
static uint8_t pin_func[26];
static uint32_t mock_ms;
static int sleep_locks;
static int spi_clk_on;
static int busy_polls;

static uint8_t flash_sectors[5][FLASH_SECTOR_BYTES]; /* 0,1=cards, 2,3=image, 4=previous */
static uint8_t ram_bw[PANEL_PLANE_BYTES];
static uint8_t ram_red[PANEL_PLANE_BYTES];
static uint8_t active_ram;
static uint16_t ram_off;
static int full_paints;
static int partial_paints;
static uint8_t prior_new[4000],last_new[4000],prior_old[4000],last_old[4000];
static uint8_t last_cmd;
static uint8_t saw_lut;

void drv_pin_init(const pin_config_t *cfg, uint32_t n) {
    for (uint32_t i = 0; i < n; i++) pin_func[cfg[i].dig_pad] = cfg[i].func.pin_func;
}
void drv_gpio_set_dir(OM_GPIO_Type *g, gpio_mask_t mask, gpio_dir_t dir) {
    (void)g;
    if (dir == GPIO_DIR_OUTPUT) gpio_dir |= mask; else gpio_dir &= ~mask;
}
void drv_gpio_write(OM_GPIO_Type *g, gpio_mask_t mask, gpio_level_t val) {
    (void)g;
    if (val == GPIO_LEVEL_HIGH) gpio_out |= mask; else gpio_out &= ~mask;
}
uint32_t drv_gpio_read(OM_GPIO_Type *g, gpio_mask_t mask) {
    (void)g;
    if (mask & (1u << PIN_EPD_BUSY)) {
        if (busy_polls > 0) { busy_polls--; return mask; }
        return 0;
    }
    return gpio_out & mask;
}
om_error_t drv_spi_init(OM_SPI_Type *s, spi_config_t *cfg) { (void)s; (void)cfg; spi_clk_on = 1; return OM_ERROR_OK; }
void *drv_spi_control(OM_SPI_Type *s, spi_control_t ctrl, void *arg) { (void)s; (void)arg; if (ctrl == SPI_CONTROL_CLK_DISABLE) spi_clk_on = 0; return NULL; }
om_error_t drv_spi_transfer(OM_SPI_Type *s, const uint8_t *tx, uint16_t txn, uint8_t *rx, uint16_t rxn, uint32_t to) {
    (void)s; (void)rx; (void)rxn; (void)to;
    assert(spi_clk_on);
    uint8_t is_data = (gpio_out & (1u << PIN_EPD_DC)) != 0;
    if (!is_data) {
        last_cmd = tx[0];
        if (tx[0] == 0x24 || tx[0] == 0x26) { active_ram = tx[0]; ram_off = 0; }
        else if (tx[0] == 0x20) busy_polls = 2;
    } else {
        if (last_cmd == 0x32 && txn == 153) saw_lut = 1;
        else if (last_cmd == 0x22 && txn == 1) {
            if (tx[0] == 0xB1) saw_lut = 0;
            if (tx[0] == 0xC7) {
                if (saw_lut) {
                    partial_paints++;
                    memcpy(prior_new,last_new,4000); memcpy(last_new,ram_bw,4000);
                    memcpy(prior_old,last_old,4000); memcpy(last_old,ram_red,4000);
                }
                else full_paints++;
            }
        } else if (active_ram == 0x24 && (last_cmd == 0x24)) {
            assert(ram_off + txn <= PANEL_PLANE_BYTES);
            memcpy(ram_bw + ram_off, tx, txn);
            ram_off += txn;
        } else if (active_ram == 0x26 && (last_cmd == 0x26)) {
            assert(ram_off + txn <= PANEL_PLANE_BYTES);
            memcpy(ram_red + ram_off, tx, txn);
            ram_off += txn;
        }
    }
    return OM_ERROR_OK;
}
uint32_t drv_pmu_timer_cnt_get(void) { return mock_ms * 32; }
uint32_t PMU_TIMER_TICK2MS(uint32_t t) { return t / 32; }
void drv_wdt_keep_alive(void) {}
void DRV_DELAY_US(uint32_t us) { (void)us; mock_ms += 1; }
void pm_sleep_prevent(pm_id_t id) { (void)id; sleep_locks++; }
void pm_sleep_allow(pm_id_t id) { (void)id; if (sleep_locks > 0) sleep_locks--; }

const uint8_t *card_sector(unsigned slot) {
    assert(slot < 2);
    return flash_sectors[slot];
}
int card_store(unsigned slot, unsigned offset, uint8_t *data, unsigned length) {
    assert(slot < 2);
    if (!data) { memset(flash_sectors[slot], 0xFF, FLASH_SECTOR_BYTES); return 0; }
    assert(offset + length <= FLASH_SECTOR_BYTES);
    memcpy(flash_sectors[slot] + offset, data, length);
    return 0;
}
int previous_write(unsigned offset, uint8_t *data) {
    if (!data) { memset(flash_sectors[4], 0xFF, FLASH_SECTOR_BYTES); return 0; }
    assert(offset + 16 <= FLASH_SECTOR_BYTES);
    memcpy(flash_sectors[4] + offset, data, 16);
    return 0;
}
void previous_read(unsigned offset, uint8_t *data, unsigned n) {
    assert(offset + n <= FLASH_SECTOR_BYTES);
    memcpy(data, flash_sectors[4] + offset, n);
}
int image_write(unsigned offset, uint8_t *data) {
    if (!data) {
        unsigned page = offset >> 12;
        assert(page < 2);
        memset(flash_sectors[2 + page], 0xFF, FLASH_SECTOR_BYTES);
        return 0;
    }
    unsigned page = offset >> 12;
    assert(page < 2);
    memcpy(flash_sectors[2 + page] + (offset & 0xFFFu), data, 16);
    return 0;
}
void image_read(unsigned offset, uint8_t *data, unsigned n) {
    for (unsigned i = 0; i < n; i++) {
        unsigned pos = offset + i;
        assert((pos >> 12) < 2);
        data[i] = flash_sectors[2 + (pos >> 12)][pos & 0xFFFu];
    }
}

static int mock_temp(void) { return 24; }
static unsigned int mock_vbat(void) { return 2980u; }
static uint32_t mock_now_ms(void) { return mock_ms; }
static void mock_pump(void) { mock_ms += 1; }

int main(void) {
    m3_clock c;
    uint8_t q[20], r[20];
    const ek_io io = { NULL, panel_prepare, panel_write, panel_refresh, panel_off };

    memset(flash_sectors, 0xFF, sizeof(flash_sectors));
    panel_init_pins();
    panel_bind_hooks(mock_now_ms, mock_pump);

    clock_init(&c);
    c.temperature = mock_temp;
    c.voltage_mv = mock_vbat;
    assert(clock_paint(&c, &io) == 0);

    /* 1. 0x40 Status & 250x122 BIG capability bit (0x20) + M3C marker */
    memset(q, 0, sizeof(q)); q[0] = 0x40;
    assert(clock_command(&c, q, 1, r, mock_ms) == 20 && r[1] == 0);
    assert((r[3] & 0x20u) == 0x20u && memcmp(r + 17, "M3C", 3) == 0);

    /* 2. 0x4C Sensors (24 C, 2980 mV) */
    memset(q, 0, sizeof(q)); q[0] = 0x4C;
    assert(clock_command(&c, q, 1, r, mock_ms) == 20 && r[1] == 0);
    uint16_t mv = (uint16_t)r[4] | ((uint16_t)r[5] << 8);
    assert(mv == 2980u && (int8_t)r[6] == 24);

    /* 3. Upload 108 chunks (1728B card) & commit 0x44 -> full BWR refresh */
    uint8_t card[CARD_SIZE];
    memset(card, 0, sizeof(card));
    uint32_t crc = ~ek_crc32(~0u, card, CARD_SIZE);
    memset(q, 0, sizeof(q));
    q[0] = 0x42;
    q[1] = (uint8_t)crc; q[2] = (uint8_t)(crc >> 8);
    q[3] = (uint8_t)(crc >> 16); q[4] = (uint8_t)(crc >> 24);
    assert(clock_command(&c, q, 5, r, mock_ms) == 20 && r[1] == 0);
    for (unsigned idx = 0; idx < CARD_SIZE / 16u; idx++) {
        memset(q, 0, sizeof(q));
        q[0] = 0x43;
        q[1] = (uint8_t)idx;
        memcpy(q + 2, card + idx * 16u, 16);
        assert(clock_command(&c, q, 18, r, mock_ms) == 20 && r[1] == 0);
    }
    uint32_t t0 = 850638900u;
    memset(q, 0, sizeof(q));
    q[0] = 0x44;
    q[1] = (uint8_t)t0; q[2] = (uint8_t)(t0 >> 8);
    q[3] = (uint8_t)(t0 >> 16); q[4] = (uint8_t)(t0 >> 24);
    int full_before = full_paints;
    assert(clock_command(&c, q, 5, r, mock_ms) == 20 && r[1] == 0);
    assert(clock_paint(&c, &io) == 0 && full_paints == full_before + 1);
    memset(q, 0, sizeof(q)); q[0] = 0x4C;
    assert(clock_command(&c, q, 1, r, mock_ms) == 20 && r[1] == 0);

    /* 4. 0x4D Style/Extended capabilities (canvas digest bit 3 of byte 3 set) */
    memset(q, 0, sizeof(q)); q[0] = 0x4D; q[1] = 0;
    assert(clock_command(&c, q, 2, r, mock_ms) == 20 && r[1] == 0 && (r[3] & 0x08u));

    uint8_t original_red[4000];
    memcpy(original_red,ram_red,4000);
    uint8_t previous_bw[4000];
    memcpy(previous_bw,ram_bw,sizeof previous_bw);
    /* 5. Advance 60s -> autonomous partial diff LUT */
    saw_lut = 0;
    int part_before = partial_paints;
    mock_ms += 60000u;
    clock_advance(&c, mock_ms);
    assert(clock_paint(&c, &io) == 0);
    assert(partial_paints == part_before + 1 && saw_lut == 1);
    assert(!memcmp(previous_bw,ram_red,sizeof previous_bw));
    assert(memcmp(previous_bw,ram_bw,sizeof previous_bw));
    assert(sleep_locks == 0);
    memset(q, 0, sizeof(q)); q[0] = 0x4C;
    assert(clock_command(&c, q, 1, r, mock_ms) == 20 && r[1] == 0);
    printf("0x4C flags: r[2]=0x%02X r[3]=0x%02X r[7]=0x%02X mv=%u temp=%d\n",
           r[2], r[3], r[7], (unsigned)(r[4] | (r[5] << 8)), (int)(int8_t)r[6]);
    fflush(stdout);

    /* 19th physical partial is followed by a two-pass cleanup. */
    c.policy[1]|=32;
    c.partial_count=19;
    panel_set_profile(4);
    memcpy(previous_bw,ram_bw,4000);
    mock_ms+=60000u;
    clock_advance(&c,mock_ms);
    part_before=partial_paints;
    assert(!clock_paint(&c,&io) && partial_paints==part_before+2);
    assert(c.partial_count==21 && !sleep_locks);
    assert(!memcmp(prior_old,previous_bw,4000));
    assert(!memcmp(prior_new,last_old,4000));
    assert(memcmp(prior_new,previous_bw,4000) && memcmp(prior_new,last_new,4000));
    for(unsigned i=0;i<4000;i++){
        unsigned changed=prior_new[i]^prior_old[i];
        assert(!(changed & original_red[i]));
        if(i%16==15)assert(!(changed&63));
    }
    c.partial_count=19;
    c.policy[5]=20;
    part_before=partial_paints;
    mock_ms+=60000u;
    clock_advance(&c,mock_ms);
    assert(!clock_paint(&c,&io) && partial_paints==part_before+1);
    assert(c.partial_count==20);
    c.policy[5]=59;
    c.policy[1]&=7;
    /* Full-only must choose the color RAM before issuing any panel command. */
    c.policy[1]|=24;
    mock_ms+=60000u;
    clock_advance(&c,mock_ms);
    full_before=full_paints;
    assert(!clock_paint(&c,&io) && full_paints==full_before+1);
    assert(!saw_lut && !c.partial_count && c.last_mode==1);
    c.policy[1]&=7;

    /* 6. Policy read (0x53), write (0x54), & reboot persistence */
    memset(q, 0, sizeof(q)); q[0] = 0x53;
    assert(clock_command(&c, q, 1, r, mock_ms) == 20 && r[1] == 0);
    uint8_t pol[12];
    memcpy(pol, r + 4, 12);
    assert((r[3]&0xf8)==0x88);
    pol[1]|=32;
    pol[7]=22; pol[8]=6; /* quiet hours 22:00..06:00 */
    uint32_t pcrc = ~ek_crc32(~0u, pol, 12);
    memset(q, 0, sizeof(q));
    q[0] = 0x54;
    memcpy(q + 1, pol, 12);
    q[13] = (uint8_t)pcrc; q[14] = (uint8_t)(pcrc >> 8);
    q[15] = (uint8_t)(pcrc >> 16); q[16] = (uint8_t)(pcrc >> 24);
    assert(clock_command(&c, q, 17, r, mock_ms) == 20 && r[1] == 0);

    /* Reboot simulation */
    clock_init(&c);
    c.temperature = mock_temp;
    c.voltage_mv = mock_vbat;
    assert(c.generation == 2 && c.policy_revision == 1);
    memset(q, 0, sizeof(q)); q[0] = 0x53;
    assert(clock_command(&c, q, 1, r, mock_ms) == 20 && r[1] == 0);
    assert(memcmp(r + 4, pol, 12) == 0);
    memset(q, 0, sizeof(q)); q[0] = 0x55; /* telemetry */
    assert(clock_command(&c, q, 1, r, mock_ms) == 20 && r[1] == 0);

    puts("OM6626 ZKC21V-N M3C + panel + flash e2e passed");
    return 0;
}
"""


def test_m3c_unit(cc: list[str]) -> None:
    with tempfile.TemporaryDirectory(prefix="om6626_m3c_test_", ignore_cleanup_errors=True) as tmp:
        d = Path(tmp)
        (d / "m3_clock.h").write_text(
            (SHARED_DIR / "include" / "m3_clock.h")
            .read_text(encoding="utf-8")
            .replace("#define CARD_SIZE 1264u", "#define CARD_SIZE 1728u"),
            encoding="utf-8",
        )
        (d / "m3_clock.c").write_text(
            "#define OM26_PROFILES 1\n" + (SHARED_DIR / "src" / "m3_clock.c")
            .read_text(encoding="utf-8")
            .replace("0x3143334d", "0x3243334d"),
            encoding="utf-8",
        )
        (d / "clock_assets.h").write_text(
            (TLSR_DIR / "native_assets.h").read_text(encoding="utf-8"), encoding="utf-8"
        )
        (d / "panel_mock_hal.h").write_text(PANEL_MOCK_HAL_H, encoding="utf-8")
        (d / "harness.c").write_text(OM6626_E2E_HARNESS_C, encoding="utf-8")
        exe = d / "om6626_e2e.exe"
        cmd = cc + [
            "-std=c11",
            "-O2",
            "-DPANEL_HOST_MOCK=1",
            f"-I{d}",
            f"-I{FW_DIR}",
            f"-I{SHARED_DIR / 'include'}",
            str(d / "harness.c"),
            str(FW_DIR / "panel.c"),
            str(d / "m3_clock.c"),
            str(SHARED_DIR / "src" / "eink.c"),
            "-o",
            str(exe),
        ]
        subprocess.check_call(cmd)
        out = subprocess.check_output([str(exe)], cwd=d, text=True)
        for line in out.strip().splitlines():
            print("[PASS]", line)


def test_gateway_replay() -> None:
    if not GATEWAY_REPLAY.exists():
        print(f"[SKIP] Gateway replay script not found at {GATEWAY_REPLAY}")
        return
    out = subprocess.check_output([sys.executable, str(GATEWAY_REPLAY)], text=True)
    for line in out.strip().splitlines():
        print("[PASS]", line)


def test_power_window(cc: list[str]) -> None:
    source = (FW_DIR / "clock_main.c").read_text(encoding="utf8")
    window = re.search(r"^#define SWD_WINDOW_MS .*", source, re.M).group()
    begin = source.index("const uint32_t before = now_ms();", source.index("int main(void)"))
    body = source[begin:source.index("OM_CRITICAL_END();", begin)]
    harness = r'''
#include <assert.h>
#include <stdint.h>
typedef enum { PM_STATUS_ACTIVE, PM_STATUS_IDLE, PM_STATUS_SLEEP, PM_STATUS_DEEP_SLEEP } pm_status_t;
static unsigned tick, window_done, om_boot_stage=8, debug, connected, rgb_active,
                repaint_due, refresh_request, events, sleep_returns, last_sleep_ms;
static pm_status_t allowed=PM_STATUS_DEEP_SLEEP;
static int mode_seen;
#define now_ms() tick
#define debugger_attached() debug
#define radio_connected() connected
#define evt_get_all() events
#define pm_sleep_check() allowed
static void pm_sleep(pm_status_t mode) {mode_seen=mode; tick+=50;}
WINDOW
static int step(void) {
    mode_seen=-1;
    BODY
    return mode_seen;
}
int main(void) {
    assert(SWD_WINDOW_MS>=300000u);
    tick=SWD_WINDOW_MS-1;
    assert(step()==PM_STATUS_IDLE && !window_done);
    debug=1;
    assert(step()==PM_STATUS_IDLE && window_done);
    debug=0; connected=1; assert(step()==PM_STATUS_IDLE);
    connected=0; rgb_active=1; assert(step()==PM_STATUS_IDLE);
    rgb_active=0; refresh_request=1; assert(step()==PM_STATUS_IDLE);
    refresh_request=0; repaint_due=1; assert(step()==-1);
    repaint_due=0; events=1; assert(step()==-1);
    events=0; om_boot_stage=7; assert(step()==PM_STATUS_IDLE);
    om_boot_stage=8; allowed=PM_STATUS_ACTIVE; assert(step()==PM_STATUS_ACTIVE);
    allowed=PM_STATUS_IDLE; assert(step()==PM_STATUS_IDLE && sleep_returns==0);
    allowed=PM_STATUS_DEEP_SLEEP; assert(step()==PM_STATUS_SLEEP);
    assert(sleep_returns==1 && last_sleep_ms==50);
    tick=0; assert(step()==PM_STATUS_SLEEP);
    debug=1; assert(step()==PM_STATUS_IDLE);
    window_done=0; debug=0; assert(step()==PM_STATUS_IDLE);
}
'''.replace("\nWINDOW\n", "\n"+window+"\n").replace("BODY", body)
    with tempfile.TemporaryDirectory() as tmp:
        path = Path(tmp) / "power.c"
        path.write_text(harness, encoding="utf8")
        exe = path.with_suffix(".exe")
        subprocess.run(cc + ["-std=c11", str(path), "-o", str(exe)], check=True)
        subprocess.run([str(exe)], check=True)
    print("[PASS] SWD window, debugger, BLE, PWM, SDK vetoes, wrap and reset")


def main() -> None:
    cc = find_host_cc()
    test_build_artifacts()
    test_power_window(cc)
    test_panel_mock(cc)
    test_m3c_unit(cc)
    test_gateway_replay()
    print("All OM6626 ZKC21V-N tests passed.")


if __name__ == "__main__":
    main()
