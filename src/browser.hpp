// SPDX-License-Identifier: LicenseRef-MITNC-1.1
#pragma once
#include "campus.hpp"
namespace planner {
struct Page {
    Portal source;
    std::wstring text;
};
std::vector<Page> readCampusWindows();
} // namespace planner
