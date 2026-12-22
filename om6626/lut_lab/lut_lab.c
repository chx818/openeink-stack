#include "om.h"
#include "om_driver.h"
#include "evt.h"
#include "pm.h"
#include "ob_config.h"

#include "board.h"

#include <stdint.h>
#include <string.h>

/*
 * Standalone SWD-controlled EPD waveform & OTP diagnostic firmware for ZKC21V-N.
 * Keeps SWD enabled (GPIO0/GPIO1) and deep sleep disabled.
 * Never writes to internal Flash; all persistent clock sectors stay untouched.
 */

#define PIN_MASK(p)         (1u << (p))
#define LAB_MAGIC           0x4C555431u /* "LUT1" */

#define LAB_OP_NOP          0u
#define LAB_OP_PROBE        1u
#define LAB_OP_REFRESH      2u
#define LAB_OP_READ_SENS    3u
#define LAB_OP_PIN_INFO     4u

#define LAB_FLAG_WRITE_LUT      (1u << 0)
#define LAB_FLAG_BORDER         (1u << 1)
#define LAB_FLAG_DISP1          (1u << 2)
#define LAB_FLAG_DUMMY_GATE     (1u << 3)
#define LAB_FLAG_TEMP_OVR       (1u << 4)
#define LAB_FLAG_VOLT_OVR       (1u << 5)
#define LAB_FLAG_EOPT_OVR       (1u << 6)
#define LAB_FLAG_SKIP_B1        (1u << 7)
#define LAB_FLAG_NO_SLEEP       (1u << 8)
#define LAB_FLAG_DIFF_MODE      (1u << 10)
#define LAB_FLAG_USE_CUSTOM_RAM (1u << 11)
#define LAB_FLAG_READ_AFTER_B1  (1u << 12)
#define LAB_FLAG_PARTIAL_WIN    (1u << 13)
#define LAB_FLAG_DISP_OPT       (1u << 14)

typedef struct {
    volatile uint32_t magic;
    volatile uint32_t seq;
    volatile uint32_t done_seq;
    volatile uint32_t op;
    volatile uint32_t flags;
    volatile uint32_t timeout_ms;
    volatile uint32_t old_pattern; /* 0=blank_w, 1=blocks_A, 2=blocks_B, 3=all_black, 100+NN=digits NN */
    volatile uint32_t new_pattern;
    volatile uint32_t ctrl2;       /* 0x22 arg for activation (default 0xC7) */
    volatile uint32_t lut_len;     /* bytes for 0x32 (typically 153) */

    volatile uint8_t border;
    volatile uint8_t disp1_0;
    volatile uint8_t disp1_1;
    volatile uint8_t dummy_line;
    volatile uint8_t gate_time;
    volatile uint8_t temp_msb;
    volatile uint8_t temp_lsb;
    volatile uint8_t vgh_vgl;
    volatile uint8_t vsh1;
    volatile uint8_t vsh2;
    volatile uint8_t vsl;
    volatile uint8_t vcom;
    volatile uint8_t eopt;
    volatile uint8_t win_x0;
    volatile uint8_t win_x1;
    volatile uint8_t win_y0;
    volatile uint8_t win_y1;
    volatile uint8_t red_enable;   /* 1 = include static red bar in pattern */
    volatile uint8_t read_phase;   /* 0 or 1 for bit-banged read sampling */
    volatile uint8_t reserved0;

    volatile uint8_t disp_opt[10];
    volatile uint8_t pad0[2];
    volatile uint8_t lut[160];

    /* Outputs */
    volatile int32_t  rc;
    volatile uint32_t status;      /* 0=ok, 1=spi_init, 2=spi_tx, 3=wait_hi, 4=wait_lo, 5=init_busy */
    volatile uint32_t otp_ms;
    volatile uint32_t busy_high_ms;
    volatile uint32_t busy_ms;
    volatile uint32_t total_ms;
    volatile int32_t  die_temp_c;
    volatile uint32_t vbat_mv;
    volatile uint32_t heartbeat;

    /* Probe dump outputs */
    volatile uint8_t reg_2f[2];        /* phase 0, phase 1 */
    volatile uint8_t reg_1b[2];        /* temp raw msb, lsb */
    volatile uint8_t reg_2d[12];       /* OTP display options (11 bytes) */
    volatile uint8_t reg_03[2];
    volatile uint8_t reg_04[4];
    volatile uint8_t reg_2c[2];
    volatile uint8_t reg_3c[2];
    volatile uint8_t reg_3f[2];
    volatile uint8_t lut_echo_match[2];/* count matching out of 153 for phase 0, 1 */
    volatile uint8_t lut_echo_0[153];
    volatile uint8_t pad1[3];
    volatile uint8_t lut_echo_1[153];
    volatile uint8_t pad2[3];
    volatile uint8_t otp_lut[153];
    volatile uint8_t pad3[3];
    volatile uint8_t otp_lut_p1[153];
    volatile uint8_t pad4[3];
    volatile uint8_t reg_2f_post[2];
    volatile uint8_t pad5[2];

    /* Optional full-frame buffers (landscape 250x16 = 4000B each) */
    uint8_t old_bw[PANEL_PLANE_BYTES];
    uint8_t new_bw[PANEL_PLANE_BYTES];
    uint8_t red[PANEL_PLANE_BYTES];
} lab_mailbox_t;

lab_mailbox_t g_lab __attribute__((aligned(4)));

static uint8_t rot_buf[PANEL_PLANE_BYTES];

static uint32_t last_pmu_tick;
static uint64_t sub_ms_ticks;
static uint32_t now_ms_acc;
static uint8_t  time_started;
static uint8_t  spi_active;
static uint8_t  panel_err;

static uint32_t now_ms(void)
{
    uint32_t cur = drv_pmu_timer_cnt_get();
    if (!time_started) {
        last_pmu_tick = cur;
        time_started = 1u;
        return now_ms_acc;
    }
    uint32_t delta = (uint32_t)(cur - last_pmu_tick);
    last_pmu_tick = cur;
    sub_ms_ticks += (uint64_t)delta * 1000u;
    now_ms_acc += (uint32_t)(sub_ms_ticks >> 15);
    sub_ms_ticks &= 0x7FFFu;
    return now_ms_acc;
}

static void delay_ms(uint32_t ms)
{
    uint32_t start = now_ms();
    while ((uint32_t)(now_ms() - start) < ms) {
        drv_wdt_keep_alive();
        DRV_DELAY_US(250u);
    }
}

static void led_idle(void)
{
    static const pin_config_t pins[] = {
        { PIN_LED_R, { PINMUX_PAD4_GPIO_MODE_CFG },  PMU_PIN_MODE_PU, PMU_PIN_DRIVER_CURRENT_NORMAL },
        { PIN_LED_G, { PINMUX_PAD18_GPIO_MODE_CFG }, PMU_PIN_MODE_PP, PMU_PIN_DRIVER_CURRENT_NORMAL },
        { PIN_LED_B, { PINMUX_PAD17_GPIO_MODE_CFG }, PMU_PIN_MODE_PP, PMU_PIN_DRIVER_CURRENT_NORMAL },
    };
    drv_gpio_write(OM_GPIO0, PIN_MASK(PIN_LED_G) | PIN_MASK(PIN_LED_B), GPIO_LEVEL_HIGH);
    drv_gpio_set_dir(OM_GPIO0, PIN_MASK(PIN_LED_R), GPIO_DIR_INPUT);
    drv_gpio_set_dir(OM_GPIO0, PIN_MASK(PIN_LED_G) | PIN_MASK(PIN_LED_B), GPIO_DIR_OUTPUT);
    drv_pin_init(pins, sizeof(pins) / sizeof(pins[0]));
}

static int read_temperature_c(void)
{
    int temp_c = (int)(intptr_t)drv_adc_control(ADC_CONTROL_READ_TEMPERATURE, NULL);
    drv_adc_control(ADC_CONTROL_DISABLE_CLOCK, NULL);
    return (temp_c >= -40 && temp_c <= 85) ? temp_c : -128;
}

static unsigned int read_battery_mv(void)
{
    drv_adc_config_t cfg = {
        .channel         = ADC_CH_VBAT,
        .mode            = ADC_MODE_SINGLE,
        .gain            = ADC_GAIN_1_3,
        .sum_num         = ADC_SUM_NUM_256,
        .sampling_cycles = ADC_SAMPLING_CYCLES_128,
    };
    int16_t samples[8] = {0};
    if (drv_adc_control(ADC_CONTROL_IS_BUSY, NULL) || drv_adc_init(&cfg) != OM_ERROR_OK) return 0;
    om_error_t rc = drv_adc_read(ADC_CH_VBAT, samples, 8);
    if (rc != OM_ERROR_BUSY) drv_adc_control(ADC_CONTROL_DISABLE_CLOCK, NULL);
    if (rc != OM_ERROR_OK) return 0;
    unsigned sum = 0, count = 0;
    for (unsigned i = 2; i < 8; i++) {
        if (samples[i] < 1500 || samples[i] > 5000) continue;
        sum += (unsigned)samples[i];
        count++;
    }
    return count ? (sum + count / 2u) / count : 0u;
}

/* ---- Low-level EPD pin helpers (HW SPI1 + GPIO bit-bang for reads) ---- */

static void spi_release_low(void)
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

static void spi_acquire_hw(void)
{
    if (spi_active) return;
    static const pin_config_t spi_pins[] = {
        { PIN_EPD_SCLK, { PINMUX_PAD15_SPI1_SCK_CFG },  PMU_PIN_MODE_PP, PMU_PIN_DRIVER_CURRENT_NORMAL },
        { PIN_EPD_MOSI, { PINMUX_PAD21_SPI1_DO_CFG },   PMU_PIN_MODE_PP, PMU_PIN_DRIVER_CURRENT_NORMAL },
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
        panel_err = 1u;
        return;
    }
    spi_active = 1u;
}

static void spi_enter_bb(void)
{
    static const pin_config_t bb_pins[] = {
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
    drv_pin_init(bb_pins, sizeof(bb_pins) / sizeof(bb_pins[0]));
    drv_gpio_set_dir(OM_GPIO0,
        PIN_MASK(PIN_EPD_CS) | PIN_MASK(PIN_EPD_DC) | PIN_MASK(PIN_EPD_RST) |
        PIN_MASK(PIN_EPD_SCLK) | PIN_MASK(PIN_EPD_MOSI) | PIN_MASK(PIN_EPD_EN),
        GPIO_DIR_OUTPUT);
    drv_gpio_set_dir(OM_GPIO0, PIN_MASK(PIN_EPD_BUSY), GPIO_DIR_INPUT);
    drv_gpio_write(OM_GPIO0, PIN_MASK(PIN_EPD_CS) | PIN_MASK(PIN_EPD_RST), GPIO_LEVEL_HIGH);
    drv_gpio_write(OM_GPIO0, PIN_MASK(PIN_EPD_SCLK) | PIN_MASK(PIN_EPD_MOSI) | PIN_MASK(PIN_EPD_DC), GPIO_LEVEL_LOW);
}

static void bb_sda_input(void)
{
    static const pin_config_t in_pin[] = {
        { PIN_EPD_MOSI, { PINMUX_PAD21_GPIO_MODE_CFG }, PMU_PIN_MODE_FLOAT, PMU_PIN_DRIVER_CURRENT_NORMAL },
    };
    drv_gpio_set_dir(OM_GPIO0, PIN_MASK(PIN_EPD_MOSI), GPIO_DIR_INPUT);
    drv_pin_init(in_pin, 1u);
}

static void bb_sda_output(void)
{
    static const pin_config_t out_pin[] = {
        { PIN_EPD_MOSI, { PINMUX_PAD21_GPIO_MODE_CFG }, PMU_PIN_MODE_PP, PMU_PIN_DRIVER_CURRENT_NORMAL },
    };
    drv_pin_init(out_pin, 1u);
    drv_gpio_write(OM_GPIO0, PIN_MASK(PIN_EPD_MOSI), GPIO_LEVEL_LOW);
    drv_gpio_set_dir(OM_GPIO0, PIN_MASK(PIN_EPD_MOSI), GPIO_DIR_OUTPUT);
}

static void bb_tx_byte(uint8_t v)
{
    for (int b = 7; b >= 0; b--) {
        drv_gpio_write(OM_GPIO0, PIN_MASK(PIN_EPD_SCLK), GPIO_LEVEL_LOW);
        drv_gpio_write(OM_GPIO0, PIN_MASK(PIN_EPD_MOSI), (v & (1u << b)) ? GPIO_LEVEL_HIGH : GPIO_LEVEL_LOW);
        DRV_DELAY_US(2u);
        drv_gpio_write(OM_GPIO0, PIN_MASK(PIN_EPD_SCLK), GPIO_LEVEL_HIGH);
        DRV_DELAY_US(2u);
    }
    drv_gpio_write(OM_GPIO0, PIN_MASK(PIN_EPD_SCLK), GPIO_LEVEL_LOW);
}

static void bb_cmd_data(uint8_t cmd, const uint8_t *data, uint16_t len)
{
    drv_gpio_write(OM_GPIO0, PIN_MASK(PIN_EPD_DC), GPIO_LEVEL_LOW);
    drv_gpio_write(OM_GPIO0, PIN_MASK(PIN_EPD_CS), GPIO_LEVEL_LOW);
    DRV_DELAY_US(2u);
    bb_tx_byte(cmd);
    drv_gpio_write(OM_GPIO0, PIN_MASK(PIN_EPD_CS), GPIO_LEVEL_HIGH);
    if (len && data) {
        DRV_DELAY_US(2u);
        drv_gpio_write(OM_GPIO0, PIN_MASK(PIN_EPD_DC), GPIO_LEVEL_HIGH);
        drv_gpio_write(OM_GPIO0, PIN_MASK(PIN_EPD_CS), GPIO_LEVEL_LOW);
        DRV_DELAY_US(2u);
        for (uint16_t i = 0; i < len; i++) {
            bb_tx_byte(data[i]);
        }
        drv_gpio_write(OM_GPIO0, PIN_MASK(PIN_EPD_CS), GPIO_LEVEL_HIGH);
    }
}

static void bb_read(uint8_t cmd, uint8_t *dst, uint16_t n, uint8_t late)
{
    drv_gpio_write(OM_GPIO0, PIN_MASK(PIN_EPD_DC), GPIO_LEVEL_LOW);
    drv_gpio_write(OM_GPIO0, PIN_MASK(PIN_EPD_CS), GPIO_LEVEL_LOW);
    DRV_DELAY_US(2u);
    bb_tx_byte(cmd);
    /* Keep CS low across command->read turnaround, matching SSD1680 & tlsr8359/panel.c */
    bb_sda_input();
    drv_gpio_write(OM_GPIO0, PIN_MASK(PIN_EPD_DC), GPIO_LEVEL_HIGH);
    drv_gpio_write(OM_GPIO0, PIN_MASK(PIN_EPD_SCLK), GPIO_LEVEL_LOW);
    DRV_DELAY_US(4u);
    for (uint16_t i = 0; i < n; i++) {
        uint8_t v = 0;
        for (int b = 0; b < 8; b++) {
            if (late) {
                drv_gpio_write(OM_GPIO0, PIN_MASK(PIN_EPD_SCLK), GPIO_LEVEL_HIGH);
                DRV_DELAY_US(2u);
            }
            v = (uint8_t)((v << 1) | (drv_gpio_read(OM_GPIO0, PIN_MASK(PIN_EPD_MOSI)) ? 1u : 0u));
            if (!late) {
                drv_gpio_write(OM_GPIO0, PIN_MASK(PIN_EPD_SCLK), GPIO_LEVEL_HIGH);
                DRV_DELAY_US(2u);
            }
            drv_gpio_write(OM_GPIO0, PIN_MASK(PIN_EPD_SCLK), GPIO_LEVEL_LOW);
            DRV_DELAY_US(2u);
        }
        dst[i] = v;
    }
    drv_gpio_write(OM_GPIO0, PIN_MASK(PIN_EPD_CS), GPIO_LEVEL_HIGH);
    bb_sda_output();
}

static void hw_tx(uint8_t is_data, const uint8_t *buf, uint16_t len)
{
    if (!len || panel_err) return;
    drv_gpio_write(OM_GPIO0, PIN_MASK(PIN_EPD_DC), is_data ? GPIO_LEVEL_HIGH : GPIO_LEVEL_LOW);
    drv_gpio_write(OM_GPIO0, PIN_MASK(PIN_EPD_CS), GPIO_LEVEL_LOW);
    if (drv_spi_transfer(OM_SPI1, buf, len, NULL, 0u, 500u) != OM_ERROR_OK) {
        panel_err = 2u;
    }
    drv_gpio_write(OM_GPIO0, PIN_MASK(PIN_EPD_CS), GPIO_LEVEL_HIGH);
}

static void hw_cmd(uint8_t cmd)
{
    hw_tx(0u, &cmd, 1u);
}

static void hw_cmd_data(uint8_t cmd, const uint8_t *data, uint16_t len)
{
    hw_tx(0u, &cmd, 1u);
    if (len && data) {
        hw_tx(1u, data, len);
    }
}

static uint8_t busy_high(void)
{
    return drv_gpio_read(OM_GPIO0, PIN_MASK(PIN_EPD_BUSY)) != 0u;
}

static int wait_busy(uint8_t target_high, uint32_t timeout_ms)
{
    uint32_t start = now_ms();
    while (busy_high() != target_high) {
        drv_wdt_keep_alive();
        if ((uint32_t)(now_ms() - start) >= timeout_ms) {
            if (!panel_err) panel_err = target_high ? 3u : 4u;
            return -1;
        }
    }
    return 0;
}

static void panel_hw_reset_on(void)
{
    drv_gpio_write(OM_GPIO0, PIN_MASK(PIN_EPD_EN), GPIO_LEVEL_HIGH);
    delay_ms(15u);
    drv_gpio_write(OM_GPIO0, PIN_MASK(PIN_EPD_RST), GPIO_LEVEL_LOW);
    delay_ms(10u);
    drv_gpio_write(OM_GPIO0, PIN_MASK(PIN_EPD_RST), GPIO_LEVEL_HIGH);
    delay_ms(10u);
}

static void panel_power_off(uint8_t send_sleep)
{
    if (send_sleep && !panel_err && spi_active) {
        static const uint8_t m = 0x01u;
        hw_cmd_data(0x10u, &m, 1u);
        delay_ms(2u);
    }
    spi_release_low();
}

/* ---- Pattern generator (250x122 landscape, 1 = white, 0 = black; red 1 = red) ---- */

static void px_black(uint8_t *bw, uint8_t *red, int x, int y)
{
    if (x < 0 || x >= 250 || y < 0 || y >= 122) return;
    bw[x * 16 + (y >> 3)] &= (uint8_t)~(0x80u >> (y & 7));
    if (red) red[x * 16 + (y >> 3)] &= (uint8_t)~(0x80u >> (y & 7));
}

static void px_red(uint8_t *bw, uint8_t *red, int x, int y)
{
    if (x < 0 || x >= 250 || y < 0 || y >= 122 || !red) return;
    red[x * 16 + (y >> 3)] |= (uint8_t)(0x80u >> (y & 7));
    bw[x * 16 + (y >> 3)] |= (uint8_t)(0x80u >> (y & 7));
}

static void fill_rect(uint8_t *bw, uint8_t *red, int x0, int y0, int w, int h, int is_red)
{
    for (int x = x0; x < x0 + w; x++) {
        for (int y = y0; y < y0 + h; y++) {
            if (is_red) px_red(bw, red, x, y);
            else px_black(bw, red, x, y);
        }
    }
}

static void draw_7seg(uint8_t *bw, int x0, int y0, int w, int h, int b, int val)
{
    static const uint8_t segs[10] = { 63, 6, 91, 79, 102, 109, 125, 7, 127, 111 };
    if (val < 0 || val > 9) return;
    int mid = (h - b) / 2;
    uint8_t mask = segs[val];
    if (mask & 1)  fill_rect(bw, NULL, x0, y0, w, b, 0);                 /* top */
    if (mask & 8)  fill_rect(bw, NULL, x0, y0 + h - b, w, b, 0);         /* bottom */
    if (mask & 64) fill_rect(bw, NULL, x0, y0 + mid, w, b, 0);           /* mid */
    if (mask & 32) fill_rect(bw, NULL, x0, y0, b, mid + b, 0);           /* top-left */
    if (mask & 16) fill_rect(bw, NULL, x0, y0 + mid, b, h - mid, 0);     /* bot-left */
    if (mask & 2)  fill_rect(bw, NULL, x0 + w - b, y0, b, mid + b, 0);   /* top-right */
    if (mask & 4)  fill_rect(bw, NULL, x0 + w - b, y0 + mid, b, h - mid, 0); /* bot-right */
}

static void gen_pattern(uint32_t pat, uint8_t *bw, uint8_t *red, uint8_t red_en)
{
    memset(bw, 0xFF, PANEL_PLANE_BYTES);
    if (red) memset(red, 0x00, PANEL_PLANE_BYTES);

    if (pat == 0u) {
        return; /* all white */
    }
    if (pat == 3u) {
        memset(bw, 0x00, PANEL_PLANE_BYTES);
        return; /* all black */
    }
    if (pat == 4u && red) {
        memset(red, 0xFF, PANEL_PLANE_BYTES);
        return; /* all red */
    }

    /* Static reference controls on the right side */
    fill_rect(bw, red, 128, 12, 34, 40, 0);           /* fixed black ref square */
    /* Fixed white square with thin black border */
    fill_rect(bw, red, 128, 66, 34, 2, 0);
    fill_rect(bw, red, 128, 108, 34, 2, 0);
    fill_rect(bw, red, 128, 66, 2, 44, 0);
    fill_rect(bw, red, 160, 66, 2, 44, 0);
    /* Fixed black bar + optional fixed red bar */
    fill_rect(bw, red, 180, 12, 16, 98, 0);
    if (red_en && red) {
        fill_rect(bw, red, 208, 12, 26, 98, 1);
    }

    if (pat == 1u) {
        /* blocks_A: left toggle square black, right toggle white */
        fill_rect(bw, red, 16, 20, 44, 80, 0);
    } else if (pat == 2u) {
        /* blocks_B: left toggle white, right toggle black */
        fill_rect(bw, red, 70, 20, 44, 80, 0);
    } else if (pat >= 100u && pat < 200u) {
        /* 2 big 7-seg digits (e.g. 147 = "47") */
        unsigned nn = pat - 100u;
        draw_7seg(bw, 14, 16, 46, 86, 10, (int)(nn / 10u));
        draw_7seg(bw, 70, 16, 46, 86, 10, (int)(nn % 10u));
    }
}

static void rotate_column(uint8_t *dst, const uint8_t *src, int bw)
{
    memset(dst, 0, PANEL_WIDTH_BYTES);
    for (unsigned y = 0; y < 122u; y++) {
        if (src[y >> 3] & (0x80u >> (y & 7))) {
            unsigned t = 121u - y;
            dst[t >> 3] |= (uint8_t)(0x80u >> (t & 7));
        }
    }
    if (bw) dst[15] |= 0x3Fu;
}

static void rotate_plane(uint8_t *dst, const uint8_t *src, int bw)
{
    for (unsigned x = 0; x < 250u; x++) {
        rotate_column(dst + (249u - x) * 16u, src + x * 16u, bw);
    }
}

static void hw_write_plane(uint8_t ram, const uint8_t *src, int bw)
{
    static const uint8_t x0 = 0x00u;
    static const uint8_t y0[2] = { 0xF9u, 0x00u };
    rotate_plane(rot_buf, src, bw);
    hw_cmd_data(0x4Eu, &x0, 1u);
    hw_cmd_data(0x4Fu, y0, 2u);
    hw_cmd(ram);
    for (unsigned i = 0; i < PANEL_PLANE_BYTES; i += 64u) {
        unsigned rest = PANEL_PLANE_BYTES - i;
        hw_tx(1u, rot_buf + i, (uint16_t)(rest < 64u ? rest : 64u));
        if (panel_err) return;
    }
}

/* ---- Lab operations ---- */

static void op_probe(void)
{
    uint32_t t0 = now_ms();
    panel_err = 0u;
    memset((void *)g_lab.reg_2f, 0, 2);
    memset((void *)g_lab.reg_1b, 0, 2);
    memset((void *)g_lab.reg_2d, 0, sizeof(g_lab.reg_2d));
    memset((void *)g_lab.lut_echo_match, 0, 2);
    memset((void *)g_lab.lut_echo_0, 0, 153);
    memset((void *)g_lab.lut_echo_1, 0, 153);
    memset((void *)g_lab.otp_lut, 0, 153);
    memset((void *)g_lab.otp_lut_p1, 0, 153);
    memset((void *)g_lab.reg_2f_post, 0, 2);

    g_lab.die_temp_c = read_temperature_c();
    g_lab.vbat_mv = read_battery_mv();

    spi_enter_bb();
    panel_hw_reset_on();
    if (wait_busy(0u, 2000u) != 0) {
        g_lab.rc = -1;
        g_lab.status = panel_err;
        spi_release_low();
        return;
    }
    bb_cmd_data(0x12u, NULL, 0u);
    delay_ms(10u);
    if (wait_busy(0u, 2000u) != 0) {
        g_lab.rc = -2;
        g_lab.status = panel_err;
        spi_release_low();
        return;
    }

    uint8_t v2f0 = 0, v2f1 = 0;
    bb_read(0x2Fu, &v2f0, 1u, 0u);
    bb_read(0x2Fu, &v2f1, 1u, 1u);
    g_lab.reg_2f[0] = v2f0;
    g_lab.reg_2f[1] = v2f1;

    /* Test 0x32 -> 0x33 echo in both sampling phases */
    static uint8_t pat[153], got[153];
    for (unsigned i = 0; i < 153u; i++) pat[i] = (uint8_t)((i * 37u + 0x53u) & 0x77u);
    for (uint8_t ph = 0; ph < 2u; ph++) {
        bb_cmd_data(0x32u, pat, 153u);
        bb_read(0x33u, got, 153u, ph);
        uint8_t m = 0;
        for (unsigned i = 0; i < 153u; i++) {
            if (got[i] == pat[i]) m++;
            if (ph == 0u) g_lab.lut_echo_0[i] = got[i];
            else g_lab.lut_echo_1[i] = got[i];
        }
        g_lab.lut_echo_match[ph] = m;
    }

    /* Reset cleanly, run stock init + B1 load OTP, read 0x1B, 0x2D, 0x33, 0x03/04/2C/3C/3F */
    bb_cmd_data(0x12u, NULL, 0u);
    delay_ms(10u);
    if (wait_busy(0u, 2000u) != 0) {
        g_lab.rc = -3;
        g_lab.status = panel_err;
        spi_release_low();
        return;
    }

    static const uint8_t mux[3] = { 0xF9u, 0x00u, 0x00u };
    static const uint8_t entry = 0x01u;
    static const uint8_t rx[2] = { 0x00u, 0x0Fu };
    static const uint8_t ry[4] = { 0xF9u, 0x00u, 0x00u, 0x00u };
    static const uint8_t bd = 0x05u;
    static const uint8_t d1[2] = { 0x00u, 0x80u };
    static const uint8_t tint = 0x80u;
    static const uint8_t b1 = 0xB1u;
    bb_cmd_data(0x01u, mux, 3u);
    bb_cmd_data(0x11u, &entry, 1u);
    bb_cmd_data(0x44u, rx, 2u);
    bb_cmd_data(0x45u, ry, 4u);
    bb_cmd_data(0x3Cu, &bd, 1u);
    bb_cmd_data(0x21u, d1, 2u);
    bb_cmd_data(0x18u, &tint, 1u);

    uint32_t ot0 = now_ms();
    bb_cmd_data(0x22u, &b1, 1u);
    bb_cmd_data(0x20u, NULL, 0u);
    delay_ms(10u);
    if (wait_busy(0u, 5000u) != 0) {
        g_lab.rc = -4;
        g_lab.status = panel_err;
        spi_release_low();
        return;
    }
    g_lab.otp_ms = now_ms() - ot0;

    uint8_t ph = g_lab.read_phase ? 1u : 0u;
    uint8_t tmp[12];
    bb_read(0x2Fu, tmp, 1u, 0u); g_lab.reg_2f_post[0] = tmp[0];
    bb_read(0x2Fu, tmp, 1u, 1u); g_lab.reg_2f_post[1] = tmp[0];
    bb_read(0x1Bu, tmp, 2u, ph); g_lab.reg_1b[0] = tmp[0]; g_lab.reg_1b[1] = tmp[1];
    bb_read(0x2Du, tmp, 11u, ph);
    for (unsigned i = 0; i < 11u; i++) g_lab.reg_2d[i] = tmp[i];

    bb_read(0x33u, got, 153u, 0u);
    for (unsigned i = 0; i < 153u; i++) g_lab.otp_lut[i] = got[i];
    bb_read(0x33u, got, 153u, 1u);
    for (unsigned i = 0; i < 153u; i++) g_lab.otp_lut_p1[i] = got[i];

    bb_read(0x03u, tmp, 1u, ph); g_lab.reg_03[0] = tmp[0];
    bb_read(0x04u, tmp, 3u, ph); g_lab.reg_04[0] = tmp[0]; g_lab.reg_04[1] = tmp[1]; g_lab.reg_04[2] = tmp[2];
    bb_read(0x2Cu, tmp, 1u, ph); g_lab.reg_2c[0] = tmp[0];
    bb_read(0x3Cu, tmp, 1u, ph); g_lab.reg_3c[0] = tmp[0];
    bb_read(0x3Fu, tmp, 1u, ph); g_lab.reg_3f[0] = tmp[0];

    static const uint8_t slp = 0x01u;
    bb_cmd_data(0x10u, &slp, 1u);
    delay_ms(2u);
    spi_release_low();

    g_lab.total_ms = now_ms() - t0;
    g_lab.status = 0u;
    g_lab.rc = 0;
}

static void op_refresh(void)
{
    uint32_t t0 = now_ms();
    uint32_t flags = g_lab.flags;
    uint32_t timeout = g_lab.timeout_ms ? g_lab.timeout_ms : 20000u;
    uint8_t ctrl2 = (uint8_t)(g_lab.ctrl2 ? g_lab.ctrl2 : 0xC7u);
    uint8_t diff = (flags & LAB_FLAG_DIFF_MODE) != 0u;

    panel_err = 0u;
    g_lab.otp_ms = 0u;
    g_lab.busy_high_ms = 0u;
    g_lab.busy_ms = 0u;
    g_lab.die_temp_c = read_temperature_c();
    g_lab.vbat_mv = read_battery_mv();

    spi_acquire_hw();
    if (!spi_active) {
        g_lab.rc = -1;
        g_lab.status = panel_err;
        spi_release_low();
        return;
    }

    panel_hw_reset_on();
    if (wait_busy(0u, 2000u) != 0) {
        panel_err = 5u;
        goto out_err;
    }
    hw_cmd(0x12u);
    delay_ms(10u);
    if (wait_busy(0u, 2000u) != 0) {
        panel_err = 5u;
        goto out_err;
    }

    static const uint8_t mux[3] = { 0xF9u, 0x00u, 0x00u };
    static const uint8_t entry = 0x01u;
    static const uint8_t rx_full[2] = { 0x00u, 0x0Fu };
    static const uint8_t ry_full[4] = { 0xF9u, 0x00u, 0x00u, 0x00u };
    static const uint8_t bd_full = 0x05u;
    static const uint8_t d1_full[2] = { 0x00u, 0x80u };
    static const uint8_t tint = 0x80u;
    hw_cmd_data(0x01u, mux, 3u);
    hw_cmd_data(0x11u, &entry, 1u);
    hw_cmd_data(0x44u, rx_full, 2u);
    hw_cmd_data(0x45u, ry_full, 4u);
    hw_cmd_data(0x3Cu, &bd_full, 1u);
    hw_cmd_data(0x21u, d1_full, 2u);

    if (flags & LAB_FLAG_TEMP_OVR) {
        uint8_t tv[2] = { g_lab.temp_msb, g_lab.temp_lsb };
        hw_cmd_data(0x1Au, tv, 2u);
    } else {
        hw_cmd_data(0x18u, &tint, 1u);
    }

    if (!(flags & LAB_FLAG_SKIP_B1)) {
        uint8_t load_otp = (flags & LAB_FLAG_TEMP_OVR) ? 0x91u : 0xB1u;
        uint32_t ot0 = now_ms();
        hw_cmd_data(0x22u, &load_otp, 1u);
        hw_cmd(0x20u);
        delay_ms(10u);
        if (wait_busy(0u, 5000u) != 0) goto out_err;
        g_lab.otp_ms = now_ms() - ot0;
    }

    if (flags & LAB_FLAG_READ_AFTER_B1) {
        static uint8_t got[153];
        spi_enter_bb();
        bb_read(0x33u, got, 153u, g_lab.read_phase ? 1u : 0u);
        for (unsigned i = 0; i < 153u; i++) g_lab.otp_lut[i] = got[i];
        spi_acquire_hw();
        if (!spi_active) goto out_err;
    }

    if (flags & LAB_FLAG_DISP1) {
        uint8_t d1[2] = { g_lab.disp1_0, g_lab.disp1_1 };
        hw_cmd_data(0x21u, d1, 2u);
    }
    if (flags & LAB_FLAG_DISP_OPT) {
        uint8_t opt[10];
        for (unsigned i = 0; i < 10u; i++) opt[i] = g_lab.disp_opt[i];
        hw_cmd_data(0x37u, opt, 10u);
    }
    if (flags & LAB_FLAG_BORDER) {
        uint8_t b = g_lab.border;
        hw_cmd_data(0x3Cu, &b, 1u);
    }
    if (flags & LAB_FLAG_DUMMY_GATE) {
        uint8_t dl = g_lab.dummy_line, gt = g_lab.gate_time;
        hw_cmd_data(0x3Au, &dl, 1u);
        hw_cmd_data(0x3Bu, &gt, 1u);
    }
    if (flags & LAB_FLAG_VOLT_OVR) {
        uint8_t g = g_lab.vgh_vgl;
        uint8_t s[3] = { g_lab.vsh1, g_lab.vsh2, g_lab.vsl };
        uint8_t v = g_lab.vcom;
        hw_cmd_data(0x03u, &g, 1u);
        hw_cmd_data(0x04u, s, 3u);
        hw_cmd_data(0x2Cu, &v, 1u);
    }
    if (flags & LAB_FLAG_EOPT_OVR) {
        uint8_t eo = g_lab.eopt;
        hw_cmd_data(0x3Fu, &eo, 1u);
    }
    if (flags & LAB_FLAG_WRITE_LUT) {
        static uint8_t lut_copy[160];
        uint16_t len = (uint16_t)(g_lab.lut_len ? g_lab.lut_len : 153u);
        if (len > sizeof(lut_copy)) len = sizeof(lut_copy);
        for (unsigned i = 0; i < len; i++) lut_copy[i] = g_lab.lut[i];
        hw_cmd_data(0x32u, lut_copy, len);
    }
    if (flags & LAB_FLAG_PARTIAL_WIN) {
        uint8_t wx[2] = { g_lab.win_x0, g_lab.win_x1 };
        uint8_t wy[4] = { g_lab.win_y1, 0x00u, g_lab.win_y0, 0x00u };
        hw_cmd_data(0x44u, wx, 2u);
        hw_cmd_data(0x45u, wy, 4u);
    }

    if (!(flags & LAB_FLAG_USE_CUSTOM_RAM)) {
        gen_pattern(g_lab.new_pattern, g_lab.new_bw, g_lab.red, g_lab.red_enable);
        if (diff) {
            gen_pattern(g_lab.old_pattern, g_lab.old_bw, NULL, 0u);
        }
    }

    hw_write_plane(0x24u, g_lab.new_bw, 1);
    if (panel_err) goto out_err;
    if (diff) {
        hw_write_plane(0x26u, g_lab.old_bw, 1);
    } else {
        hw_write_plane(0x26u, g_lab.red, 0);
    }
    if (panel_err) goto out_err;

    hw_cmd_data(0x22u, &ctrl2, 1u);
    hw_cmd(0x20u);
    if (panel_err) goto out_err;

    uint32_t b0 = now_ms();
    if (wait_busy(1u, 1500u) != 0) goto out_err;
    g_lab.busy_high_ms = now_ms() - b0;
    if (wait_busy(0u, timeout) != 0) goto out_err;
    g_lab.busy_ms = now_ms() - b0;

    panel_power_off((flags & LAB_FLAG_NO_SLEEP) ? 0u : 1u);
    g_lab.total_ms = now_ms() - t0;
    g_lab.status = 0u;
    g_lab.rc = 0;
    return;

out_err:
    g_lab.busy_ms = now_ms() - t0;
    g_lab.total_ms = now_ms() - t0;
    g_lab.status = panel_err;
    g_lab.rc = -1;
    panel_power_off(0u);
}

static void board_init(void)
{
    static const pin_config_t debug_pins[] = {
        { PIN_NFC_SCL, { PINMUX_JTAG_MODE_CFG }, PMU_PIN_MODE_PU, PMU_PIN_DRIVER_CURRENT_NORMAL },
        { PIN_NFC_SDA, { PINMUX_JTAG_MODE_CFG }, PMU_PIN_MODE_PU, PMU_PIN_DRIVER_CURRENT_NORMAL },
    };
    static const pin_config_t nfc_pins[] = {
        { PIN_NFC_EN,  { PINMUX_PAD19_GPIO_MODE_CFG }, PMU_PIN_MODE_PP, PMU_PIN_DRIVER_CURRENT_NORMAL },
        { PIN_NFC_IRQ, { PINMUX_PAD2_GPIO_MODE_CFG },  PMU_PIN_MODE_PD, PMU_PIN_DRIVER_CURRENT_NORMAL },
    };
    static const pin_config_t en_pin[] = {
        { PIN_EPD_EN, { PINMUX_PAD7_GPIO_MODE_CFG }, PMU_PIN_MODE_PP, PMU_PIN_DRIVER_CURRENT_NORMAL },
    };

    drv_pmu_jtag_enable(true);
    drv_pin_init(debug_pins, sizeof(debug_pins) / sizeof(debug_pins[0]));
    pm_sleep_enable(false);
    drv_gpio_control(OM_GPIO0, GPIO_CONTROL_CLK_ENABLE, NULL);
    led_idle();
    drv_gpio_write(OM_GPIO0, PIN_MASK(PIN_LED_G), GPIO_LEVEL_LOW);

    drv_pmu_select_32k(PMU_32K_SEL_RC);
    drv_pmu_dcdc_enable(true);
    drv_gpio_write(OM_GPIO0, PIN_MASK(PIN_NFC_EN), GPIO_LEVEL_LOW);
    drv_gpio_set_dir(OM_GPIO0, PIN_MASK(PIN_NFC_EN), GPIO_DIR_OUTPUT);
    drv_gpio_set_dir(OM_GPIO0, PIN_MASK(PIN_NFC_IRQ), GPIO_DIR_INPUT);
    drv_pin_init(nfc_pins, sizeof(nfc_pins) / sizeof(nfc_pins[0]));

    drv_pin_init(en_pin, 1u);
    spi_release_low();
}

int main(void)
{
    board_init();
    drv_wdt_init(0);
    __enable_irq();

    memset((void *)&g_lab, 0, sizeof(g_lab));
    g_lab.magic = LAB_MAGIC;
    g_lab.die_temp_c = read_temperature_c();
    g_lab.vbat_mv = read_battery_mv();
    drv_gpio_write(OM_GPIO0, PIN_MASK(PIN_LED_G), GPIO_LEVEL_HIGH);

    while (1) {
        drv_wdt_keep_alive();
        g_lab.heartbeat = now_ms();
        uint32_t seq = g_lab.seq;
        if (seq != g_lab.done_seq) {
            drv_gpio_write(OM_GPIO0, PIN_MASK(PIN_LED_B), GPIO_LEVEL_LOW);
            switch (g_lab.op) {
            case LAB_OP_PROBE:
                op_probe();
                break;
            case LAB_OP_REFRESH:
                op_refresh();
                break;
            case LAB_OP_READ_SENS:
                g_lab.die_temp_c = read_temperature_c();
                g_lab.vbat_mv = read_battery_mv();
                g_lab.status = 0u;
                g_lab.rc = 0;
                break;
            default:
                g_lab.status = 0u;
                g_lab.rc = 0;
                break;
            }
            drv_gpio_write(OM_GPIO0, PIN_MASK(PIN_LED_B), GPIO_LEVEL_HIGH);
            g_lab.done_seq = seq;
        }
        DRV_DELAY_US(2000u);
    }
}
