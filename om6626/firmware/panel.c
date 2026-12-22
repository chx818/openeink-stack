#include "panel.h"
#include "board.h"

#ifndef PANEL_HOST_MOCK
#include "om.h"
#include "om_driver.h"
#include "pm.h"
#include "evt.h"
#else
#include "panel_mock_hal.h"
#endif

#include <string.h>

/*
 * ZKC21V-N 2.13" BWR EPD panel driver (OM6626B + SSD1680-compatible controller).
 *
 * Pin polarity & sequence verified against om6626b-1mb-16de153a5b2b.bin:
 *   - EN (GPIO7):   1 = power on, 0 = power off
 *   - BUSY (GPIO3): 1 = controller busy, 0 = idle
 *   - DC (GPIO20):  0 = command, 1 = data
 *   - CS (GPIO22):  0 = selected, 1 = deselected
 *   - RST (GPIO16): 0 = reset asserted, 1 = normal operation
 *   - SCLK (GPIO15): SPI1_SCK
 *   - MOSI (GPIO21): SPI1_DO
 */

#define PIN_MASK(p)             (1u << (p))

#define BUSY_WAIT_START_MS      1000u
#define BUSY_WAIT_DONE_MS       60000u
#define BUSY_WAIT_PARTIAL_MS    10000u

#ifndef ZKC42_TEST
/* 0x26 is old BW on differential updates. Group 0 drives only changed
 * pixels. LUT1 (old black -> white) and LUT2 (old white -> black) are
 * opposite polarities. Keep the panel's temperature-selected voltages. */
static const uint8_t partial_lut[153] = {
    [12] = 0x80,
    [24] = 0x40,
    [60] = 16,  /* TP[0A], frames */
    [144] = 0x22, [145] = 0x22, [146] = 0x22,
    [147] = 0x22, [148] = 0x22, [149] = 0x22,
};

/* Experimental ZKC21V-N traces from lut_lab/dist/cand{1,2}.hex.
 * Never override OTP voltages. Full-only is resolved before RAM selection. */
static const uint8_t candidate1[153] = {
    [12] = 0x66, [13] = 0x66, [14] = 0x80,
    [24] = 0x99, [25] = 0x99, [26] = 0x40,
    [60] = 0x02, [61] = 0x02, [63] = 0x02, [64] = 0x02, [66] = 0x02, [67] = 0x06, [68] = 0x06, [69] = 0x01,
    [74] = 0x28,
    [144] = 0x22, [145] = 0x22, [146] = 0x22, [147] = 0x22, [148] = 0x22, [149] = 0x22,
};
static const uint8_t candidate2[153] = {
    [12] = 0x66, [13] = 0x66, [14] = 0x80,
    [24] = 0x99, [25] = 0x99, [26] = 0x40,
    [60] = 0x02, [61] = 0x02, [63] = 0x02, [64] = 0x02, [66] = 0x02, [67] = 0x04, [68] = 0x04, [70] = 0x04, [71] = 0x04,
    [73] = 0x01, [74] = 0x32,
    [144] = 0x22, [145] = 0x22, [146] = 0x22, [147] = 0x22, [148] = 0x22, [149] = 0x22,
};

static const uint8_t *waveform = partial_lut;
void panel_set_profile(uint8_t profile)
{
    waveform = (profile == 1 || profile == 4) ? candidate1 : profile == 2 ? candidate2 : partial_lut;
}

#endif
static uint8_t panel_powered;
static uint8_t spi_active;
static uint8_t panel_status;
static uint16_t refresh_duration;

uint8_t panel_last_status(void) { return panel_status; }
uint16_t panel_busy_ms(void) { return refresh_duration; }
#ifndef ZKC42_TEST
static uint8_t active_ram;
static uint16_t cursor_off;
static uint8_t rotated_plane[PANEL_PLANE_BYTES];
static uint8_t partial_mode;
#endif
static volatile uint8_t busy_waiting;

static uint32_t (*ms_now_fn)(void);
static void (*idle_pump_fn)(void);

void panel_bind_hooks(uint32_t (*now_ms)(void), void (*idle_pump)(void))
{
    ms_now_fn = now_ms;
    idle_pump_fn = idle_pump;
}

uint8_t panel_is_busy_waiting(void)
{
    return busy_waiting;
}

static uint32_t now_ms(void)
{
    if (ms_now_fn) {
        return ms_now_fn();
    }
    return PMU_TIMER_TICK2MS(drv_pmu_timer_cnt_get());
}

static void panel_delay_ms(uint32_t ms)
{
    uint32_t start = now_ms();
    if (ms == 0u) {
        return;
    }
    while ((uint32_t)(now_ms() - start) < ms) {
        drv_wdt_keep_alive();
        if (idle_pump_fn && !busy_waiting) {
            idle_pump_fn();
        } else {
            DRV_DELAY_US(500u);
        }
    }
}

static void spi_bus_acquire(void)
{
    if (spi_active) {
        return;
    }
    static const pin_config_t spi_pins[] = {
        { PIN_EPD_SCLK, { PINMUX_PAD15_SPI1_SCK_CFG }, PMU_PIN_MODE_PP, PMU_PIN_DRIVER_CURRENT_NORMAL },
        { PIN_EPD_MOSI, { PINMUX_PAD21_SPI1_DO_CFG },  PMU_PIN_MODE_PP, PMU_PIN_DRIVER_CURRENT_NORMAL },
        { PIN_EPD_CS,   { PINMUX_PAD22_GPIO_MODE_CFG }, PMU_PIN_MODE_PP, PMU_PIN_DRIVER_CURRENT_NORMAL },
        { PIN_EPD_DC,   { PINMUX_PAD20_GPIO_MODE_CFG }, PMU_PIN_MODE_PP, PMU_PIN_DRIVER_CURRENT_NORMAL },
        { PIN_EPD_RST,  { PINMUX_PAD16_GPIO_MODE_CFG }, PMU_PIN_MODE_PP, PMU_PIN_DRIVER_CURRENT_NORMAL },
        { PIN_EPD_BUSY, { PINMUX_PAD3_GPIO_MODE_CFG },  PMU_PIN_MODE_PD, PMU_PIN_DRIVER_CURRENT_NORMAL },
    };
    drv_pin_init(spi_pins, sizeof(spi_pins) / sizeof(spi_pins[0]));

    drv_gpio_set_dir(OM_GPIO0,
        PIN_MASK(PIN_EPD_CS) | PIN_MASK(PIN_EPD_DC) | PIN_MASK(PIN_EPD_RST) | PIN_MASK(PIN_EPD_EN),
        GPIO_DIR_OUTPUT);
    drv_gpio_set_dir(OM_GPIO0, PIN_MASK(PIN_EPD_BUSY), GPIO_DIR_INPUT);
    drv_gpio_write(OM_GPIO0, PIN_MASK(PIN_EPD_CS) | PIN_MASK(PIN_EPD_RST), GPIO_LEVEL_HIGH);
    drv_gpio_write(OM_GPIO0, PIN_MASK(PIN_EPD_DC), GPIO_LEVEL_LOW);

    spi_config_t cfg = {
        .freq      = 4000000u,
        .mode      = SPI_MODE_0,
        .role      = SPI_ROLE_MASTER,
        .wire      = SPI_WIRE_4,
        .first_bit = SPI_MSB_FIRST,
        .cs_valid  = SPI_CS_LOW,
    };
    if (drv_spi_init(OM_SPI1, &cfg) != OM_ERROR_OK) {
        panel_status = 1;
        return;
    }
    spi_active = 1u;
}

static void spi_bus_release_low(void)
{
    static const pin_config_t idle_pins[] = {
        { PIN_EPD_SCLK, { PINMUX_PAD15_GPIO_MODE_CFG }, PMU_PIN_MODE_PP, PMU_PIN_DRIVER_CURRENT_NORMAL },
        { PIN_EPD_MOSI, { PINMUX_PAD21_GPIO_MODE_CFG }, PMU_PIN_MODE_PP, PMU_PIN_DRIVER_CURRENT_NORMAL },
        { PIN_EPD_CS,   { PINMUX_PAD22_GPIO_MODE_CFG }, PMU_PIN_MODE_PP, PMU_PIN_DRIVER_CURRENT_NORMAL },
        { PIN_EPD_DC,   { PINMUX_PAD20_GPIO_MODE_CFG }, PMU_PIN_MODE_PP, PMU_PIN_DRIVER_CURRENT_NORMAL },
        { PIN_EPD_RST,  { PINMUX_PAD16_GPIO_MODE_CFG }, PMU_PIN_MODE_PP, PMU_PIN_DRIVER_CURRENT_NORMAL },
        { PIN_EPD_BUSY, { PINMUX_PAD3_GPIO_MODE_CFG },  PMU_PIN_MODE_PD, PMU_PIN_DRIVER_CURRENT_NORMAL },
    };
    if (spi_active) {
        drv_spi_control(OM_SPI1, SPI_CONTROL_CLK_DISABLE, NULL);
        spi_active = 0u;
    }
    drv_pin_init(idle_pins, sizeof(idle_pins) / sizeof(idle_pins[0]));
    drv_gpio_set_dir(OM_GPIO0,
        PIN_MASK(PIN_EPD_CS) | PIN_MASK(PIN_EPD_DC) | PIN_MASK(PIN_EPD_RST) |
        PIN_MASK(PIN_EPD_SCLK) | PIN_MASK(PIN_EPD_MOSI) | PIN_MASK(PIN_EPD_EN),
        GPIO_DIR_OUTPUT);
    drv_gpio_set_dir(OM_GPIO0, PIN_MASK(PIN_EPD_BUSY), GPIO_DIR_INPUT);
    drv_gpio_write(OM_GPIO0,
        PIN_MASK(PIN_EPD_CS) | PIN_MASK(PIN_EPD_DC) | PIN_MASK(PIN_EPD_RST) |
        PIN_MASK(PIN_EPD_SCLK) | PIN_MASK(PIN_EPD_MOSI) | PIN_MASK(PIN_EPD_EN),
        GPIO_LEVEL_LOW);
}

static void epd_tx(uint8_t is_data, const uint8_t *buf, uint16_t len)
{
    if (!len || panel_status) {
        return;
    }
    drv_gpio_write(OM_GPIO0, PIN_MASK(PIN_EPD_DC), is_data ? GPIO_LEVEL_HIGH : GPIO_LEVEL_LOW);
    drv_gpio_write(OM_GPIO0, PIN_MASK(PIN_EPD_CS), GPIO_LEVEL_LOW);
    if (drv_spi_transfer(OM_SPI1, buf, len, NULL, 0u, 500u) != OM_ERROR_OK) {
        panel_status = 2;
    }
    drv_gpio_write(OM_GPIO0, PIN_MASK(PIN_EPD_CS), GPIO_LEVEL_HIGH);
}

static void epd_cmd(uint8_t cmd)
{
    epd_tx(0u, &cmd, 1u);
}

static void epd_cmd_data(uint8_t cmd, const uint8_t *data, uint16_t len)
{
    epd_tx(0u, &cmd, 1u);
    if (len && data) {
        epd_tx(1u, data, len);
    }
}

static uint8_t epd_busy_high(void)
{
    return drv_gpio_read(OM_GPIO0, PIN_MASK(PIN_EPD_BUSY)) != 0u;
}

static int wait_busy_level(uint8_t target_high, uint32_t timeout_ms)
{
    uint32_t start = now_ms();
    busy_waiting = 1u;
    while (epd_busy_high() != target_high) {
        drv_wdt_keep_alive();
        if (idle_pump_fn) {
            idle_pump_fn();
        }
        if ((uint32_t)(now_ms() - start) >= timeout_ms) {
            busy_waiting = 0u;
            if (!panel_status) panel_status = target_high ? 3 : 4;
            return -1;
        }
    }
    busy_waiting = 0u;
    return 0;
}

static int wait_busy_cycle(uint32_t done_timeout_ms)
{
    if (wait_busy_level(1u, BUSY_WAIT_START_MS) != 0) {
        return -1;
    }
    return wait_busy_level(0u, done_timeout_ms);
}

#ifdef ZKC42_TEST
#include "panel42.inc"
#else
static void epd_set_window_cursor(uint16_t off)
{
    uint8_t x = (uint8_t)(off & 0x0Fu);
    uint8_t y = (uint8_t)(249u - (off >> 4));
    uint8_t y2[2] = { y, 0x00u };
    epd_cmd_data(0x4Eu, &x, 1u);
    epd_cmd_data(0x4Fu, y2, 2u);
}

void panel_sleep_now(void)
{
    if (panel_powered) {
        if (spi_active && !panel_status) {
            static const uint8_t sleep_mode = 0x01u;
            epd_cmd_data(0x10u, &sleep_mode, 1u);
            panel_delay_ms(2u);
        }
        panel_powered = 0u;
        pm_sleep_allow(PM_ID_USER0);
    }
    active_ram = 0u;
    cursor_off = 0xFFFFu;
    spi_bus_release_low();
}

void panel_init_pins(void)
{
    static const pin_config_t en_pin[] = {
        { PIN_EPD_EN, { PINMUX_PAD7_GPIO_MODE_CFG }, PMU_PIN_MODE_PP, PMU_PIN_DRIVER_CURRENT_NORMAL },
    };
    drv_pin_init(en_pin, 1u);
    panel_powered = 0u;
    spi_active = 0u;
    active_ram = 0u;
    cursor_off = 0xFFFFu;
    spi_bus_release_low();
}

int panel_prepare(void *ctx, uint8_t partial)
{
    static const uint8_t mux_250[3]    = { 0xF9u, 0x00u, 0x00u };
    static const uint8_t data_entry    = 0x01u;
    static const uint8_t ram_x[2]      = { 0x00u, 0x0Fu };
    static const uint8_t ram_y[4]      = { 0xF9u, 0x00u, 0x00u, 0x00u };
    static const uint8_t border_full   = 0x05u;
    static const uint8_t border_part   = 0xC0u;
    static const uint8_t disp_ctrl1[2] = { 0x00u, 0x80u };
    static const uint8_t temp_int      = 0x80u;
    (void)ctx;

    partial_mode = partial;
    panel_status = 0;
    refresh_duration = 0;
    pm_sleep_prevent(PM_ID_USER0);
    panel_powered = 1u;
    spi_bus_acquire();
    if (!spi_active) {
        panel_sleep_now();
        return -1;
    }

    drv_gpio_write(OM_GPIO0, PIN_MASK(PIN_EPD_EN), GPIO_LEVEL_HIGH);
    panel_delay_ms(10u);

    /* Hardware reset pulse */
    drv_gpio_write(OM_GPIO0, PIN_MASK(PIN_EPD_RST), GPIO_LEVEL_LOW);
    panel_delay_ms(10u);
    drv_gpio_write(OM_GPIO0, PIN_MASK(PIN_EPD_RST), GPIO_LEVEL_HIGH);
    panel_delay_ms(10u);

    if (wait_busy_level(0u, BUSY_WAIT_START_MS) != 0) {
        panel_sleep_now();
        return -1;
    }

    epd_cmd(0x12u); /* SWRESET */
    panel_delay_ms(10u);
    if (wait_busy_level(0u, BUSY_WAIT_START_MS) != 0) {
        panel_sleep_now();
        return -1;
    }

    epd_cmd_data(0x01u, mux_250, 3u);
    epd_cmd_data(0x11u, &data_entry, 1u);
    epd_cmd_data(0x44u, ram_x, 2u);
    epd_cmd_data(0x45u, ram_y, 4u);
    epd_cmd_data(0x3Cu, &border_full, 1u);
    epd_cmd_data(0x21u, disp_ctrl1, 2u);
    epd_cmd_data(0x18u, &temp_int, 1u);

    /* Factory ZKC21V sequence. Load temperature and OTP first, before
     * writing either RAM or the optional differential waveform. */
    const uint8_t load_otp = 0xb1;
    epd_cmd_data(0x22u, &load_otp, 1u);
    epd_cmd(0x20u);
    panel_delay_ms(10u);
    if (panel_status || wait_busy_level(0u, 5000u)) {
        panel_sleep_now();
        return -1;
    }
    if (partial) {
        epd_cmd_data(0x3Cu, &border_part, 1u);
        epd_cmd_data(0x32u, waveform, sizeof(partial_lut));
    }

    active_ram = 0x24u;
    cursor_off = 0;
    return panel_status ? -1 : 0;
}

/* Each landscape column is 122 visible bits plus six padding bits. Keep
 * the padding on the same side so neither color shifts by six rows. */
static void rotate_column(uint8_t *dst, const uint8_t *src, int bw)
{
    memset(dst, 0, PANEL_WIDTH_BYTES);
    for (unsigned y = 0; y < 122; y++) {
        if (src[y / 8] & (0x80u >> (y % 8))) {
            unsigned target = 121 - y;
            dst[target / 8] |= 0x80u >> (target % 8);
        }
    }
    if (bw) dst[15] |= 0x3fu;
}

int panel_write(void *ctx, uint8_t ram, uint16_t off, const uint8_t *p, uint8_t n)
{
    (void)ctx;
    if (!panel_powered || !spi_active || !p || !n || !active_ram ||
        ram != active_ram || off != cursor_off || n % PANEL_WIDTH_BYTES ||
        (uint32_t)off + n > PANEL_PLANE_BYTES) return -1;

    for (unsigned i = 0; i < n; i += PANEL_WIDTH_BYTES) {
        unsigned dst = PANEL_PLANE_BYTES - off - i - PANEL_WIDTH_BYTES;
        rotate_column(rotated_plane + dst, p + i, ram == 0x24u || partial_mode);
    }
    cursor_off += n;
    if (cursor_off == PANEL_PLANE_BYTES) {
        epd_set_window_cursor(0);
        epd_cmd(ram);
        for (unsigned i = 0; i < PANEL_PLANE_BYTES; i += 64) {
            unsigned rest = PANEL_PLANE_BYTES - i;
            epd_tx(1u, rotated_plane + i, rest < 64 ? rest : 64);
            if (panel_status) return -1;
        }
        cursor_off = 0;
        active_ram = ram == 0x24u ? 0x26u : 0;
    }
    return 0;
}

int panel_refresh(void *ctx, uint8_t partial)
{
    uint8_t ctrl2;
    uint32_t timeout;
    (void)ctx;

    if (!panel_powered || !spi_active || active_ram || partial != partial_mode) {
        return -1;
    }

    ctrl2 = 0xC7u; /* OTP already loaded, preserve custom LUT if partial */
    timeout = partial ? BUSY_WAIT_PARTIAL_MS : BUSY_WAIT_DONE_MS;

    epd_cmd_data(0x22u, &ctrl2, 1u);
    epd_cmd(0x20u);

    uint32_t started = now_ms();
    int rc = panel_status ? -1 : wait_busy_cycle(timeout);
    refresh_duration = (uint16_t)(now_ms() - started);
    if (rc != 0) {
        panel_sleep_now();
        return -1;
    }
    return 0;
}

void panel_off(void *ctx)
{
    (void)ctx;
    panel_sleep_now();
}
#endif
