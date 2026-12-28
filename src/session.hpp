// SPDX-License-Identifier: LicenseRef-MITNC-1.1
#pragma once
#include "calendar.hpp"
#include <filesystem>

namespace planner {
enum class Change { Ok, Invalid, Locked };
struct Session {
    Book book;
    Plan plan;
    AlarmLog log;
    Minute anchor = 0;
    Change put(Item item, Minute now, bool unlockConflicts = false);
    void erase(int id, Minute now);
    void toggle(Block block, Minute now);
    void rebuild(Minute now) {
        anchor = now;
        plan = arrange(book, now);
    }
};
bool valid(const Item& item);
bool valid(const Rules& rules);
bool save(const Session& session, const std::filesystem::path& path);
bool load(Session& session, const std::filesystem::path& path);
std::wstring fromUTF8(const std::string& bytes);
std::string toUTF8(const std::wstring& text);
} // namespace planner
