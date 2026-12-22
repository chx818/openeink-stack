#include "om.h"
#include "om_driver.h"
#include "evt.h"
#include "pm.h"
#include "nvds.h"
#include "ob_config.h"
#include "omble.h"

#include "board.h"
#include "panel.h"
#include "radio.h"
#include "m3_clock.h"

#include <string.h>

#define FLASH_VERIFY_CHUNK  64u
/* Leave margin for the internal RC oscillator. Re-arm on every boot. */
#define SWD_WINDOW_MS 330000u
static uint8_t window_done;
static uint32_t sleep_returns;
static uint32_t last_sleep_ms;

static int debugger_attached(void)
{
    return (CoreDebug->DHCSR & CoreDebug_DHCSR_C_DEBUGEN_Msk) != 0;
}

static m3_clock clock_state;
static evt_timer_t wake_timer;
static evt_timer_t rgb_timer;
static uint8_t repaint_due;
static uint8_t refresh_request;
static uint8_t last_request;
static uint8_t last_failure;
static uint8_t rgb_active;

/* Readable over SWD even before BLE service registration. */
volatile uint32_t om_boot_stage;
volatile uint32_t om_boot_result;

static uint8_t card_cache[2][CARD_RECORD_SIZE];
static uint8_t card_cache_init;

static uint32_t last_pmu_tick;
static uint64_t sub_ms_ticks;
static uint32_t now_ms_acc;
static uint8_t  time_started;

static const ek_io epd_io = {
    .context = NULL,
    .prepare = panel_prepare,
    .write   = panel_write,
    .refresh = panel_refresh,
    .off     = panel_off,
};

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

static void pump_ble_events(void)
{
    evt_schedule();
}

static int flash_write_verify(uint32_t addr, const uint8_t *data, uint32_t len)
{
    uint8_t check[FLASH_VERIFY_CHUNK];
    uint32_t off = 0u;

    drv_sf_write(OM_SF, 0, addr, (uint8_t *)data, len);
    while (off < len) {
        uint32_t n = len - off;
        if (n > sizeof(check)) {
            n = sizeof(check);
        }
        drv_sf_read(OM_SF, 0, addr + off, check, n);
        if (memcmp(check, data + off, n) != 0) {
            return -1;
        }
        off += n;
    }
    return 0;
}

static void init_card_cache(void)
{
    if (card_cache_init) {
        return;
    }
    for (unsigned slot = 0u; slot < 2u; slot++) {
        drv_sf_read(OM_SF, 0, CARD_BASE + slot * FLASH_SECTOR_BYTES,
                    card_cache[slot], sizeof(card_cache[slot]));
    }
    card_cache_init = 1u;
}

const uint8_t *card_sector(unsigned slot)
{
    if (slot >= 2u) {
        return NULL;
    }
    init_card_cache();
    return card_cache[slot];
}

/* The last 16 bytes of each sector identify this application. Logical
 * image offsets skip these markers, including for reads spanning both pages. */
#define SECTOR_DATA (FLASH_SECTOR_BYTES - 16u)
static const uint8_t owner[16] = "M3CLK-OM6626-v1";

static int prepare_sector(uint32_t base)
{
    uint8_t tail[16];
    uint8_t block[64];
    drv_sf_read(OM_SF, 0, base + SECTOR_DATA, tail, sizeof(tail));
    if (memcmp(tail, owner, sizeof(tail)) == 0) {
        drv_sf_erase(OM_SF, 0, base, FLASH_SECTOR_BYTES);
    }
    for (unsigned offset = 0; offset < FLASH_SECTOR_BYTES; offset += sizeof(block)) {
        drv_sf_read(OM_SF, 0, base + offset, block, sizeof(block));
        for (unsigned i = 0; i < sizeof(block); i++) {
            if (block[i] != 0xff) return -1;
        }
    }
    memcpy(tail, owner, sizeof(tail));
    return flash_write_verify(base + SECTOR_DATA, tail, sizeof(tail));
}

int card_store(unsigned slot, unsigned offset, uint8_t *data, unsigned length)
{
    if (slot >= 2 || slot == clock_state.slot || offset % 16 ||
        offset > CARD_RECORD_SIZE - 16 || (data ? length != 16 : offset || length)) {
        return -1;
    }
    init_card_cache();
    uint32_t base = CARD_BASE + slot * FLASH_SECTOR_BYTES;
    if (!data) {
        if (prepare_sector(base)) return -1;
        memset(card_cache[slot], 0xff, sizeof(card_cache[slot]));
        return 0;
    }
    if (flash_write_verify(base + offset, data, length)) return -1;
    memcpy(card_cache[slot] + offset, data, length);
    return 0;
}

int previous_write(unsigned offset, uint8_t *data)
{
    if (!data) return offset == 0 ? prepare_sector(PREVIOUS_BASE) : -1;
    if (offset % 16 || offset >= SECTOR_DATA) return -1;
    return flash_write_verify(PREVIOUS_BASE + offset, data, 16);
}

void previous_read(unsigned offset, uint8_t *data, unsigned n)
{
    if (offset > SECTOR_DATA || n > SECTOR_DATA - offset) {
        memset(data, 0xff, n);
        return;
    }
    if (n) drv_sf_read(OM_SF, 0, PREVIOUS_BASE + offset, data, n);
}

int image_write(unsigned offset, uint8_t *data)
{
    if (!data) {
        if (offset != 0 && offset != FLASH_SECTOR_BYTES) return -1;
        return prepare_sector(IMAGE_BASE + offset);
    }
    if (offset % 16 || offset >= 2 * SECTOR_DATA) return -1;
    return flash_write_verify(IMAGE_BASE + offset + (offset >= SECTOR_DATA ? 16 : 0), data, 16);
}

void image_read(unsigned offset, uint8_t *data, unsigned n)
{
    if (offset > 2 * SECTOR_DATA || n > 2 * SECTOR_DATA - offset) {
        memset(data, 0xff, n);
        return;
    }
    if (offset < SECTOR_DATA && n > SECTOR_DATA - offset) {
        unsigned first = SECTOR_DATA - offset;
        drv_sf_read(OM_SF, 0, IMAGE_BASE + offset, data, first);
        offset += first;
        data += first;
        n -= first;
    }
    if (n) drv_sf_read(OM_SF, 0, IMAGE_BASE + offset + (offset >= SECTOR_DATA ? 16 : 0), data, n);
}

static int read_temperature_c(void)
{
    int temp_c = (int)(intptr_t)drv_adc_control(ADC_CONTROL_READ_TEMPERATURE, NULL);
    drv_adc_control(ADC_CONTROL_DISABLE_CLOCK, NULL);
    return temp_c >= -40 && temp_c <= 85 ? temp_c : TEMP_UNKNOWN;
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
        sum += samples[i];
        count++;
    }
    return count ? (sum + count / 2) / count : 0;
}

#define LED_MASK ((1u << PIN_LED_R) | (1u << PIN_LED_G) | (1u << PIN_LED_B))

static void led_idle(void)
{
    static const pin_config_t pins[] = {
        { PIN_LED_R, { PINMUX_PAD4_GPIO_MODE_CFG },  PMU_PIN_MODE_PU, PMU_PIN_DRIVER_CURRENT_NORMAL },
        { PIN_LED_G, { PINMUX_PAD18_GPIO_MODE_CFG }, PMU_PIN_MODE_PP, PMU_PIN_DRIVER_CURRENT_NORMAL },
        { PIN_LED_B, { PINMUX_PAD17_GPIO_MODE_CFG }, PMU_PIN_MODE_PP, PMU_PIN_DRIVER_CURRENT_NORMAL },
    };
    drv_gpio_write(OM_GPIO0, LED_MASK, GPIO_LEVEL_HIGH);
    drv_gpio_set_dir(OM_GPIO0, 1u << PIN_LED_R, GPIO_DIR_INPUT);
    drv_gpio_set_dir(OM_GPIO0, (1u << PIN_LED_G) | (1u << PIN_LED_B), GPIO_DIR_OUTPUT);
    drv_pin_init(pins, sizeof(pins) / sizeof(pins[0]));
}

static void led_off(evt_timer_t *timer, void *param)
{
    (void)timer;
    (void)param;
    led_idle();
    if (rgb_active) {
        drv_tim_pwm_output_stop(OM_TIM0, TIM_CHAN_ALL);
        drv_tim_uninit(OM_TIM0);
        rgb_active = 0;
    }
}

static int led_rgb(const uint8_t *rgb, uint16_t duration_ms)
{
    static const pin_config_t pins[] = {
        { PIN_LED_R, { PINMUX_PAD4_TIMER0_IO1_CFG },  PMU_PIN_MODE_PP, PMU_PIN_DRIVER_CURRENT_NORMAL },
        { PIN_LED_G, { PINMUX_PAD18_TIMER0_IO3_CFG }, PMU_PIN_MODE_PP, PMU_PIN_DRIVER_CURRENT_NORMAL },
        { PIN_LED_B, { PINMUX_PAD17_TIMER0_IO2_CFG }, PMU_PIN_MODE_PP, PMU_PIN_DRIVER_CURRENT_NORMAL },
    };
    evt_timer_del(&rgb_timer);
    if (!duration_ms) {
        led_off(NULL, NULL);
        return 0;
    }
    const tim_pwm_output_config_t cfg = {
        .cnt_freq = 256000u,
        .period_cnt = 255u,
        .chan = {
            [TIM_CHAN_1] = { 1u, { TIM_PWM_POL_ACTIVE_LOW, rgb[0], false } },
            [TIM_CHAN_2] = { 1u, { TIM_PWM_POL_ACTIVE_LOW, rgb[2], false } },
            [TIM_CHAN_3] = { 1u, { TIM_PWM_POL_ACTIVE_LOW, rgb[1], false } },
        },
    };
    if (!rgb_active && drv_tim_init(OM_TIM0) != OM_ERROR_OK) return -1;
    rgb_active = 1;
    if (drv_tim_pwm_output_start(OM_TIM0, &cfg) != OM_ERROR_OK ||
        !evt_timer_set(&rgb_timer, duration_ms, EVT_TIMER_ONE_SHOT, led_off, NULL)) {
        led_off(NULL, NULL);
        return -1;
    }
    drv_pin_init(pins, sizeof(pins) / sizeof(pins[0]));
    return 0;
}

static void on_wake_timer(evt_timer_t *timer, void *param);

static void schedule_next_wake(void)
{
    if (clock_state.seconds == CLOCK_UNSET && !refresh_request && !clock_state.receiving_image) {
        evt_timer_del(&wake_timer);
        return;
    }
    uint32_t wait = clock_wait_ms(&clock_state);
    evt_timer_del(&wake_timer);
    if (wait != 0xFFFFFFFFu) {
        if (!wait) wait = 1u;
        /* Cap single timer interval to 60 minutes to stay well within PMU timer span */
        if (wait > 3600000u) {
            wait = 3600000u;
        }
        evt_timer_set(&wake_timer, wait, EVT_TIMER_ONE_SHOT, on_wake_timer, NULL);
    }
}

static void run_clock_tick(void)
{
    clock_advance(&clock_state, now_ms());
    if (clock_state.seconds != CLOCK_UNSET || refresh_request) {
        last_request = refresh_request ? refresh_request : 0x4b;
        refresh_request = 0;
        panel_set_profile(clock_state.policy[1] >> 3);
        last_failure = clock_paint(&clock_state, &epd_io) != 0;
        clock_advance(&clock_state, now_ms());
        if (clock_state.failed) clock_state.failed_ms = clock_state.updated_ms;
    }
    schedule_next_wake();
}

static void on_wake_timer(evt_timer_t *timer, void *param)
{
    (void)timer;
    (void)param;
    /* Panel wait can pump SDK events, so the callback only requests a paint. */
    repaint_due = 1u;
}

static uint8_t on_ble_command(const uint8_t *cmd, uint8_t len, uint8_t *reply,
                              uint32_t arrival_ms)
{
    if (cmd[0] == 0x37) {
        reply[0] = cmd[0];
        reply[1] = EK_LENGTH;
        if (len == 2 && cmd[1] == 0) {
            led_rgb(NULL, 0);
            reply[1] = EK_OK;
        } else if (len == 6) {
            const uint16_t duration = cmd[4] | (uint16_t)cmd[5] << 8;
            if (duration && duration <= 10000u)
                reply[1] = led_rgb(cmd + 1, duration) ? EK_HARDWARE : EK_OK;
        }
        reply[2] = 1;
        memcpy(reply + 17, "M3C", 3);
        return 20;
    }

    uint32_t ms = now_ms();
    clock_advance(&clock_state, ms);
    if (cmd[0] == 0x57 && len == 1) {
        uint8_t status = 0x40;
        clock_command(&clock_state, &status, 1, reply, 0);
        reply[0] = 0x57;
        memcpy(reply + 4, &ms, 4);
        memcpy(reply + 8, &sleep_returns, 4);
        memcpy(reply + 12, &last_sleep_ms, 4);
        reply[16] = window_done | (debugger_attached() ? 2u : 0u);
        return 20;
    }
    if (cmd[0] == 0x46 && len == 1) {
        uint8_t status = 0x40;
        clock_command(&clock_state, &status, 1, reply, 0);
        reply[0] = 0x46;
        memset(reply + 4, 0, 10);
        reply[4] = panel_last_status();
        memcpy(reply + 5, "OM26", 4);
        reply[9] = clock_state.shown_temp;
        uint16_t busy_ms = panel_busy_ms();
        reply[10] = busy_ms;
        reply[11] = busy_ms >> 8;
        reply[12] = last_request;
        reply[13] = last_failure;
        return 20;
    }
    uint8_t rlen = clock_command(&clock_state, cmd, len, reply, ms - arrival_ms);
    if (!reply[1] && (cmd[0] == 0x41 || cmd[0] == 0x44 || cmd[0] == 0x45 || cmd[0] == 0x4f)) {
        refresh_request = cmd[0];
        // Dispatch once the BLE acknowledgement is queued. A following
        // status request must observe the completed paint or its error.
        repaint_due = 1u;
        return rlen;
    }
    schedule_next_wake();
    return rlen;
}

static void board_hardware_init(void)
{
    static const pin_config_t debug_pins[] = {
        { PIN_NFC_SCL, { PINMUX_JTAG_MODE_CFG }, PMU_PIN_MODE_PU, PMU_PIN_DRIVER_CURRENT_NORMAL },
        { PIN_NFC_SDA, { PINMUX_JTAG_MODE_CFG }, PMU_PIN_MODE_PU, PMU_PIN_DRIVER_CURRENT_NORMAL },
    };
    static const pin_config_t nfc_pins[] = {
        { PIN_NFC_EN,  { PINMUX_PAD19_GPIO_MODE_CFG }, PMU_PIN_MODE_PP, PMU_PIN_DRIVER_CURRENT_NORMAL },
        { PIN_NFC_IRQ, { PINMUX_PAD2_GPIO_MODE_CFG },  PMU_PIN_MODE_PD, PMU_PIN_DRIVER_CURRENT_NORMAL },
    };

    drv_pmu_jtag_enable(true);
    drv_pin_init(debug_pins, sizeof(debug_pins) / sizeof(debug_pins[0]));
    /* Main loop explicitly limits pm_sleep_check() before pm_sleep(). */
    pm_sleep_enable(false);
    drv_gpio_control(OM_GPIO0, GPIO_CONTROL_CLK_ENABLE, NULL);
    led_idle();
    drv_gpio_write(OM_GPIO0, 1u << PIN_LED_G, GPIO_LEVEL_LOW);
    om_boot_stage = 1u;

    drv_pmu_select_32k(PMU_32K_SEL_RC);
    drv_pmu_dcdc_enable(true);
    drv_gpio_write(OM_GPIO0, 1u << PIN_NFC_EN, GPIO_LEVEL_LOW);
    drv_gpio_set_dir(OM_GPIO0, 1u << PIN_NFC_EN, GPIO_DIR_OUTPUT);
    drv_gpio_set_dir(OM_GPIO0, 1u << PIN_NFC_IRQ, GPIO_DIR_INPUT);
    drv_pin_init(nfc_pins, sizeof(nfc_pins) / sizeof(nfc_pins[0]));
    om_boot_stage = 2u;

    panel_init_pins();
    panel_bind_hooks(now_ms, pump_ble_events);

    drv_sf_enable(OM_SF, 0);

}

int main(void)
{
    struct ob_stack_param stack_param = {
        .max_connection       = OB_LE_HOST_CONNECTION_NB,
        .max_ext_adv_set      = OB_LE_HOST_ADV_SET_NUM,
        .max_att_mtu          = OB_LE_HOST_ATT_MTU,
        .max_gatt_serv_num    = OB_LE_HOST_MAX_GATT_SERV_NUM,
        .max_gatt_write_cache = OB_LE_HOST_ATT_WRITE_CACHE_SIZE,
        .smp_sc_support       = false,
        .max_user_event_num   = 1u,
    };

    board_hardware_init();
    drv_wdt_init(0);
    om_boot_stage = 3u;
    drv_rf_init();
    om_boot_stage = 4u;
    evt_init();
    evt_timer_init();
    om_boot_result = nvds_init(0u);
    om_boot_stage = 5u;
    uint32_t stack_status = omble_init(&stack_param);
    om_boot_result = stack_status;
    om_boot_stage = 6u;

    /* Reset_Handler masks IRQs. Unmask once the radio and its handlers exist. */
    __enable_irq();
    if (stack_status == OB_ERROR_NO_ERR) {
        om_boot_result = radio_init(on_ble_command, now_ms);
        om_boot_stage = 7u;
    }

    if (om_boot_result == OB_ERROR_NO_ERR) {
        evt_timer_set(&rgb_timer, 180u, EVT_TIMER_ONE_SHOT, led_off, NULL);
    } else {
        drv_gpio_write(OM_GPIO0, 1u << PIN_LED_G, GPIO_LEVEL_HIGH);
        drv_gpio_write(OM_GPIO0, 1u << PIN_LED_B, GPIO_LEVEL_LOW);
    }

    clock_init(&clock_state);
    clock_state.temperature = read_temperature_c;
    clock_state.voltage_mv  = read_battery_mv;
    if (om_boot_result == OB_ERROR_NO_ERR) om_boot_stage = 8u;

    (void)now_ms();
    while (1) {
        drv_wdt_keep_alive();
        evt_schedule();
        radio_poll();
        if (repaint_due) {
            repaint_due = 0;
            run_clock_tick();
        }
        OM_CRITICAL_BEGIN();
        const uint32_t before = now_ms();
        if (!window_done && before >= SWD_WINDOW_MS) window_done = 1;
        const int can_sleep = window_done && om_boot_stage == 8u &&
            !debugger_attached() && !radio_connected() && !rgb_active &&
            !repaint_due && !refresh_request;
        if (!evt_get_all() && !repaint_due) {
            /* Respect the SDK's BLE, timer and peripheral vetoes. Cap the
             * result here: DEEP_SLEEP can stop the 32 kHz clock entirely. */
            pm_status_t mode = pm_sleep_check();
            if (mode > PM_STATUS_IDLE)
                mode = can_sleep ? PM_STATUS_SLEEP : PM_STATUS_IDLE;
            if (!evt_get_all()) {
                pm_sleep(mode);
                if (mode == PM_STATUS_SLEEP) {
                    last_sleep_ms = now_ms() - before;
                    ++sleep_returns;
                }
            }
        }
        OM_CRITICAL_END();
    }
}
