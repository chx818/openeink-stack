# E-ink display VPS service — implementation spec for Codex

You are implementing the VPS program for a personal e-ink display
system. The consumer/operator of your API is Muse (an AI agent with
hard connector constraints) plus an ESP32 gateway. A tested reference prototype ships with this
spec (`../vps/`, `../tests/`); your job is the production version:
same semantics, plus persistence, deployment, and hardening.

**Acceptance criterion: `contract_tests.py` in this folder passes
100% against your deployed service, plus the manual checks in §9.**
Where this spec says MUST, deviating breaks Muse's integration.

## 0. Hard constraints (do not deviate)

1. HTTPS only, real domain, port 443 (Caddy or Nginx + Let's Encrypt
   in front is fine; the app itself may bind localhost).
2. Auth is `Authorization: Bearer <token>` on every protected route.
   Tokens MUST NOT travel in URLs, query strings, or logs.
3. Two tokens, disjoint scopes (§2). No unauthenticated data routes.
4. API paths, field names, enums, and error shapes exactly as §4 /
   `openapi.yaml`. Additive changes only within `/v1`.
5. Refresh semantics exactly as §6 (red layer forces full refresh,
   hash dedupe, idempotency, partial counting from ACKs).
6. Image bytes exactly as §5 (plane order, bit order, stride).
7. Muse is NOT in any minute/hour loop. Anything computable by
   rule (dates, countdowns, schedule states, weather thresholds,
   timers) MUST be computed by your service or the gateway, never by
   calling an LLM.

## 1. System overview

Three tiers (see `../INTERFACE_CONTRACT.md` for the short version):

- **ESP32 gateway** (firmware in `../gateway/`):
  polls your gateway API, fetches images + asset packs, writes BLE
  tags, ACKs applied versions. Composes M3 minute frames locally.
- **Your VPS service**: state store (SQLite), renderer (semantic
  fields -> BWR planes), deterministic rule engine, image serving
  with Range support, day-plan storage, asset-pack building, health
  bookkeeping.
- **Muse**: writes one day plan per day, patches completions after
  study segments, handles exceptions. Talks to your content API.

Hardware: Hanshow Stellar M3 250x122 BWR and XL3 400x300 BWR
(CC2640R2F tags). BW partial refresh ~1.4 s; red requires full
refresh. Seed the display registry with `stellar-m3` and
`stellar-xl3` (config file, editable).

**Phasing (user decision 2026-12-13): phase 1 is the M3 only.**
Implement the full API for both displays, but the M3 clock face
(§6) is the launch content; XL3 rendering is phase 2 and may ship
as the reference layout without blocking phase 1 acceptance.

**Sites:** this set lives in the user's office; a second set at
home is planned. Each physical set has its own gateway
(`gateway_id`, e.g. `gw-office`, later `gw-home`) and its own
gateway token. Displays belong to exactly one gateway; day plans
are stored per site (`site` field, e.g. `office`). A gateway only
ever sees its own displays and its site's asset pack.

**Time authority (hard boundary):** the VPS clock
(NTP-disciplined) is the source of truth, never Muse. Every poll
response carries `server_time`; the gateway syncs its RTC from
it on each poll (NTP directly is an acceptable alternative) and
schedules minute boundaries, BLE connections, and night behavior
from its own clock. Muse writes carry no time-critical semantics
and Muse is never in any timekeeping loop.

**Measured BLE constraint:** each gateway-initiated BLE connection
takes ~20 s before the panel reacts (user-measured). Therefore
nothing in this system updates faster than once per minute, and
the gateway schedules each connection ~22 s ahead of the minute
boundary it targets (20 s connect + 1.4 s refresh) so the new
minute lands on time. There is no per-second or 30 s dynamic
content anywhere; a study-segment countdown display was removed
for exactly this reason.

## 2. Authentication and security

Threat model: the service is internet-facing and will be scanned.
Attackers may try to read state, write offensive content to the
screens, impersonate the gateway, brute-force tokens, or spam
writes to wear the panels. Design accordingly:

- **Tokens**: bearer tokens, each >= 32 random bytes (base64url).
  Generate server-side at install; print once to the operator
  console. One `muse_token` (day plan + content API). One
  `gateway_token` **per gateway**, bound server-side to its
  `gateway_id` (poll, image fetch, asset pack, ACK for that
  gateway's displays only). A poll/ACK/image request naming a
  different gateway or another gateway's display returns 403; the
  body's `gateway_id` is validated against the token, never
  trusted on its own.
- **Storage**: store only SHA-256 hashes of tokens (config or DB).
  Compare with a constant-time function (`hmac.compare_digest`).
  Never log token values; log token scope + outcome only.
- **Provisioning**: the operator enters `muse_token` into Muse's
  secure entry form and `gateway_token` into the gateway firmware
  config. Your install docs must say: never paste tokens into chat
  tools or commit them to git.
- **Rotation**: support two active hashes per scope (current +
  previous) so rotation has a grace window; document the procedure.
- **Rate limiting**: per-IP failed-auth limit (e.g. 10 failures /
  60 s -> 429 for 5 min) and a global request cap. Successful-auth
  write coalescing: at most one version bump per display per 5 s
  (urgent priority exempt); hash dedupe (§6) already makes no-op
  writes free.
- **Validation**: JSON body <= 64 KB (413 above); strict schemas
  (§4, `schemas/`); template allowlist; text fields <= 120 chars;
  unknown display -> 404; unknown fields -> 400. Reject anything
  else. This bounds content-injection and panel-wear abuse.
- **Transport**: TLS 1.2+; HSTS; no directory listing; `Server`
  header minimized. `/health` is the only public route and returns
  no data beyond `{"ok": true}`.
- **Audit log**: append-only log of writes (timestamp, scope,
  display_id, version, refresh_mode, idempotency_key) and auth
  failures. Rotate daily, keep 30 days.
- **Out of scope**: IP allowlisting (Muse egress and home IPs are
  not stable), mTLS, OAuth. Bearer-over-TLS with 256-bit tokens and
  rate limiting is the intended control. An optional MCP adapter
  (§8) reuses the same muse_token.

## 3. Data model

- `Display`: display_id, gateway_id (site binding), model, width,
  height, colors, battery_mv, last_seen, applied_version,
  applied_hash, partial_count_since_full, last_full_refresh_at.
- `DesiredState`: display_id, template, fields (JSON), version
  (monotonic per display), content_hash, bw_hash, red_hash,
  refresh_mode (`partial_bw`|`full`), refresh_reason, priority
  (`low`|`normal`|`urgent`), expires_at, idempotency_key, created_at.
- `DayPlan`: site, plan_date, countdowns[], schedule[] (start, end,
  label, kind), xl3_bottom (minimum_task, retest_list,
  week_progress), weather fields (filled by your weather rule).
  Stored per (site, plan_date); Muse writes one plan per site per
  day. Schema: `schemas/day_plan.schema.json`, example in
  `examples/`.
- Persistence: SQLite (WAL). Idempotency keys retained 7 days.
  Desired states survive restarts; versions never reset.

## 4. API

Base: `https://<domain>/v1`. JSON bodies; errors always
`{"ok": false, "error": "..."}` with 400/401/403/404/413/429.
Full machine-readable definition: `openapi.yaml`. Summary:

| Route | Scope | Purpose |
|---|---|---|
| `GET /health` | public | liveness, no data |
| `GET /v1/displays` | muse | registry + sync state |
| `POST /v1/displays/set_desired_content` | muse | write semantic content |
| `POST /v1/displays/get_state` | muse | applied vs desired, in_sync |
| `GET /v1/gateway/status` | muse | sync summary + stale displays |
| `POST /v1/dayplan` | muse | store today's plan, rebuild asset pack |
| `POST /v1/dayplan/patch` | muse | merge same-day changes |
| `POST /v1/weather` | muse | set the M3 weather for a site and local date |
| `POST /v1/gateway/poll` | gateway | updates newer than known_versions |
| `GET /v1/images/{display_id}/{version}` | gateway | BWR planes, Range |
| `GET /v1/gateway/assetpack` | gateway | M3 text strips + schedule |
| `POST /v1/gateway/ack` | gateway | applied version/hash/battery/mode |

Cross-scope calls MUST return 403 (a gateway token writing content,
a Muse token ACKing). Missing/invalid token -> 401.

`set_desired_content` semantics (all MUST):
- Identical visible content (same content_hash) -> `changed:false`,
  same version, no refresh.
- Repeated idempotency_key -> original version, `deduped:true`.
- Response includes `refresh_mode` + `refresh_reason` (§6).
- `expires_at` in the past -> stored but never delivered by poll.

## 5. Image format

`GET /v1/images/{display_id}/{version}` returns two concatenated
1bpp planes, BW first then red:
- Row-major, MSB first, bit 1 = white/clear, bit 0 = ink.
- Row stride = ceil(width/8) bytes; padding bits = 1.
- Plane size = stride * height (M3: 3904 B, XL3: 15000 B).
- Headers: `X-Image-Hash` (sha256 of the full byte string, first 16
  hex chars), `Accept-Ranges: bytes`; honor `Range: bytes=a-b`
  with 206 + `Content-Range`. Stale version -> 404.
- Rendering: templates `clock_calendar` and `calendar_schedule`
  MUST match the reference layouts in `../vps/renderer.py`
  (including the XL3 calendar + right schedule strip + bottom
  block, and red fields per template). CJK font: Noto Sans/Serif
  CJK on the server. Text must be fitted (shrink-to-fit) rather
  than clipped.

## 6. Refresh policy and rule engine

Implement exactly (reference: `../vps/core.py`, `../vps/rules.py`):

- Split fields into BW layer and red layer (red fields per template;
  `clock_calendar`/`calendar_schedule`: countdown line; `notice`:
  note line; overridable per write via `red_fields`). Hash layers
  separately (canonical JSON, sha256, 16 hex chars).
- Red hash changed -> `full` (reason `red_changed`, or
  `red_changed_urgent` when priority=urgent). BW-only -> `partial_bw`.
- Force `full` when partial_count_since_full >= 20
  (`partial_limit_ghosting`) or at the first write of a new day at/
  after 07:00 (`daily_full`). First write ever: `first_paint`.
- ACK is the source of truth: `full` resets the partial counter and
  stamps last_full_refresh_at; `partial_bw` increments it.
- Schedule strip states by clock: ended -> done, first not-ended ->
  next (inverse-video), rest -> future. Recompute at period
  boundaries; re-render XL3 then (BW partial unless red changed).
- Weather: fetch hourly from a weather API (operator-configured
  key/city); re-render the weather line only on condition change,
  rain start/stop, warning change, or >= 2°C move. Rain warnings go
  on the red layer (they change at most daily in practice).
- Countdowns and calendar: pure date arithmetic at 07:00 daily full
  refresh. Lunar date line: compute with a maintained lunar
  library if available; omit rather than guess.
- M3 clock face (phase 1, template `m3_clock`, final layout
  user-refined 2026-12-13): date line on top; clock raised one
  line under it with red hour digits; red divider below the clock
  with a clear visual gap; weather condition + temperature range
  (+ short extra like wind) in the right column beside the clock;
  two text lines below the divider (next or running segment;
  minimum task). Reference: `render_m3_clock_v4` in
  `../vps/renderer.py`, mockups `../examples/m3_v4_*.png`. The red
  hour makes every hour boundary a full refresh, which doubles as
  the ghosting reset: register `stellar-m3` with
  `max_partials_before_full=59`. Minute digits, weather and text
  lines ride BW partials (weather re-rendered only on the §6
  thresholds; a severe-weather warning may use red and ride the
  next hourly full refresh, or force one if urgent). Connections
  are scheduled ~22 s ahead of each minute boundary (§1).
- Study segments: no dynamic countdown. During a segment the M3
  shows the segment label and end time (minutes-left may update
  with the minute partial); at segment end the line flips to the
  next item. Segment state is a pure rule over the day plan
  (`segment_state` in `../vps/rules.py`).
- Optional notices on the local-clock M3 use the lower text area. A
  one-line notice temporarily takes the schedule row; a two-line
  notice uses both rows. The clock, date and weather stay in their
  usual positions. The gateway gets the rendered text through the
  asset pack and resumes the normal lower text at the next scheduled
  refresh after `expires_at`.
- Night behavior 23:00-07:00 is **gateway-local policy**, set in
  gateway config (`night_mode`: `hourly` = update on the hour
  only, `frozen` = no updates; default `hourly`). It is not a
  Muse decision and Muse writes nothing time-based overnight;
  urgent content still flows through poll whenever the gateway
  next connects. This set sits in an office, so hourly updates
  disturb no one; the home set can choose `frozen` in its own
  gateway config.

## 7. Gateway protocol expectations

- Poll every 30-60 s with `known_versions`; respond only with
  newer, unexpired updates for that gateway's displays, including
  `image_url`, hashes, `refresh_mode`, and `server_time`. The
  gateway syncs its clock from `server_time` (correct drift > 2 s)
  or NTP, and derives all minute/hour scheduling locally.
- Asset pack: base64 1bpp strips (same bit convention as §5) for
  date line, each schedule label, and unit words, plus the schedule
  JSON. Rebuild on day-plan writes. The gateway composes M3 frames
  locally (digits + strips + rectangles); your pack format must
  match `../vps/assetpack.py` outputs (strip names `date_strip`,
  `label:<text>`, `unit:minutes_later`, `unit:running`). Digit
  glyphs are plane-agnostic: the gateway pastes hour digits into
  the red plane and minute digits into the BW plane from the same
  glyph set. The gateway schedules each minute's BLE connection
  ~22 s ahead of the boundary (§1); at the hour boundary it
  requests/applies a full refresh.
- Offline behavior: gateway keeps clock/timer running from cache;
  your service marks displays stale after 1 h without ACK and
  surfaces them in `/v1/gateway/status` for Muse to report.

## 8. Optional MCP adapter (only if requested later)

Streamable HTTP at `https://<domain>/mcp`, same muse_token bearer
auth, tools exactly as `../vps/mcp_tools.json`. It is a thin adapter
over the same core functions; REST remains the primary API.

## 9. Acceptance

Automated: `EINK_BASE_URL=... EINK_MUSE_TOKEN=... EINK_GATEWAY_TOKEN=... python3 contract_tests.py` must pass 100%.
Manual checks:
- [ ] Service survives restart with versions/state intact (SQLite).
- [ ] Tokens exist only as hashes in config/DB; grep the repo and
      logs: no token values.
- [ ] TLS: `curl https://<domain>/health` works; http redirects or
      refuses; certificate auto-renews.
- [ ] Audit log records writes and auth failures.
- [ ] Install doc: token generation, entering muse_token into
      Muse's secure form, gateway_token into firmware config,
      rotation procedure.

## 10. Deliverables

Source repo with: service code, `openapi.yaml` kept in sync,
deployment files (Docker Compose or systemd unit + Caddyfile),
install/rotation docs, and the contract tests passing in CI or
locally. Language/framework is your choice (Python/FastAPI or
Node are both fine); semantics and security above are not.
