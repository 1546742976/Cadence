// SPDX-License-Identifier: LicenseRef-MITNC-1.1
#include <windows.h>
#include <algorithm>
#include <iostream>
#include <filesystem>
#include <chrono>
#include <string>
#include <stdexcept>
#include <gdiplus.h>
namespace fs=std::filesystem;
using std::wstring;
// 只向本次启动的 Cadence 进程发消息，不操作已经打开的窗口。
DWORD childId=0;
int checks=0;
void check(bool ok,const char* msg) {
    if(!ok) throw std::runtime_error(msg);
    ++checks;
    std::cout<<"[PASS] "<<msg<<std::endl;
}
struct WindowQuery {wstring cls,title;HWND result{};};
BOOL CALLBACK collect(HWND w,LPARAM param) {
    DWORD id=0;
    GetWindowThreadProcessId(w,&id);
    if(id!=childId) return TRUE;
    auto* q=reinterpret_cast<WindowQuery*>(param);
    wchar_t cls[128]{},title[256]{};
    GetClassNameW(w,cls,128);
    GetWindowTextW(w,title,256);
    if(q->cls==cls && wstring(title).find(q->title)!=wstring::npos) {q->result=w;return FALSE;}
    return TRUE;
}
HWND awaitWindow(wstring cls,wstring title,int loops=100) {
    WindowQuery q{cls,title};
    for(int i=0;i<loops && !q.result;++i) {EnumWindows(collect,reinterpret_cast<LPARAM>(&q));Sleep(35);}
    return q.result;
}
void waitClose(HWND window) {
    for(int i=0;i<100 && IsWindow(window);++i) Sleep(25);
    if(IsWindow(window)) throw std::runtime_error("dialog did not close");
}
void capture(HWND w,const wchar_t* file) {
    RECT r{};GetClientRect(w,&r);
    HDC dc=GetDC(w),mem=CreateCompatibleDC(dc);
    HBITMAP data=CreateCompatibleBitmap(dc,r.right,r.bottom);
    auto old=SelectObject(mem,data);
    PrintWindow(w,mem,PW_CLIENTONLY|2);
    SelectObject(mem,old);
    CLSID png={0x557cf406,0x1a04,0x11d3,{0x9a,0x73,0x00,0x00,0xf8,0x1e,0xf3,0x2e}};
    {Gdiplus::Bitmap img(data,nullptr);img.Save(file,&png,nullptr);}
    DeleteObject(data);DeleteDC(mem);ReleaseDC(w,dc);
}
void click(HWND w,int x,int y,UINT msg=WM_LBUTTONUP) {
    RECT r{};GetClientRect(w,&r);
    float z=std::min({float(GetDpiForWindow(w))/96,r.right/1060.f,r.bottom/670.f});
    int xx=x<0?r.right+int(x*z):int(x*z);
    int yy=y<0?r.bottom+int(y*z):int(y*z);
    PostMessageW(w,msg,0,MAKELPARAM(xx,yy));
    Sleep(100);
}
void set(HWND w,int id,const wchar_t* value) {SendDlgItemMessageW(w,id,WM_SETTEXT,0,reinterpret_cast<LPARAM>(value));}
int fieldValue(HWND w,int id) {
    wchar_t buf[100]{};
    SendDlgItemMessageW(w,id,WM_GETTEXT,100,reinterpret_cast<LPARAM>(buf));return _wtoi(buf);
}
void button(HWND w,int id) {PostMessageW(w,WM_COMMAND,MAKEWPARAM(id,BN_CLICKED),reinterpret_cast<LPARAM>(GetDlgItem(w,id)));}
int main() {
    if(FindWindowW(L"Cadence.Student.Week.v1",nullptr)) {std::cerr<<"Close existing Cadence first\n";return 2;}
    SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
    ULONG_PTR token=0;Gdiplus::GdiplusStartupInput gd;
    GdiplusStartup(&token,&gd,nullptr);
    auto root = fs::absolute(L"build") / (L"ui-"+std::to_wstring(GetTickCount64()));
    fs::create_directories(root);
    // 使用未来两天的时间，以免测试触发当下的提醒。
    using namespace std::chrono;
    auto date=[](int offset) {
        auto day=floor<days>(system_clock::now())+days{offset};
        const year_month_day ymd{day};
        return std::to_wstring(int(ymd.year()))+L"-"+std::to_wstring(unsigned(ymd.month()))+
               L"-"+std::to_wstring(unsigned(ymd.day()));
    };
    auto exe=fs::absolute(L"Cadence.exe");
    STARTUPINFOW info{};info.cb=sizeof(info);info.dwFlags=STARTF_USESHOWWINDOW;info.wShowWindow=SW_HIDE;
    PROCESS_INFORMATION p{};
    wstring args=L"\""+exe.wstring()+L"\" --portable";
    if(!CreateProcessW(exe.c_str(),args.data(),nullptr,nullptr,FALSE,0,nullptr,root.c_str(),&info,&p)) return 3;
    childId=p.dwProcessId;
    HWND app=nullptr;
    int code=0;
    try {
        app=awaitWindow(L"Cadence.Student.Week.v1",L"Cadence");
        check(app!=nullptr,"Cadence started with its own data folder");
        SendMessageW(app,WM_PAINT,0,0);
        click(app,-70,35);
        auto form=awaitWindow(L"#32770",L"新建日程");
        check(form!=nullptr,"opening the native editor");
        auto combo=GetDlgItem(form,10);
        SendMessageW(combo,CB_SETCURSEL,2,0);
        SendMessageW(form,WM_COMMAND,MAKEWPARAM(10,CBN_SELCHANGE),reinterpret_cast<LPARAM>(combo));
        set(form,11,L"界面检查作业");
        set(form,13,date(2).c_str());set(form,14,L"08:00");
        set(form,15,date(3).c_str());set(form,16,L"18:00");
        set(form,32,L"90");set(form,34,L"40");
        Sleep(100);capture(form,L"build/editor.png");
        button(form,IDOK);waitClose(form);
        Sleep(120);
        check(fs::exists(root/L"calendar.state"),"new task saved");
        click(app,-428,35);
        auto list=awaitWindow(L"#32770",L"全部日程");
        check(list && SendDlgItemMessageW(list,10,LB_GETCOUNT,0,0)==1,"all items lists one new task");
        button(list,IDOK);
        form=awaitWindow(L"#32770",L"编辑日程");
        check(form && fieldValue(form,34)==40,"editor restores 40 minutes of progress");
        SendDlgItemMessageW(form,37,BM_CLICK,0,0);
        for(int n=0;n<60 && fieldValue(form,34)!=90;++n) Sleep(20);
        capture(form,L"build/filled.png");
        check(fieldValue(form,34)==90,"mark complete");
        button(form,IDOK);waitClose(form);
        Sleep(150);
        click(app,-428,35);
        list=awaitWindow(L"#32770",L"全部日程");
        if(!list) throw std::runtime_error("reopen saved item");
        button(list,IDOK);form=awaitWindow(L"#32770",L"编辑日程");
        check(form && fieldValue(form,34)==90,"reopening shows the saved 90 minutes");
        button(form,IDCANCEL);waitClose(form);
        click(app,-142,35);
        form=awaitWindow(L"#32770",L"排程和提醒");
        check(form && fieldValue(form,16)==60,"settings show the one-hour alarm");
        capture(form,L"build/settings.png");
        button(form,IDCANCEL);waitClose(form);
        click(app,-60,-25);SendMessageW(app,WM_PAINT,0,0);
        click(app,-428,35);
        list=awaitWindow(L"#32770",L"全部日程");
        check(list && SendDlgItemMessageW(list,10,LB_GETCOUNT,0,0)>10,"demo uses independent example data");
        button(list,IDCANCEL);waitClose(list);
        click(app,-60,-25);SendMessageW(app,WM_PAINT,0,0);
        click(app,-428,35);
        list=awaitWindow(L"#32770",L"全部日程");
        check(list && SendDlgItemMessageW(list,10,LB_GETCOUNT,0,0)==1,"return from demo preserves the original data");
        button(list,IDCANCEL);waitClose(list);
        PostMessageW(app,WM_CLOSE,0,0);
        Sleep(250);
        check(IsWindow(app) && !IsWindowVisible(app) && IsWindowEnabled(app),"close keeps app in tray");
        PostMessageW(app,WM_APP+12,1,WM_LBUTTONDBLCLK);
        Sleep(180);
        check(IsWindowVisible(app),"tray double-click restores window");
    } catch(const std::exception& e) {
        code=4;std::cerr<<"[FAIL] "<<e.what()<<", process "<<childId<<std::endl;
    }
    for(int n=0;n<3;++n) {
        auto modal=awaitWindow(L"#32770",L"",1);
        if(modal) PostMessageW(modal,WM_CLOSE,0,0);
    }
    if(app && IsWindow(app)) PostMessageW(app,WM_COMMAND,202,0); // 托盘菜单的退出命令
    if(WaitForSingleObject(p.hProcess,3000)!=WAIT_OBJECT_0) {std::cerr<<"did not exit\n";code=5;}
    DWORD result=0;
    if(!GetExitCodeProcess(p.hProcess,&result) || result!=0) code=5;
    if(code==0) std::cout<<checks<<" window checks passed\n";
    CloseHandle(p.hThread);CloseHandle(p.hProcess);
    Gdiplus::GdiplusShutdown(token);
    return code;
}
