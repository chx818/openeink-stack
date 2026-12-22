# M3 clock gateway prototype

The ESP32 connects to M3 `<M3-MAC>` using the tag transaction
protocol v1, and draws a 212x104 clock. Set time over COM6 with
`python set_time.py`. Display time is UTC+8. After ESP32 power loss or restart,
set time again; Wi-Fi and NTP are not configured.

The first update after startup or time setting is a full refresh. The first
successful update in each six-hour UTC period also uses a full refresh
(02:00, 08:00, 14:00, 20:00 UTC+8). Other updates use black/white differential
refresh. Both old and new full planes are transmitted; this is not a native
window-only transfer. A full refresh is also necessary if the tag's baseline
is unknown or does not match the gateway's retained revision and CRC.

The gateway holds the previous frame in RAM, verifies capabilities, geometry,
revision and both plane CRCs before a partial refresh, and changes its saved
baseline only after a matching commit acknowledgement. If a commit outcome is
uncertain, the next attempt is full. If a transaction is active, the gateway
does not overwrite it. There is no additional 60-second refresh interval.
If a transfer crosses into a
new minute before commit, it aborts the stale frame and retries. Transfer and
refresh still create display latency, and the minute can change during the
physical refresh itself.

On 2026-12-13 the tag's gateway-policy experimental firmware was confirmed
via CAPS. A full refresh and multiple partial refreshes completed using the
ESP32; the user confirmed the first partial updated the time and had acceptable
ghosting. About 23.5 seconds per partial included transfer and refresh before
the 60-second interval guard. The second test build with the interval guard
also completed a full update and a partial update. The six-hour rollover has
not yet been observed. The partial waveform remains experimental; some pink
ghosting has been observed, and long-term lifespan, power draw and temperature
behaviour remain unverified.
