#ifndef ZKC21V_PANEL_H
#define ZKC21V_PANEL_H

#include <stdint.h>

void panel_set_profile(uint8_t profile);
uint8_t panel_last_status(void);
uint16_t panel_busy_ms(void);
void panel_init_pins(void);
void panel_bind_hooks(uint32_t (*now_ms)(void), void (*idle_pump)(void));
uint8_t panel_is_busy_waiting(void);
void panel_sleep_now(void);

int panel_prepare(void *ctx, uint8_t partial);
int panel_write(void *ctx, uint8_t ram, uint16_t off, const uint8_t *p, uint8_t n);
int panel_refresh(void *ctx, uint8_t partial);
void panel_off(void *ctx);

#endif /* ZKC21V_PANEL_H */
