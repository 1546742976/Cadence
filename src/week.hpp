// SPDX-License-Identifier: LicenseRef-MITNC-1.1
#pragma once
#include "session.hpp"
namespace planner {
struct Card {
    Block block;
    bool travel = false;
    int column = 0, columns = 1;
};
struct Week {
    int first = 480, last = 1320;
    std::vector<Card> cards;
};
Week weekView(const Session& s, Minute mondayStart);
} // namespace planner
