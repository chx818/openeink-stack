# XL3 implementation brief (for Codex)

Decided by Muse at the user's request, 2026-12-13. The M3 is live;
this brief covers the XL3 (400×300 BWR, display id `stellar-xl3`,
gateway `gw-office`) phase. Hardware note: the XL3 currently runs
on programmer power while the user waits for a battery box to
solder; implement and test against it as-is, launch timing is the
user's call.

## Role split

The M3 owns "now" (clock, today's weather, next item, minimum
task). The XL3 owns overview and horizon. No clock and no current
weather on the XL3.

## Layout (reference: `render_xl3_office` in `../vps/renderer.py`,
mockups `../examples/xl3_office_*.png`)

- Top-left (300 px wide): month calendar. Today ringed red;
  milestone days dotted (small BW dot under the number).
- Right strip (100 px): the whole day timeline, classes + study
  slots merged, one row per schedule item (time, label):
  - `done`: BW tick at right.
  - `running`: red vertical bar at the row's left edge.
  - `next`: BW inverse-video row.
  - `future`: plain.
- Bottom block under the calendar:
  - Line 1 (red): dual countdown, e.g. `教资笔试 82天 · 事业编 3月`.
  - Line 2: week progress `本周备考 3/5段` + progress bar +
    `连2天` streak.
  - Line 3: retest queue `待重测：一点两地 · 百千万 · 1310`.
    A severe weather warning replaces this line in red while
    active (see weather note below).

## Refresh rules (user decision 2026-12-13)

- **No independent timed full refresh.** A full refresh happens
  exactly when the red layer changes. The red layer is: today's
  calendar ring, the countdown line, and the running item's red
  bar. It therefore changes at every segment boundary (bar moves)
  and daily (ring + countdown), which yields a full refresh every
  few hours during the day and at the 23:58 rollover — satisfying
  the user's "at least every 6–8 hours" requirement without a
  timer.
- BW-only changes (done ticks, next-item inverse, progress bar,
  retest line) use `partial_bw`.
- Safety only: force a full refresh if `partial_count_since_full`
  reaches 20 (ghosting guard). With red-driven fulls at segment
  boundaries this should rarely trigger.
- Re-render triggers (VPS): day-plan write/patch, each schedule
  boundary (item state changes), 23:58 rollover (next day's plan,
  ring, countdowns), weather-warning change. Hash-dedupe as usual:
  unchanged planes do not refresh.

## Data contract (what Muse writes, what the VPS derives)

Muse writes only the existing day plan (`POST /v1/dayplan`,
`POST /v1/dayplan/patch`); no new Muse-facing endpoint is needed.
Schema: `schemas/day_plan.schema.json` (updated).

- `schedule[]`: {start, end, label, kind} — classes and study
  slots merged by Muse. The VPS derives each item's state
  (done/running/next/future) from the clock; Muse never writes
  states.
- `countdowns[]`: {label, target_date, display}. With a
  `target_date` the VPS renders exact days (`教资笔试 82天`).
  With `target_date: null` it renders `display` verbatim
  (`事业编 3月` until the exam date is published).
- `xl3_bottom.week_progress`: {done, total, streak}. Muse
  patches this after each scored study segment.
- `xl3_bottom.retest_list`: strings; VPS renders the first three
  joined by ` · ` after `待重测：`.
- `xl3_bottom.milestones`: [{date, label}]; VPS dots those dates
  in the displayed month.
- `xl3_bottom.minimum_task`: unchanged; the M3 uses it, and the
  XL3 may show it only in the post-rollover preview variant
  (below).

## Rollover and preview

Next-day content takes effect at **23:58** local (user rule).
Before 23:58 the XL3 shows today's content even if tomorrow's
plan is already stored. From 23:58 until the next morning the
bottom block may switch to a tomorrow preview (tomorrow's first
items + minimum task); the calendar ring and countdowns already
belong to the new day at rollover.

## Weather warning (small API addition)

`POST /v1/weather` gains an optional `warning` string (e.g.
`暴雨橙色预警`). Muse includes it only when CMA has an active
warning for Shaoguan. While present, the XL3 replaces the retest
line with the warning in red; a warning change is a red change
and therefore a full refresh under the rules above. The M3
ignores `warning` (its weather strips are unchanged).

## Gateway duties for the XL3

- Poll as today (60 s is fine). Fetch the image only when
  `desired_version` changes.
- Image: BW plane then red plane, 15000 bytes each (stride 50),
  row-major MSB-first, bit 1 = white, as in SPEC §7. Stream in
  chunks (the tag has 20 KB RAM); Range resume + `X-Image-Hash`
  as already specified.
- Apply `partial_bw` when the VPS marks only the BW plane
  changed; otherwise full. ACK `refresh_mode_used` truthfully —
  it drives the ghosting bookkeeping.
- The XL3 frame is fully VPS-rendered (no gateway composition,
  no asset pack, no per-minute updates).

## Acceptance checks (XL3 phase)

1. With a day plan stored, the XL3 shows calendar + strip +
   countdown/progress/retest matching the mockup layout.
2. At a schedule boundary the red bar moves and the ACK reports
   a full refresh; a patch that only changes `week_progress`
   produces a BW partial.
3. Before 23:58 the XL3 still shows today's plan after tomorrow's
   plan is written; at 23:58 it rolls over.
4. A weather write with `warning` set shows the red warning line;
   clearing it restores the retest line.
5. `countdowns` with `target_date: null` renders `display`
   verbatim; with a date it renders exact days.
6. No full refresh occurs on a timer when nothing changed
   (hash dedupe), and the 20-partial safety full still works.
