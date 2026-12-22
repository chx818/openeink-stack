import sys
import unittest
from datetime import date, datetime, time
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "vps"))

from assetpack import build_asset_pack, compose_m3_clock_frame, compose_m3_timer_frame  # noqa: E402
from rules import (  # noqa: E402
    ScheduleItem,
    countdown_days,
    full_refresh_due,
    m3_mode,
    next_event,
    strip_states,
    segment_state,
    weather_changed,
)

ITEMS = [
    ScheduleItem(time(8, 0), time(8, 45), "信息技术", "class"),
    ScheduleItem(time(14, 40), time(15, 10), "备考事业编", "study"),
    ScheduleItem(time(19, 30), time(20, 0), "教资段", "study"),
]


class TestRules(unittest.TestCase):
    def test_strip_states_at_1427(self):
        states = strip_states(ITEMS, datetime(2026, 12, 14, 14, 27))
        self.assertEqual([s[2] for s in states], ["done", "next", "future"])

    def test_next_event_minutes(self):
        item, mins = next_event(ITEMS, datetime(2026, 12, 14, 14, 27))
        self.assertEqual(item.label, "备考事业编")
        self.assertEqual(mins, 13)

    def test_next_event_running(self):
        item, mins = next_event(ITEMS, datetime(2026, 12, 14, 14, 50))
        self.assertEqual((item.label, mins), ("备考事业编", 0))

    def test_countdown(self):
        self.assertEqual(countdown_days(date(2027, 3, 6), date(2026, 12, 14)), 82)

    def test_weather_threshold(self):
        old = {"condition": "多云", "temp_c": 18, "rain_next_3h": False, "warning": ""}
        self.assertFalse(weather_changed(old, {"condition": "多云", "temp_c": 19, "rain_next_3h": False, "warning": ""}))
        self.assertTrue(weather_changed(old, {"condition": "多云", "temp_c": 16, "rain_next_3h": False, "warning": ""}))
        self.assertTrue(weather_changed(old, {"condition": "多云", "temp_c": 18, "rain_next_3h": True, "warning": ""}))

    def test_segment_state(self):
        items = [ScheduleItem(time(14, 40), time(15, 10), "备考事业编", "study")]
        running = segment_state(items, datetime(2026, 12, 14, 14, 45))
        self.assertEqual(running["state"], "running")
        self.assertEqual(running["ends_at"], "15:10")
        self.assertEqual(running["minutes_left"], 25)
        nxt = segment_state(items, datetime(2026, 12, 14, 14, 8))
        self.assertEqual(nxt["state"], "next")
        self.assertEqual(nxt["starts_at"], "14:40")
        self.assertEqual(nxt["minutes_until"], 32)
        self.assertIsNone(segment_state(items, datetime(2026, 12, 14, 16, 0)))

    def test_full_refresh_due(self):
        self.assertTrue(full_refresh_due(None, datetime(2026, 12, 14, 7, 0), 0))
        self.assertFalse(full_refresh_due(datetime(2026, 12, 14, 7, 0), datetime(2026, 12, 14, 15, 0), 3))
        self.assertTrue(full_refresh_due(datetime(2026, 12, 14, 7, 0), datetime(2026, 12, 14, 15, 0), 20))

    def test_m3_mode(self):
        self.assertEqual(m3_mode(datetime(2026, 12, 14, 23, 30), None), "night")
        self.assertEqual(m3_mode(datetime(2026, 12, 14, 14, 27), None), "clock_next")
        items = [ScheduleItem(time(14, 40), time(15, 10), "备考事业编", "study")]
        running = segment_state(items, datetime(2026, 12, 14, 14, 45))
        self.assertEqual(m3_mode(datetime(2026, 12, 14, 14, 45), running), "segment")

    def test_gateway_composes_clock_frame(self):
        pack = build_asset_pack("12月14日 星期一", ["备考事业编", "剩余"])
        frame = compose_m3_clock_frame(pack, "14:27", "备考事业编", 13)
        self.assertEqual(frame.size, (250, 122))
        timer = compose_m3_timer_frame(pack, "备考事业编", "07:32", 0.16)
        self.assertEqual(timer.size, (250, 122))


if __name__ == "__main__":
    unittest.main()
