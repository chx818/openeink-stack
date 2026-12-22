"""Verify pure astronomical lunar calendar, terms, moon phase, and progress fields."""
import shutil
import subprocess
import tempfile
import unittest
from pathlib import Path
from test_m3_lines import GATEWAY

CPP = r'''
#include <cstdio>
#include <cstring>
#include <ctime>
#include "astro_calendar.h"

int main() {
    auto check = [](bool ok, const char *msg) {
        if (!ok) { fprintf(stderr, "FAIL: %s\n", msg); return false; }
        return true;
    };
    bool ok = true;
    struct Case { int y, m, d; const char *expect; const char *gz; };
    Case cases[] = {
        {2024, 2, 10, "正月初一", "甲辰龙年"},
        {2025, 1, 29, "正月初一", "乙巳蛇年"},
        {2025, 7, 25, "闰六月初一", "乙巳蛇年"},
        {2026, 2, 17, "正月初一", "丙午马年"},
        {2026, 9, 25, "八月十五", "丙午马年"},
        {2026, 12, 9, "冬月初一", "丙午马年"},
        {2026, 12, 20, "冬月十二", "丙午马年"},
        {2027, 2, 6, "正月初一", "丁未羊年"},
        {2028, 1, 26, "正月初一", "戊申猴年"},
        {2028, 6, 23, "闰五月初一", "戊申猴年"},
        {2029, 2, 13, "正月初一", "己酉鸡年"},
        {2030, 2, 3, "正月初一", "庚戌狗年"},
    };
    for (const auto &c : cases) {
        auto lu = astro::lunar(c.y, c.m, c.d);
        auto s = astro::monthStr(lu);
        auto gz = astro::ganzhiYear(lu.ly);
        if (s != c.expect) { fprintf(stderr, "LUNAR %d-%d-%d got %s want %s\n", c.y, c.m, c.d, s.c_str(), c.expect); ok = false; }
        if (gz != c.gz) { fprintf(stderr, "GZ %d-%d-%d got %s want %s\n", c.y, c.m, c.d, gz.c_str(), c.gz); ok = false; }
    }
    auto t26_9 = astro::monthTerms(2026, 9);
    ok &= check(t26_9[7] && !strcmp(t26_9[7], "白露"), "2026-09-07 白露");
    auto t26_12 = astro::monthTerms(2026, 12);
    ok &= check(t26_12[7] && !strcmp(t26_12[7], "大雪"), "2026-12-07 大雪");
    ok &= check(t26_12[22] && !strcmp(t26_12[22], "冬至"), "2026-12-22 冬至");
    auto nt = astro::nextTerm(2026, 12, 20);
    ok &= check(!strcmp(nt.name, "冬至") && nt.days == 2, "nextTerm 2026-12-20");
    // Verify daysUntilSpring hits actual 正月初一 (not leap) for 2024..2032.
    for (int y = 2024; y <= 2032; ++y) {
        int delta = astro::daysUntilSpring(y, 1, 1);
        int dn = astro::cstDay(astro::jdOf(y, 1, 1)) + delta;
        int ty = 0, tm = 0, td = 0;
        astro::dateOf(dn, ty, tm, td);
        auto lu = astro::lunar(ty, tm, td);
        if (delta < 0 || delta > 60 || lu.lm != 1 || lu.ld != 1 || lu.leap) {
            fprintf(stderr, "SPRING %d -> %d-%d-%d (%s)\n", y, ty, tm, td, astro::monthStr(lu).c_str());
            ok = false;
        }
    }
    // Check field() on 2026-12-20 12:00 (Sunday)
    struct tm tm{};
    tm.tm_year = 2026 - 1900; tm.tm_mon = 11; tm.tm_mday = 20; tm.tm_hour = 12; tm.tm_min = 0;
    ok &= check(astro::field("date.ymd", tm) == "2026-12-20", "date.ymd");
    ok &= check(astro::field("date.weekday", tm) == "周日", "date.weekday");
    ok &= check(astro::field("date.week", tm) == "第51周", "date.week");
    ok &= check(astro::field("lunar.short", tm) == "冬月十二", "lunar.short");
    ok &= check(astro::field("term.next_in", tm) == "冬至2天", "term.next_in");
    ok &= check(astro::field("progress.day", tm) == "50%", "progress.day");
    ok &= check(astro::field("progress.week", tm) == "92%", "progress.week");
    ok &= check(astro::field("countdown.newyear", tm) == "12", "countdown.newyear");
    ok &= check(astro::field("countdown.spring", tm) == "48", "countdown.spring");
    // New moon & full moon sanity (2026-12-09 new moon, 2026-12-24 full moon)
    auto nm = astro::moon(2026, 12, 9, 12);
    auto fm = astro::moon(2026, 12, 24, 12);
    ok &= check(nm.pct <= 5 && !strcmp(nm.label, "新月"), "new moon 2026-12-09");
    ok &= check(fm.pct >= 95 && !strcmp(fm.label, "满月"), "full moon 2026-12-24");
    int py = 0, pm = 0, pd = 0;
    ok &= check(astro::parseYmd("2028-02-29", py, pm, pd) && py == 2028 && pm == 2 && pd == 29, "leap feb 29 valid");
    ok &= check(!astro::parseYmd("2026-02-29", py, pm, pd), "non-leap feb 29 invalid");
    ok &= check(!astro::parseYmd("2026-13-01", py, pm, pd), "month 13 invalid");
    // Verify 2026-12-20 weekday and ISO week
    ok &= check(astro::weekday(2026, 12, 20) == 0, "weekday 2026-12-20 is Sun");
    ok &= check(astro::weekday(2026, 12, 21) == 1, "weekday 2026-12-21 is Mon");
    return ok ? 0 : 1;
}
'''


class AstroCalendarTests(unittest.TestCase):
    def test_astro_calendar_cpp(self):
        with tempfile.TemporaryDirectory() as tmp:
            folder = Path(tmp)
            src = folder / 'astro.cpp'
            exe = folder / 'astro.exe'
            src.write_text(CPP, encoding='utf8')
            subprocess.run([shutil.which('g++'), '-std=c++17', '-Wall', '-Wextra', '-Werror',
                            '-I', GATEWAY / 'include', src, '-o', exe], check=True)
            res = subprocess.run([exe], capture_output=True, text=True)
            self.assertEqual(res.returncode, 0, res.stderr)


if __name__ == '__main__':
    unittest.main()
