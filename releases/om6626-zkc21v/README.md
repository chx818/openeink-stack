# Clock Firmware for Zkong ZKC21V-N (OnMicro OM6626B 2.13" BWR)

SWD-enabled M3C firmware for the 2.13-inch **ZKC21V-N** (`OM6626B` + `122x250` SSD1680-compatible BWR display), compatible with the `eink-mcp-gateway` ESP32-S3 gateway and Web Bluetooth M3 Clock UI (`250x122` landscape / `BIG` layout, `CARD_SIZE = 1728`, `0x20` capability flag).

Open `m3-clock.html` and select the matching ZKC21V device. Each battery change requires a fresh time sync. The RGB controls appear when the device reports OM26. Use the clock panel for the five text lines, calendar, combined clock/calendar, photo and live widgets. The gateway can read voltage, die temperature and display counters and configure the refresh policy.

## Hardware Map (ZKC21V-N panel record at `0x0A7000`)

| Signal | GPIO | Notes |
| --- | --- | --- |
| EPD_CS | GPIO22 (`0x16`) | Manual active-low SPI CS |
| EPD_RST | GPIO16 (`0x10`) | Active-low hardware reset |
| EPD_SCLK | GPIO15 (`0x0F`) | `SPI1_SCK` when powered on, output low at idle |
| EPD_MOSI | GPIO21 (`0x15`) | `SPI1_DO` when powered on, output low at idle |
| EPD_DC | GPIO20 (`0x14`) | `0 = command`, `1 = data` |
| EPD_BUSY | GPIO3 (`0x03`) | Active-high (`1 = busy`, `0 = idle`) |
| EPD_EN | GPIO7 (`0x07`) | Active-high panel power switch (`1 = on`, `0 = off`) |
| LED R / G / B | GPIO4 / 18 / 17 | Active-low RGB PWM, PAD4 idle as input-PU (BOOT strap) |
| NFC EN | GPIO19 | Held low (disabled) |

## Internal 1 MiB Flash Layout

| Address Range | Purpose | Status |
| --- | --- | --- |
| `0x001000..0x002FFF` | MBR0 / MBR1 | Update app entry only (`start=0x004000`, `len=172940`, `crc16=0xda7f`) |
| `0x003000..0x003FFF` | CPFT calibration data | **Untouched** |
| `0x004000..0x02E38B` | `zkc21v-m3c-app.bin` | Application (`172940` bytes, limit `282624`) |
| `0x0A6000..0x0A9FFF` | Stock ZKC pin config & image | **Untouched** |
| `0x0F0000..0x0F4FFF` | M3C persistent storage (5 x 4 KiB) | Slot 0 (`0x0F0000`), Slot 1 (`0x0F1000`), Canvas (`0x0F2000..0x0F3FFF`), Prev (`0x0F4000`) |
| `0x0FC000..0x0FFFFF` | NVDS / BKUP / CONF | **Untouched** |

## Build Summary

- Flash base: `0x00004000`
- App image size: `172940` bytes (`168.9 KiB`)
- App `om_crc16_ccitt(0)`: `0xDA7F`
- SWD pins stay configured. Each boot reserves 330 seconds before timed sleep is allowed. An active debugger, BLE connection, display update or PWM holds the MCU awake.
- Timed sleep keeps the 32 kHz clock. GPIO-only deep sleep is never selected. BLE command 0x57 reports uptime, timed sleep returns, last sleep duration (three little-endian uint32 values at offsets 4/8/12) and flags at byte 16 (bit 0 window elapsed, bit 1 debugger enabled).
- RAM allocation including RAM code, stack and heap: `41504` bytes (`40.5 KiB` of `80 KiB`)

## Rebuilding & Verifying

```powershell
python om6626/build.py
python om6626/test_native.py
```
