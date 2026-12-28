// SPDX-License-Identifier: LicenseRef-MITNC-1.1
#pragma once
#include <compare>
#include <map>
#include <string>
#include <vector>

namespace planner {
// 以本地日历的分钟编号表示时间。所有区间含开始、不含结束。
using Minute = long long;
constexpr int Day = 1440;
enum class Kind { Course, Exam, Task, Event };

struct Item {
    int id = 0;
    Kind kind = Kind::Course;
    std::wstring title;
    Minute start = 0;
    Minute end = 0;                 // 任务用 end 表示截止时间
    int minutes = 0;               // 任务预计用时
    int done = 0;
    bool important = false, split = true;
    int weeks = 1;                 // 连续每周重复的次数，含第一周
    std::wstring place{}, source{}, uid{};
};

struct Block {
    int id;
    Minute start, end;
    bool operator==(const Block&) const = default;
};
using Blocks = std::vector<Block>;

struct Rules {
    int begin = 480, finish = 1320;
    int lunch = 720, lunchEnd = 810;
    int dinner = 1050, dinnerEnd = 1110;
    int examLead = 60, startLead = 10, dueLead = 60;
};

struct Book {
    Rules rules;
    std::vector<Item> items;
    Blocks locks;
};

struct Plan {
    Blocks blocks;
    std::map<int, int> missing;    // 任务编号 -> 未排下的分钟数
};

const Item* findItem(const Book& book, int id);
Blocks events(const Book& book, Minute from, Minute to);
Plan arrange(const Book& book, Minute now);

enum class Bell { Exam, Start, Due };
struct Notice {
    int id;
    Minute at;
    Bell type;
    auto operator<=>(const Notice&) const = default;
};
using Notices = std::vector<Notice>;
// 0 表示提醒过，-1 表示错过，正数为下一次再响的时间。
using AlarmLog = std::map<Notice, Minute>;
Notices poll(const Book&, const Plan&, Minute now, AlarmLog&);
void postpone(AlarmLog& log, Notice key, Minute now);
} // namespace planner
