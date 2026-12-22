#pragma once
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <ctime>
#include <string>

// Pure astronomical Chinese lunar calendar, 24 solar terms, moon phase, and
// progress helpers (Jean Meeus orbital formulas, UTC+8, zero lookup tables).
namespace astro {

struct Lunar {
    int ly;
    int lm;
    int ld;
    bool leap;
    int nextDn;
    int dn;
};

struct TermInfo {
    const char *name;
    int days;
};

struct LabelInfo {
    const char *text;
    bool hi;
};

struct MoonInfo {
    int pct;
    const char *label;
};

inline constexpr double Pi = 3.14159265358979323846;
inline constexpr double Rad = Pi / 180.0;

inline double mod360(double x) {
    const double r = std::fmod(x, 360.0);
    return r < 0.0 ? r + 360.0 : r;
}

inline int floorInt(double x) {
    return static_cast<int>(std::floor(x));
}

inline bool isLeapYear(int y) {
    return (y % 4 == 0 && y % 100 != 0) || (y % 400 == 0);
}

inline int daysInMonth(int y, int m) {
    static constexpr int d[13] = {0, 31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31};
    if (m < 1 || m > 12) return 30;
    return d[m] + ((m == 2 && isLeapYear(y)) ? 1 : 0);
}

inline int dayOfYear(int y, int m, int d) {
    int n = d;
    for (int i = 1; i < m; ++i) n += daysInMonth(y, i);
    return n;
}

inline int daysInYear(int y) {
    return isLeapYear(y) ? 366 : 365;
}

inline double jdOf(int y, int m, int d) {
    if (m <= 2) {
        --y;
        m += 12;
    }
    const int a = floorInt(y / 100.0);
    const int b = 2 - a + floorInt(a / 4.0);
    return floorInt(365.25 * (y + 4716)) + floorInt(30.6001 * (m + 1)) + d + b - 1524.5;
}

inline int cstDay(double jd) {
    return floorInt(jd + 8.0 / 24.0 + 0.5);
}

inline void dateOf(int dn, int &y, int &m, int &d) {
    int a = dn;
    if (dn >= 2299161) {
        const int q = floorInt((dn - 1867216.25) / 36524.25);
        a = dn + 1 + q - floorInt(q / 4.0);
    }
    const int b = a + 1524;
    const int c = floorInt((b - 122.1) / 365.25);
    const int dd = floorInt(365.25 * c);
    const int e = floorInt((b - dd) / 30.6001);
    d = b - dd - floorInt(30.6001 * e);
    m = e < 14 ? e - 1 : e - 13;
    y = m > 2 ? c - 4716 : c - 4715;
}

// 0 = Sunday .. 6 = Saturday
inline int weekday(int y, int m, int d) {
    const int dn = cstDay(jdOf(y, m, d));
    return ((dn + 1) % 7 + 7) % 7;
}

inline int isoWeek(int y, int m, int d) {
    const int dn = cstDay(jdOf(y, m, d));
    const int wd = (dn + 7) % 7; // 0 = Monday .. 6 = Sunday
    const int thuDn = dn + 3 - wd;
    int ty = 0, tm = 0, td = 0;
    dateOf(thuDn, ty, tm, td);
    const int jan1 = cstDay(jdOf(ty, 1, 1));
    return (thuDn - jan1) / 7 + 1;
}

inline double sunLon(double jd) {
    const double t = (jd - 2451545.0) / 36525.0;
    const double l0 = mod360(280.46646 + 36000.76983 * t + 0.0003032 * t * t);
    const double m = mod360(357.52911 + 35999.05029 * t - 0.0001537 * t * t) * Rad;
    const double c = (1.914602 - 0.004817 * t - 0.000014 * t * t) * std::sin(m) +
                     (0.019993 - 0.000101 * t) * std::sin(2.0 * m) +
                     0.000289 * std::sin(3.0 * m);
    const double om = (125.04 - 1934.136 * t) * Rad;
    return mod360(l0 + c - 0.00569 - 0.00478 * std::sin(om));
}

inline double termJd(int y, int m, double deg) {
    double jd = jdOf(y, m, 15);
    for (int i = 0; i < 8; ++i) {
        const double df = mod360(deg - sunLon(jd) + 180.0) - 180.0;
        jd += df / 0.98564736;
    }
    return jd;
}

inline double nmJd(int k) {
    const double t = k / 1236.85;
    const double t2 = t * t;
    const double t3 = t2 * t;
    const double t4 = t3 * t;
    const double jde = 2451550.09766 + 29.530588861 * k + 0.00015437 * t2 -
                       1.5e-7 * t3 + 7.3e-10 * t4;
    const double m = mod360(2.5534 + 29.10535670 * k - 1.4e-6 * t2 - 1.1e-7 * t3) * Rad;
    const double mp = mod360(201.5643 + 385.81693528 * k + 0.0107582 * t2 +
                             1.238e-5 * t3 - 5.8e-8 * t4) * Rad;
    const double f = mod360(160.7108 + 390.67050284 * k - 0.0016118 * t2 -
                            2.27e-6 * t3 + 1.1e-8 * t4) * Rad;
    const double e = 1.0 - 0.002516 * t - 7.4e-6 * t2;
    return jde - 0.40720 * std::sin(mp) + 0.17241 * e * std::sin(m) +
           0.01608 * std::sin(2.0 * mp) + 0.01039 * std::sin(2.0 * f) +
           0.00739 * e * std::sin(mp - m) - 0.00514 * e * std::sin(mp + m) +
           0.00208 * e * e * std::sin(2.0 * m) - 0.00111 * std::sin(mp - 2.0 * f) -
           0.00057 * std::sin(mp + 2.0 * f) + 0.00056 * e * std::sin(2.0 * mp + m) -
           0.00042 * std::sin(3.0 * mp) + 0.00042 * e * std::sin(m + 2.0 * f) +
           0.00038 * e * std::sin(m - 2.0 * f) - 0.00024 * std::sin(2.0 * mp - m);
}

inline int nmLe(int dn) {
    int k = floorInt((dn - 2451550.5) / 29.530588861);
    while (cstDay(nmJd(k + 1)) <= dn) ++k;
    while (cstDay(nmJd(k)) > dn) --k;
    return k;
}

inline int monthIndex(int dn) {
    return floorInt(sunLon(dn - 0.5 - 8.0 / 24.0) / 30.0);
}

inline int month11k(int y) {
    return nmLe(cstDay(termJd(y, 12, 270.0)));
}

inline Lunar lunar(int y, int m, int d) {
    const int dn = cstDay(jdOf(y, m, d));
    const int k = nmLe(dn);
    const int a11 = month11k(y);
    const int prev11 = k < a11 ? month11k(y - 1) : a11;
    const int next11 = k < a11 ? a11 : month11k(y + 1);
    int lp = -1;
    if (next11 - prev11 == 13) {
        int pi = monthIndex(cstDay(nmJd(prev11)));
        for (int i = 1; i < 14; ++i) {
            const int ci = monthIndex(cstDay(nmJd(prev11 + i)));
            if (ci == pi) {
                lp = i - 1;
                break;
            }
            pi = ci;
        }
    }
    const int off = k - prev11;
    const bool isLeap = lp > 0 && off == lp;
    const int lm = ((lp > 0 && off >= lp) ? (off + 9) : (off + 10)) % 12 + 1;
    const int sy = k >= a11 ? y : y - 1;
    const int ly = (lm >= 11 && off < 3) ? sy : sy + ((off >= 2 && !(lp == 1 && off == 2)) ? 1 : 0);
    return Lunar{ly, lm, dn - cstDay(nmJd(k)) + 1, isLeap, cstDay(nmJd(k + 1)), dn};
}

inline constexpr const char *termNames[24] = {
    "春分", "清明", "谷雨", "立夏", "小满", "芒种", "夏至", "小暑",
    "大暑", "立秋", "处暑", "白露", "秋分", "寒露", "霜降", "立冬",
    "小雪", "大雪", "冬至", "小寒", "大寒", "立春", "雨水", "惊蛰"
};
inline constexpr int termMo[24] = {
    3, 3, 4, 4, 5, 5, 6, 6, 7, 7, 8, 8, 9, 9, 10, 10, 11, 11, 12, 1, 1, 2, 2, 3
};
inline constexpr const char *mNames[13] = {
    "", "正月", "二月", "三月", "四月", "五月", "六月",
    "七月", "八月", "九月", "十月", "冬月", "腊月"
};
inline constexpr const char *dNames[31] = {
    "", "初一", "初二", "初三", "初四", "初五", "初六", "初七", "初八", "初九", "初十",
    "十一", "十二", "十三", "十四", "十五", "十六", "十七", "十八", "十九", "二十",
    "廿一", "廿二", "廿三", "廿四", "廿五", "廿六", "廿七", "廿八", "廿九", "三十"
};
inline constexpr const char *stems[10] = {"甲", "乙", "丙", "丁", "戊", "己", "庚", "辛", "壬", "癸"};
inline constexpr const char *branches[12] = {"子", "丑", "寅", "卯", "辰", "巳", "午", "未", "申", "酉", "戌", "亥"};
inline constexpr const char *zodiac[12] = {"鼠", "牛", "虎", "兔", "龙", "蛇", "马", "羊", "猴", "鸡", "狗", "猪"};
inline constexpr const char *wdNames[7] = {"周日", "周一", "周二", "周三", "周四", "周五", "周六"};

struct TermDay {
    const char *name;
    int dn;
};

inline std::array<TermDay, 24> yearTerms(int y) {
    std::array<TermDay, 24> out{};
    for (int i = 0; i < 24; ++i)
        out[i] = TermDay{termNames[i], cstDay(termJd(y, termMo[i], i * 15.0))};
    std::sort(out.begin(), out.end(), [](const TermDay &a, const TermDay &b) {
        return a.dn < b.dn;
    });
    return out;
}

inline std::array<const char *, 32> monthTerms(int y, int m) {
    std::array<const char *, 32> out{};
    for (const auto &t : yearTerms(y)) {
        int ty = 0, tm = 0, td = 0;
        dateOf(t.dn, ty, tm, td);
        if (ty == y && tm == m && td >= 1 && td <= 31) out[td] = t.name;
    }
    return out;
}

inline const char *solarFest(int m, int d) {
    if (m == 1 && d == 1) return "元旦";
    if (m == 3 && d == 8) return "妇女";
    if (m == 5 && d == 1) return "劳动";
    if (m == 6 && d == 1) return "儿童";
    if (m == 10 && d == 1) return "国庆";
    if (m == 12 && d == 25) return "圣诞";
    return nullptr;
}

inline const char *lunarFest(int lm, int ld) {
    if (lm == 1 && ld == 1) return "春节";
    if (lm == 1 && ld == 15) return "元宵";
    if (lm == 5 && ld == 5) return "端午";
    if (lm == 7 && ld == 7) return "七夕";
    if (lm == 8 && ld == 15) return "中秋";
    if (lm == 9 && ld == 9) return "重阳";
    if (lm == 12 && ld == 8) return "腊八";
    return nullptr;
}

inline LabelInfo label(int y, int m, int d, const std::array<const char *, 32> &tm) {
    const auto lu = lunar(y, m, d);
    if (!lu.leap && lu.lm == 12 && lu.nextDn - lu.dn == 1) return LabelInfo{"除夕", true};
    if (!lu.leap) {
        if (const char *lf = lunarFest(lu.lm, lu.ld)) return LabelInfo{lf, true};
    }
    if (const char *sf = solarFest(m, d)) return LabelInfo{sf, true};
    if (d >= 1 && d <= 31 && tm[d]) return LabelInfo{tm[d], true};
    if (lu.ld == 1) return LabelInfo{mNames[lu.lm], false}; // caller adds 闰 prefix if lu.leap
    return LabelInfo{dNames[lu.ld], false};
}

inline std::string monthStr(const Lunar &lu) {
    std::string s = lu.leap ? "闰" : "";
    s += mNames[lu.lm];
    s += dNames[lu.ld];
    return s;
}

inline std::string ganzhiYear(int ly) {
    const int s = ((ly - 4) % 10 + 10) % 10;
    const int b = ((ly - 4) % 12 + 12) % 12;
    return std::string(stems[s]) + branches[b] + zodiac[b] + "年";
}

inline TermInfo nextTerm(int y, int m, int d) {
    const int dn = cstDay(jdOf(y, m, d));
    for (int yy : {y, y + 1}) {
        for (const auto &t : yearTerms(yy)) {
            if (t.dn >= dn) return TermInfo{t.name, t.dn - dn};
        }
    }
    return TermInfo{"", 0};
}

inline MoonInfo moon(int y, int m, int d, int hour = 12) {
    const double jd = jdOf(y, m, d) + (hour - 8.0) / 24.0;
    const int dn = cstDay(jdOf(y, m, d));
    const int k = nmLe(dn);
    const double prev = nmJd(k);
    const double next = nmJd(k + 1);
    const double span = next - prev;
    double age = (jd - prev) / (span > 0.0 ? span : 29.530588861);
    age -= std::floor(age);
    const int pct = std::max(0, std::min(100, static_cast<int>(std::lround(50.0 * (1.0 - std::cos(2.0 * Pi * age))))));
    const char *name = "新月";
    if (age < 0.035 || age >= 0.965) name = "新月";
    else if (age < 0.215) name = "峨眉月";
    else if (age < 0.285) name = "上弦月";
    else if (age < 0.465) name = "盈凸月";
    else if (age < 0.535) name = "满月";
    else if (age < 0.715) name = "亏凸月";
    else if (age < 0.785) name = "下弦月";
    else name = "残月";
    return MoonInfo{pct, name};
}

inline int daysUntilSolar(int y, int m, int d, int tm, int td) {
    const int nowDn = cstDay(jdOf(y, m, d));
    int target = cstDay(jdOf(y, tm, td));
    if (target < nowDn) target = cstDay(jdOf(y + 1, tm, td));
    return target - nowDn;
}

inline int daysUntilSpring(int y, int m, int d) {
    const int nowDn = cstDay(jdOf(y, m, d));
    for (int yy : {y, y + 1}) {
        const int a11 = month11k(yy - 1);
        const int b11 = month11k(yy);
        int lp = -1;
        if (b11 - a11 == 13) {
            int pi = monthIndex(cstDay(nmJd(a11)));
            for (int i = 1; i < 14; ++i) {
                const int ci = monthIndex(cstDay(nmJd(a11 + i)));
                if (ci == pi) { lp = i - 1; break; }
                pi = ci;
            }
        }
        const int cnyOff = (lp > 0 && lp <= 2) ? 3 : 2;
        const int cnyDn = cstDay(nmJd(a11 + cnyOff));
        if (cnyDn >= nowDn) return cnyDn - nowDn;
    }
    return 0;
}

inline bool parseYmd(const char *s, int &y, int &m, int &d) {
    if (!s || std::strlen(s) != 10 || s[4] != '-' || s[7] != '-') return false;
    auto digit = [](char c) { return c >= '0' && c <= '9'; };
    for (int i : {0, 1, 2, 3, 5, 6, 8, 9})
        if (!digit(s[i])) return false;
    y = (s[0] - '0') * 1000 + (s[1] - '0') * 100 + (s[2] - '0') * 10 + (s[3] - '0');
    m = (s[5] - '0') * 10 + (s[6] - '0');
    d = (s[8] - '0') * 10 + (s[9] - '0');
    return y >= 1970 && y <= 2099 && m >= 1 && m <= 12 && d >= 1 && d <= daysInMonth(y, m);
}

inline std::string field(const char *key, const struct tm &now) {
    if (!key) return "";
    const int y = now.tm_year + 1900;
    const int m = now.tm_mon + 1;
    const int d = now.tm_mday;
    const int wd = weekday(y, m, d);
    char buf[32]{};
    if (!std::strcmp(key, "date.ymd")) {
        std::snprintf(buf, sizeof(buf), "%04d-%02d-%02d", y, m, d);
        return buf;
    }
    if (!std::strcmp(key, "date.md")) {
        std::snprintf(buf, sizeof(buf), "%d月%d日", m, d);
        return buf;
    }
    if (!std::strcmp(key, "date.ym")) {
        std::snprintf(buf, sizeof(buf), "%04d年%d月", y, m);
        return buf;
    }
    if (!std::strcmp(key, "date.year")) {
        std::snprintf(buf, sizeof(buf), "%04d", y);
        return buf;
    }
    if (!std::strcmp(key, "date.day")) {
        std::snprintf(buf, sizeof(buf), "%02d", d);
        return buf;
    }
    if (!std::strcmp(key, "date.weekday")) return wdNames[wd];
    if (!std::strcmp(key, "date.week")) {
        std::snprintf(buf, sizeof(buf), "第%d周", isoWeek(y, m, d));
        return buf;
    }
    if (!std::strcmp(key, "date.weeknum")) {
        std::snprintf(buf, sizeof(buf), "%02d", isoWeek(y, m, d));
        return buf;
    }
    const auto lu = lunar(y, m, d);
    if (!std::strcmp(key, "lunar.short")) return monthStr(lu);
    if (!std::strcmp(key, "lunar.ganzhi")) return ganzhiYear(lu.ly);
    if (!std::strcmp(key, "lunar.day")) return dNames[lu.ld];
    if (!std::strcmp(key, "term.next")) return nextTerm(y, m, d).name;
    if (!std::strcmp(key, "term.next_in")) {
        const auto nt = nextTerm(y, m, d);
        if (!nt.days) return std::string("今日") + nt.name;
        std::snprintf(buf, sizeof(buf), "%s%d天", nt.name, nt.days);
        return buf;
    }
    if (!std::strcmp(key, "moon.label")) return moon(y, m, d, now.tm_hour).label;
    if (!std::strcmp(key, "moon.pct")) {
        std::snprintf(buf, sizeof(buf), "%d%%", moon(y, m, d, now.tm_hour).pct);
        return buf;
    }
    if (!std::strcmp(key, "progress.day")) {
        const int pct = (now.tm_hour * 60 + now.tm_min) * 100 / 1440;
        std::snprintf(buf, sizeof(buf), "%d%%", std::max(0, std::min(100, pct)));
        return buf;
    }
    if (!std::strcmp(key, "progress.week")) {
        const int wdMon = (wd + 6) % 7;
        const int pct = (wdMon * 1440 + now.tm_hour * 60 + now.tm_min) * 100 / (7 * 1440);
        std::snprintf(buf, sizeof(buf), "%d%%", std::max(0, std::min(100, pct)));
        return buf;
    }
    if (!std::strcmp(key, "progress.month")) {
        const int pct = d * 100 / daysInMonth(y, m);
        std::snprintf(buf, sizeof(buf), "%d%%", std::max(0, std::min(100, pct)));
        return buf;
    }
    if (!std::strcmp(key, "progress.year")) {
        const int pct = dayOfYear(y, m, d) * 100 / daysInYear(y);
        std::snprintf(buf, sizeof(buf), "%d%%", std::max(0, std::min(100, pct)));
        return buf;
    }
    if (!std::strcmp(key, "countdown.newyear")) {
        std::snprintf(buf, sizeof(buf), "%d", daysUntilSolar(y, m, d, 1, 1));
        return buf;
    }
    if (!std::strcmp(key, "countdown.spring")) {
        std::snprintf(buf, sizeof(buf), "%d", daysUntilSpring(y, m, d));
        return buf;
    }
    return "";
}

} // namespace astro
