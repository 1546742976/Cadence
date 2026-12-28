// SPDX-License-Identifier: LicenseRef-MITNC-1.1
#pragma once
#include "planner.hpp"
#include <optional>

namespace planner {
inline Minute dayStart(Minute t) { return t - (t % Day + Day) % Day; }
inline Minute monday(Minute t) { return dayStart(t) - ((dayStart(t)/Day + 3) % 7 + 7) % 7 * Day; }
std::optional<Minute> parseDay(std::wstring s);
int parseTime(const std::wstring& text);
std::wstring dayText(Minute t);
std::wstring clockText(Minute t);
Minute localNow();
} // namespace planner
