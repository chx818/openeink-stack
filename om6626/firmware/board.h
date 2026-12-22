#ifndef ZKC21V_BOARD_H
#define ZKC21V_BOARD_H

#include <stdint.h>

/*
 * ZKC21V-N hardware pinout verified from om6626b-1mb-16de153a5b2b.bin @ 0x0A7000:
 *   Pin record: 16 FF 10 0F 15 14 03 07
 *   [CS, BS, RST, SCLK, MOSI, DC, BUSY, EN]
 */
#define PIN_EPD_CS      22u
#define PIN_EPD_RST     16u
#define PIN_EPD_SCLK    15u
#define PIN_EPD_MOSI    21u
#define PIN_EPD_DC      20u
#define PIN_EPD_BUSY     3u
#define PIN_EPD_EN       7u

/* ZKC21V RGB LEDs (active low; PAD4 is also BOOT strap so keep idle/input-PU early) */
#define PIN_LED_R        4u
#define PIN_LED_G       18u
#define PIN_LED_B       17u

/* ZKC21V NFC front-end (unused; keep power enable low) */
#define PIN_NFC_SCL      0u
#define PIN_NFC_SDA      1u
#define PIN_NFC_IRQ      2u
#define PIN_NFC_EN      19u

/* 2.13" SSD1680-compatible BWR display (physical 128x250, visible 122x250) */
#define PANEL_WIDTH_BYTES   16u
#define PANEL_HEIGHT        250u
#define PANEL_PLANE_BYTES   (PANEL_WIDTH_BYTES * PANEL_HEIGHT) /* 4000 bytes */

/*
 * Internal 1 MiB Flash layout (0x001000..0x002FFF MBR, 0x003000..0x003FFF CPFT,
 * 0x004000..0x0A5FFF App, 0x0A6000..0x0A9FFF ZKC factory/stock, 0x0FC000..0x0FFFFF NVDS):
 * Five dedicated 4 KiB sectors in 0x0F0000..0x0F4FFF for M3C persistence.
 */
#define FLASH_SECTOR_BYTES  4096u
#define CARD_BASE           0x0F0000u   /* 2 sectors: slot 0 @ 0x0F0000, slot 1 @ 0x0F1000 */
#define IMAGE_BASE          0x0F2000u   /* 2 sectors: 0x0F2000..0x0F3FFF (8144 B photo/canvas) */
#define PREVIOUS_BASE       0x0F4000u   /* 1 sector:  0x0F4000..0x0F4FFF (4080 B previous BW/Red) */

/* BLE GATT 128-bit UUIDs (little-endian byte order for omble) */
#define UUID_BYTES(lo) \
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0xb0, \
    0x00, 0x40, 0x51, 0x04, (uint8_t)(lo), (uint8_t)((lo) >> 8), 0x00, 0xf0

#define M3C_SVC_UUID_LE     UUID_BYTES(0xfff0u)
#define M3C_CHR_UUID_LE     UUID_BYTES(0xfff1u)

#endif /* ZKC21V_BOARD_H */
