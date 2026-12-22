"""Reference VPS server v2: auth scopes, validation, day plan, images.

Implements INTERFACE_CONTRACT.md / codex-spec/SPEC.md semantics so the
black-box contract tests pass against it. Production differences:
SQLite persistence instead of in-memory dicts, HTTPS via Caddy/Nginx
in front (this binds 127.0.0.1), structured audit logging.

Run:
  EINK_MUSE_TOKEN=... EINK_GATEWAY_TOKEN=... python3 server.py

Auth design (see SPEC.md section 2):
- Two bearer tokens with disjoint scopes. Only SHA-256 hashes are
  kept in memory/config; comparison is constant-time.
- Muse scope: day plan + content writes + reads.
- Gateway scope: poll, image fetch, asset pack, ACK. A gateway token
  can never write content; a Muse token can never ACK.
- Failed-auth rate limiting per source IP; body size cap; strict
  field validation (template allowlist, text length caps).
"""
from __future__ import annotations

import base64
import hashlib
import hmac
import json
import os
import re
import time
from datetime import date, datetime, time as dtime
from http.server import BaseHTTPRequestHandler, HTTPServer

from assetpack import build_asset_pack
from core import RED_FIELDS_BY_TEMPLATE, Display, DisplayStore
from renderer import render_clock_calendar_bwr, render_xl3_calendar_schedule
from rules import ScheduleItem, countdown_days, strip_states

MAX_BODY = 65536
MAX_TEXT = 120
TEMPLATES = {"clock_calendar", "calendar_schedule", "study_timer", "notice", "weather", "blank"}
WEEKDAYS = "一二三四五六日"


def _hash_token(tok: str) -> str:
    return hashlib.sha256(tok.encode()).hexdigest()


MUSE_HASH = _hash_token(os.environ.get("EINK_MUSE_TOKEN") or os.environ.get("EINK_API_TOKEN", ""))
GW_HASH = _hash_token(os.environ.get("EINK_GATEWAY_TOKEN", ""))
# One gateway token per physical gateway, bound to its gateway_id
# (the office set now; the future home set gets its own token).
GW_ID = os.environ.get("EINK_GATEWAY_ID", "gw-office")
GW_SITE = GW_ID.removeprefix("gw-")
_AUTH_FAILS: dict[str, list[float]] = {}

store = DisplayStore()
# M3 clock: red hour digits force an hourly full refresh, which
# doubles as the ghosting reset, so the partial budget is 59/hour.
store.register_display(Display("stellar-m3", "Hanshow Stellar M3 (CC2640R2F)", 250, 122, "bwr", max_partials_before_full=59))
store.register_display(Display("stellar-xl3", "Hanshow Stellar XL3 (CC2640R2F)", 400, 300, "bwr"))
dayplans: dict[str, dict] = {}  # site -> plan (office, home, ...)


def encode_plane(img) -> bytes:
    """Pack a mode-"1" plane: row-major, MSB first, bit 1 = white."""
    w, h = img.size
    stride = (w + 7) // 8
    out = bytearray([0xFF]) * (stride * h)
    px = img.load()
    for yy in range(h):
        for xx in range(w):
            if px[xx, yy] == 0:
                out[yy * stride + xx // 8] &= ~(0x80 >> (xx % 8))
    return bytes(out)


def render_image_bytes(display_id: str) -> bytes | None:
    d = store.displays.get(display_id)
    desired = store.desired.get(display_id)
    if not d or not desired:
        return None
    dayplan = dayplans.get(d.gateway_id.removeprefix("gw-"), {})
    if desired.template == "calendar_schedule" and dayplan:
        items = [
            ScheduleItem(
                dtime.fromisoformat(s["start"]), dtime.fromisoformat(s["end"]), s["label"], s.get("kind", "other")
            )
            for s in dayplan.get("schedule", [])
        ]
        now = datetime.now()
        bottom = {
            "kind": "weather",
            "lines": [
                (dayplan.get("weather_line", "天气待更新"), False),
                (f"距教资笔试 {countdown_days(date(2027, 3, 6), now.date())}天", True),
                (f"今日最小任务：{dayplan.get('xl3_bottom', {}).get('minimum_task', '')}", False),
            ],
        }
        bw, red, _ = render_xl3_calendar_schedule(now.year, now.month, now.day, strip_states(items, now), bottom)
    else:
        red_fields = RED_FIELDS_BY_TEMPLATE.get(desired.template, set())
        bw, red, _ = render_clock_calendar_bwr(desired.fields, d.width, d.height, red_fields)
    return encode_plane(bw) + encode_plane(red)


def validate_content(body: dict) -> str | None:
    if body.get("template") not in TEMPLATES:
        return "unknown template"
    fields = body.get("fields", {})
    if not isinstance(fields, dict):
        return "fields must be an object"
    for k, v in fields.items():
        if not isinstance(v, (str, int, float, bool)):
            return f"field {k} must be a scalar"
        if isinstance(v, str) and len(v) > MAX_TEXT:
            return f"field {k} too long"
    if body.get("priority", "normal") not in ("low", "normal", "urgent"):
        return "bad priority"
    return None


class Handler(BaseHTTPRequestHandler):
    # ---- plumbing ---------------------------------------------------
    def _send(self, code: int, obj: dict) -> None:
        body = json.dumps(obj, ensure_ascii=False).encode("utf-8")
        self.send_response(code)
        self.send_header("Content-Type", "application/json; charset=utf-8")
        self.send_header("Content-Length", str(len(body)))
        self.end_headers()
        self.wfile.write(body)

    def _scope(self) -> str | None:
        auth = self.headers.get("Authorization", "")
        if not auth.startswith("Bearer "):
            return None
        h = _hash_token(auth[7:])
        if MUSE_HASH and hmac.compare_digest(h, MUSE_HASH):
            return "muse"
        if GW_HASH and hmac.compare_digest(h, GW_HASH):
            return "gateway"
        self._note_auth_fail()
        return None

    def _note_auth_fail(self) -> None:
        ip = self.client_address[0]
        now = time.time()
        fails = [t for t in _AUTH_FAILS.get(ip, []) if now - t < 60]
        fails.append(now)
        _AUTH_FAILS[ip] = fails

    def _rate_limited(self) -> bool:
        ip = self.client_address[0]
        now = time.time()
        return len([t for t in _AUTH_FAILS.get(ip, []) if now - t < 60]) >= 10

    def _require(self, scope: str) -> bool:
        if self._rate_limited():
            self._send(429, {"ok": False, "error": "too many failed auth attempts"})
            return False
        actual = self._scope()
        if actual is None:
            self._send(401, {"ok": False, "error": "unauthorized"})
            return False
        if actual != scope:
            self._send(403, {"ok": False, "error": "forbidden for this token scope"})
            return False
        return True

    def _body(self) -> dict | None:
        length = int(self.headers.get("Content-Length") or 0)
        if length > MAX_BODY:
            self._send(413, {"ok": False, "error": "body too large"})
            return None
        try:
            return json.loads(self.rfile.read(length) or b"{}")
        except json.JSONDecodeError:
            self._send(400, {"ok": False, "error": "invalid json"})
            return None

    # ---- routes -------------------------------------------------------
    def do_GET(self):  # noqa: N802
        if self.path == "/health":
            return self._send(200, {"ok": True})
        if self.path == "/v1/displays":
            if self._require("muse"):
                return self._send(200, {"ok": True, "displays": store.list_displays()})
            return
        if self.path == "/v1/gateway/status":
            if self._require("muse"):
                return self._send(200, store.gateway_status())
            return
        if self.path == "/v1/gateway/assetpack":
            if self._require("gateway"):
                return self._send(200, self._assetpack())
            return
        m = re.fullmatch(r"/v1/images/([\w-]+)/(\d+)", self.path)
        if m:
            if self._require("gateway"):
                return self._image(m.group(1), int(m.group(2)))
            return
        return self._send(404, {"ok": False, "error": "not found"})

    def do_POST(self):  # noqa: N802
        muse_routes = {
            "/v1/displays/set_desired_content": self._set_content,
            "/v1/displays/get_state": lambda b: store.get_display_state(b["display_id"]),
            "/v1/dayplan": self._set_dayplan,
            "/v1/dayplan/patch": self._patch_dayplan,
        }
        gw_routes = {
            "/v1/gateway/poll": self._poll,
            "/v1/gateway/ack": self._ack,
        }
        if self.path in muse_routes:
            if not self._require("muse"):
                return
            handler = muse_routes[self.path]
        elif self.path in gw_routes:
            if not self._require("gateway"):
                return
            handler = gw_routes[self.path]
        else:
            return self._send(404, {"ok": False, "error": "not found"})
        body = self._body()
        if body is None:
            return
        try:
            result = handler(body)
        except KeyError as exc:
            return self._send(400, {"ok": False, "error": f"missing field: {exc}"})
        code = result.pop("_status", None) or (200 if result.get("ok", True) else (404 if "unknown display" in str(result.get("error", "")) else 400))
        return self._send(code, result)

    # ---- handlers -----------------------------------------------------
    def _set_content(self, b: dict) -> dict:
        err = validate_content(b)
        if err:
            return {"ok": False, "error": err}
        return store.set_desired_content(
            b["display_id"], b["template"], b.get("fields", {}),
            b.get("priority", "normal"), b.get("expires_at"),
            b.get("idempotency_key", ""), b.get("red_fields"),
        )

    def _poll(self, b: dict) -> dict:
        # Gateway token is bound to one gateway_id; a mismatched
        # body gateway_id is rejected rather than trusted.
        if b.get("gateway_id", GW_ID) != GW_ID:
            return {"ok": False, "error": "gateway_id does not match token", "_status": 403}
        return store.gateway_poll(GW_ID, b.get("known_versions", {}))

    def _ack(self, b: dict) -> dict:
        d = store.displays.get(b["display_id"])
        if d and d.gateway_id != GW_ID:
            return {"ok": False, "error": "display belongs to another gateway", "_status": 403}
        return store.gateway_ack(
            b["display_id"], int(b["applied_version"]), b.get("applied_hash", ""),
            b.get("battery_pct"), b.get("refresh_mode_used", ""),
        )

    def _set_dayplan(self, b: dict) -> dict:
        if "plan_date" not in b or "schedule" not in b:
            return {"ok": False, "error": "dayplan requires plan_date and schedule"}
        site = b.get("site", "office")
        dayplans[site] = b
        xl3 = store.displays.get("stellar-xl3")
        if xl3 and xl3.gateway_id.removeprefix("gw-") == site:
            store.set_desired_content(
                "stellar-xl3", "calendar_schedule",
                {"countdown_line": "dayplan", "task_line": b.get("xl3_bottom", {}).get("minimum_task", "")},
                idempotency_key=f"dayplan-{site}-{b['plan_date']}-{int(time.time())}",
            )
        return {"ok": True, "plan_date": b["plan_date"], "site": site}

    def _patch_dayplan(self, b: dict) -> dict:
        site = b.get("site", "office")
        plan = dayplans.get(site)
        if not plan:
            return {"ok": False, "error": "no dayplan to patch"}
        plan.update(b)
        return {"ok": True, "plan_date": plan.get("plan_date"), "site": site}

    def _assetpack(self) -> dict:
        dayplan = dayplans.get(GW_SITE, {})
        labels = [s["label"] for s in dayplan.get("schedule", [])] + ["剩余"]
        today = date.today()
        weather = None
        if dayplan.get("weather_condition") and dayplan.get("temp_range"):
            weather = (dayplan["weather_condition"], dayplan["temp_range"])
        pack = build_asset_pack(f"{today.month}月{today.day}日 星期{WEEKDAYS[today.weekday()]}", labels, weather)
        return {
            "ok": True,
            "strips": {
                name: {"w": img.width, "h": img.height, "data_b64": base64.b64encode(encode_plane(img)).decode()}
                for name, img in pack.items()
            },
            "schedule": dayplan.get("schedule", []),
        }

    def _image(self, display_id: str, version: int) -> None:
        d = store.displays.get(display_id)
        if d and d.gateway_id != GW_ID:
            return self._send(403, {"ok": False, "error": "display belongs to another gateway"})
        desired = store.desired.get(display_id)
        if not desired or desired.version != version:
            return self._send(404, {"ok": False, "error": "stale or unknown version"})
        data = render_image_bytes(display_id)
        if data is None:
            return self._send(404, {"ok": False, "error": "no image"})
        img_hash = hashlib.sha256(data).hexdigest()[:16]
        start, end, code = 0, len(data) - 1, 200
        range_hdr = self.headers.get("Range", "")
        m = re.fullmatch(r"bytes=(\d+)-(\d*)", range_hdr or "")
        if m:
            start = int(m.group(1))
            end = int(m.group(2)) if m.group(2) else len(data) - 1
            end = min(end, len(data) - 1)
            if start > end:
                return self._send(416, {"ok": False, "error": "range not satisfiable"})
            code = 206
        chunk = data[start : end + 1]
        self.send_response(code)
        self.send_header("Content-Type", "application/octet-stream")
        self.send_header("Content-Length", str(len(chunk)))
        self.send_header("X-Image-Hash", img_hash)
        self.send_header("Accept-Ranges", "bytes")
        if code == 206:
            self.send_header("Content-Range", f"bytes {start}-{end}/{len(data)}")
        self.end_headers()
        self.wfile.write(chunk)

    def log_message(self, *args):
        pass


if __name__ == "__main__":
    port = int(os.environ.get("PORT", "8765"))
    print(f"eink v2 on 127.0.0.1:{port} muse={'set' if MUSE_HASH else 'MISSING'} gateway={'set' if GW_HASH else 'MISSING'}")
    HTTPServer(("127.0.0.1", port), Handler).serve_forever()
