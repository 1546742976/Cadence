// SPDX-License-Identifier: LicenseRef-MITNC-1.1
#include "calendar.hpp"
#include <algorithm>
#include <chrono>
#include <ctime>
#include <cwchar>

namespace planner {
using namespace std::chrono;

std::optional<Minute> parseDay(std::wstring s) {
    std::replace(s.begin(), s.end(), L'/', L'-');
    int y, m, d;
    wchar_t extra;
    if (std::swscanf(s.c_str(), L"%4d-%2d-%2d%lc", &y, &m, &d, &extra) != 3 ||
        y < 1970 || y > 2199 || m < 1 || m > 12 || d < 1 || d > 31) return {};
    year_month_day date{year{y},month(unsigned(m)),day(unsigned(d))};
    if (!date.ok()) return {};
    return sys_days(date).time_since_epoch().count() * 1LL * Day;
}

int parseTime(const std::wstring& text) {
    int h, m;
    wchar_t extra;
    if (std::swscanf(text.c_str(), L"%2d:%2d%lc", &h, &m, &extra) != 2 ||
        h < 0 || h >= 24 || m < 0 || m >= 60) return -1;
    return h * 60 + m;
}

std::wstring dayText(Minute t) {
    year_month_day date{sys_days{days{dayStart(t)/Day}}};
    wchar_t buf[24];
    std::swprintf(buf, 24, L"%04d-%02u-%02u", int(date.year()), unsigned(date.month()), unsigned(date.day()));
    return buf;
}

std::wstring clockText(Minute t) {
    int minutes = int(t - dayStart(t));
    wchar_t buf[12];
    std::swprintf(buf, 12, L"%02d:%02d", minutes / 60, minutes % 60);
    return buf;
}

Minute localNow() {
    auto now = std::time(nullptr);
    std::tm t{};
    localtime_s(&t, &now);
    year_month_day date{year{1900+t.tm_year},month(1+t.tm_mon),day(t.tm_mday)};
    return sys_days(date).time_since_epoch().count() * 1LL * Day + t.tm_hour * 60 + t.tm_min;
}
} // namespace planner
