# Gateway-enabled standalone 2.13-inch clocks

The clock channel serves policy, local wall time, text cards and tag telemetry for compatible autonomous firmware. VPS endpoints use the existing bearer tokens, rate limits and gateway ownership rules. The S3 local editor uses the gateway's own management login. The legacy desired-frame, image, asset-pack and ACK endpoints retain their behavior.

## Enrollment

`POST /v1/gateway/displays` accepts the optional boolean `tag_clock` with a gateway token.

```json
{"display_id":"desk-m3","kind":"m3","tag_clock":true}
```

An explicitly enrolled new 2.13-inch clock receives `local_clock=true` and the default `m3_clock` template. An existing dynamically registered 2.13-inch screen can receive this setting when it has no saved template binding. Existing explicit bindings are preserved. `tag_clock=true` requires `kind=m3`. Omitting the field preserves the existing registration behavior.

## Gateway synchronization

`POST /v1/gateway/clock` requires a gateway token belonging to the display.

```json
{
  "display_id":"stellar-m3",
  "width":212,
  "height":104,
  "telemetry":{
    "sampled_at":1797566400,
    "local_seconds":850118400,
    "battery_mv":2950,
    "temperature_c":22,
    "last_refresh_mode":"partial_bw",
    "partial_count":5,
    "successful_refresh_count":300,
    "card_crc32":4294967295,
    "policy_revision":512,
    "time_known":true
  },
  "config":{"sync_interval_seconds":21600}
}
```

`telemetry` and `config` are optional. A telemetry object requires every documented field and rejects unknown fields. `sampled_at` is a Unix timestamp. `local_seconds` is the tag's local wall time since January 1, 2000. Battery and temperature accept null when unavailable. Mode accepts `unknown`, `full` and `partial_bw`. Policy revision and partial count are unsigned 16-bit integers. Local seconds, successful refresh count and card CRC are unsigned 32-bit integers. Battery accepts 0 through 65535 mV and temperature accepts −128 through 127°C. An older sample cannot replace a newer stored sample. Reception time is stored independently from sample time.

The gateway can merge a configuration update for its own display using the same validation as the Muse configuration endpoint. An invalid request has no configuration or telemetry side effects.

The response contains `ok`, `server_time` as Unix time, `local_seconds` using the server's configured timezone, `config`, `card`, `telemetry` and `telemetry_received_at`. Configuration includes both the named `policy` object and its 12-byte `policy_b64` encoding. A card contains the following fields.

```json
{"data_b64":"...","crc32":123456789,"hash":"0123456789abcdef","expires_at":null}
```

CRC32 is unsigned IEEE CRC32 of the decoded card. Hash is the first 16 hexadecimal characters of SHA-256 of the same bytes. An active expiring overlay adds `fallback_card` with the same shape and a null expiry. The gateway must cache that fallback alongside the active card and restore it when the active card's Unix expiry passes, including while offline. The fallback reflects the authoritative base content at synchronization time. Subsequent day-plan or weather changes require another synchronization.

The physical panel supplied by the gateway must be 212×104 or 250×122. Legacy server configuration can retain its existing M3 canvas dimensions. The card request selects the physical card geometry. The display must support the clock protocol and use the `m3_clock` template binding. Another explicit template returns HTTP 409 and remains saved.

## Configuration

`POST /v1/clock/config` requires a Muse token.

```json
{
  "display_id":"stellar-m3",
  "config":{
    "sync_interval_seconds":21600,
    "telemetry_interval_seconds":1800,
    "policy":{
      "autonomous_enabled":true,
      "night_enabled":false,
      "temp_guard":true,
      "interval_minutes":1,
      "full_interval_minutes":60,
      "max_partials":59,
      "night_start_hour":23,
      "night_end_hour":7,
      "night_interval_minutes":60,
      "min_temp":10,
      "max_temp":45
    }
  }
}
```

Every configuration field is optional and merges with the stored configuration. The values above are the defaults. Boolean fields require JSON booleans. Synchronization and telemetry intervals accept integer seconds from 60 through 604800. Normal and night refresh intervals accept 1 through 60 minutes. Full-refresh interval accepts 1 through 1440 minutes. Maximum partials accepts 0 through 1440, with zero disabling that limit. Night hours accept 0 through 23. Temperature bounds accept integer Celsius values from −40 through 85 and require `min_temp < max_temp`. Unknown fields are rejected.

The policy wire representation is 12 bytes.

| Offset | Encoding | Value |
| --- | --- | --- |
| 0 | uint8 | Version 1 |
| 1 | uint8 flags | Autonomous bit 0, night bit 1, temperature guard bit 2 |
| 2 | uint8 | Normal interval in minutes |
| 3 | uint16 little-endian | Full interval in minutes |
| 5 | uint16 little-endian | Maximum partials |
| 7 | uint8 | Night start hour |
| 8 | uint8 | Night end hour |
| 9 | uint8 | Night interval in minutes |
| 10 | int8 | Minimum temperature |
| 11 | int8 | Maximum temperature |

The default bytes are `01 05 01 3c 00 3b 00 17 07 3c 0a 2d`.

## Read-only state

`GET /v1/clock/<display_id>` accepts a Muse token or a read-only monitor token scoped to the display's gateway. It returns defaults even before the first clock synchronization, provided the compatible display is registered. An unknown display returns HTTP 404.

The response contains `ok`, `display_id`, `server_time`, `config`, `config_updated_at`, `telemetry`, `telemetry_received_at` and `layout`. Timestamps are Unix values or null before the first update. `layout` contains `supported`, `template_id` and `reason`. A custom or other non-clock binding reports `supported=false` with an explanation. Configuration reads and writes perform no BLE operation. Each compatible display entry in the existing display state response also contains this object under `clock`.

## Card layout and content

Each region is row-major, MSB-first black ink with a one bit representing black. Empty pixels and final padding bytes are zero. Regions concatenate without headers.

| Panel | Weather regions | Bottom regions | Total bytes |
| --- | --- | --- | --- |
| 212×104 low resolution | Three 64×15 regions, offsets 0, 120 and 240 | Two 200×18 regions, offsets 360 and 810 | 1264, including four final zero bytes |
| 250×122 high resolution | Three 80×17 regions, offsets 0, 170 and 340 | Two 232×21 regions, offsets 510 and 1119 | 1728 |

Weather regions contain `weather_condition`, `temp_range` and `weather_extra`. Bottom regions contain `next_line` and `note_line` when supplied, falling back to `task_line`. Low-resolution weather uses the renderer's 12-pixel font. High-resolution weather and all bottom rows use its 16-pixel font. Configured pixel fonts are reused through `renderer._font`. Text uses a single row and truncates with an ellipsis to fit the available width. Date and clock digits remain owned by the tag firmware.

Every request resolves current weather, day-plan inputs, configured semantic slots and active overlays through the template service. Previous desired snapshots never supply card text. Notice overlays replace the two bottom rows until their expiry. Expiring `m3_clock` slot overlays can replace weather and bottom content. The fixed firmware card geometry supports the built-in `m3_clock` layout. Arbitrary custom layout elements and font styles require a separate firmware/layout contract.

Telemetry is saved separately from legacy applied-version and ACK state. Reporting a successful autonomous refresh updates the clock telemetry without advancing a desired-frame version or modifying legacy refresh counters.

## S3 clock guard and weather replay

S3 management reports `clock_guard_version=1`. The web UI uses the existing authenticated, CSRF-protected management endpoint. A card operation carries the displayed `clock_snapshot`. The gateway compares the device ID, BLE address, dimensions, stored generation, card CRC32 and style CRC32. These values detect stale state. They do not authenticate a BLE peripheral or reconstruct unknown graphics.

The S3 reads all four `0x4D` style pages and checks their page numbers and generation before interpreting the view. A new write requires a matching baseline, a classic view and an idle transfer. Policy changes also advance the generation. The gateway rechecks the baseline before BEGIN, checks the block counter on each reply, then checks the committed card, style, generation, display flags and successful refresh count. A missed COMMIT reply can be recovered by polling status. A broken connection can require another inspection. The existing protocol cannot perform atomic compare-and-swap across multiple independent writers.

- **Read sensors** sends queries. The dedicated sync command additionally requests time synchronization. Existing scheduled work can run independently.
- **Check weather copy** validates the current non-expiring CC2640 cache, tests a temporary file, checks the digest, composes both weather states and restores the original bytes in memory. It sends no tag commands.
- **Pause VPS delivery** stops automatic VPS card and policy writes. For a matching default CC2640 style and a verified unexpired base without an overlay, the S3 retains a device-specific copy in LittleFS. The local copy contains the displayed text as pixels. Treat device storage as private. The first upgrade can retain the previous managed mode when the first healthy classic snapshot matches the verified cache.
- **Weather demo**, **warning demo**, **clear test warning** and **restore** are explicit manual tests on known CC2640 cards. They can trigger full refreshes. The first row combines a condition and current temperature with a four-pixel gap. The second holds the daily range. A test warning replaces the wind description in row three. Bytes 360–1263 remain unchanged. The demo font includes only the sample glyphs.
- **Enable VPS delivery** authorizes the current VPS card and refresh policy. Restore the original snapshot first if you need to see the pre-test text. When [S3 QWeather](qweather.zh-CN.md) is enabled on a classic CC2640 M3, the gateway merges local weather into the first 360 bytes of a validated VPS card and keeps the last 904 bytes for Muse content and padding. With weather off the VPS still supplies all five rows.

### Local template editor

See [screen layouts](screen-layouts.zh-CN.md) for the S3 layout version 2 API. Use `GET /api/layout?id=desk` to retrieve a verified classic card, a locally saved native clock canvas or a saved 400×300 layout. The five regions belong to the classic layout only. Branding and chip names do not select geometry. The VPS display object exposes `panel` with `size_in`, `width`, `height`, `resolution` and `source`. A clock report takes precedence over the configured image dimensions.

The visual designer shares its source with the offline preview. Use the native canvas mode for draggable widgets on either clock resolution. A single image slot is replaced on write. Export the editable source before applying a design. The classic card is retained for restoration. The local 400×300 layout is a static image. For optional pointer, touch, PNG and byte-level tests, install Python Playwright and Pillow with Chrome available, then run `python test/browser_canvas.py`.

### Legacy bottom-row editor

The following compatibility API applies until a five-region template is saved.

The S3 LAN management page uses HTTP Digest. Writes require the existing `X-Eink-CSRF` header. These endpoints are local to the gateway. They require no remote API token. A classic CC2640 M3 with a verified copy can preview both rows under VPS management. To apply local text, enable local independent operation for that display first. Returning control to the VPS allows it to replace both rows.

1. Check `clock_lines_version=1` in `GET /api/state`. Read the display's `line_version` and `line_crc`. An absent version means that a verified preview is unavailable.
2. Read `GET /api/clock/lines?id=desk`. A missing verified copy returns 409. The response contains `version`, `base` and `rows`. Require the version to match the state. Decode `base` from Base64 to 900 bytes of original pixels, 200×36 with a 25-byte stride, MSB first, one for black. Apply the two row specifications to reconstruct the current image. Compare its unsigned CRC32 to `line_crc`.
3. A row of `null` restores the original pixels for that row. An empty array clears it. Otherwise supply one to four objects with `text`, `gap` and `limit`. The gap precedes the text. All widths are pixels. Zero limit uses actual width. A positive limit reserves capacity for validation only. Text advances by its actual glyph widths. The sum of gaps and reserved widths must fit 200 pixels. Unknown glyphs block the edit.
4. Submit JSON to `POST /api/action` with `action` set to `clock_lines`, the display `id`, the original `line_version`, the proposed two-row bitmap's unsigned `line_crc`, and `config` containing both `rows`. To leave an already edited second row intact, send its existing specification. Only use `null` to select its original bitmap.
5. HTTP 202 means queued. Check the operation result in `/api/state` and wait for `clock_confirming` to clear. Read back the new layout and check its CRC. The gateway skips identical pixels. Changed pixels require a full card transfer and refresh. A reconnect can extend the confirmation time. Reload after a stale version or a conflicting edit.

### Development checks

Run from the gateway directory with Python, pyserial, cryptography, a native C++ compiler and Chrome. Build esp32s3_home first to install ArduinoJson. The optional tag replay also needs GCC, Pillow and the sibling CC2640 firmware checkout. Asset regeneration and native replays use the sibling cc2640 and tlsr8359 projects by default.

```text
python -m platformio run -e esp32s3_home
python -m unittest discover -s test -v
python test/browser_s3_clock.py
python test/browser_m3_lines.py
python make_m3_local.py --check
python test/replay_cc2640.py
python test/replay_tlsr8359.py
```

The sensor, transport and display simulations do not measure physical ghosting, energy consumption, radio reliability or the hardware impact of sudden power loss.
