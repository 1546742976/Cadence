// SPDX-License-Identifier: LicenseRef-MITNC-1.1
#include "import.hpp"
#include <algorithm>
#include <cmath>

namespace planner {
using std::wstring, std::to_wstring;
wstring trim(const wstring& s) {
    auto at=s.find_first_not_of(L" \t\r\n\u3000\ufeff");
    return at==wstring::npos?L"":s.substr(at,s.find_last_not_of(L" \t\r\n\u3000\ufeff")-at+1);
}
namespace {
int natural(const wstring& text,int fallback) {
    if(text.empty()) return fallback;
    if(text.size()>7 || text.find_first_not_of(L"0123456789")!=wstring::npos) return -1;
    return std::stoi(text);
}
bool flag(const wstring& s) { return s==L"是" || s==L"1" || s==L"TRUE" || s==L"true"; }
}

Batch readTable(const Table& rows,const wstring& source) {
    if(rows.empty()) return {{},{L"没有表格数据。"}};
    std::map<wstring,std::size_t> columns;
    for(std::size_t i=0;i<rows.front().size();++i) columns[trim(rows.front()[i])]=i;
    for(auto key:{L"类型",L"名称",L"日期",L"开始",L"结束"})
        if(!columns.contains(key)) return {{},{wstring(L"缺少表头「")+key+L"」。请对照 examples 里的示例。"}};
    Batch result;
    for(std::size_t n=1;n<rows.size();++n) {
        auto& row=rows[n];
        if(std::all_of(row.begin(),row.end(),[](auto& s){return trim(s).empty();})) continue;
        auto val=[&](const wstring& key)->wstring {
            auto it=columns.find(key);
            return it!=columns.end() && it->second<row.size()?trim(row[it->second]):L"";
        };
        auto error=[&](const wstring& text){result.errors.push_back(L"第 "+to_wstring(n+1)+L" 行，"+text);};
        Item item;
        auto type=val(L"类型");
        if(type==L"课程") item.kind=Kind::Course;
        else if(type==L"考试") item.kind=Kind::Exam;
        else if(type==L"作业" || type==L"任务") item.kind=Kind::Task;
        else if(type==L"活动") item.kind=Kind::Event;
        else {error(L"类型应为课程、考试、作业或活动。");continue;}
        item.title=val(L"名称");item.place=val(L"地点");
        item.source=source;item.uid=val(L"编号");
        auto day=parseDay(val(L"日期"));
        auto endDay=val(L"结束日期").empty()?day:parseDay(val(L"结束日期"));
        int from=parseTime(val(L"开始")),to=parseTime(val(L"结束"));
        if(!day || !endDay || from<0 || to<0) {error(L"日期或时间无效。");continue;}
        item.start=*day+from;item.end=*endDay+to;
        if(item.kind==Kind::Task) {
            item.minutes=natural(val(L"预计分钟"),0);
            item.important=flag(val(L"标星"));
            item.split=val(L"允许分段").empty() || flag(val(L"允许分段"));
        } else item.weeks=natural(val(L"重复周数"),1);
        if(!valid(item)) {error(L"请核对名称、起止时间、用时和重复周数。");continue;}
        result.items.push_back(item);
    }
    return result;
}

Batch readCsv(const wstring& text) {
    Table rows;
    Row row;
    wstring cell;
    bool quoted=false;
    for(std::size_t n=0;n<text.size();++n) {
        wchar_t c=text[n];
        if(c==L'"') {
            if(quoted && n+1<text.size() && text[n+1]==L'"') {cell+=L'"';++n;}
            else quoted=!quoted;
        } else if(!quoted && (c==L',' || c==L'\t' || c==L'\n')) {
            row.push_back(trim(cell));cell.clear();
            if(c==L'\n') {rows.push_back(std::move(row)); row.clear();}
        } else if(c!=L'\r') cell+=c;
    }
    if(quoted) return {{},{L"引号没有成对出现，无法识别 CSV 表格。"}};
    if(!cell.empty() || !row.empty()) {row.push_back(trim(cell));rows.push_back(std::move(row));}
    return readTable(rows,L"CSV");
}
Match compare(const Book& book,const Item& incoming) {
    int possible=0;
    for(const auto& old : book.items) {
        bool uid=!incoming.uid.empty() && incoming.uid==old.uid && incoming.source==old.source;
        bool title=incoming.kind==old.kind && incoming.title==old.title;
        if(!uid && !title) continue;
        bool sameDate=dayStart(incoming.start)==dayStart(old.start);
        bool sameTime=incoming.start==old.start && incoming.end==old.end;
        bool samePlace=old.place==incoming.place || incoming.place.empty();
        bool task=incoming.kind==Kind::Task;
        if(title && sameTime && samePlace && incoming.weeks==old.weeks &&
           (!task || (incoming.minutes==old.minutes && incoming.important==old.important &&
                      incoming.split==old.split)))
            return {MatchType::Same,old.id};
        if(uid) return {MatchType::Conflict,old.id};
        if(title && (sameDate || old.kind==Kind::Exam || (task && incoming.end==old.end))) possible=old.id;
        if(title && old.weeks>1 && incoming.weeks==1) {
            auto distance=incoming.start-old.start;
            if(distance>=0 && distance%(7*Day)==0 && distance/(7*Day)<old.weeks &&
               incoming.end==old.end+distance && samePlace) return {MatchType::Same,old.id};
        }
    }
    if(possible) return {MatchType::Conflict,possible};
    return {MatchType::New,0};
}
} // namespace planner
