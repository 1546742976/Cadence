// SPDX-License-Identifier: LicenseRef-MITNC-1.1
#include "forms.hpp"
#include "transfer.hpp"
#include <windowsx.h>
#include <shellapi.h>
#include <shlobj.h>
#include <commctrl.h>
#include <algorithm>
#include <memory>

namespace ui {
using std::to_wstring;
namespace fs=std::filesystem;
namespace {
constexpr UINT TrayMsg=WM_APP+12, RefreshMsg=WM_APP+13;
const UINT shellRestarted=RegisterWindowMessageW(L"TaskbarCreated");
constexpr auto ClassName=L"Cadence.Student.Week.v1";
constexpr auto AppName=L"Cadence";
constexpr int OpenTray=201,QuitTray=202,HistoryTray=203;

fs::path dataFile() {
    PWSTR folder=nullptr;
    if (FAILED(SHGetKnownFolderPath(FOLDERID_LocalAppData,0,nullptr,&folder))) return {};
    fs::path home(folder);
    CoTaskMemFree(folder);
    home/=AppName;
    std::error_code ec;
    fs::create_directories(home,ec);
    return ec?fs::path{}:home/L"calendar.state";
}

class Desktop {
public:
    HWND win=nullptr;
    HICON icon=nullptr;
    fs::path path;
    Session personal,example;
    View view;
    bool tray=false,ringing=false,reporting=false;
    NOTIFYICONDATAW trayData{};
    Session& active() { return view.demo?example:personal; }
    Minute now() { return view.demo?view.now:localNow(); }
    void redraw() { InvalidateRect(win,nullptr,FALSE); }

    void mount() {
        trayData.cbSize=sizeof(trayData);
        trayData.hWnd=win; trayData.uID=1;
        trayData.uFlags=NIF_MESSAGE|NIF_ICON|NIF_TIP;
        trayData.uCallbackMessage=TrayMsg; trayData.hIcon=icon;
        lstrcpynW(trayData.szTip,L"Cadence · 双击打开日程，右键退出",128);
        tray=Shell_NotifyIconW(NIM_ADD,&trayData);
    }
    void show() {
        ShowWindow(win,IsIconic(win)?SW_RESTORE:SW_SHOW);
        SetForegroundWindow(win);
    }
    void hide() {
        if(!tray) {
            if(ask(win,L"系统托盘不可用，退出后不会提醒。要退出吗？")) DestroyWindow(win);
            return;
        }
        ShowWindow(win,SW_HIDE);
    }
    void persist() {
        if(!save(personal,path) && !reporting) {
            reporting=true;
            tell(win,L"保存失败，请检查文件夹的写入权限。数据仍留在当前窗口中。\n"+path.wstring());
            reporting=false;
        }
    }
    void history() {
        auto& s=active();
        std::vector<std::pair<Minute,wstring>> rows;
        for(auto& [key,status]:s.log) {
            const Item* i=findItem(s.book,key.id);
            if(!i) continue;
            wstring type=key.type==Bell::Exam?L"考试":key.type==Bell::Due?L"截止":L"开始";
            wstring state=status<0?L"已错过":status==0?L"已提醒":L"稍后 "+clockText(status);
            rows.emplace_back(key.at,dayText(key.at)+L"   "+clockText(key.at)+L"   "+type+L"   "+i->title+L"   "+state);
        }
        std::sort(rows.rbegin(),rows.rend());
        std::vector<wstring> lines;
        for(auto& row:rows) lines.push_back(row.second);
        pick(win,L"提醒记录",lines.empty()?L"还没有提醒记录。":L"列表显示日程发生或作业截止的时间。",lines,L"关闭",true);
    }

    void notify(Notice key,Minute time) {
        const auto* item=findItem(personal.book,key.id);
        if(!item) return;
        const bool exam=key.type==Bell::Exam;
        wstring reason=exam?L"即将考试":key.type==Bell::Due?L"作业即将截止":L"日程即将开始";
        wstring text=item->title+L"\n"+dayText(key.at)+L"   "+clockText(key.at)+L"   "+item->place;
        bool later=exam && time+5<key.at;
        int answer=Form{}.run(win,L"Cadence · "+reason,480,230,[&](Form& f){
            f.label(-1,reason+L"    还有 "+to_wstring(key.at-time)+L" 分钟",24,24,434);
            f.label(-1,text,24,67,434,82);
            if(later) f.button(100,L"5 分钟后再响",138,171,162);
            f.button(IDOK,L"知道了",314,171,142);
            SetWindowPos(f.window,HWND_TOPMOST,0,0,0,0,SWP_NOSIZE|SWP_NOMOVE|SWP_SHOWWINDOW);
            if(exam) {
                PlaySoundW(L"SystemExclamation",nullptr,SND_ALIAS|SND_ASYNC|SND_LOOP|SND_NODEFAULT);
            }
        },[](Form& f,int id,int){ if(id==IDOK || id==100) f.finish(id); });
        if(exam) PlaySoundW(nullptr,nullptr,0);
        if(answer==100) postpone(personal.log,key,localNow());
    }

    void tick() {
        if(ringing || reporting) return;
        Minute time=localNow();
        bool changed=false;
        if(!view.demo && view.now!=time) {
            if(view.week==monday(view.now) && monday(time)!=view.week) view.week=monday(time);
            view.now=time;
            redraw();
        }
        auto& s=personal;
        if(dayStart(time)!=dayStart(s.anchor)) {
            s.rebuild(time); changed=true;
        }
        auto oldCount=s.log.size();
        auto notices=poll(s.book,s.plan,time,s.log);
        if(changed || oldCount!=s.log.size() || !notices.empty()) {
            persist();redraw();
        }
        ringing=true;
        for(auto key:notices) notify(key,localNow());
        ringing=false;
        if(!notices.empty()) {persist();redraw();}
    }

    void allItems() {
        auto& s=active();
        auto items=s.book.items;
        std::stable_sort(items.begin(),items.end(),[](auto& a,auto& b){
            return (a.kind==Kind::Task?a.end:a.start)<(b.kind==Kind::Task?b.end:b.start);
        });
        std::vector<wstring> lines;
        for(auto& i:items) {
            bool task=i.kind==Kind::Task;
            auto at=task?i.end:i.start;
            wstring info=dayText(at)+L"  "+clockText(at)+(task?L" 截止":L"")+L"  ";
            info+=kindText(i.kind)+L"    "+i.title+L"    "+i.place;
            if(task) {
                info+=L"  "+to_wstring(i.done)+L"/"+to_wstring(i.minutes)+L" 分钟";
                if(i.done==i.minutes) info+=L"   已完成";
                if(s.plan.missing.contains(i.id)) info+=L"   还差 "+to_wstring(s.plan.missing.at(i.id))+L" 分钟";
            } else if(i.weeks>1) info+=L"   每周重复，共 "+to_wstring(i.weeks)+L" 周";
            lines.push_back(info);
        }
        int n=pick(win,L"全部日程",lines.empty()?L"还没有日程。按 Ctrl + N 添加第一项。":
            L"双击一项编辑。可在作业中更新已完成的分钟数。",lines,L"编辑");
        if(n>=0 && editor(win,s,now(),items[n].id,0)) changed();
    }

    void changed() {
        if(!view.demo) { persist(); PostMessageW(win,RefreshMsg,0,0); }
        view.hover=-1;
        redraw();
    }
    void action(Hit h, int y=0) {
        auto& s=active();
        Minute time=now();
        switch(h.action) {
        case Previous: view.week-=7*Day; break;
        case Next: view.week+=7*Day; break;
        case Today: view.week=monday(time); break;
        case All: allItems();break;
        case Alerts: history();break;
        case Settings: if(settings(win,s,time)) changed();break;
        case Import: case Sync:
            if(transfer(win,s,time,h.action==Sync)) changed();
            break;
        case Demo:
            view.demo=!view.demo;
            view.week=monday(localNow());
            view.now=view.demo?view.week+2*Day+620:localNow();
            if(view.demo) example=sample(view.week);
            else example={};
            break;
        case Edit: case Blank: case Add: {
            Minute at=(time+29)/30*30;
            if(h.action==Blank) {
                auto week=weekView(s,view.week);
                auto offset=int((y/view.scale-h.box.Y)/h.box.Height*(week.last-week.first));
                at=h.at+week.first+offset/30*30;
            }
            if(editor(win,s,time,h.id,at)) {
                if(h.action==Blank || h.action==Add) {
                    auto& item=s.book.items.back();
                    view.week=monday(item.start);
                }
                changed();
            }
            break;
        }
        default: break;
        }
        view.hover=-1;
        redraw();
    }

    void context(Hit h) {
        auto& s=active();
        if(h.action!=Edit) return;
        for(auto b:s.plan.blocks)
            if(b.id==h.id && b.start==h.at && b.end>now()) {
                s.toggle(b,now());changed();return;
            }
        tell(win,L"只有尚未结束的作业时段可以锁定。");
    }

    void paint() {
        PAINTSTRUCT ps{};
        HDC dc=BeginPaint(win,&ps);
        RECT rect{};
        GetClientRect(win,&rect);
        if(rect.right>0 && rect.bottom>0) {
            Gdiplus::Bitmap frame(rect.right,rect.bottom,PixelFormat32bppPARGB);
            { Gdiplus::Graphics canvas(&frame);
              view.paint(canvas,rect.right,rect.bottom,GetDpiForWindow(win)/96.f,active()); }
            Gdiplus::Graphics output(dc);
            output.DrawImage(&frame,0,0,int(rect.right),int(rect.bottom));
        }
        EndPaint(win,&ps);
    }

    LRESULT message(UINT msg,WPARAM w,LPARAM l) {
        if(msg==shellRestarted) { mount(); if(!tray) show(); return 0; }
        switch(msg) {
        case WM_CREATE:
            mount(); SetTimer(win,1,1000,nullptr); PostMessageW(win,RefreshMsg,0,0); return 0;
        case WM_DPICHANGED: {
            auto r=reinterpret_cast<RECT*>(l);
            SetWindowPos(win,nullptr,r->left,r->top,r->right-r->left,r->bottom-r->top,SWP_NOZORDER);
            return 0;
        }
        case WM_GETMINMAXINFO: {
            auto a=reinterpret_cast<MINMAXINFO*>(l);
            a->ptMinTrackSize={990,650};
            return 0;
        }
        case WM_PAINT: paint(); return 0;
        case WM_ERASEBKGND: return 1;
        case WM_MOUSEMOVE: {
            int i=view.locate(GET_X_LPARAM(l),GET_Y_LPARAM(l));
            if(i!=view.hover) {view.hover=i;redraw();}
            bool blank=i>=0 && view.hits[i].action==Blank;
            SetCursor(LoadCursorW(nullptr,i<0?IDC_ARROW:blank?IDC_CROSS:IDC_HAND));
            TRACKMOUSEEVENT track{sizeof(track),TME_LEAVE,win,0};
            TrackMouseEvent(&track);
            return 0;
        }
        case WM_MOUSELEAVE: view.hover=-1;redraw();return 0;
        case WM_LBUTTONUP: case WM_LBUTTONDBLCLK: case WM_RBUTTONUP: {
            int y=GET_Y_LPARAM(l);
            int i=view.locate(GET_X_LPARAM(l),y);
            if(i<0) return 0;
            Hit h=view.hits[i];
            if(msg==WM_RBUTTONUP) context(h);
            else if((msg==WM_LBUTTONDBLCLK)==(h.action==Blank)) action(h,y);
            return 0;
        }
        case WM_KEYDOWN: {
            if(l&(1LL<<30)) break;
            bool ctrl=(GetKeyState(VK_CONTROL)&0x8000)!=0;
            Action command=None;
            if(w==VK_LEFT) command=Previous;
            if(w==VK_RIGHT) command=Next;
            if(w==VK_HOME) command=Today;
            if(ctrl && w=='N') command=Add;
            if(ctrl && w=='L') command=All;
            if(ctrl && w=='I') command=Import;
            if(w==VK_F5) command=Sync;
            if(ctrl && w=='H') command=Alerts;
            if(ctrl && w==VK_OEM_COMMA) command=Settings;
            if(ctrl && w=='D') command=Demo;
            if(ctrl && w=='Q') {DestroyWindow(win);return 0;}
            if(command!=None) action({{},command});
            return 0;
        }
        case WM_POWERBROADCAST:
            if(w==PBT_APMRESUMEAUTOMATIC || w==PBT_APMRESUMESUSPEND)
                PostMessageW(win,RefreshMsg,0,0);
            return TRUE;
        case RefreshMsg: case WM_TIMER: case WM_TIMECHANGE: tick();return 0;
        case WM_COMMAND:
            if(LOWORD(w)==QuitTray) { DestroyWindow(win);return 0; }
            break;
        case TrayMsg:
            if(l==WM_LBUTTONDBLCLK) show();
            if(l==WM_RBUTTONUP && IsWindowEnabled(win)) {
                POINT pt{};
                GetCursorPos(&pt);
                HMENU menu=CreatePopupMenu();
                AppendMenuW(menu,MF_STRING,OpenTray,L"打开 Cadence");
                AppendMenuW(menu,MF_STRING,HistoryTray,L"提醒记录");
                AppendMenuW(menu,MF_SEPARATOR,0,nullptr);
                AppendMenuW(menu,MF_STRING,QuitTray,L"退出并停止提醒");
                SetForegroundWindow(win);
                int result=TrackPopupMenu(menu,TPM_RETURNCMD|TPM_RIGHTBUTTON,pt.x,pt.y,0,win,nullptr);
                DestroyMenu(menu);
                if(result==OpenTray) show();
                if(result==HistoryTray) {show();history();}
                if(result==QuitTray) PostMessageW(win,WM_COMMAND,QuitTray,0);
            }
            return 0;
        case WM_CLOSE: hide();return 0;
        case WM_DESTROY:
            KillTimer(win,1);
            if(tray) Shell_NotifyIconW(NIM_DELETE,&trayData);
            PostQuitMessage(0);
            return 0;
        }
        return DefWindowProcW(win,msg,w,l);
    }
};

LRESULT CALLBACK windowProc(HWND w,UINT msg,WPARAM p,LPARAM l) {
    auto* app=reinterpret_cast<Desktop*>(GetWindowLongPtrW(w,GWLP_USERDATA));
    if(msg==WM_NCCREATE) {
        app=static_cast<Desktop*>(reinterpret_cast<CREATESTRUCTW*>(l)->lpCreateParams);
        app->win=w;
        SetWindowLongPtrW(w,GWLP_USERDATA,reinterpret_cast<LONG_PTR>(app));
    }
    return app?app->message(msg,p,l):DefWindowProcW(w,msg,p,l);
}

int run(HINSTANCE instance,bool demo,bool portable) {
    if(HWND existing=FindWindowW(ClassName,nullptr)) {
        ShowWindow(existing,SW_RESTORE);
        SetForegroundWindow(existing);
        return 0;
    }
    Desktop app;
    app.path=portable?fs::current_path()/L"calendar.state":dataFile();
    if(app.path.empty() || (fs::exists(app.path) && !load(app.personal,app.path))) {
        tell(nullptr,L"无法读取本地日程。已保留原文件，请检查路径和文件内容。\n"+app.path.wstring());
        return 1;
    }
    Minute t=localNow();
    if(!app.personal.anchor) app.personal.rebuild(t);
    app.view.now=t;
    app.view.week=monday(t);
    if(demo) {
        app.view.demo=true;
        app.example=sample(app.view.week);
        app.view.now=app.view.week+2*Day+620;
    }

    WNDCLASSW wc{};
    wc.hInstance=instance; wc.hCursor=LoadCursorW(nullptr,IDC_ARROW);
    wc.lpfnWndProc=windowProc;wc.style=CS_HREDRAW|CS_VREDRAW|CS_DBLCLKS;
    wc.lpszClassName=ClassName;wc.hIcon=app.icon=appIcon();
    if(!RegisterClassW(&wc)) return 2;
    RECT rect{};
    SystemParametersInfoW(SPI_GETWORKAREA,0,&rect,0);
    float dpi=GetDpiForSystem()/96.f;
    int width=std::min<int>(int(1390*dpi),rect.right-rect.left-28);
    int height=std::min<int>(int(910*dpi),rect.bottom-rect.top-28);
    HWND w=CreateWindowW(ClassName,L"Cadence  ·  学生日程",WS_OVERLAPPEDWINDOW,
             (rect.left+rect.right-width)/2,(rect.bottom+rect.top-height)/2,width,height,
             nullptr,nullptr,instance,&app);
    if(!w) return 3;
    ShowWindow(w,SW_SHOW);
    MSG msg{};
    while(GetMessageW(&msg,nullptr,0,0)>0) {
        TranslateMessage(&msg);
        DispatchMessageW(&msg);
    }
    if(app.icon) DestroyIcon(app.icon);
    return int(msg.wParam);
}
} // namespace
} // namespace ui

int WINAPI wWinMain(HINSTANCE instance,HINSTANCE,PWSTR args,int) {
    SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
    HRESULT com=CoInitializeEx(nullptr,COINIT_APARTMENTTHREADED);
    INITCOMMONCONTROLSEX controls{sizeof(controls),ICC_STANDARD_CLASSES};
    InitCommonControlsEx(&controls);
    Gdiplus::GdiplusStartupInput config;
    ULONG_PTR token{};
    if (Gdiplus::GdiplusStartup(&token,&config,nullptr)!=Gdiplus::Ok) return 1;
    const std::wstring option=args;
    int result=ui::run(instance,option==L"--demo",option==L"--portable");
    Gdiplus::GdiplusShutdown(token);
    if(SUCCEEDED(com)) CoUninitialize();
    return result;
}
