// SPDX-License-Identifier: LicenseRef-MITNC-1.1
#pragma once
#include "import.hpp"
namespace planner {
enum class Portal { Unknown, Office, Study, Flight };
Portal portalFor(std::wstring url);
std::wstring portalName(Portal portal);
struct Term {
    Minute firstMonday = 0;
    bool tianmu = false;
};
bool hasPeriods(const std::wstring& page);
Batch readPage(Portal portal,const std::wstring& page,Minute now,Term term={});
} // namespace planner
