// SPDX-License-Identifier: LicenseRef-MITNC-1.1
#include "session.hpp"
#include <windows.h>
#include <algorithm>
#include <fstream>
#include <iomanip>
#include <set>
#include <sstream>

namespace planner {
std::wstring fromUTF8(const std::string& bytes) {
    int n = MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, bytes.data(), int(bytes.size()), nullptr, 0);
    std::wstring w(n, L'\0');
    if (n) MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, bytes.data(), int(bytes.size()), w.data(), n);
    if (!w.empty() && w.front()==0xfeff) w.erase(w.begin());
    return w;
}

std::string toUTF8(const std::wstring& w) {
    int n = WideCharToMultiByte(CP_UTF8, 0, w.data(), int(w.size()), nullptr, 0, nullptr, nullptr);
    std::string bytes(n, '\0');
    if (n) WideCharToMultiByte(CP_UTF8, 0, w.data(), int(w.size()), bytes.data(), n, nullptr, nullptr);
    return bytes;
}

bool valid(const Item& i) {
    if (i.id < 0 || i.title.find_first_not_of(L" \t\r\n") == std::wstring::npos ||
        i.end <= i.start || i.start < 0 || i.end >= 84007LL * Day ||
        i.weeks < 1 || i.weeks > 104) return false;
    if (i.kind == Kind::Task)
        return i.minutes > 0 && i.minutes <= 100000 && i.done >= 0 && i.done <= i.minutes;
    return i.end - i.start <= 366LL * Day;
}

bool valid(const Rules& r) {
    return r.begin >= 0 && r.finish > r.begin && r.finish <= Day &&
           r.lunch >= 0 && r.lunch <= r.lunchEnd && r.lunchEnd <= Day &&
           r.dinner >= 0 && r.dinner <= r.dinnerEnd && r.dinnerEnd <= Day &&
           r.examLead > 0 && r.examLead <= Day && r.startLead > 0 &&
           r.startLead <= Day && r.dueLead > 0 && r.dueLead <= Day;
}

Change Session::put(Item item, Minute now, bool unlockConflicts) {
    if (!valid(item)) return Change::Invalid;
    if (item.id == 0) {
        int next = 1;
        for (const auto& i : book.items) next = std::max(next, i.id + 1);
        item.id = next;
    }
    auto conflict = [&](Block b) {
        if (b.end <= now) return false;
        if (b.id == item.id)
            return item.kind != Kind::Task || b.end > item.end || b.start < item.start;
        if (item.kind == Kind::Task) return false;
        for (int n=0; n<item.weeks; ++n) {
            Minute offset = n * 7LL * Day;
            Minute before = item.kind == Kind::Exam ? 60 : 0;
            if (b.end > item.start + offset - before && b.start < item.end + offset)
                return true;
        }
        return false;
    };
    if (!unlockConflicts && std::any_of(book.locks.begin(), book.locks.end(), conflict))
        return Change::Locked;
    std::erase_if(book.locks, conflict);
    auto pos = std::find_if(book.items.begin(), book.items.end(), [&](auto& i){return i.id == item.id;});
    if (pos == book.items.end()) book.items.push_back(item);
    else {
        if (pos->start != item.start || pos->end != item.end || pos->kind != item.kind)
            std::erase_if(log,[&](auto& pair){return pair.first.id==item.id;});
        *pos = item;
    }
    if (item.kind == Kind::Task && item.done == item.minutes)
        std::erase_if(book.locks,[&](Block b){return b.id == item.id;});
    rebuild(now);
    return Change::Ok;
}

void Session::erase(int id, Minute now) {
    std::erase_if(book.items,[&](const Item& i){return i.id==id;});
    std::erase_if(book.locks,[&](Block b){return b.id==id;});
    std::erase_if(log,[&](auto& pair){return pair.first.id==id;});
    rebuild(now);
}

void Session::toggle(Block block, Minute now) {
    auto same = [&](Block b){return b.id == block.id && b.start == block.start;};
    if (!std::erase_if(book.locks,same) && block.end > now &&
        std::find(plan.blocks.begin(),plan.blocks.end(),block) != plan.blocks.end())
        book.locks.push_back(block);
    rebuild(now);
}

bool save(const Session& s, const std::filesystem::path& path) {
    const auto& r = s.book.rules;
    std::wostringstream out;
    out << L"Cadence/1 " << s.anchor << L'\n'
        << r.begin << ' ' << r.finish << ' ' << r.lunch << ' ' << r.lunchEnd << ' '
        << r.dinner << ' ' << r.dinnerEnd << ' ' << r.examLead << ' ' << r.startLead
        << ' ' << r.dueLead << L'\n';
    for (const auto& i : s.book.items)
        out << L"I " << i.id << ' ' << int(i.kind) << ' ' << i.start << ' ' << i.end
            << ' ' << i.minutes << ' ' << i.done << ' ' << i.important << ' ' << i.split
            << ' ' << i.weeks << ' ' << std::quoted(i.title) << ' ' << std::quoted(i.place)
            << ' ' << std::quoted(i.source) << ' ' << std::quoted(i.uid) << L'\n';
    for (auto b : s.book.locks)
        out << L"L " << b.id << ' ' << b.start << ' ' << b.end << L'\n';
    for (auto& [key,when] : s.log)
        out << L"A " << key.id << ' ' << key.at << ' ' << int(key.type) << ' ' << when << L'\n';
    out << L"END\n";

    // 完整写出后再替换上一次的文件。中间失败时保留旧数据。
    auto tmp = path;
    tmp += L".tmp";
    std::ofstream file(tmp, std::ios::binary | std::ios::trunc);
    file << toUTF8(out.str());
    file.close();
    return file.good() && MoveFileExW(tmp.c_str(), path.c_str(),
                                       MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH);
}

bool load(Session& dest, const std::filesystem::path& path) {
    std::ifstream file(path, std::ios::binary);
    if (!file) return false;
    std::string bytes((std::istreambuf_iterator<char>(file)), {});
    std::wistringstream in(fromUTF8(bytes));
    std::wstring tag;
    Session s;
    Rules& r = s.book.rules;
    if (!(in >> tag >> s.anchor) || tag != L"Cadence/1" || s.anchor < 0 ||
        !(in >> r.begin >> r.finish >> r.lunch >> r.lunchEnd >> r.dinner >> r.dinnerEnd
             >> r.examLead >> r.startLead >> r.dueLead) || !valid(r)) return false;
    std::set<int> ids;
    while (in >> tag) {
        if (tag == L"I") {
            Item item;
            int kind;
            if (!(in >> item.id >> kind >> item.start >> item.end >> item.minutes >> item.done
                     >> item.important >> item.split >> item.weeks >> std::quoted(item.title)
                     >> std::quoted(item.place) >> std::quoted(item.source) >> std::quoted(item.uid))
                || kind < 0 || kind > int(Kind::Event) || item.id <= 0 ||
                !ids.insert(item.id).second) return false;
            item.kind = Kind(kind);
            if (!valid(item)) return false;
            s.book.items.push_back(item);
        } else if (tag == L"L") {
            Block b{};
            if (!(in >> b.id >> b.start >> b.end) || !ids.contains(b.id) ||
                b.start < 0 || b.start >= b.end) return false;
            s.book.locks.push_back(b);
        } else if (tag == L"A") {
            Notice key{};
            int type;
            Minute when;
            if (!(in >> key.id >> key.at >> type >> when) || type < 0 || type > 2) return false;
            key.type = Bell(type);
            s.log[key] = when;
        } else if (tag == L"END") {
            s.rebuild(s.anchor);
            dest = std::move(s);
            return true;
        } else return false;
    }
    return false;
}
} // namespace planner
