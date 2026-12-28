// SPDX-License-Identifier: LicenseRef-MITNC-1.1
#include "import.hpp"
#include <sstream>
#include <algorithm>

namespace planner {
using std::wstring;
namespace {
wstring unescape(const wstring& s) {
    wstring text;
    for(std::size_t n=0;n<s.size();++n) {
        if(s[n]==L'\\' && n+1<s.size()) {
            wchar_t c=s[++n];text+=c==L'n' || c==L'N'?L' ':c;
        } else text+=s[n];
    }
    return text;
}

// 本项目的日历时区为北京时间，带 Z 的时间统一加 8 小时。
std::optional<Minute> timestamp(const wstring& key,wstring s) {
    if(key.find(L"TZID=")!=wstring::npos && key.find(L"TZID=Asia/Shanghai")==wstring::npos &&
       key.find(L"TZID=China Standard Time")==wstring::npos && key.find(L"TZID=UTC")==wstring::npos)
        return {};
    bool utc=s.ends_with(L'Z') || key.find(L"TZID=UTC")!=wstring::npos;
    if(s.ends_with(L'Z')) s.pop_back();
    if((s.size()!=15 && s.size()!=13 && s.size()!=8) ||
       s.find_first_not_of(L"0123456789T")!=wstring::npos) return {};
    auto day=parseDay(s.substr(0,4)+L"-"+s.substr(4,2)+L"-"+s.substr(6,2));
    if(!day || s.size()==8) return day;
    if(s[8]!=L'T') return {};
    int t=parseTime(s.substr(9,2)+L":"+s.substr(11,2));
    if(t<0) return {};
    return *day+t+(utc?480:0);
}

int repeat(const wstring& value,Minute start) {
    if(value.empty()) return 1;
    bool weekly=false;
    int weeks=0;
    std::wistringstream rules(value);
    wstring p;
    while(std::getline(rules,p,L';')) {
        if(p==L"FREQ=WEEKLY") weekly=true;
        else if(p.starts_with(L"COUNT=")) {
            auto n=p.substr(6);
            if(n.empty() || n.size()>3 || n.find_first_not_of(L"0123456789")!=wstring::npos) return 0;
            weeks=std::stoi(n);
        } else if(p.starts_with(L"UNTIL=")) {
            auto last=timestamp(L"",p.substr(6));
            if(!last || dayStart(*last)<dayStart(start)) return 0;
            weeks=int((dayStart(*last)-dayStart(start))/(7*Day))+1;
        } else if(p.starts_with(L"BYDAY=")) {
            static const wchar_t* weekdays[]={L"MO",L"TU",L"WE",L"TH",L"FR",L"SA",L"SU"};
            if(p.substr(6)!=weekdays[(dayStart(start)-monday(start))/Day]) return 0;
        } else if(p!=L"INTERVAL=1" && !p.starts_with(L"WKST=")) return 0;
    }
    return weekly?weeks:0;
}
} // namespace

Batch readIcs(const wstring& text) {
    std::wistringstream input(text);
    std::vector<wstring> lines;
    wstring line;
    while(std::getline(input,line)) {
        if(line.ends_with(L'\r')) line.pop_back();
        if(!lines.empty() && (line.starts_with(L' ') || line.starts_with(L'\t'))) lines.back()+=line.substr(1);
        else lines.push_back(line);
    }
    Batch batch;
    Item item;
    wstring rule,category;
    bool inEvent=false,bad=false,hasStart=false,hasEnd=false,cancelled=false;
    for(auto& raw:lines) {
        auto colon=raw.find(L':');
        if(colon==wstring::npos) continue;
        auto key=raw.substr(0,colon),name=key.substr(0,key.find(L';')),value=trim(raw.substr(colon+1));
        if(name==L"BEGIN" && value==L"VEVENT") {
            item={}; item.source=L"ICS"; rule.clear(); category.clear();
            inEvent=true;bad=hasStart=hasEnd=cancelled=false;
            continue;
        }
        if(!inEvent) continue;
        if(name==L"END" && value==L"VEVENT") {
            inEvent=false;
            if(cancelled) continue;
            item.weeks=repeat(rule,item.start);
            auto label=category+item.title;
            if(label.find(L"考试")!=wstring::npos || label.find(L"期末考")!=wstring::npos ||
               label.find(L"Exam")!=wstring::npos || label.find(L"EXAM")!=wstring::npos)
                item.kind=Kind::Exam;
            else if(item.weeks>1 || label.find(L"课")!=wstring::npos) item.kind=Kind::Course;
            else item.kind=Kind::Event;
            if(bad || !hasStart || !hasEnd || !valid(item))
                batch.errors.push_back(L"未导入「"+item.title+L"」，请检查起止时间、时区或重复规则。");
            else batch.items.push_back(item);
        } else if(name==L"UID") item.uid=value;
        else if(name==L"SUMMARY") item.title=unescape(value);
        else if(name==L"LOCATION") item.place=unescape(value);
        else if(name==L"CATEGORIES") category=value;
        else if(name==L"RRULE") rule=value;
        else if(name==L"EXDATE" || name==L"RDATE" || name==L"RECURRENCE-ID") bad=true;
        else if(name==L"STATUS" && value==L"CANCELLED") cancelled=true;
        else if(name==L"DTSTART" || name==L"DTEND") {
            auto t=timestamp(key,value);
            if(!t) {bad=true;continue;}
            if(name==L"DTSTART") { item.start=*t;hasStart=true; }
            else { item.end=*t;hasEnd=true; }
        }
    }
    if(inEvent) batch.errors.push_back(L"日历最后一项缺少结束标记。");
    if(batch.items.empty() && batch.errors.empty()) batch.errors.push_back(L"没有可用的日历事件。");
    return batch;
}
} // namespace planner
