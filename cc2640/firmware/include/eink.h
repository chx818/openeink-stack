/* Transport-independent display transactions; no framebuffer or heap. */
#ifndef EINK_H
#define EINK_H
#include <stdint.h>
#include <stddef.h>
#define EINK_PROTOCOL_MAJOR 1
#define EINK_PROTOCOL_MINOR 0
#define EINK_BLOCK 64
#define EINK_TIMEOUT_MS 30000u
#define EINK_MAX_PARTIAL 0u /* CAPS: 0 = no firmware quota; gateway owns refresh policy */
#define EK_MODE_PARTIAL 1u
#define EK_MODE_FLASH 2u
enum { EK_OK=0,EK_LENGTH=1,EK_UNSUPPORTED=2,EK_STATE=3,EK_REVISION=4,EK_ORDER=5,
 EK_CRC=6,EK_RED=7,EK_HARDWARE=8,EK_TIMEOUT=9,EK_LIMIT=10,EK_BUSY=11,EK_TRANSACTION=12 };
enum { EK_CAPS=0x30,EK_STATUS=0x31,EK_BEGIN=0x32,EK_DATA=0x33,EK_COMMIT=0x34,EK_ABORT=0x35 };
typedef struct { uint8_t id,partial,experimental;uint16_t width,height; } ek_profile;
typedef struct {
 void *context;
 int (*prepare)(void*,uint8_t mode);
 int (*write)(void*,uint8_t ram,uint16_t offset,const uint8_t*,uint8_t);
 int (*refresh)(void*,uint8_t mode);
 void (*off)(void*);
} ek_io;
typedef struct {
 ek_profile profile;ek_io io;
 uint32_t revision,bw_crc,red_crc,last_ms,crc_old,crc_new,crc_red,want_bw,want_red;
 uint16_t txid,next,last_offset,last_commit,partial_count;
 uint8_t known,active,mode,last_error,last_count,flash_available,last_packet[6+3*EINK_BLOCK],begin[16];
} ek_state;
extern const ek_profile ek_xl3n,ek_m3,ek_m3_experimental;
void ek_init(ek_state*,const ek_profile*,const ek_io*);
void ek_invalidate(ek_state*);
void ek_poll(ek_state*,uint32_t ms);
/* replies always <=20 bytes; serialized calls from one task only */
size_t ek_handle(ek_state*,const uint8_t*,size_t,uint8_t reply[20],uint32_t ms);
uint32_t ek_crc32(uint32_t running,const uint8_t*,size_t);
#endif
