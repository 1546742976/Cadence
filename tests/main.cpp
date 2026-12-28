// SPDX-License-Identifier: LicenseRef-MITNC-1.1
#include "../src/planner.hpp"
#include "../src/calendar.hpp"
#include "../src/session.hpp"
#include "../src/week.hpp"
#include "../src/import.hpp"
#include "../src/campus.hpp"
#include <chrono>
#include <fstream>
#include <algorithm>
#include <iostream>
#include <stdexcept>

using namespace planner;

namespace {
int checks = 0;
void check(bool ok, const char* label) {
    if (!ok) throw std::runtime_error(label);
    std::cout << "[PASS] " << label << '\n';
    ++checks;
}
constexpr Minute hour(int n) { return n * 60; }

void planning() {
    Book book;
    book.items = {
        {1, Kind::Exam, L"数字电路", hour(9), hour(10)},
        {2, Kind::Task, L"交作业", 0, hour(12), 60}
    };
    auto plan = arrange(book, hour(8));
    check(plan.blocks == Blocks{{2, hour(10), hour(11)}},
          "09:00 exam reserves 08:00-10:00 for travel and the exam");
}

void deadlines() {
    Book book;
    book.items = {
        {1, Kind::Task, L"读书", 0, hour(16), 90},
        {2, Kind::Task, L"小测复习", 0, hour(12), 60},
        {3, Kind::Course, L"物理课", hour(9), hour(11)}
    };
    auto plan = arrange(book, hour(8));
    check(plan.blocks == Blocks{{2,480,540},{1,660,720},{1,810,840}},
          "earliest deadline first, split across class and lunch");
}

void progress() {
    Book book;
    book.items = {
        {1, Kind::Task, L"不拆分", 0, hour(11), 80},
        {2, Kind::Task, L"报告", 0, hour(11), 90},
        {3, Kind::Course, L"答辩", 540, 600}
    };
    book.items[0].split = false;
    book.items[1].important = true;
    book.items[1].done = 40;
    auto plan = arrange(book, hour(8));
    check(plan.blocks == Blocks{{2,480,530}} && plan.missing.at(1) == 80,
          "same deadline uses star, subtract progress, continuous task must fit");
}

void locked() {
    Book book;
    const Minute week = Day * 7;
    book.items = {
        {1, Kind::Course, L"数学", 510, 560},
        {2, Kind::Task, L"实验", 0, week + 630, 90},
        {3, Kind::Task, L"阅读", 0, week + 640, 50}
    };
    book.items[0].weeks = 2;
    book.locks = {{3, week + 580, week + 630}};
    auto plan = arrange(book, week + 480);
    check(plan.blocks == Blocks{{3,week+580,week+630},{2,week+480,week+510}}
          && plan.missing.at(2) == 60 && !plan.missing.contains(3),
          "weekly class and lock stay put, unused 20 minute gap is too short");
}

void alarm() {
    Book book;
    book.items = {{1, Kind::Exam, L"高数", 540, 660}};
    AlarmLog log;
    auto before = poll(book, {}, 479, log);
    auto bell = poll(book, {}, 480, log);
    auto again = poll(book, {}, 480, log);
    check(before.empty() && bell == Notices{{1,540,Bell::Exam}} && again.empty(),
          "exam alarm fires at 08:00 exactly once, never at 07:59");
}

void moveExam() {
    Book book;
    book.items = {{1, Kind::Exam, L"高数", 540, 660},
                  {2, Kind::Task, L"阅读", 0, 720, 60}};
    AlarmLog log;
    book.items[0].start = 600;
    book.items[0].end = 720;
    auto plan = arrange(book, 480);
    auto old = poll(book, {}, 480, log);
    auto alarm = poll(book, {}, 540, log);
    check(old.empty() && alarm == Notices{{1,600,Bell::Exam}} &&
          plan.blocks == Blocks{{2,480,540}},
          "exam moved to 10:00 cancels old bell and frees 08:00");
    postpone(log, alarm.front(), 540);
    auto early = poll(book, {}, 544, log);
    auto late = poll(book, {}, 545, log);
    check(early.empty() && late == alarm && poll(book, {}, 546, log).empty(),
          "snooze repeats once after five minutes");
}

void wake() {
    Book book;
    book.items = {{1, Kind::Exam, L"高数", 540, 660}};
    AlarmLog log;
    check(poll(book, {}, 510, log) == Notices{{1,540,Bell::Exam}} &&
          poll(book, {}, 511, log).empty(), "wake before exam catches one missed bell");
    AlarmLog missed;
    auto alerts = poll(book, {}, 550, missed);
    check(alerts.empty() && missed.at({1,540,Bell::Exam}) == -1,
          "wake after start records a missed exam without ringing");
}

void normalAlerts() {
    Book b;
    b.items = {{1,Kind::Course,L"电子技术",490,530},
               {2,Kind::Task,L"报告",0,540,30},
               {3,Kind::Task,L"已提交",0,540,20,20},
               {4,Kind::Exam,L"英语",510,590}};
    b.rules.examLead = 30;
    Plan p;
    p.blocks.push_back({2,490,520});
    AlarmLog log;
    auto n = poll(b,p,480,log);
    std::sort(n.begin(), n.end());
    check(n == Notices{{1,490,Bell::Start},{2,490,Bell::Start},{2,540,Bell::Due},
                       {4,510,Bell::Exam}},
          "configurable alarm, 10 minute start and 60 minute pending deadline alerts");
}

void calendarDates() {
    auto day = parseDay(L"2027-01-03");
    check(day && dayText(monday(*day)) == L"2026-12-28" &&
          dayText(*day+Day) == L"2027-01-04" &&
          !parseDay(L"2027-02-29") && parseDay(L"2028/2/29") &&
          parseTime(L"08:05") == 485 && parseTime(L"8:60") == -1 &&
          clockText(*day+485) == L"08:05",
          "week crosses New Year, leap-day and minute boundaries");
}

void keepData() {
    auto path = std::filesystem::current_path() /
                (L"cadence-" + std::to_wstring(std::chrono::steady_clock::now().time_since_epoch().count()) + L".state");
    Session a;
    a.book.items = {{1,Kind::Task,L"复习 \"C++\" 第三章",0,900,75,15,true}};
    a.book.items[0].place = L"图书馆 B201";
    a.book.locks = {{1,600,660}};
    a.book.rules.startLead = 15;
    a.log[{1,600,Bell::Start}] = 598;
    a.rebuild(480);
    Session b;
    check(save(a,path), "write a session to a writable folder");
    check(load(b,path) && b.book.items.size()==1 &&
          b.book.items[0].title == a.book.items[0].title &&
          b.book.items[0].place == L"图书馆 B201" && b.book.rules.startLead == 15 &&
          b.plan.blocks == a.book.locks && a.log == b.log,
          "restart keeps Chinese text, quotes, locks, preferences and snooze");
    { std::ofstream broken(path); broken << "partial"; }
    check(!load(b,path) && b.book.items.size()==1, "invalid file keeps prior data intact");
    std::filesystem::remove(path);
}

void newCourse() {
    Session s;
    Item assignment{0,Kind::Task,L"写报告",0,900,60};
    check(s.put(assignment,480)==Change::Ok && s.plan.blocks==Blocks{{1,480,540}},
          "create task, assign id, schedule immediately");
    auto b = s.plan.blocks.front();
    s.toggle(b,480);
    Item exam{0,Kind::Exam,L"考试",540,660};
    check(s.put(exam,480)==Change::Locked && s.book.items.size()==1 &&
          s.plan.blocks==Blocks{b}, "new exam cannot silently move a locked block");
    check(s.put(exam,480,true)==Change::Ok && s.book.locks.empty() &&
          s.plan.blocks==Blocks{{1,660,720}}, "confirm unlock then reschedule");
    s.erase(2,480);
    check(s.plan.blocks==Blocks{{1,480,540}}, "delete exam releases travel time");
}

void weekCards() {
    Session s;
    auto day = *parseDay(L"2026-12-28");
    s.book.items={{1,Kind::Course,L"实验",day+500,day+600},
                  {2,Kind::Exam,L"线代",day+540,day+630},
                  {3,Kind::Event,L"跨日",day+1420,day+1480}};
    auto w=weekView(s,day);
    check(w.cards.size()==5 && w.first<=0 && w.last==1440 &&
          w.cards[0].columns == 2 && w.cards[1].column == 1 &&
          w.cards.back().block.start == day+Day, "overlap uses two lanes and overnight event spans two days");
}

void csvRows() {
    auto csv=readCsv(L"类型,名称,日期,开始,结束,地点,预计分钟,重复周数,标星,允许分段,编号\r\n"
                     L"考试,\"数学,上\",2027/1/12,09:00,11:00,教室 102,,,,,M-1\r\n"
                     L"作业,报告,2027/1/10,08:00,22:00,,90,1,是,否,T-2\n"
                     L"课程,无效,2027/1/40,10:00,11:00,,,,,,\n");
    check(csv.items.size()==2 && csv.errors.size()==1 && csv.items[0].title==L"数学,上" &&
          csv.items[0].kind==Kind::Exam && csv.items[1].minutes==90 && csv.items[1].important &&
          !csv.items[1].split && csv.items[0].uid==L"M-1",
          "CSV quoted commas, task preferences and invalid-row reporting");
}

void icsCalendar() {
    auto batch=readIcs(L"BEGIN:VCALENDAR\r\nBEGIN:VEVENT\r\nUID:math-exam\r\n"
        L"SUMMARY:期末考\r\n 试\\,高数\r\nDTSTART:20270112T010000Z\r\n"
        L"DTEND:20270112T030000Z\r\nLOCATION:教室 101\r\nEND:VEVENT\r\n"
        L"BEGIN:VEVENT\r\nSUMMARY:体育课\r\nDTSTART;TZID=Asia/Shanghai:20270112T150000\r\n"
        L"DTEND;TZID=Asia/Shanghai:20270112T163000\r\nRRULE:FREQ=WEEKLY;COUNT=8\r\n"
        L"END:VEVENT\r\nEND:VCALENDAR\r\n");
    check(batch.items.size()==2 && batch.items[0].title==L"期末考试,高数" &&
          batch.items[0].kind==Kind::Exam && batch.items[0].start==*parseDay(L"2027-01-12")+540 &&
          batch.items[1].weeks==8 && batch.items[1].kind==Kind::Course,
          "ICS folded lines, UTC conversion to Beijing and eight weekly classes");
}

void sampleFiles() {
    for(auto ext:{L".xlsx",L".csv",L".ics"}) {
        auto data=readFile(std::filesystem::path(L"examples")/(std::wstring(L"week")+ext));
        if(data.items.empty() && !data.errors.empty()) std::cerr << toUTF8(data.errors.front()) << '\n';
        check(!data.items.empty() && data.items.front().title==L"数字电路考试" &&
              data.items.front().start==*parseDay(L"2027-01-12")+540 &&
              data.items.front().end==*parseDay(L"2027-01-12")+660 &&
              data.items.front().kind==Kind::Exam && data.items.front().place==L"教学楼 205" &&
              data.errors.empty(), toUTF8(std::wstring(L"read example ")+ext).c_str());
    }
}

void mergeFiles() {
    Session s;
    const auto day=*parseDay(L"2027-01-12");
    for(auto ext:{L".csv",L".ics",L".xlsx"}) {
        auto batch=readFile(std::filesystem::path(L"examples")/(std::wstring(L"week")+ext));
        for(auto& item:batch.items) {
            auto match=compare(s.book,item);
            if(match.type==MatchType::New) s.put(item,day+400);
            else if(match.type!=MatchType::Same) throw std::runtime_error("unexpected conflict");
        }
    }
    check(s.book.items.size()==4 && poll(s.book,{},day+480,s.log)==Notices{{1,day+540,Bell::Exam}},
          "same exam across all three file types creates one alarm");
    Item update=s.book.items[0];
    update.id=0;
    update.source=L"南航教务";
    update.start+=60; update.end+=60;
    auto change=compare(s.book,update);
    check(change.type==MatchType::Conflict && change.id==1 && s.book.items[0].start==day+540,
          "preview of a rescheduled exam leaves the original untouched");
    update.id=change.id;
    s.put(update,day+480);
    check(s.book.items.size()==4 && poll(s.book,{},day+480,s.log).empty() &&
          poll(s.book,{},day+540,s.log)==Notices{{1,day+600,Bell::Exam}},
          "accepting new time replaces the prior exam and its alarm");
}

void schools() {
    Minute d=*parseDay(L"2027-01-12");
    auto exam=readPage(Portal::Office,L"考试安排\n数字电路 2027-01-12 09:00-11:00 教学楼 205",d-2*Day);
    auto hw=readPage(Portal::Study,L"作业列表\n实验报告\n截止时间：2027-01-12 17:00\n未交",d-2*Day);
    auto lesson=readPage(Portal::Flight,L"大学英语\t2027年1月12日\t14:00 至 15:40\t教室 201",d-2*Day);
    check(exam.items.size()==1 && exam.items[0].kind==Kind::Exam &&
          exam.items[0].start==d+540 && exam.items[0].place==L"教学楼 205",
          "AAO dated exam text keeps time and room");
    check(hw.items.size()==1 && hw.items[0].kind==Kind::Task &&
          hw.items[0].end==d+1020 && hw.items[0].title==L"实验报告",
          "Chaoxing deadline uses the preceding assignment name");
    check(lesson.items.size()==1 && lesson.items[0].kind==Kind::Course &&
          lesson.items[0].start==d+840 && lesson.items[0].end==d+940,
          "Feitian lesson text accepts Chinese dates");
    check(readPage(Portal::Office,L"统一身份认证\n请输入学生账号登录",d).items.empty() &&
          portalFor(L"https://ft.nuaa.edu.cn/app")==Portal::Flight &&
          portalFor(L"https://mooc1.chaoxing.com/item")==Portal::Study &&
          portalFor(L"https://aao-eas.nuaa.edu.cn.example.org/")==Portal::Unknown,
          "login screen or unrelated site imports nothing");
}

void campusTimetable() {
    const Minute mon=*parseDay(L"2026-09-07");
    auto text=L"模拟电路 星期二 第1-2节 第1-8周 教学楼 101";
    auto mainCampus=readPage(Portal::Office,text,mon,{mon,false});
    auto lake=readPage(Portal::Office,text,mon,{mon,true});
    check(mainCampus.items.size()==1 && mainCampus.items[0].start==mon+Day+480 &&
          mainCampus.items[0].end==mon+Day+585 && mainCampus.items[0].weeks==8 &&
          lake.items.size()==1 && lake.items[0].start==mon+Day+510 && lake.items[0].end==mon+Day+615,
          "week-based course uses the selected campus bell schedule");
    check(readPage(Portal::Office,text,mon).items.empty(),
          "week-only course will not guess term start");
}

} // namespace

int main() {
    try {
        planning();
        campusTimetable();
        schools();
        mergeFiles();
        sampleFiles();
        icsCalendar();
        csvRows();
        weekCards();
        newCourse();
        keepData();
        calendarDates();
        normalAlerts();
        wake();
        moveExam();
        alarm();
        locked();
        progress();
        deadlines();
        std::cout << checks << " checks passed\n";
        return 0;
    } catch (const std::exception& e) {
        std::cerr << "[FAIL] " << e.what() << '\n';
        return 1;
    }
}
