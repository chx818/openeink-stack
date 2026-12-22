#pragma once
/* E31A routing inferred from original panel routines at 0x3d32c..0x3dce6.
 * Check continuity against the actual PCB before connecting the panel. */
#define PIN_RST  GPIO_PD4
#define PIN_DC   GPIO_PD7
#define PIN_BUSY GPIO_PA1
#define PIN_CS   GPIO_PB4
#define PIN_SCK  GPIO_PB5
#define PIN_DATA GPIO_PB6
#define PIN_PWR  GPIO_PB7
#define PWR_ACTIVE 0
#define BUSY_ACTIVE 1
#define CARD_BASE 0x70000u
#define CARD_SECTOR 4096u
#define CLOCK_VALUE 14
#define UUID_BYTES(lo) 0,0,0,0,0,0,0,0xb0,0,0x40,0x51,0x04,lo,0xff,0,0xf0

