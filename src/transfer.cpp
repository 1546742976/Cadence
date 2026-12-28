// SPDX-License-Identifier: LicenseRef-MITNC-1.1
#include "transfer.hpp"
#include "browser.hpp"
#include <commdlg.h>
#include <atomic>
#include <memory>
#include <thread>
#include <algorithm>

namespace ui {
namespace {
using std::to_wstring;
std::filesystem::path chooseFile(HWND parent) {
    wchar_t buffer[4096]{};
    OPENFILENAMEW d{};
    d.lStructSize=sizeof(d);d.hwndOwner=parent;d.lpstrFile=buffer;d.nMaxFile=4096;
    d.lpstrTitle=L"导入日程";
    d.lpstrFilter=L"日程文件 (*.csv, *.ics, *.xlsx)\0*.csv;*.ics;*.xlsx\0Excel (*.xlsx)\0*.xlsx\0CSV (*.csv)\0*.csv\0日历 (*.ics)\0*.ics\0\0";
    d.Flags=OFN_FILEMUSTEXIST|OFN_PATHMUSTEXIST|OFN_NOCHANGEDIR|OFN_EXPLORER;
    return GetOpenFileNameW(&d)?std::filesystem::path(buffer):std::filesystem::path{};
}

bool chooseTerm(HWND parent,Term& term) {
    return Form{}.run(parent,L"根据节次换算时间",545,263,[](Form& f){
        f.label(-1,L"课表用了周次和节次。请填第一周的周一日期。",22,22,503);
        f.label(-1,L"第一周周一",22,68,163);
        f.field(10,L"",183,64,185);
        f.label(-1,L"年-月-日",385,68,120);
        f.checkbox(11,L"天目湖校区（未选为将军路或明故宫）",false,22,114,502);
        f.label(-1,L"节次参照南航 2026–2027 学年校历。",22,160,503);
        f.button(IDCANCEL,L"取消",275,208,108);
        f.button(IDOK,L"继续",395,208,125);
    },[&](Form& f,int id,int){
        if(id!=IDOK) return;
        auto day=parseDay(f.get(10));
        if(!day || *day!=monday(*day)) return f.error(10,L"请填写周一，例如 2026-09-07。");
        term={*day,IsDlgButtonChecked(f.window,11)==BST_CHECKED};f.finish();
    })==IDOK;
}

Page pasteText(HWND parent,const wstring& reason) {
    Page page{Portal::Unknown,{}};
    Form{}.run(parent,L"从页面文字导入",685,482,[&](Form& f){
        f.label(-1,reason,22,15,638,51);
        f.label(-1,L"数据来源",22,81,100);
        auto combo=f.add(10,L"COMBOBOX",L"",125,76,237,148,CBS_DROPDOWNLIST|WS_TABSTOP);
        for(Portal p:{Portal::Office,Portal::Study,Portal::Flight}) {
            auto name=portalName(p);
            SendMessageW(combo,CB_ADDSTRING,0,reinterpret_cast<LPARAM>(name.c_str()));
        }
        SendMessageW(combo,CB_SETCURSEL,0,0);
        f.label(-1,L"只粘贴日程行。示例为「数字电路考试 2027-01-12 09:00-11:00 教学楼 205」。",22,123,640,53);
        f.add(11,L"EDIT",L"",22,177,638,221,ES_MULTILINE|ES_WANTRETURN|ES_AUTOVSCROLL|WS_VSCROLL|WS_TABSTOP|WS_BORDER);
        f.button(IDCANCEL,L"取消",408,425,112);
        f.button(IDOK,L"预览",538,425,122);
    },[&](Form& f,int id,int){
        if(id!=IDOK) return;
        page.source=Portal(1+SendDlgItemMessageW(f.window,10,CB_GETCURSEL,0,0));
        page.text=f.get(11);
        if(trim(page.text).empty()) return f.error(11,L"先粘贴一行日程。");
        f.finish();
    });
    return page;
}

std::vector<Page> openedPages(HWND parent) {
    struct Job { std::vector<Page> pages; std::atomic<bool> ready=false; };
    auto job=std::make_shared<Job>();
    int outcome=Form{}.run(parent,L"一键同步",605,208,[&](Form& f){
        f.label(-1,L"正在读取已打开的南航教务、学习通和飞天云课堂页面。",24,22,550,45);
        f.label(-1,L"每个浏览器窗口只读当前标签页，稍后可以核对变更。\n没有读取到内容时，可手动粘贴页面文字。",24,72,550,67);
        f.button(IDCANCEL,L"取消",449,154,128);
        SetTimer(f.window,1,100,nullptr);
        std::thread([job] {
            try {job->pages=readCampusWindows();} catch(...) {job->pages.clear();}
            job->ready=true;
        }).detach();
    },[&](Form& f,int id,int){
        if(id==0 && job->ready) f.finish();
    });
    if(outcome!=IDOK) return {};
    if(job->pages.empty()) {
        auto page=pasteText(parent,L"没有读到可用页面。请登录后将目标页放在独立浏览器窗口前台再试，也可以在下方粘贴个人日程。");
        if(!page.text.empty()) return {std::move(page)};
    }
    return job->pages;
}

Batch readOnline(HWND parent,Minute now) {
    auto pages=openedPages(parent);
    Batch result;
    Term term;
    for(auto& page:pages) {
        if(page.source==Portal::Office && hasPeriods(page.text) && !term.firstMonday &&
           !chooseTerm(parent,term)) return {};
        auto b=readPage(page.source,page.text,now,term);
        result.items.insert(result.items.end(),b.items.begin(),b.items.end());
        for(auto& error:b.errors) result.errors.push_back(portalName(page.source)+L"  "+error);
    }
    return result;
}

wstring describe(const Item& item) {
    auto when=item.kind==Kind::Task?item.end:item.start;
    wstring s=kindText(item.kind)+L"  "+item.title+L"  "+dayText(when)+L" "+clockText(when);
    if(item.kind==Kind::Task) s+=L" 截止  "+to_wstring(item.minutes)+L" 分钟";
    else {
        s+=L"–";
        if(dayStart(item.start)!=dayStart(item.end)) s+=dayText(item.end)+L" ";
        s+=clockText(item.end);
        if(item.weeks>1) s+=L"  共 "+to_wstring(item.weeks)+L" 周";
    }
    if(!item.place.empty()) s+=L"  "+item.place;
    return s;
}

bool estimate(HWND parent,Item& item) {
    return Form{}.run(parent,L"补充作业用时",510,212,[&](Form& f) {
        f.label(-1,L"「"+item.title+L"」需要多长时间完成？",22,18,460,70);
        f.label(-1,L"预计用时（分钟）",22,94,193);
        f.field(10,to_wstring(item.minutes),227,90,151);
        f.button(IDCANCEL,L"跳过这项",239,153,116);
        f.button(IDOK,L"确定",371,153,114);
    },[&](Form& f,int id,int){
        if(id!=IDOK) return;
        int minutes=number(f.get(10));
        if(minutes<1 || minutes>100000) return f.error(10,L"请填写分钟数。");
        item.minutes=minutes;f.finish();
    })==IDOK;
}
} // namespace

bool transfer(HWND parent,Session& session,Minute now,bool sync) {
    Batch data;
    if(sync) data=readOnline(parent,now);
    else {
        auto file=chooseFile(parent);
        if(file.empty()) return false;
        data=readFile(file);
    }
    if(data.items.empty()) {
        if(!data.errors.empty()) pick(parent,L"未导入",L"没有可导入的日程。本地记录未改变。",data.errors,L"关闭",true);
        return false;
    }

    // 所有操作先在副本上完成。直到最后确认，个人日程和闹钟都保持不变。
    Session draft=session;
    int added=0,updated=0,skipped=0;
    std::vector<wstring> lines;
    for(auto item:data.items) {
        auto match=compare(draft.book,item);
        if(match.type==MatchType::Same) {++skipped;continue;}
        if(match.type==MatchType::Conflict) {
            auto& old=*findItem(draft.book,match.id);
            int decision=pick(parent,L"核对变更",L"发现同名或同编号记录。请选择如何处理。取消将放弃本批导入。",
                {L"保留本地    "+describe(old),L"替换为    "+describe(item),
                 L"作为另一条日程新增"},L"下一步");
            if(decision<0) return false;
            if(!decision) {++skipped;continue;}
            if(decision==1) {
                item.id=old.id;
                if(item.kind==Kind::Task && old.kind==Kind::Task) {
                    item.done=old.done;
                    if(sync) {
                        item.minutes=old.minutes;item.important=old.important;
                        item.split=old.split;item.start=old.start;
                    }
                }
            }
        }
        if(sync && item.kind==Kind::Task && !item.id && !estimate(parent,item)) {++skipped;continue;}
        auto status=draft.put(item,now);
        if(status==Change::Locked) {
            if(!ask(parent,L"「"+item.title+L"」与锁定作业冲突。确定解锁并重排吗？选择否会跳过该项。")) {
                ++skipped;continue;
            }
            status=draft.put(item,now,true);
        }
        if(status!=Change::Ok) {data.errors.push_back(L"检查数据后重试  "+item.title);continue;}
        if(item.id) ++updated;
        else ++added;
        lines.push_back(wstring(item.id?L"更新  ":L"新增  ")+item.source+L"  "+describe(item));
    }
    for(auto& err:data.errors) lines.push_back(L"跳过  "+err);
    wstring summary=L"新增 "+to_wstring(added)+L" 项，更新 "+to_wstring(updated)+
                    L" 项，重复或跳过 "+to_wstring(skipped+data.errors.size())+L" 项。";
    if(added+updated==0) {
        pick(parent,L"没有变化",summary+L" 本地日程未改变。",lines,L"知道了",true);
        return false;
    }
    auto n=pick(parent,L"确认导入",summary+L"\n核对日期和时间后再确认。取消会放弃本批全部改动。",lines,L"确认导入");
    if(n<0) return false;
    // 预览期间新产生的提醒记录也要保留。
    for(auto& [key,status]:session.log) {
        auto old=findItem(session.book,key.id),next=findItem(draft.book,key.id);
        if(old && next && next->start==old->start && next->end==old->end) draft.log[key]=status;
    }
    session=std::move(draft);
    return true;
}
} // namespace ui
