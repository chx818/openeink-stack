"""E-ink display state core.

Design rule: Muse (or any MCP client) writes *semantic desired state*,
never raw bitmaps and never raw BLE writes. The VPS renders the bitmap,
hashes it, and only wakes the gateway when the hash actually changed.
The ESP32-S3 gateway polls for a newer version, pushes the image over
BLE, and ACKs the applied version back. That ACK is what lets Muse
verify delivery instead of fire-and-forget.
"""
from __future__ import annotations

import hashlib
import json
import time
from dataclasses import dataclass, field


def canonical_hash(payload: dict) -> str:
    blob = json.dumps(payload, ensure_ascii=False, sort_keys=True).encode("utf-8")
    return hashlib.sha256(blob).hexdigest()[:16]


# Refresh policy, based on the user's measured hardware behavior
# (2026-12-13): BLE refresh works, black/white fast partial refresh
# takes ~1.4 s, red cannot partial-refresh and needs a full refresh.
# So content is split into a BW layer (cheap, partial-friendly) and a
# red layer (expensive, full-refresh only). Red changes are batched;
# BW-only changes ride the 1.4 s partial path. Repeated partials
# accumulate ghosting, so a full refresh is forced after N partials
# or at least once a day.
RED_FIELDS_BY_TEMPLATE: dict[str, set[str]] = {
    "clock_calendar": {"countdown_line"},
    "calendar_schedule": {"countdown_line"},
    # M3 phase-1 clock: red hour digits change hourly, so the hour
    # boundary takes a full refresh that doubles as the ghosting
    # reset; the M3 display is registered with
    # max_partials_before_full=59 to match that cycle.
    "m3_clock": {"hour", "countdown_days"},
    "notice": {"note_line"},
    "weather": set(),
    "blank": set(),
}
FULL_REFRESH_MAX_AGE_S = 24 * 3600


@dataclass
class Display:
    display_id: str
    model: str
    width: int
    height: int
    colors: str  # "mono" | "bwr" | "bwy" | "bwry"
    # Site binding: each physical set (office, home, ...) has its own
    # gateway; a gateway only ever receives its own displays.
    gateway_id: str = "gw-office"
    battery_pct: int | None = None
    last_seen: float | None = None
    applied_version: int = 0
    applied_hash: str = ""
    # Measured on the user's hardware; tune per panel after ghosting tests.
    bw_partial_seconds: float = 1.4
    supports_red_partial: bool = False
    max_partials_before_full: int = 20
    partial_count_since_full: int = 0
    last_full_refresh_at: float | None = None


@dataclass
class DesiredState:
    display_id: str
    template: str
    fields: dict
    version: int
    content_hash: str
    bw_hash: str = ""
    red_hash: str = ""
    refresh_mode: str = "full"  # "partial_bw" | "full"
    refresh_reason: str = "first_paint"
    priority: str = "normal"  # low | normal | urgent
    expires_at: float | None = None
    created_at: float = field(default_factory=time.time)


class DisplayStore:
    """In-memory prototype store. Production: swap dicts for SQLite."""

    def __init__(self) -> None:
        self.displays: dict[str, Display] = {}
        self.desired: dict[str, DesiredState] = {}
        self._seen_idempotency_keys: dict[str, int] = {}

    # ---- registry -------------------------------------------------
    def register_display(self, display: Display) -> Display:
        self.displays[display.display_id] = display
        return display

    def list_displays(self) -> list[dict]:
        out = []
        for d in self.displays.values():
            desired = self.desired.get(d.display_id)
            out.append(
                {
                    "display_id": d.display_id,
                    "gateway_id": d.gateway_id,
                    "model": d.model,
                    "width": d.width,
                    "height": d.height,
                    "colors": d.colors,
                    "battery_pct": d.battery_pct,
                    "last_seen": d.last_seen,
                    "applied_version": d.applied_version,
                    "desired_version": desired.version if desired else 0,
                    "in_sync": bool(desired) and d.applied_version == desired.version,
                    "partial_count_since_full": d.partial_count_since_full,
                    "last_full_refresh_at": d.last_full_refresh_at,
                }
            )
        return out

    # ---- refresh policy ---------------------------------------------
    def _decide_refresh(
        self, display: Display, current: DesiredState | None, red_hash: str, priority: str
    ) -> tuple[str, str]:
        if current is None:
            return "full", "first_paint"
        if red_hash != current.red_hash and not display.supports_red_partial:
            # Red pigment cannot partial-refresh on this hardware.
            # Urgent red changes still go full immediately; normal ones
            # are simply decided full here and can be batched by the
            # caller (e.g. Muse writes red changes once each morning).
            return "full", "red_changed_urgent" if priority == "urgent" else "red_changed"
        if display.partial_count_since_full >= display.max_partials_before_full:
            return "full", "partial_limit_ghosting"
        if (
            display.last_full_refresh_at is None
            or time.time() - display.last_full_refresh_at > FULL_REFRESH_MAX_AGE_S
        ):
            return "full", "daily_full"
        return "partial_bw", "bw_only_change"

    # ---- MCP-facing write -----------------------------------------
    def set_desired_content(
        self,
        display_id: str,
        template: str,
        fields: dict,
        priority: str = "normal",
        expires_at: float | None = None,
        idempotency_key: str = "",
        red_fields: list[str] | None = None,
    ) -> dict:
        if display_id not in self.displays:
            return {"ok": False, "error": f"unknown display_id: {display_id}"}
        if idempotency_key and idempotency_key in self._seen_idempotency_keys:
            version = self._seen_idempotency_keys[idempotency_key]
            return {"ok": True, "version": version, "deduped": True, "changed": False}

        display = self.displays[display_id]
        red_keys = set(red_fields) if red_fields is not None else RED_FIELDS_BY_TEMPLATE.get(template, set())
        red_payload = {k: fields[k] for k in sorted(red_keys) if k in fields}
        bw_payload = {
            "template": template,
            "fields": {k: v for k, v in fields.items() if k not in red_keys},
        }
        new_hash = canonical_hash({"template": template, "fields": fields})
        bw_hash = canonical_hash(bw_payload)
        red_hash = canonical_hash(red_payload)
        current = self.desired.get(display_id)
        if current and current.content_hash == new_hash:
            # Same visible content: do not bump version, do not refresh panel.
            return {"ok": True, "version": current.version, "deduped": False, "changed": False}

        refresh_mode, refresh_reason = self._decide_refresh(display, current, red_hash, priority)
        version = (current.version + 1) if current else 1
        self.desired[display_id] = DesiredState(
            display_id=display_id,
            template=template,
            fields=fields,
            version=version,
            content_hash=new_hash,
            bw_hash=bw_hash,
            red_hash=red_hash,
            refresh_mode=refresh_mode,
            refresh_reason=refresh_reason,
            priority=priority,
            expires_at=expires_at,
        )
        if idempotency_key:
            self._seen_idempotency_keys[idempotency_key] = version
        return {
            "ok": True,
            "version": version,
            "hash": new_hash,
            "changed": True,
            "refresh_mode": refresh_mode,
            "refresh_reason": refresh_reason,
        }

    def get_display_state(self, display_id: str) -> dict:
        d = self.displays.get(display_id)
        if not d:
            return {"ok": False, "error": f"unknown display_id: {display_id}"}
        desired = self.desired.get(display_id)
        return {
            "ok": True,
            "display": {
                "display_id": d.display_id,
                "applied_version": d.applied_version,
                "applied_hash": d.applied_hash,
                "battery_pct": d.battery_pct,
                "last_seen": d.last_seen,
                "partial_count_since_full": d.partial_count_since_full,
                "last_full_refresh_at": d.last_full_refresh_at,
            },
            "desired": (
                {
                    "template": desired.template,
                    "fields": desired.fields,
                    "version": desired.version,
                    "hash": desired.content_hash,
                    "bw_hash": desired.bw_hash,
                    "red_hash": desired.red_hash,
                    "refresh_mode": desired.refresh_mode,
                    "refresh_reason": desired.refresh_reason,
                    "priority": desired.priority,
                    "expires_at": desired.expires_at,
                }
                if desired
                else None
            ),
            "in_sync": bool(desired) and d.applied_version == desired.version,
        }

    # ---- gateway-facing -------------------------------------------
    def gateway_poll(self, gateway_id: str, known_versions: dict[str, int]) -> dict:
        """Return only this gateway's displays whose desired version >
        gateway's known version.

        Time authority: the VPS clock (NTP-disciplined) is the source
        of truth. Every poll response carries server_time; the
        gateway syncs its RTC from it (or from NTP directly) and
        schedules minute boundaries and BLE connections from its own
        clock. Muse never participates in timekeeping."""
        updates = []
        for display_id, desired in self.desired.items():
            if self.displays[display_id].gateway_id != gateway_id:
                continue
            if desired.expires_at and desired.expires_at < time.time():
                continue
            if known_versions.get(display_id, 0) < desired.version:
                d = self.displays[display_id]
                updates.append(
                    {
                        "display_id": display_id,
                        "version": desired.version,
                        "hash": desired.content_hash,
                        "bw_hash": desired.bw_hash,
                        "red_hash": desired.red_hash,
                        "refresh_mode": desired.refresh_mode,
                        "refresh_reason": desired.refresh_reason,
                        "template": desired.template,
                        "fields": desired.fields,
                        "width": d.width,
                        "height": d.height,
                        "colors": d.colors,
                        "priority": desired.priority,
                    }
                )
        return {"ok": True, "gateway_id": gateway_id, "updates": updates, "server_time": time.time()}

    def gateway_ack(
        self,
        display_id: str,
        applied_version: int,
        applied_hash: str = "",
        battery_pct: int | None = None,
        refresh_mode_used: str = "",
    ) -> dict:
        d = self.displays.get(display_id)
        if not d:
            return {"ok": False, "error": f"unknown display_id: {display_id}"}
        d.applied_version = max(d.applied_version, applied_version)
        d.applied_hash = applied_hash or d.applied_hash
        d.battery_pct = battery_pct if battery_pct is not None else d.battery_pct
        d.last_seen = time.time()
        # The ACK is the source of truth for ghosting bookkeeping:
        # count what the panel actually did, not what was requested.
        if refresh_mode_used == "full":
            d.partial_count_since_full = 0
            d.last_full_refresh_at = time.time()
        elif refresh_mode_used == "partial_bw":
            d.partial_count_since_full += 1
        return {
            "ok": True,
            "display_id": display_id,
            "applied_version": d.applied_version,
            "partial_count_since_full": d.partial_count_since_full,
        }

    def gateway_status(self) -> dict:
        now = time.time()
        stale = [
            d.display_id
            for d in self.displays.values()
            if d.last_seen is None or now - d.last_seen > 3600
        ]
        return {"ok": True, "displays": self.list_displays(), "stale_displays": stale}
