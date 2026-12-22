import sys
import unittest
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "vps"))

from core import Display, DisplayStore  # noqa: E402
from renderer import render_clock_calendar, render_clock_calendar_bwr  # noqa: E402


class TestCore(unittest.TestCase):
    def setUp(self):
        self.store = DisplayStore()
        self.store.register_display(Display("desk-42", "demo", 400, 300, "bwr"))

    def test_set_poll_ack_cycle(self):
        r = self.store.set_desired_content(
            "desk-42", "clock_calendar", {"date_line": "12月13日"}, idempotency_key="k1"
        )
        self.assertTrue(r["ok"] and r["changed"] and r["version"] == 1)
        poll = self.store.gateway_poll("gw-office", {"desk-42": 0})
        self.assertEqual(self.store.gateway_poll("gw-home", {"desk-42": 0})["updates"], [])
        self.assertEqual(len(poll["updates"]), 1)
        ack = self.store.gateway_ack("desk-42", 1, r["hash"], battery_pct=87)
        self.assertTrue(ack["ok"])
        state = self.store.get_display_state("desk-42")
        self.assertTrue(state["in_sync"])
        self.assertEqual(state["display"]["battery_pct"], 87)

    def test_unchanged_content_does_not_bump_version(self):
        self.store.set_desired_content("desk-42", "notice", {"note_line": "hi"})
        r2 = self.store.set_desired_content("desk-42", "notice", {"note_line": "hi"})
        self.assertFalse(r2["changed"])
        self.assertEqual(r2["version"], 1)

    def test_idempotency_key_dedupes_retry(self):
        self.store.set_desired_content("desk-42", "notice", {"note_line": "a"}, idempotency_key="k9")
        r = self.store.set_desired_content("desk-42", "notice", {"note_line": "b"}, idempotency_key="k9")
        self.assertTrue(r["deduped"])
        self.assertEqual(self.store.get_display_state("desk-42")["desired"]["version"], 1)

    def test_unknown_display_rejected(self):
        r = self.store.set_desired_content("nope", "notice", {})
        self.assertFalse(r["ok"])

    def test_renderer_produces_panel_sized_image(self):
        img = render_clock_calendar(
            {"date_line": "12月13日", "weekday": "星期日", "weather_line": "多云"},
            400,
            300,
        )
        self.assertEqual(img.size, (400, 300))

    def _paint_and_ack_full(self, fields):
        r = self.store.set_desired_content("desk-42", "clock_calendar", fields)
        self.store.gateway_ack("desk-42", r["version"], r.get("hash", ""), refresh_mode_used="full")
        return r

    def test_bw_only_change_uses_partial(self):
        self._paint_and_ack_full({"date_line": "12月13日", "countdown_line": "83天", "weather_line": "多云"})
        r = self.store.set_desired_content(
            "desk-42", "clock_calendar",
            {"date_line": "12月13日", "countdown_line": "83天", "weather_line": "小雨"},
        )
        self.assertEqual(r["refresh_mode"], "partial_bw")
        self.assertEqual(r["refresh_reason"], "bw_only_change")

    def test_red_change_forces_full(self):
        self._paint_and_ack_full({"date_line": "12月13日", "countdown_line": "83天", "weather_line": "多云"})
        r = self.store.set_desired_content(
            "desk-42", "clock_calendar",
            {"date_line": "12月14日", "countdown_line": "82天", "weather_line": "多云"},
        )
        self.assertEqual(r["refresh_mode"], "full")
        self.assertEqual(r["refresh_reason"], "red_changed")

    def test_partial_limit_forces_full_and_ack_resets_counter(self):
        self._paint_and_ack_full({"date_line": "12月13日", "countdown_line": "83天", "weather_line": "多云"})
        d = self.store.displays["desk-42"]
        d.partial_count_since_full = d.max_partials_before_full
        r = self.store.set_desired_content(
            "desk-42", "clock_calendar",
            {"date_line": "12月13日", "countdown_line": "83天", "weather_line": "晴"},
        )
        self.assertEqual(r["refresh_mode"], "full")
        self.assertEqual(r["refresh_reason"], "partial_limit_ghosting")
        ack = self.store.gateway_ack("desk-42", r["version"], refresh_mode_used="full")
        self.assertEqual(ack["partial_count_since_full"], 0)

    def test_partial_ack_increments_counter(self):
        self._paint_and_ack_full({"date_line": "12月13日", "countdown_line": "83天", "weather_line": "多云"})
        r = self.store.set_desired_content(
            "desk-42", "clock_calendar",
            {"date_line": "12月13日", "countdown_line": "83天", "weather_line": "晴"},
        )
        ack = self.store.gateway_ack("desk-42", r["version"], refresh_mode_used="partial_bw")
        self.assertEqual(ack["partial_count_since_full"], 1)

    def test_bwr_renderer_planes_and_red_preview(self):
        fields = {
            "date_line": "12月13日", "weekday": "星期日", "weather_line": "多云",
            "countdown_line": "距笔试约83天", "next_line": "40题混合限时",
        }
        for w, h in ((250, 122), (400, 300)):  # Stellar M3, Stellar XL3
            bw, red, preview = render_clock_calendar_bwr(fields, w, h)
            self.assertEqual(bw.size, (w, h))
            self.assertEqual(red.size, (w, h))
            colors = preview.getcolors(maxcolors=100000)
            self.assertTrue(any(c == (200, 0, 0) for _, c in colors), f"no red pixels at {w}x{h}")


if __name__ == "__main__":
    unittest.main()
