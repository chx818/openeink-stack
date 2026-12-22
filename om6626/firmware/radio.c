#include "radio.h"
#include "board.h"
#include "panel.h"

#include "om.h"
#include "om_driver.h"
#include "nvds.h"
#include "nvds_tags.h"
#include "omble.h"

#include <stdio.h>
#include <string.h>

#define CONN_INVALID        0xFFu
#define M3C_NOTIFY_ID       0x4Du

#define RX_QUEUE_DEPTH      4u
#define RX_MAX_LEN          244u
#define TX_QUEUE_DEPTH      8u
#define TX_MAX_LEN          20u

enum {
    IDX_GAP_SVC = 0,
    IDX_GAP_NAME_CHAR,
    IDX_GAP_NAME_VAL,
    IDX_GAP_APPE_CHAR,
    IDX_GAP_APPE_VAL,
};

enum {
    IDX_M3C_SVC = 0,
    IDX_M3C_CHAR,
    IDX_M3C_VAL,
    IDX_M3C_CCCD,
};

static uint8_t  s_mac[OB_GAP_ADDR_LEN];
static char     s_dev_name[16];
static uint16_t s_gap_handle;
static uint16_t s_m3c_handle;
static uint8_t  s_conn_idx = CONN_INVALID;
static uint8_t  s_ntf_enabled;
static uint8_t  s_tx_busy;
static uint8_t  s_adv_running;
static radio_cmd_handler_t s_handler;
static uint32_t (*s_now_ms)(void);
volatile uint32_t om_adv_status;

typedef struct {
    uint8_t len;
    uint8_t data[RX_MAX_LEN];
    uint32_t arrival_ms;
} rx_slot_t;

typedef struct {
    uint8_t len;
    uint8_t data[TX_MAX_LEN];
} tx_slot_t;

static rx_slot_t s_rx_q[RX_QUEUE_DEPTH];
static volatile uint8_t s_rx_head;
static volatile uint8_t s_rx_tail;

static tx_slot_t s_tx_q[TX_QUEUE_DEPTH];
static uint8_t s_tx_head;
static uint8_t s_tx_tail;

static const uint8_t uuid_gap_svc[2]    = { 0x00u, 0x18u };
static const uint8_t uuid_gap_name[2]   = { 0x00u, 0x2Au };
static const uint8_t uuid_gap_appe[2]   = { 0x01u, 0x2Au };
static const uint8_t gap_appearance[2]= { 0x00u, 0x00u };

static const uint8_t uuid_m3c_svc[16]   = { M3C_SVC_UUID_LE };
static const uint8_t uuid_m3c_chr[16]   = { M3C_CHR_UUID_LE };

static uint32_t fnv1a_32(const uint8_t *p, size_t n)
{
    uint32_t h = 2166136261u;
    for (size_t i = 0; i < n; i++) {
        h ^= p[i];
        h *= 16777619u;
    }
    return h;
}

static uint32_t init_device_identity(void)
{
    uint16_t len = OB_GAP_ADDR_LEN;
    uint8_t valid = 0u;

    memset(s_mac, 0, sizeof(s_mac));
    if (nvds_get(NVDS_TAG_BD_ADDRESS, &len, s_mac) == NVDS_OK && len == OB_GAP_ADDR_LEN) {
        uint8_t or_all = 0u, and_all = 0xFFu;
        for (size_t i = 0; i < OB_GAP_ADDR_LEN; i++) {
            or_all |= s_mac[i];
            and_all &= s_mac[i];
        }
        if (or_all != 0u && and_all != 0xFFu) {
            valid = 1u;
        }
    }

    if (!valid) {
        uint8_t uid[16];
        memset(uid, 0, sizeof(uid));
        drv_sf_read_uid_ex(OM_SF, 0, uid, sizeof(uid));
        uint32_t lo = fnv1a_32(uid, sizeof(uid));
        uint32_t hi = fnv1a_32(uid + 8, 8) ^ (lo >> 8);
        s_mac[0] = (uint8_t)(lo & 0xFFu);
        s_mac[1] = (uint8_t)((lo >> 8) & 0xFFu);
        s_mac[2] = (uint8_t)((lo >> 16) & 0xFFu);
        s_mac[3] = (uint8_t)((hi) & 0xFFu);
        s_mac[4] = (uint8_t)((hi >> 8) & 0xFFu);
        s_mac[5] = (uint8_t)((hi >> 16) & 0xFFu);
    }

    /* Static random address requires top two MSB bits = 11 */
    s_mac[5] = (uint8_t)((s_mac[5] & 0x3Fu) | 0xC0u);


#ifdef ZKC42_TEST
    snprintf(s_dev_name, sizeof(s_dev_name), "ZKC42V-%02X%02X%02X",
#else
    snprintf(s_dev_name, sizeof(s_dev_name), "ZKC21V-%02X%02X%02X",
#endif
             s_mac[2], s_mac[1], s_mac[0]);
    return ob_gap_addr_set(OB_ADV_ADDR_TYPE_RANDOM, s_mac);
}

static void start_advertising(void)
{
    static uint8_t adv_buf[31];
    static uint8_t scan_buf[31];
    uint8_t name_len = (uint8_t)strlen(s_dev_name);

    if (s_conn_idx != CONN_INVALID || s_adv_running) {
        return;
    }

    /* Flags (LE General Discoverable, BR/EDR Not Supported) + Complete Local Name */
    adv_buf[0] = 2u;
    adv_buf[1] = 0x01u;
    adv_buf[2] = 0x06u;
    adv_buf[3] = (uint8_t)(1u + name_len);
    adv_buf[4] = 0x09u;
    memcpy(&adv_buf[5], s_dev_name, name_len);

    /* Scan response: Complete 128-bit M3C Service UUID */
    scan_buf[0] = 17u;
    scan_buf[1] = 0x07u;
    memcpy(&scan_buf[2], uuid_m3c_svc, 16u);

    static ob_data_t adv_data = { adv_buf, 0 };
    static ob_data_t rsp_data = { scan_buf, 18u };
    adv_data.len = 5u + name_len;

    static ob_gap_addr_t dummy_peer = { OB_ADV_ADDR_TYPE_PUBLIC, {0} };
    static ob_adv_param_t param;
    memset(&param, 0, sizeof(param));
    param.prim_intv_min  = 320u;  /* 200 ms (0.625 ms units) */
    param.prim_intv_max  = 400u;  /* 250 ms */
    param.adv_properties = OB_ADV_PROP_LEGACY_IND;
    param.own_addr_type  = OB_ADV_ADDR_TYPE_RANDOM;
    param.prim_ch_map    = OB_ADV_CH_ALL;
    param.peer_addr      = &dummy_peer;
    param.filter_policy  = OB_ADV_FILTER_NONE;
    param.prim_phy       = OB_ADV_PHY_1M;
    param.secd_phy       = OB_ADV_PHY_1M;
#ifdef ZKC42_TEST
    param.tx_pwr         = 4;
#else
    param.tx_pwr         = 0;
#endif
    param.timeout        = 0;
    param.local_addr     = s_mac;

    om_adv_status = ob_gap_adv_start(0u, &param, &adv_data, &rsp_data);
    if (om_adv_status == OB_ERROR_NO_ERR) {
        s_adv_running = 1u;
    }
}

static uint32_t register_services(void)
{
    static const ob_gatt_item_t gap_atts[] = {
        { ob_att_char_def, OB_UUID_16BIT, OB_ATT_PROP_READ, 0, 0 },
        { uuid_gap_name,   OB_UUID_16BIT, OB_ATT_PROP_READ, 0, 0 },
        { ob_att_char_def, OB_UUID_16BIT, OB_ATT_PROP_READ, 0, 0 },
        { uuid_gap_appe,   OB_UUID_16BIT, OB_ATT_PROP_READ, 0, 0 },
    };
    static const ob_gatt_serv_t gap_serv = {
        uuid_gap_svc, OB_UUID_16BIT,
        sizeof(gap_atts) / sizeof(gap_atts[0]), gap_atts
    };

    static const ob_gatt_item_t m3c_atts[] = {
        { ob_att_char_def, OB_UUID_16BIT,  OB_ATT_PROP_READ, 0, 0 },
        { uuid_m3c_chr,    OB_UUID_128BIT, OB_ATT_PROP_WRITE | OB_ATT_PROP_WRITE_CMD | OB_ATT_PROP_NTF, 0, 0 },
        { ob_att_cccd_def, OB_UUID_16BIT,  OB_ATT_PROP_READ | OB_ATT_PROP_WRITE, 0, 0 },
    };
    static const ob_gatt_serv_t m3c_serv = {
        uuid_m3c_svc, OB_UUID_128BIT,
        sizeof(m3c_atts) / sizeof(m3c_atts[0]), m3c_atts
    };

    uint32_t rc = ob_gatts_add_service(&gap_serv, &s_gap_handle);
    if (rc != OB_ERROR_NO_ERR) return rc;
    return ob_gatts_add_service(&m3c_serv, &s_m3c_handle);
}

static void tx_flush(void)
{
    if (s_conn_idx == CONN_INVALID || !s_ntf_enabled || s_tx_busy) {
        return;
    }
    if (s_tx_head == s_tx_tail) {
        return;
    }

    const tx_slot_t *slot = &s_tx_q[s_tx_tail];
    ob_gatts_hvx_t hvx = {
        OB_HANDLE_VALUE_NTF,
        (uint16_t)(s_m3c_handle + IDX_M3C_VAL),
        slot->data,
        slot->len,
        M3C_NOTIFY_ID,
    };

    if (ob_gatts_send_hvx(s_conn_idx, &hvx) == OB_ERROR_NO_ERR) {
        s_tx_busy = 1u;
        s_tx_tail = (uint8_t)((s_tx_tail + 1u) % TX_QUEUE_DEPTH);
    }
}

void radio_notify(const uint8_t *data, uint8_t len)
{
    if (s_conn_idx == CONN_INVALID || !s_ntf_enabled || !data || !len) {
        return;
    }
    if (len > TX_MAX_LEN) {
        len = TX_MAX_LEN;
    }
    uint8_t next = (uint8_t)((s_tx_head + 1u) % TX_QUEUE_DEPTH);
    if (next == s_tx_tail) {
        /* Drop oldest pending notification if queue saturates */
        s_tx_tail = (uint8_t)((s_tx_tail + 1u) % TX_QUEUE_DEPTH);
    }
    s_tx_q[s_tx_head].len = len;
    memcpy(s_tx_q[s_tx_head].data, data, len);
    s_tx_head = next;
    tx_flush();
}

static void enqueue_rx(const uint8_t *data, uint16_t len)
{
    if (!data || len == 0u || len > RX_MAX_LEN) {
        return;
    }
    uint8_t next = (uint8_t)((s_rx_head + 1u) % RX_QUEUE_DEPTH);
    if (next == s_rx_tail) {
        return;
    }
    s_rx_q[s_rx_head].arrival_ms = s_now_ms();
    s_rx_q[s_rx_head].len = (uint8_t)len;
    memcpy(s_rx_q[s_rx_head].data, data, len);
    s_rx_head = next;
}

static void ble_evt_cb(uint16_t evt_id, const omble_evt_t *evt)
{
    switch (evt_id) {
        case OB_GAP_EVT_CONNECTED: {
            s_conn_idx = evt->gap.conn_idx;
            s_adv_running = 0u;
            s_ntf_enabled = 0u;
            s_tx_busy = 0u;
            s_tx_head = s_tx_tail = 0u;
            s_rx_head = s_rx_tail = 0u;
            /* Request fast connection interval (15..30 ms) for rapid chunked uploads */
            ob_gap_conn_params_t params = { 12u, 0u, 500u };
            ob_gap_conn_param_update(s_conn_idx, &params);
            break;
        }
        case OB_GAP_EVT_DISCONNECTED:
            s_conn_idx = CONN_INVALID;
            s_ntf_enabled = 0u;
            s_tx_busy = 0u;
            s_tx_head = s_tx_tail = 0u;
            s_rx_head = s_rx_tail = 0u;
            s_adv_running = 0u;
            start_advertising();
            break;

        case OB_GAP_EVT_ADV_STATE_CHANGED:
            if (evt->gap.adv_state_changed.state == OB_GAP_ADV_ST_STARTED) {
                s_adv_running = 1u;
            } else {
                s_adv_running = 0u;
                if (s_conn_idx == CONN_INVALID &&
                    evt->gap.adv_state_changed.state != OB_GAP_ADV_ST_STOPPED_BY_USER) {
                    start_advertising();
                }
            }
            break;

        case OB_GATTS_EVT_READ_REQ: {
            const ob_gatts_evt_read_req_t *req = &evt->gatt.read_req;
            if (req->att_hdl == s_gap_handle + IDX_GAP_NAME_VAL) {
                ob_gatts_read_response(evt->gatt.conn_idx, OB_GATT_ERR_NO_ERROR,
                                       (const uint8_t *)s_dev_name, (uint16_t)strlen(s_dev_name));
            } else if (req->att_hdl == s_gap_handle + IDX_GAP_APPE_VAL) {
                ob_gatts_read_response(evt->gatt.conn_idx, OB_GATT_ERR_NO_ERROR,
                                       gap_appearance, sizeof(gap_appearance));
            } else if (req->att_hdl == s_m3c_handle + IDX_M3C_CCCD) {
                uint8_t cccd[2] = { s_ntf_enabled ? 1u : 0u, 0u };
                ob_gatts_read_response(evt->gatt.conn_idx, OB_GATT_ERR_NO_ERROR,
                                       cccd, sizeof(cccd));
            } else {
                ob_gatts_read_response(evt->gatt.conn_idx, OB_GATT_ERR_READ_NOT_PERMITTED, NULL, 0u);
            }
            break;
        }

        case OB_GATTS_EVT_WRITE_REQ: {
            const ob_gatts_evt_write_req_t *req = &evt->gatt.write_req;
            if (req->att_hdl == s_m3c_handle + IDX_M3C_CCCD) {
                ob_gatts_write_response(evt->gatt.conn_idx, OB_GATT_ERR_NO_ERROR);
                s_ntf_enabled = (req->len >= 1u && (req->data[0] & 0x01u)) ? 1u : 0u;
                tx_flush();
            } else if (req->att_hdl == s_m3c_handle + IDX_M3C_VAL) {
                ob_gatts_write_response(evt->gatt.conn_idx, OB_GATT_ERR_NO_ERROR);
                enqueue_rx(req->data, req->len);
            } else {
                ob_gatts_write_response(evt->gatt.conn_idx, OB_GATT_ERR_WRITE_NOT_PERMITTED);
            }
            break;
        }

        case OB_GATT_EVT_TX_COMPLETE:
            if (evt->gatt.tx_complete.id == M3C_NOTIFY_ID) {
                s_tx_busy = 0u;
                tx_flush();
            }
            break;

        default:
            break;
    }
}

uint32_t radio_init(radio_cmd_handler_t handler, uint32_t (*now_ms)(void))
{
    s_handler = handler;
    s_now_ms = now_ms;
    uint32_t rc = init_device_identity();
    if (rc != OB_ERROR_NO_ERR) return rc;
    rc = ob_event_callback_reg(ble_evt_cb);
    if (rc != OB_ERROR_NO_ERR) return rc;
    rc = register_services();
    if (rc != OB_ERROR_NO_ERR) return rc;
    start_advertising();
    return om_adv_status;
}

void radio_poll(void)
{
    tx_flush();

    /* Never start another blocking EPD/flash command while panel wait is active */
    if (panel_is_busy_waiting()) {
        return;
    }

    if (s_rx_tail != s_rx_head && s_handler) {
        uint8_t cmd[RX_MAX_LEN];
        uint8_t len = s_rx_q[s_rx_tail].len;
        uint32_t arrival_ms = s_rx_q[s_rx_tail].arrival_ms;
        memcpy(cmd, s_rx_q[s_rx_tail].data, len);
        s_rx_tail = (uint8_t)((s_rx_tail + 1u) % RX_QUEUE_DEPTH);

        uint8_t reply[TX_MAX_LEN];
        memset(reply, 0, sizeof(reply));
        uint8_t rlen = s_handler(cmd, len, reply, arrival_ms);
        if (rlen > 0u) {
            radio_notify(reply, rlen);
        }
    }
}

const uint8_t *radio_mac(void)
{
    return s_mac;
}

const char *radio_name(void)
{
    return s_dev_name;
}

uint8_t radio_connected(void)
{
    return s_conn_idx != CONN_INVALID;
}
