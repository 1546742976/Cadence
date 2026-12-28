// SPDX-License-Identifier: LicenseRef-MITNC-1.1
#include "planner.hpp"
#include <algorithm>

namespace planner {
namespace {
struct Slot { Minute start, end; };
using Slots = std::vector<Slot>;

// 从所有空档中扣掉一个占用时段，保留左右两端还能用的部分。
void reserve(Slots& free, Minute start, Minute end) {
    if (start >= end) return;
    Slots kept;
    for (auto s : free) {
        if (s.end <= start || s.start >= end) {
            kept.push_back(s);
            continue;
        }
        if (s.start < start) kept.push_back({s.start, start});
        if (s.end > end) kept.push_back({end, s.end});
    }
    free.swap(kept);
}

Slots available(const Rules& r, Minute now, Minute until) {
    Slots free;
    for (auto day = now - now % Day; day < until; day += Day) {
        const Minute start = std::max(now, day + r.begin);
        const Minute end = std::min(until, day + r.finish);
        if (start >= end) continue;
        Slots today{{start, end}};
        reserve(today, day + r.lunch, day + r.lunchEnd);
        reserve(today, day + r.dinner, day + r.dinnerEnd);
        free.insert(free.end(), today.begin(), today.end());
    }
    return free;
}
} // namespace

const Item* findItem(const Book& book, int id) {
    for (const auto& item : book.items)
        if (item.id == id) return &item;
    return nullptr;
}

Blocks events(const Book& book, Minute from, Minute to) {
    Blocks result;
    for (const auto& item : book.items) {
        if (item.kind == Kind::Task) continue;
        for (int i = 0; i < item.weeks; ++i) {
            Minute offset = i * 7LL * Day;
            if (item.start + offset < to && item.end + offset > from)
                result.push_back({item.id, item.start + offset, item.end + offset});
        }
    }
    return result;
}

Plan arrange(const Book& book, Minute now) {
    Plan plan;
    std::vector<Item> tasks;
    for (const auto& item : book.items)
        if (item.kind == Kind::Task) tasks.push_back(item);
    std::stable_sort(tasks.begin(), tasks.end(), [](auto& a, auto& b) {
        if (a.end != b.end) return a.end < b.end;
        return a.important && !b.important;
    });
    if (tasks.empty()) return plan;
    Slots free = available(book.rules, now, tasks.back().end);
    for (auto e : events(book, now, tasks.back().end + 60)) {
        bool exam = findItem(book, e.id)->kind == Kind::Exam;
        reserve(free, e.start - (exam ? 60 : 0), e.end);
    }
    std::map<int, int> locked;
    for (auto block : book.locks) {
        auto item = findItem(book, block.id);
        if (!item || item->kind != Kind::Task || block.end <= now) continue;
        int left = item->minutes - item->done - locked[item->id];
        block.end = std::min({block.end, item->end, block.start + left});
        if (block.end <= block.start || block.end <= now) continue;
        locked[block.id] += int(block.end - block.start);
        reserve(free, block.start, block.end);
        plan.blocks.push_back(block);
    }
    for (const auto& task : tasks) {
        int left = task.minutes - task.done - locked[task.id];
        const auto firstNew = plan.blocks.size();
        for (auto slot : free) {
            if (left <= 0 || slot.start >= task.end) break;
            const Minute start = std::max(slot.start, task.start);
            const Minute end = std::min({slot.end, task.end, start + left});
            const int minimum = task.split ? std::min(30, left) : left;
            if (end - start < minimum) continue;
            plan.blocks.push_back({task.id, start, end});
            left -= int(end - start);
        }
        if (left > 0) plan.missing[task.id] = left;
        for (auto i = firstNew; i < plan.blocks.size(); ++i)
            reserve(free, plan.blocks[i].start, plan.blocks[i].end);
    }
    return plan;
}
} // namespace planner
