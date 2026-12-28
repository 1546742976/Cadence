// SPDX-License-Identifier: LicenseRef-MITNC-1.1
#include "campus.hpp"
#include <algorithm>
#include <cwctype>
#include <regex>
#include <sstream>

namespace planner {
using std::wstring;
using std::wregex;
using std::wsmatch;
using std::wsregex_iterator;
using std::to_wstring;

Portal portalFor(wstring url) {
    std::transform(url.begin(),url.end(),url.begin(),[](wchar_t c){return std::towlower(c);});
    auto sep=url.find(L"://");
    if(sep!=wstring::npos) {
        if(!url.starts_with(L"https://") && !url.starts_with(L"http://")) return Portal::Unknown;
        url.erase(0,sep+3);
    }
    auto host=url.substr(0,url.find_first_of(L"/?#"));
    if(host.find(L'@')!=wstring::npos) return Portal::Unknown;
    if(host.ends_with(L":443")) host.resize(host.size()-4);
    if(host==L"aao-eas.nuaa.edu.cn") return Portal::Office;
    if(host==L"ft.nuaa.edu.cn") return Portal::Flight;
    if(host==L"chaoxing.com" || host.ends_with(L".chaoxing.com")) return Portal::Study;
    return Portal::Unknown;
}

wstring portalName(Portal portal) {
    if(portal==Portal::Office) return L"南航教务";
    if(portal==Portal::Study) return L"学习通";
    if(portal==Portal::Flight) return L"飞天云课堂";
    return L"未识别";
}

namespace {
bool has(const wstring& s,const wchar_t* needle) { return s.find(needle)!=wstring::npos; }
wstring cleanName(wstring title) {
    for(auto s:{L"考试时间",L"课程时间",L"上课时间",L"截止时间",L"截止日期",L"开始时间",
                L"考试安排",L"考试日期",L"课程名称",L"作业名称",L"截止",L"时间:",L"时间："}) {
        auto pos=title.find(s);
        if(pos!=wstring::npos) title.erase(pos,wcslen(s));
    }
    auto first=title.find_first_not_of(L"\t :：-丨|");
    if(first==wstring::npos) return {};
    auto last=title.find_last_not_of(L"\t :：-丨|");
    return title.substr(first,last-first+1);
}

struct Stamp { Minute time;std::size_t start,after; };
std::vector<Stamp> times(const wstring& line) {
    static const wregex dateRe(LR"((20\d{2})[年/.-](\d{1,2})[月/.-](\d{1,2})日?)");
    static const wregex timeRe(LR"((\d{1,2}):(\d{2})(:\d{2})?)");
    std::vector<Stamp> out;
    auto next=wsregex_iterator(line.begin(),line.end(),dateRe),last=wsregex_iterator();
    if(next==last) return {};
    std::optional<Minute> d;
    std::size_t from=0;
    for(auto t=wsregex_iterator(line.begin(),line.end(),timeRe);t!=last;++t) {
        while(next!=last && next->position()<t->position()) {
            const auto& date=*next;
            d=parseDay(date[1].str()+L"-"+date[2].str()+L"-"+date[3].str());
            from=std::size_t(date.position());
            ++next;
        }
        int minute=parseTime((*t)[1].str()+L":"+(*t)[2].str());
        if(d && minute>=0) out.push_back({*d+minute,from,std::size_t(t->position()+t->length())});
    }
    return out;
}
} // namespace

bool hasPeriods(const wstring& page) {
    return has(page,L"节") && (has(page,L"星期") || has(page,L"周"));
}

namespace {
// 教务处 2026–2027 校历。第 1 行为将军路、明故宫，第 2 行为天目湖。
constexpr int periods[2][11]={
    {480,535,615,670,840,895,975,1030,1125,1180,1235},
    {510,565,630,685,840,895,960,1015,1125,1180,1235}
};

bool periodRow(const wstring& line,Term term,Batch& result) {
    if(!hasPeriods(line)) return false;
    static const wregex wd(LR"((?:星期|周)([一二三四五六日天]))");
    static const wregex span(LR"(第?\s*(\d{1,2})\s*(?:[-~至—]\s*(\d{1,2}))?\s*节)");
    static const wregex weeks(LR"(第?\s*(\d{1,2})\s*(?:[-~至—]\s*(\d{1,2}))?\s*周)");
    wsmatch d,p,w;
    if(!std::regex_search(line,d,wd) || !std::regex_search(line,p,span) || !std::regex_search(line,w,weeks))
        return false;
    int weekday=std::min(6,int(wstring(L"一二三四五六日天").find(d[1].str())));
    int first=std::stoi(p[1]),last=p[2].matched?std::stoi(p[2]):first;
    int from=std::stoi(w[1]),to=w[2].matched?std::stoi(w[2]):from;
    if(!term.firstMonday || monday(term.firstMonday)!=term.firstMonday || first<1 || last<first ||
       last>11 || from<1 || to<from || to>53 || has(line,L"单周") || has(line,L"双周") ||
       has(line,L"(单)") || has(line,L"(双)") || has(line,L"（双）") || has(line,L"（单）")) {
        result.errors.push_back(L"周次、节次或学期首日不明确，已跳过该课。");
        return true;
    }
    auto head=std::min({p.position(),d.position(),w.position()});
    auto tail=std::max({p.position()+p.length(),d.position()+d.length(),w.position()+w.length()});
    Minute date=term.firstMonday+((from-1)*7+weekday)*Day;
    auto& start=periods[term.tianmu?1:0];
    Item item{0,Kind::Course,cleanName(line.substr(0,head)),date+start[first-1],date+start[last-1]+50};
    item.weeks=to-from+1;
    item.source=portalName(Portal::Office);
    item.place=trim(line.substr(tail));
    if(valid(item)) result.items.push_back(item);
    else result.errors.push_back(L"节次记录缺少课程名称。");
    return true;
}
} // namespace

Batch readPage(Portal portal,const wstring& page,Minute now,Term term) {
    Batch result;
    if(portal==Portal::Unknown || has(page,L"统一身份认证") || has(page,L"请先登录") ||
       has(page,L"登录已过期") || page.empty())
        return {{},{L"请登录后打开个人日程页面，再进行同步。"}};

    static const wregex shortDate(LR"(20\d{2}[年/.-]\d{1,2}[月/.-]\d{1,2})");
    std::wistringstream input(page);
    wstring line,previous,header,pending;
    while(std::getline(input,line)) {
        line=trim(line);
        if(line.empty() || line.size()>600) continue;
        std::replace(line.begin(),line.end(),L'：',L':');
        if(line==L"考试安排" || line==L"考试查询" || line==L"考试列表" ||
           line==L"我的课表" || line==L"个人课表" || line==L"作业列表" || line==L"课次列表") {
            header=line; previous.clear(); pending.clear(); continue;
        }
        if(!pending.empty()) {line=pending+L" "+line;pending.clear();}
        if(portal==Portal::Office && periodRow(line,term,result)) {previous.clear();continue;}
        auto stamp=times(line);
        if(stamp.empty()) {
            if(has(line,L"20") && std::regex_search(line,shortDate))
                pending=line;
            else if(line.size()<=100 && !cleanName(line).empty()) previous=line;
            continue;
        }
        bool exam=has(header,L"考试") || has(line,L"考试") || has(previous,L"考试");
        bool task=portal==Portal::Study && !exam;
        if(!task && stamp.size()==1) {pending=line;continue;}
        if(task && (has(line,L"已提交") || has(line,L"已完成"))) continue;
        auto title=cleanName(line.substr(0,stamp.front().start));
        if(title.empty()) title=cleanName(previous);
        previous.clear();
        if(title.empty() || title.size()>100) {
            result.errors.push_back(L"发现一行时间，缺少可识别的标题。");continue;
        }
        Item item;
        item.kind=exam?Kind::Exam:task?Kind::Task:Kind::Course;
        item.title=title; item.source=portalName(portal);
        item.start=stamp.front().time;
        item.end=stamp.back().time;
        if(task) {
            if(stamp.size()==1) item.start=dayStart(now);
            if(item.end<=now) continue;
            item.minutes=60;
        } else {
            if(stamp.size()!=2 || item.end-item.start>Day) {
                result.errors.push_back(L"一行中有多段时间，请手动核对。");continue;
            }
            item.place=trim(line.substr(stamp.back().after));
            if(item.place.starts_with(L"地点:") || item.place.starts_with(L"考场:"))
                item.place=trim(item.place.substr(3));
            if(item.place.size()>80) item.place.clear();
        }
        if(!valid(item)) result.errors.push_back(L"时间无效，已跳过「"+title+L"」。");
        else result.items.push_back(item);
    }
    if(result.items.empty() && result.errors.empty())
        result.errors.push_back(L"未识别到带日期和时间的记录，请打开课表明细、考试安排或作业列表。");
    return result;
}
} // namespace planner
