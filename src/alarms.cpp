// SPDX-License-Identifier: LicenseRef-MITNC-1.1
#include "planner.hpp"
#include <algorithm>

namespace planner {
// 每次直接按当前日程计算。考试改期后，旧的时间点自然不会再出现。
Notices poll(const Book& book, const Plan& plan, Minute now, AlarmLog& log) {
    Notices ready;
    const Rules& r = book.rules;
    auto consider = [&](Notice key, int lead) {
        if (now < key.at - lead) return;
        auto it = log.find(key);
        if (it != log.end() && (it->second <= 0 || now < it->second)) return;
        if (now >= key.at) {
            if (key.type == Bell::Exam) log[key] = -1;
            return;
        }
        ready.push_back(key);
        log[key] = 0;
    };

    for (auto e : events(book, now - Day, now + std::max(r.examLead, r.startLead) + 1)) {
        if (findItem(book, e.id)->kind == Kind::Exam)
            consider({e.id, e.start, Bell::Exam}, r.examLead);
        else
            consider({e.id, e.start, Bell::Start}, r.startLead);
    }
    for (auto b : plan.blocks) {
        auto item = findItem(book, b.id);
        if (item && item->done < item->minutes)
            consider({b.id, b.start, Bell::Start}, r.startLead);
    }
    for (const auto& task : book.items)
        if (task.kind == Kind::Task && task.done < task.minutes)
            consider({task.id, task.end, Bell::Due}, r.dueLead);
    return ready;
}

void postpone(AlarmLog& log, Notice key, Minute now) {
    if (now + 5 < key.at) log[key] = now + 5;
}
} // namespace planner
