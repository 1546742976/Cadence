#include "../src/planner.hpp"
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

int main() {
    try {
        planning();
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
