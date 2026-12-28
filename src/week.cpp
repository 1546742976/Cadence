// SPDX-License-Identifier: LicenseRef-MITNC-1.1
#include "week.hpp"
#include <algorithm>

namespace planner {
Week weekView(const Session& s, Minute firstDay) {
    Week week;
    auto& cards = week.cards;
    auto add = [&](Block block, bool travel = false) {
        auto start = std::max(block.start, firstDay);
        auto end = std::min(block.end, firstDay + 7*Day);
        while (start < end) {
            Minute day = dayStart(start), next = std::min(end, day + Day);
            cards.push_back({{block.id,start,next},travel});
            week.first = std::min(week.first,int(start-day)/60*60);
            week.last = std::max(week.last,(int(next-day)+59)/60*60);
            start = next;
        }
    };
    for (auto block : events(s.book,firstDay,firstDay+7*Day+60)) {
        add(block);
        if (findItem(s.book,block.id)->kind == Kind::Exam)
            add({block.id,block.start-60,block.start},true);
    }
    for (auto block : s.plan.blocks) add(block);
    std::stable_sort(cards.begin(),cards.end(),[](auto& a,auto& b){
        return a.block.start < b.block.start;
    });

    // 同一组相交的日程平分列宽。新日程优先用已经空出的列。
    std::size_t first = 0;
    while (first < cards.size()) {
        std::vector<Minute> lanes;
        Minute end = cards[first].block.end;
        std::size_t next = first;
        while (next < cards.size() && cards[next].block.start < end) {
            auto& card = cards[next++];
            auto it = std::find_if(lanes.begin(),lanes.end(),[&](auto t){return t<=card.block.start;});
            card.column = int(it-lanes.begin());
            if (it==lanes.end()) lanes.push_back(card.block.end);
            else *it=card.block.end;
            end=std::max(end,card.block.end);
        }
        for (auto i=first;i<next;++i) cards[i].columns=int(lanes.size());
        first=next;
    }
    return week;
}
} // namespace planner
