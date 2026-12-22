"""Deterministic rule engine: everything that does NOT need an LLM.

Muse (LLM) writes a day plan once a day and reacts to exceptions.
The VPS rules below derive all screen states from the day plan, the
clock, and weather data. The ESP32-S3 gateway renders minute-level
M3 frames locally from an asset pack. Token cost lives only in the
day-plan write and event-driven updates, which piggyback on Muse's
existing exam-prep turns.
"""
from __future__ import annotations

from dataclasses import dataclass
from datetime import date, datetime, time, timedelta


@dataclass
class ScheduleItem:
    start: time
    end: time
    label: str
    kind: str  # "class" | "study" | "check" | "other"


def _dt(d: date, t: time) -> datetime:
    return datetime.combine(d, t)


def strip_states(items: list[ScheduleItem], now: datetime) -> list[tuple[str, str, str]]:
    """XL3 right-strip states at `now`: done / next / future.

    The first not-yet-ended item is "next" (shown inverse-video);
    items that already ended are "done". Pure clock arithmetic.
    """
    out: list[tuple[str, str, str]] = []
    next_assigned = False
    for it in items:
        if now >= _dt(now.date(), it.end):
            state = "done"
        elif not next_assigned:
            state = "next"
            next_assigned = True
        else:
            state = "future"
        out.append((it.start.strftime("%H:%M"), it.label, state))
    return out


def next_event(items: list[ScheduleItem], now: datetime) -> tuple[ScheduleItem, int] | None:
    """Next schedule item and whole minutes until it starts (0 if running)."""
    for it in items:
        start, end = _dt(now.date(), it.start), _dt(now.date(), it.end)
        if now < start:
            return it, int((start - now).total_seconds() // 60)
        if start <= now < end:
            return it, 0
    return None


def countdown_days(target: date, today: date) -> int:
    return (target - today).days


def weather_changed(old: dict, new: dict) -> bool:
    """VPS weather rule: re-render only on meaningful change.

    Meaningful = condition change, rain start/stop, warning change,
    or temperature moved by >= 2 degrees. No LLM involved.
    """
    if old.get("condition") != new.get("condition"):
        return True
    if old.get("rain_next_3h") != new.get("rain_next_3h"):
        return True
    if old.get("warning") != new.get("warning"):
        return True
    try:
        return abs(float(new["temp_c"]) - float(old["temp_c"])) >= 2.0
    except (KeyError, TypeError, ValueError):
        return True


def segment_state(items: list[ScheduleItem], now: datetime) -> dict | None:
    """Current/next schedule segment at minute granularity.

    There is deliberately no dynamic countdown: each BLE connection
    costs ~20 s before the panel reacts (user-measured 2026-12-13),
    so per-second or 30 s timer displays are infeasible. Segment
    info (label, end time, minutes left) updates only with the
    minute clock partial.
    """
    t = now.time()
    for it in items:
        if it.start <= t < it.end:
            mins_left = int(
                (datetime.combine(now.date(), it.end) - now).total_seconds() // 60
            )
            return {
                "state": "running",
                "label": it.label,
                "ends_at": it.end.strftime("%H:%M"),
                "minutes_left": mins_left,
            }
    nxt = next_event(items, now)
    if nxt:
        item, mins = nxt
        return {
            "state": "next",
            "label": item.label,
            "starts_at": item.start.strftime("%H:%M"),
            "minutes_until": mins,
        }
    return None


def full_refresh_due(last_full: datetime | None, now: datetime, partials: int, max_partials: int = 20) -> bool:
    """Ghosting guard: full refresh at the daily 07:00 slot, after
    max_partials partials, or if no full refresh happened today."""
    if partials >= max_partials:
        return True
    if last_full is None or last_full.date() < now.date():
        return now.time() >= time(7, 0)
    return False


def m3_mode(now: datetime, segment: dict | None) -> str:
    """M3 screen mode by rule: segment face while a schedule item
    runs, clock+next in waking hours, frozen night face
    23:00-07:00. No dynamic timer mode (BLE connect latency)."""
    if now.time() >= time(23, 0) or now.time() < time(7, 0):
        return "night"
    if segment and segment.get("state") == "running":
        return "segment"
    return "clock_next"
