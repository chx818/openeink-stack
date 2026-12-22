# ESP32-S3 gateway outline (polling first, MQTT later)

The gateway is a dumb, reliable courier. All intelligence (what to show,
when, rendering, Chinese fonts) lives on the VPS + Muse side.

## Loop

1. Boot: join Wi-Fi, NTP sync (needed for TLS + local clock), load
   `known_versions` per display from NVS.
2. Every 30-60 s (or on wake): `POST /v1/gateway/poll`
   `{gateway_id, known_versions}` over HTTPS with the gateway's own
   bearer token (separate from Muse's MCP token; least privilege:
   poll + ack + fetch image only).
3. For each update: fetch rendered image for that display's exact
   resolution/colors, write it over BLE GATT to the tag, wait for the
   tag's refresh-complete indication, then `POST /v1/gateway/ack`
   `{display_id, applied_version, applied_hash, battery_pct}`.
4. If poll returns no updates: do nothing. E-ink holds its image for
   free; never refresh on a timer just to prove liveness.
5. Local clock: if a panel shows minutes, tick them locally from NTP/RTC
   with partial refresh. Do NOT round-trip Muse/VPS every minute;
   Muse only updates slow layers (date, calendar, weather, countdown).

## BLE side (Hanshow Stellar M3 / XL3, CC2640R2F — user's tags)

- The user's BLE refresh path already works, with BW fast partial
  refresh ≈ 1.4 s and no red partial refresh. The gateway's job is
  to execute the VPS-decided refresh_mode (partial_bw vs full) and
  report refresh_mode_used in the ACK.
- CC2640R2F limits: 128 KB flash, 20 KB RAM. The XL3 two-plane image
  is 30 KB, larger than RAM, so transfers must be chunked/streamed
  (tag-side external flash or panel RAM), with per-chunk flow control
  and resume after a dropped connection. The M3 image (≈7.6 KB) is
  small but should use the same chunked path for uniformity.
- Image format depends on the tags' current firmware (ATC BLE OEPL
  vs custom protocol) — confirm before coding the encoder. Keep the
  encoder in one module so the VPS contract (planes + version + hash
  + refresh_mode) does not change.
- Handle tag sleep/advertising intervals: scan windows must tolerate
  infrequent advertisements; queue updates per tag, never block the
  whole loop on one offline tag.
- Minute clock: tick locally with BW partial refresh (1.4 s is fine
  for minutes). Do not attempt a seconds display.

## Failure behavior

- VPS unreachable: keep showing last image, retry with backoff, show a
  small stale marker only after a long outage (optional).
- BLE write fails: do not ACK; next poll retries the same version.
- Power: gateway on USB/mains; tags on battery. Report battery in ACK
  so Muse can warn before a tag dies silently.
