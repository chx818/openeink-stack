# 2.13-inch multifunction firmware (M3C)

The clock continues to render locally after one successful time synchronization. The included independent `m3-clock.html` supports the existing card, style, calendar, image and widget commands. Both the CC2640 212 × 104 and TLSR8359 250 × 122 variants use the M3C protocol below.

## Firmware and preserved data

CC2640 uses `firmware.hex` and `firmware.bin`. The binary is a 128 KiB padded image. The firmware linker reserves image sectors `0x1a000` and `0x1b000`, card sectors `0x1c000` and `0x1d000`, and the BLE nonvolatile sector `0x1e000`. Programming a padded binary with a full-chip erase would erase saved user data. An updater must preserve these sectors and the device's configuration data, using selective erase/programming or an existing backup-and-restore procedure. The HEX contains the compiled firmware and CCFG records.

The standalone build excludes all image, card and BLE nonvolatile sectors from HEX programming records. The SDK's BLE NV initializer remains in the linker/debug `firmware.out` artifact. Use the distributed HEX or a storage-preserving BIN updater for firmware programming.

TLSR8359 uses `m3-tlsr8359-clock.bin`. It includes the existing Telink header and trailing CRC32. Card sectors remain `0x70000` and `0x71000`, image sectors remain `0x72000` and `0x73000`, and the factory MAC page remains `0x76000`. Update only the firmware image range and retain the existing data sectors and MAC page.

### Differential content updates

The S3 uses one firmware profile for clocks, static canvases, widgets and weather. Existing M3C tools can continue to issue five-byte commands. Bit 7 in byte 3 of the `0x4c` reply advertises an optional sixth byte (value 1) on `0x44` and `0x50`. It permits a differential content update. Omit it for legacy tags. The tag reports the actual waveform through `0x55`.

Classic cards read the old black plane from the previous card and its last displayed time and temperature. Before an eligible canvas replacement, the renderer streams the composed old black plane through a small buffer into disposable scratch storage and verifies each block. The CC2640 linker reserves `0x19000`. TLSR8359 uses `0x74000` only if erased or marked as owned by this application. The scratch page cannot restore a canvas after power loss. Back up editable templates before replacing them.

The CRC of the new composed red plane must match the last successful full paint. A change in red, an unavailable previous plane, a quota or age limit, or a temperature veto on a content commit selects the full path. Autonomous minute updates keep their original temperature deferral. A one-byte `0x45` forces a full repaint of the active view without a new card generation. A confirmation can cross a minute boundary. Check unchanged identity and healthy flags, and verify the successful refresh count minus consecutive partials exceeds the count observed before the command.

CC2640 classic weather updates were tested on a 212 × 104 tag. The native 250 × 122 build and differential canvas replacements on both geometries were tested with simulated displays.

## Policy protocol

All successful replies are 20 bytes. Bytes 0 through 3 contain opcode, status zero, version 1 and status flags. Bit 0 means the last successful display baseline is known, bit 1 means a refresh failed, and bit 2 means a card upload is in progress. Bytes 17 through 19 contain `M3C`.

`0x53` reads the policy. Bytes 4 through 15 contain the policy below. Byte 16 contains policy protocol version 1.

| Policy byte | Meaning | Default |
| --- | --- | --- |
| 0 | Format version, must equal 1 | 1 |
| 1 | Flags, bit 0 autonomous, bit 1 night interval, bit 2 temperature guard | 5 |
| 2 | Day interval in minutes, 1 through 60 | 1 |
| 3–4 | Maximum full-refresh age in minutes, little-endian, 1 through 1440 | 60 |
| 5–6 | Successful partial-refresh quota, little-endian, 0 through 1440, zero disables count quota | 59 |
| 7 | Night start hour, 0 through 23 | 23 |
| 8 | Night end hour, 0 through 23 | 7 |
| 9 | Night interval in minutes, 1 through 60 | 60 |
| 10 | Minimum partial-refresh temperature, signed Celsius | 10 |
| 11 | Maximum partial-refresh temperature, signed Celsius | 45 |

Unknown flag bits and a minimum temperature greater than the maximum are rejected. The night start is inclusive and the end is exclusive. A window can cross midnight. Equal start and end hours give an empty night window. The default flags enable autonomous refresh and the temperature guard. The night interval becomes active when bit 1 is enabled.

`0x54` writes the policy in a single 17-byte packet consisting of opcode, policy12 and standard CRC32 little-endian over policy12. Its successful reply has the same policy readback layout as `0x53`. An identical policy succeeds without a flash write or revision increment. A policy write during a staged card, style or image transfer returns busy.

The policy and its revision use a CRC-protected suffix after the existing card and style payload in each card sector. A transaction writes the inactive card payload and suffix, verifies them, and publishes the existing card header last. The legacy card header, card payload, style payload and their CRC rules retain their formats. A record from an earlier firmware without a valid policy suffix loads the defaults. Subsequent card and style commits preserve the policy.

## Runtime telemetry and display verification

`0x55` reads the following fields. Queries have no flash side effects.

| Reply byte | Meaning |
| --- | --- |
| 4 | Last successful mode, 0 unknown, 1 full, 2 partial |
| 5–6 | Successful partials since the last successful full refresh, little-endian |
| 7–10 | Total successful refreshes in this boot, little-endian |
| 11–14 | CRC32 of the currently committed card payload, little-endian |
| 15–16 | Persisted policy revision, little-endian |

The counters and last successful mode reset on boot. Failed and temperature-deferred attempts retain their previous counter values. Only a successful full refresh resets the partial count. The policy revision increments on each changed policy and wraps from 65535 to 1.

The card CRC covers exactly `CARD_SIZE` bytes, 1264 on CC2640 and 1728 on TLSR8359. It changes when flash content commits. A successful `0x44` ACK confirms that commit. To confirm the display update, capture the previous successful-refresh counter, then poll `0x55` until `(flags & 3) == 1`, the card CRC matches the desired payload, and the successful-refresh counter has increased. A changed count also confirms that a refresh occurred when the desired payload matches a previously committed card.

If the card CRC already matches and the display has failed, a `0x41` synchronization clears the retry delay and requests recovery through the normal paint path. This allows recovery without uploading the same flash payload again. A same-minute synchronization with a valid display baseline leaves the frame in place.

The existing `0x4c` reply continues to report current battery millivolts, current temperature, failure count, retry delay, deferred state, last displayed temperature and clock correction. In `0x40`, time is set when seconds differs from `0xffffffff`. Its known flag describes the display baseline.

## Scheduling and hardware constraints

Day and night intervals are evaluated against the last displayed local minute. Displaying changed content and explicit refresh commands remain available when autonomous refresh is disabled. A full refresh occurs at the next scheduled paint once the full-age interval or partial quota is reached. The renderer also uses a full refresh when the hour changes, when red content can change, when the date-only view changes day, and whenever the previous display baseline is unavailable. These requirements can cause a full refresh sooner than the configured maximum age.

The configurable temperature guard defers partial refreshes outside the requested inclusive range. It checks the sensor after panel preparation. TLSR8359 retains its existing physical partial-refresh range of 10 through 45 °C, which applies even when the policy guard is disabled or widened. CC2640 uses the configured policy guard with its existing chip-temperature sensor. A deferred partial leaves the successful display baseline and counters intact and retries on the next minute. Full refreshes retain the existing panel driver's temperature handling.

Local time and automatic clock-drift training retain their existing behavior. A power loss requires time synchronization again. Policy, styles, card data and image data persist across reboot.

## Local verification

Run from the workspace root.

```powershell
python cc2640/firmware/tools/test_clock.py
python cc2640/firmware/tests/browser_clock.py
python tlsr8359/test_native.py
python cc2640/firmware/tools/build_offline.py
```

The shared clock tests include 1,440 minute transitions, legacy card rollback, policy validation, every interrupted policy-write operation, policy retention across reboot and content commit, successful counters, same-minute synchronization, day and night schedules, full-age and partial-count quotas, temperature deferral, and queries with zero writes. Both browser replay suites compare the independent page against the actual C renderer on both display planes.

Build the gateway-capable artifacts with an explicit output directory.

```powershell
Set-Location cc2640/firmware
python tools/build_ti_cgt.py --panel m3 --standalone --output dist/m3-gateway-clock
Set-Location ../../tlsr8359
python build.py --clock --output dist/gateway-clock
```

### Read-only canvas identity (M3C revision extension)

On a successful 0x4D style read, bit 3 of byte 3 signals support for the one-byte 0x56 query. Use it only in view 2. Bytes 4–7, 8–11 and 12–15 contain the verified native canvas CRC32, generation and payload size in little-endian order. Byte 16 is 1. The CRC covers both planes, padding and 18 widget slots. Busy or invalid images are rejected. No flash write, refresh or time sync is performed. Older tags keep the previous protocol and must not receive this optional command.
