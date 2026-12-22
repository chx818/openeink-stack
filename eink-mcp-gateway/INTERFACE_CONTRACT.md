# Interface contract: Muse <-> VPS <-> ESP32 gateway <-> tags

This contract is implementer-agnostic: Muse, Codex, or the user can
build the VPS program against it and Muse's integration will work.
The reference prototype in `vps/` already implements the semantics
marked with (*).

## Roles: three tiers, Muse is deliberately the rarest

Token cost lives only in Muse (LLM) calls, so Muse is kept out of
every loop that rules can handle:

- **Tier 0 — ESP32 gateway (local rendering, no LLM)**:
  minute clock ticks, study-timer countdown (30 s cadence), M3 mode
  switching (timer / clock+next / night face), next-event minute
  counts. It composes M3 frames locally from a cached asset pack:
  VPS-pre-rendered text strips (date, labels, unit words) pasted
  with built-in digit glyphs and rectangle progress bars. No CJK
  font is needed on the gateway. It keeps working from cache if the
  VPS or Muse is unreachable.
- **Tier 1 — VPS rule engine (deterministic code, no LLM)**: date
  arithmetic (countdowns, calendar ring), schedule-strip states at
  period boundaries, hourly weather fetch with change thresholds
  (condition / rain / warning / >=2°C), XL3 frame rendering at event
  boundaries, daily 07:00 full refresh, ghosting counters, stale and
  battery bookkeeping. Implemented in `vps/rules.py` +
  `vps/assetpack.py` (tested).
- **Tier 2 — Muse (LLM, judgment only)**: writes the day plan once
  a day (piggybacked on the existing 21:40 homework-check turn, so
  marginal token cost is near zero), writes completion updates after
  study segments it already scored, reacts to exceptions
  (registration announcements, gateway offline, plan changes), and
  adjusts the weekly plan. Muse never renders minute frames, never
  polls weather, never moves calendar rings.
- **Tags**: Hanshow Stellar M3 (250x122 BWR) and XL3 (400x300 BWR),
  CC2640R2F. BW partial refresh ~1.4 s (user-measured); red requires
  full refresh. AA-powered. **Phase 1 is the M3 only** (user
  decision 2026-12-13); XL3 follows later. Each BLE connection
  takes ~20 s before the panel reacts (user-measured), so all
  updates are minute-granular and connections are scheduled ~22 s
  ahead of the minute boundary; there is no dynamic countdown
  display.
- **Sites**: this set lives in the user's office (`gw-office` /
  site `office`); a home set is planned later with its own gateway
  and token. Displays belong to one gateway; day plans are per
  site; gateways only see their own displays.
- **Time authority**: the VPS clock (NTP-disciplined) is the
  source of truth. Poll responses carry `server_time`; the gateway
  syncs its RTC from it (or NTP) and schedules everything from its
  own clock. Muse never controls time changes and is not
  responsible for night behavior (gateway-local `night_mode`
  config: `hourly` default, or `frozen`).

Daily refresh volume vs Muse calls: ~960 M3 minute partials and
~15 XL3 updates happen with zero Muse involvement; Muse writes
roughly 1 day plan + a few segment-completion updates per day.
If Muse is down, screens degrade gracefully: clock, schedule,
weather and countdowns keep running from the last day plan.

## Transport and auth (hard requirements)

Full security design: `codex-spec/SPEC.md` section 2. The service is
internet-facing and will be scanned; auth is not optional.

- HTTPS only, on a real domain, port 443. Muse's credential
  injection refuses plain http, bare IPs, and query-string tokens.
- `Authorization: Bearer <token>` header on every protected route.
  Tokens never appear in URLs or logs. Only public route:
  `GET /health` returning `{"ok": true}` with no data.
- Two separate tokens (>= 32 random bytes), disjoint scopes:
  - `muse_token`: day plan + content API (read/write desired
    state, read health).
  - `gateway_token`: gateway API only (poll, image fetch, asset
    pack, ACK). Cross-scope calls return 403; missing/invalid
    token returns 401 `{"ok": false, "error": "unauthorized"}`.
- Server stores only SHA-256 token hashes; constant-time compare.
  Rotation keeps two active hashes per scope (current + previous).
- Abuse controls: per-IP failed-auth limit (10/60 s -> 429), 64 KB
  body cap (413), strict validation (template allowlist, text
  fields <= 120 chars, unknown display -> 404, unknown fields ->
  400), write coalescing + hash dedupe against panel-wear spam,
  append-only audit log of writes and auth failures.
- No IP allowlisting: Muse egress and home IPs are not stable.
  256-bit tokens + TLS + rate limiting are the intended control.
- Provisioning: operator enters `muse_token` into Muse's secure
  entry form and `gateway_token` into gateway firmware config;
  never paste tokens in chat or commit them to a repo.
- If an MCP adapter is added later: Streamable HTTP at `https://<domain>/mcp`,
  same muse_token bearer auth, tools exactly as in `vps/mcp_tools.json`.

## Day plan API (Muse's main write)

### `POST /v1/dayplan`
Muse writes one day plan per day (schema: see
`examples/day_plan_2026-12-14.json`): countdown targets, the merged
class/study schedule, XL3 bottom-block content (minimum task, retest
list, week progress), and M3 mode policy. The VPS derives everything
else by rule and builds the M3 asset pack (text strips + schedule)
for the gateway to cache. Muse may also `POST /v1/dayplan/patch`
for same-day changes (task completed, segment moved); patches are
small and ride on turns Muse is already taking.

## Content API (Muse-facing, for ad-hoc writes)

### `GET /v1/displays`
Supports optional site and gateway_id filters (intersection) and brief=true|false|1|0, as do GET /v1/gateway/status and GET /v1/fields/screens. An empty match returns an empty array. Unknown, repeated or empty query parameters return 400. Brief rows contain only site, gateway_id and display_id. The first two routes return displays, while fields/screens returns screens with visible subscriptions only. Brief status omits gateway telemetry.

GET /v1/gateways/{gateway_id}/displays/{display_id} (Muse) returns display, subscribed, fields, slots, pending and confirmed_at. Unknown pairs return 404. Field clients use the /surface suffix for authorized subscriptions. List filters never limit PATCH fan-out.

Full mode returns registered displays: id, model, width, height, colors,
battery, last_seen, applied_version, desired_version, in_sync,
partial_count_since_full, last_full_refresh_at. (*)

### `POST /v1/displays/set_desired_content`
Body:
```json
{
  "display_id": "stellar-xl3",
  "template": "calendar_schedule",
  "fields": { "...": "template-specific short text fields" },
  "priority": "normal",
  "expires_at": 1765684800,
  "idempotency_key": "stellar-xl3-2026-12-14-morning",
  "red_fields": ["countdown_line"]
}
```
Templates: `clock_calendar`, `calendar_schedule` (month calendar +
right schedule strip + bottom block), `study_timer`, `notice`,
`weather`, `blank`.

Response: `{ok, version, hash, changed, refresh_mode, refresh_reason}`.
Semantics (*):
- Same visible content (same hash) -> `changed:false`, no version
  bump, no panel refresh.
- Repeated `idempotency_key` -> returns the original version with
  `deduped:true`; safe to retry after timeouts.
- Refresh decision is server-side: red-layer change -> `full`;
  BW-only change -> `partial_bw`; forced `full` after 20 partials or
  24 h without a full refresh. `priority:"urgent"` makes a red change
  immediate instead of batched to the morning push.

### `POST /v1/displays/get_state`
Body `{display_id}`. Returns applied state (version, hash, battery,
last_seen, partial counters) and desired state (template, fields,
version, bw_hash, red_hash, refresh_mode/reason), plus `in_sync`. (*)

### `GET /v1/gateway/status`
Per-display sync summary plus `stale_displays` (no ACK for >1 h). (*)

## Gateway API

### `POST /v1/gateway/poll`
Body `{gateway_id, known_versions: {display_id: version}}`.
Returns `updates[]` for displays whose desired version is newer and
unexpired: `{display_id, version, hash, bw_hash, red_hash,
refresh_mode, refresh_reason, image_url, width, height, colors}`. (*)

### `GET /v1/images/{display_id}/{version}`
Binary image, `Content-Type: application/octet-stream`, header
`X-Image-Hash`. Must support HTTP Range requests so the gateway can
resume interrupted downloads (XL3 image is 30 KB; the tag SoC has
20 KB RAM, so the gateway streams chunks to the tag).

Image format (both planes, concatenated BW then red):
- Row-major, MSB first, 1 = white/clear, 0 = ink present.
- Row stride = ceil(width/8) bytes (M3: 32, XL3: 50).
- Plane size = stride * height (M3: 3904 B, XL3: 15000 B).
- The gateway converts planes into the tags' BLE chunk protocol;
  that conversion is gateway-side only and may change freely.

### `POST /v1/gateway/ack`
Body `{display_id, applied_version, applied_hash, battery_mv,
refresh_mode_used, rssi}`. The ACK is the source of truth for
ghosting bookkeeping: `full` resets the partial counter and stamps
last_full_refresh_at; `partial_bw` increments it. (*) `battery_mv`
(AA pack voltage) lets Muse warn before voltage sag degrades
refresh contrast.

## Timing expectations

- Gateway poll: every 30-60 s for XL3 updates and asset packs; the
  M3 minute loop does not poll — frames are composed locally.
- Muse's writes are infrequent by design (daily plan, segment
  completions, exceptions). Nothing in the minute/hour loops waits
  on Muse.
- Quiet hours 23:00-07:00 are gateway-local policy (`night_mode`
  config: `hourly` default — update on the hour only — or
  `frozen`). Muse writes nothing time-based overnight; the
  gateway still polls and ACKs heartbeats via poll (last_seen),
  and urgent content flows whenever it next connects.
- M3 clock face (final layout): date line on top, clock raised
  under it with red hour digits, red divider with a clear gap
  below the clock, weather + temperature range right of the
  clock, two text lines below the divider. The hour boundary
  takes a full refresh (red change) that doubles as the ghosting
  reset, so `stellar-m3` runs with a 59-partial budget. Minutes,
  weather and text lines ride BW partials, connections scheduled
  ~22 s ahead of each minute boundary.
- Study segments: no dynamic countdown (BLE connect latency makes
  it infeasible). During a segment the M3 shows label + end time;
  minutes-left updates only with the minute partial. Segment
  state is derived by rule from the day plan.

## Errors and versioning

- Errors: JSON `{"ok": false, "error": "..."}` with 400/401/404.
- Unknown display_id -> 404-style error body, never a silent write.
- Path prefix `/v1`; additive fields only within v1. Breaking
  changes go to `/v2` with both served during migration.

## Acceptance tests

Executable: `codex-spec/contract_tests.py` (27 black-box checks:
auth surface and scope isolation, validation, write/poll/image/ACK
cycle, Range resume, idempotency, hash dedupe, red/BW refresh
policy, partial-limit forcing, day plan + asset pack). The
reference contract tests should run against an isolated instance. Muse verifies the
deployed service before wiring the connector. Manual checks
(persistence across restart, hashed token storage, TLS, audit log,
rotation docs) are listed in `codex-spec/SPEC.md` section 9.

## Production gaps vs the current prototype

The reference server (`vps/server.py` v2) implements the full
contract semantics in-memory. Production adds: SQLite persistence,
HTTPS via Caddy/Nginx, token provisioning/rotation tooling, audit
logging, weather fetching, and (optionally) the MCP adapter. None
of these change the contract.


## Remote text fields (P4 local changes)

Use the Muse scope. Read writable fields with `GET /v1/fields`. Use the returned
`capability` for layout constraints and `version` for the stored base text.
The two checks are independent. Example for a field whose current version is 7:

```json
{"values":{"note":"带伞"},"if_versions":{"note":7}}
```

Send to `PATCH /v1/fields`. Both `capabilities` and `if_versions` are optional maps
keyed by a subset of the submitted field IDs. A version check is scoped to the
current field lifetime. A stale base returns 409 with conflicting IDs and their
current versions. Re-read and reconcile before resubmitting. Legacy callers
without version checks keep unconditional writes subject to validation.
Use `ttl_seconds` for a temporary overlay without `if_versions`. It has no base
revision of its own. A stale capability returns 409 with updated field records.
403, 409 and 422 reject the entire batch. 422 contains per-slot errors.
A successful response reports changed keys, base versions and the number of
affected screens, not a physical refresh receipt.

Use `GET /v1/fields/manage` or
`GET /v1/gateways/{gateway}/displays/{display}/surface` to check subscriptions.
`pending` includes expired overlays awaiting reconciliation. `confirmed_at`
records a matching field report for this binding. It is cleared on an unconfirmed
rebind. A matching field report alone cannot establish panel refresh success.


### Screen field planning

GET /v1/fields/screens is a read-only planning view for Muse and scoped field clients. It returns each
(gateway_id, display_id) with its width, field IDs, slot line/part, pixel limit,
font size, character limit, and pending/confirmed state. It does not change the
field-first write path, and it does not grant permission to write a screen.
Clients still use PATCH /v1/fields with field IDs. A screen may have multiple
fields and a field may have multiple screens.

Remote fields are references and subscriptions, not firmware data. A local
template editor may bind a remote field ID, but must not compile the value into
tag firmware or silently turn it into a local field. Fixed text, local weather,
local sensor fields, and remote fields remain separate source types.

### Field capacity

GET /v1/fields/{field_id}/capacity reports max_chars, effective_max_chars (half-width), han_capacity (full-width), per-slot constraints, subscribed, version and capability. Without subscriptions the limits reflect the field definition only. POST to the same route with a single string property `value` performs a read-only fit check with the PATCH validator. Inspect fits, errors and each slot's actual_px, remaining_px and missing. Both methods accept Muse or a client with read or write access to the field.
