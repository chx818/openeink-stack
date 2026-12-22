#!/usr/bin/env python3
"""Black-box contract tests for the e-ink VPS service.

Usage:
  EINK_BASE_URL=https://eink.example.com \
  EINK_MUSE_TOKEN=... EINK_GATEWAY_TOKEN=... \
  python3 contract_tests.py

Exit code 0 = all pass. Tests are sequential and stateful; run
against a fresh or dedicated test deployment. Stdlib only.
"""
from __future__ import annotations

import json
import os
import sys
import urllib.error
import urllib.request

BASE = os.environ.get("EINK_BASE_URL", "http://127.0.0.1:8765").rstrip("/")
MUSE = os.environ.get("EINK_MUSE_TOKEN", "")
GW = os.environ.get("EINK_GATEWAY_TOKEN", "")

passed = failed = 0


def check(name: str, cond: bool, detail: str = "") -> None:
    global passed, failed
    if cond:
        passed += 1
        print(f"PASS {name}")
    else:
        failed += 1
        print(f"FAIL {name} {detail}")


def req(method: str, path: str, token: str | None = None, body: dict | None = None, headers: dict | None = None):
    data = json.dumps(body).encode() if body is not None else None
    r = urllib.request.Request(BASE + path, data=data, method=method)
    if token:
        r.add_header("Authorization", f"Bearer {token}")
    if data:
        r.add_header("Content-Type", "application/json")
    for k, v in (headers or {}).items():
        r.add_header(k, v)
    try:
        with urllib.request.urlopen(r, timeout=15) as resp:
            raw = resp.read()
            try:
                return resp.status, json.loads(raw), resp.headers
            except (json.JSONDecodeError, UnicodeDecodeError):
                return resp.status, raw, resp.headers
    except urllib.error.HTTPError as e:
        raw = e.read()
        try:
            return e.code, json.loads(raw), e.headers
        except (json.JSONDecodeError, UnicodeDecodeError):
            return e.code, raw, e.headers


def main() -> int:
    if not MUSE or not GW:
        print("EINK_MUSE_TOKEN and EINK_GATEWAY_TOKEN are required")
        return 2

    # --- auth surface -------------------------------------------------
    s, b, _ = req("GET", "/health")
    check("health is public", s == 200 and b.get("ok") is True, f"got {s}")

    s, _, _ = req("GET", "/v1/displays")
    check("no token -> 401", s == 401, f"got {s}")

    s, _, _ = req("GET", "/v1/displays", token="wrong-token")
    check("wrong token -> 401", s == 401, f"got {s}")

    s, b, _ = req("GET", "/v1/displays", token=MUSE)
    ids = {d["display_id"] for d in b.get("displays", [])} if isinstance(b, dict) else set()
    check("muse lists displays", s == 200 and {"stellar-m3", "stellar-xl3"} <= ids, f"got {s} {ids}")

    s, _, _ = req("GET", "/v1/displays", token=GW)
    check("gateway token cannot read content API -> 403", s == 403, f"got {s}")

    s, _, _ = req("POST", "/v1/gateway/ack", token=MUSE, body={"display_id": "stellar-xl3", "applied_version": 0})
    check("muse token cannot ACK -> 403", s == 403, f"got {s}")

    s, _, _ = req("POST", "/v1/displays/set_desired_content", token=GW,
                  body={"display_id": "stellar-xl3", "template": "notice", "fields": {"note_line": "x"}})
    check("gateway token cannot write content -> 403", s == 403, f"got {s}")

    # --- validation ---------------------------------------------------
    s, _, _ = req("POST", "/v1/displays/set_desired_content", token=MUSE,
                  body={"display_id": "nope", "template": "notice", "fields": {"note_line": "x"}})
    check("unknown display -> 404", s == 404, f"got {s}")

    s, _, _ = req("POST", "/v1/displays/set_desired_content", token=MUSE,
                  body={"display_id": "stellar-xl3", "template": "notice", "fields": {"note_line": "x" * 121}})
    check("oversized text field -> 400", s == 400, f"got {s}")

    s, _, _ = req("POST", "/v1/displays/set_desired_content", token=MUSE,
                  body={"display_id": "stellar-xl3", "template": "evil", "fields": {}})
    check("bad template -> 400", s == 400, f"got {s}")

    # --- write / poll / image / ack cycle -----------------------------
    fields1 = {"date_line": "12月14日", "weekday": "星期一", "weather_line": "多云",
               "countdown_line": "距教资笔试 82天", "next_line": "备考段"}
    s, b, _ = req("POST", "/v1/displays/set_desired_content", token=MUSE,
                  body={"display_id": "stellar-xl3", "template": "clock_calendar", "fields": fields1,
                        "idempotency_key": "contract-1"})
    check("set content ok", s == 200 and b.get("changed") is True, f"got {s} {b}")
    v1 = b.get("version", 0)

    s, b2, _ = req("POST", "/v1/displays/set_desired_content", token=MUSE,
                   body={"display_id": "stellar-xl3", "template": "clock_calendar",
                         "fields": {**fields1, "weather_line": "小雨"}, "idempotency_key": "contract-1"})
    check("idempotency dedupes", s == 200 and b2.get("deduped") is True and b2.get("version") == v1, f"got {b2}")

    s, b3, _ = req("POST", "/v1/displays/set_desired_content", token=MUSE,
                   body={"display_id": "stellar-xl3", "template": "clock_calendar", "fields": fields1})
    check("identical content -> changed:false", s == 200 and b3.get("changed") is False, f"got {b3}")

    s, poll, _ = req("POST", "/v1/gateway/poll", token=GW,
                     body={"gateway_id": "gw-office", "known_versions": {"stellar-xl3": 0}})
    ups = poll.get("updates", []) if isinstance(poll, dict) else []
    check("poll returns update", s == 200 and any(u["display_id"] == "stellar-xl3" and u["version"] == v1 for u in ups),
          f"got {s} {poll}")
    check("poll carries server_time (time authority)", isinstance(poll, dict) and isinstance(poll.get("server_time"), (int, float)),
          f"got {poll.get('server_time') if isinstance(poll, dict) else poll}")

    s, _, _ = req("POST", "/v1/gateway/poll", token=GW,
                  body={"gateway_id": "gw-home", "known_versions": {}})
    check("gateway_id mismatch with token -> 403", s == 403, f"got {s}")

    s, img, hdrs = req("GET", f"/v1/images/stellar-xl3/{v1}", token=GW)
    check("image fetch 30000 bytes + hash header",
          s == 200 and isinstance(img, bytes) and len(img) == 30000 and bool(hdrs.get("X-Image-Hash")),
          f"got {s} len={len(img) if isinstance(img, bytes) else 'n/a'}")

    s, part, hdrs = req("GET", f"/v1/images/stellar-xl3/{v1}", token=GW, headers={"Range": "bytes=0-99"})
    check("image Range -> 206/100 bytes", s == 206 and isinstance(part, bytes) and len(part) == 100, f"got {s}")

    s, _, _ = req("GET", f"/v1/images/stellar-xl3/{v1}", token=MUSE)
    check("muse token cannot fetch images -> 403", s == 403, f"got {s}")

    s, ack, _ = req("POST", "/v1/gateway/ack", token=GW,
                    body={"display_id": "stellar-xl3", "applied_version": v1, "battery_pct": 90,
                          "refresh_mode_used": "full"})
    check("ack full ok", s == 200 and ack.get("partial_count_since_full") == 0, f"got {s} {ack}")

    s, state, _ = req("POST", "/v1/displays/get_state", token=MUSE, body={"display_id": "stellar-xl3"})
    check("state in_sync after ack", s == 200 and state.get("in_sync") is True, f"got {state}")

    # --- refresh policy -----------------------------------------------
    s, bw, _ = req("POST", "/v1/displays/set_desired_content", token=MUSE,
                   body={"display_id": "stellar-xl3", "template": "clock_calendar",
                         "fields": {**fields1, "weather_line": "小雨"}})
    check("BW-only change -> partial_bw", s == 200 and bw.get("refresh_mode") == "partial_bw", f"got {bw}")
    v_bw = bw.get("version", 0)
    req("POST", "/v1/gateway/ack", token=GW,
        body={"display_id": "stellar-xl3", "applied_version": v_bw, "refresh_mode_used": "partial_bw"})

    s, red, _ = req("POST", "/v1/displays/set_desired_content", token=MUSE,
                    body={"display_id": "stellar-xl3", "template": "clock_calendar",
                          "fields": {**fields1, "weather_line": "小雨", "countdown_line": "距教资笔试 81天"}})
    check("red change -> full", s == 200 and red.get("refresh_mode") == "full", f"got {red}")
    v_red = red.get("version", 0)
    req("POST", "/v1/gateway/ack", token=GW,
        body={"display_id": "stellar-xl3", "applied_version": v_red, "refresh_mode_used": "full"})

    # partial limit: 20 BW partials force a full refresh
    forced = False
    cur = {**fields1, "weather_line": "小雨", "countdown_line": "距教资笔试 81天"}
    for i in range(21):
        cur = {**cur, "weather_line": f"多云{i}"}
        s, r, _ = req("POST", "/v1/displays/set_desired_content", token=MUSE,
                      body={"display_id": "stellar-xl3", "template": "clock_calendar", "fields": cur})
        if r.get("refresh_mode") == "full" and r.get("refresh_reason") == "partial_limit_ghosting":
            forced = True
            break
        req("POST", "/v1/gateway/ack", token=GW,
            body={"display_id": "stellar-xl3", "applied_version": r.get("version", 0),
                  "refresh_mode_used": "partial_bw"})
    check("partial limit forces full", forced)

    # --- day plan + asset pack -----------------------------------------
    plan = {
        "site": "office",
        "plan_date": "2026-12-14",
        "schedule": [{"start": "14:40", "end": "15:10", "label": "备考事业编", "kind": "study"}],
        "xl3_bottom": {"minimum_task": "省情重测10题", "week_progress": {"done": 3, "total": 5}},
    }
    s, b, _ = req("POST", "/v1/dayplan", token=MUSE, body=plan)
    check("dayplan stored", s == 200 and b.get("ok") is True, f"got {s} {b}")

    s, pack, _ = req("GET", "/v1/gateway/assetpack", token=GW)
    strips = pack.get("strips", {}) if isinstance(pack, dict) else {}
    check("assetpack has strips", s == 200 and "date_strip" in strips and any(k.startswith("label:") for k in strips),
          f"got {s} keys={list(strips)[:5]}")

    s, _, _ = req("GET", "/v1/gateway/assetpack", token=MUSE)
    check("muse token cannot fetch assetpack -> 403", s == 403, f"got {s}")

    print(f"\n{passed} passed, {failed} failed")
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
