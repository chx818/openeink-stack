#ifndef ZKC21V_RADIO_H
#define ZKC21V_RADIO_H

#include <stdint.h>

typedef uint8_t (*radio_cmd_handler_t)(const uint8_t *cmd, uint8_t len, uint8_t *reply, uint32_t arrival_ms);

uint32_t radio_init(radio_cmd_handler_t handler, uint32_t (*now_ms)(void));
extern volatile uint32_t om_adv_status;
void radio_poll(void);
void radio_notify(const uint8_t *data, uint8_t len);
const uint8_t *radio_mac(void);
const char *radio_name(void);
uint8_t radio_connected(void);

#endif /* ZKC21V_RADIO_H */
