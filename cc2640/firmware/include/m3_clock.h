#ifndef M3_CLOCK_H
#define M3_CLOCK_H
#include "eink.h"

#define CARD_SIZE 1264u
#define STYLE_SIZE 32u
#define STORE_SIZE (CARD_SIZE+STYLE_SIZE)
#define POLICY_SIZE 12u
#define POLICY_OFFSET (16u+STORE_SIZE)
#define CARD_RECORD_SIZE (POLICY_OFFSET+32u)
#define CLOCK_UNSET 0xffffffffu
#define TEMP_UNKNOWN (-128)
#define SKIP_PARTIAL (-2)
typedef struct {
    int (*temperature)(void);
    unsigned (*voltage_mv)(void);
    uint32_t retry_ms;
    uint32_t sync_epoch;
    int32_t rate_ppm, rate_remainder;
    uint8_t widgets[144], cadence;
    uint8_t image_ok, receiving_image;
    uint8_t staged_old, previous; /* 1 builtin card, 2 other slot, 3 saved canvas */
    uint32_t shown_red;
    uint16_t image_bytes;
    uint32_t image_crc;
    uint8_t anchored, staged, pending_style[STYLE_SIZE];
    uint8_t failures, deferred;
    int8_t shown_temp;
    uint32_t seconds, updated_ms, fraction_ms, displayed_minute;
    uint32_t generation, expected_crc, last_data_ms, failed_ms;
    uint16_t received;
    uint8_t slot, uploading, known, failed;
    uint8_t policy[POLICY_SIZE], last_mode;
    uint16_t policy_revision, partial_count;
    uint32_t refresh_count, full_minute;
} m3_clock;

/* Port functions. Only the inactive sector may be modified. */
const uint8_t *card_sector(unsigned slot);
int card_store(unsigned slot, unsigned offset, uint8_t *data, unsigned length);
/* Disposable prior black plane. Never used as a boot-time baseline. */
int previous_write(unsigned offset,uint8_t *data);
void previous_read(unsigned offset,uint8_t *data,unsigned n);
int image_write(unsigned offset,uint8_t *data);
void image_read(unsigned offset,uint8_t *data,unsigned n);
void clock_init(m3_clock *c);
void clock_advance(m3_clock *c, uint32_t ms);
uint32_t clock_wait_ms(const m3_clock *c);
uint8_t clock_command(m3_clock *c, const uint8_t *q, unsigned n,
                      uint8_t *reply, uint32_t latency_ms);
int clock_paint(m3_clock *c, const ek_io *io);
#endif
