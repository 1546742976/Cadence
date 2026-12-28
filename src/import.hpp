// SPDX-License-Identifier: LicenseRef-MITNC-1.1
#pragma once
#include "session.hpp"

namespace planner {
using Row = std::vector<std::wstring>;
using Table = std::vector<Row>;
struct Batch {
    std::vector<Item> items;
    std::vector<std::wstring> errors;
};

std::wstring trim(const std::wstring& text);
Batch readTable(const Table& rows, const std::wstring& source);
Batch readCsv(const std::wstring& text);
Batch readIcs(const std::wstring& text);
Batch readXlsx(const std::filesystem::path& path);
Batch readFile(const std::filesystem::path& path);
enum class MatchType { New, Same, Conflict };
struct Match { MatchType type; int id; };
Match compare(const Book& book,const Item& incoming);
} // namespace planner
