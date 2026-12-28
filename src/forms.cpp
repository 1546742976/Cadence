// SPDX-License-Identifier: LicenseRef-MITNC-1.1
#include "forms.hpp"
#include <algorithm>
#include <cmath>

namespace ui {
using std::to_wstring;
namespace {
INT_PTR CALLBACK formProc(HWND win,UINT msg,WPARAM w,LPARAM l) {
    Form* f=reinterpret_cast<Form*>(GetWindowLongPtrW(win,DWLP_USER));
    if(msg==WM_INITDIALOG) {
        f=reinterpret_cast<Form*>(l);
        SetWindowLongPtrW(win,DWLP_USER,l);
        f->window=win;
        SetWindowTextW(win,f->title.c_str());
        MONITORINFO monitor{};
        monitor.cbSize=sizeof(monitor);
        GetMonitorInfoW(MonitorFromWindow(GetParent(win),MONITOR_DEFAULTTONEAREST),&monitor);
        RECT work=monitor.rcWork,rect{};
        f->scale=std::min({GetDpiForWindow(win)/96.f,(work.right-work.left-30.f)/f->width,
                           (work.bottom-work.top-66.f)/f->height});
        rect.right=LONG(f->width*f->scale);
        rect.bottom=LONG(f->height*f->scale);
        AdjustWindowRectExForDpi(&rect,GetWindowLongW(win,GWL_STYLE),FALSE,
                                 GetWindowLongW(win,GWL_EXSTYLE),GetDpiForWindow(win));
        int width=rect.right-rect.left,height=rect.bottom-rect.top;
        SetWindowPos(win,nullptr,(work.left+work.right-width)/2,(work.top+work.bottom-height)/2,
                     width,height,SWP_NOZORDER);
        f->font=CreateFontW(-int(16*f->scale),0,0,0,FW_NORMAL,FALSE,FALSE,FALSE,DEFAULT_CHARSET,
                            OUT_DEFAULT_PRECIS,CLIP_DEFAULT_PRECIS,CLEARTYPE_QUALITY,DEFAULT_PITCH,
                            L"Microsoft YaHei UI");
        f->build(*f);
        return TRUE;
    }
    if (!f) return FALSE;
    if (msg==WM_CLOSE) {f->finish(IDCANCEL);return TRUE;}
    if (msg==WM_TIMER) {f->action(*f,0,int(w));return TRUE;}
    if (msg==WM_CTLCOLORDLG || msg==WM_CTLCOLORSTATIC) {
        auto dc=reinterpret_cast<HDC>(w);
        SetTextColor(dc,RGB(33,63,69));SetBkColor(dc,RGB(255,255,255));
        return reinterpret_cast<INT_PTR>(GetStockObject(WHITE_BRUSH));
    }
    if (msg==WM_COMMAND) {
        if (LOWORD(w)==IDCANCEL) f->finish(IDCANCEL);
        else f->action(*f,LOWORD(w),HIWORD(w));
        return TRUE;
    }
    return FALSE;
}
}

int Form::run(HWND parent,wstring name,int w,int h,Build init,ActionFn onAction) {
    width=w; height=h; title=std::move(name);
    build=std::move(init); action=std::move(onAction);
    struct alignas(DWORD) BlankTemplate {
        DLGTEMPLATE data;
        WORD menu,cls,caption;
    } blank{};
    blank.data.style=WS_POPUP|WS_CAPTION|WS_SYSMENU|DS_MODALFRAME|DS_CENTER;
    blank.data.cx=180; blank.data.cy=120;
    int result=int(DialogBoxIndirectParamW(GetModuleHandleW(nullptr),&blank.data,parent,
                                          formProc,reinterpret_cast<LPARAM>(this)));
    if(font) DeleteObject(font);
    return result;
}

HWND Form::add(int id,const wchar_t* type,const wstring& value,int x,int y,int w,int h,DWORD style) {
    auto unit=[&](int n){return int(std::lround(scale*n));};
    HWND child=CreateWindowExW(0,type,value.c_str(),WS_CHILD|WS_VISIBLE|style,unit(x),unit(y),unit(w),unit(h),
                               window,reinterpret_cast<HMENU>(INT_PTR(id)),GetModuleHandleW(nullptr),nullptr);
    SendMessageW(child,WM_SETFONT,reinterpret_cast<WPARAM>(font),TRUE);
    return child;
}
void Form::label(int id,const wstring& t,int x,int y,int w,int h) {
    add(id,L"STATIC",t,x,y,w,h,SS_NOPREFIX|SS_LEFT);
}
void Form::field(int id,const wstring& t,int x,int y,int w) {
    auto field=add(id,L"EDIT",t,x,y,w,29,WS_BORDER|WS_TABSTOP|ES_AUTOHSCROLL);
    SendMessageW(field,EM_SETMARGINS,EC_LEFTMARGIN|EC_RIGHTMARGIN,MAKELPARAM(5,5));
}
void Form::button(int id,const wstring& t,int x,int y,int w) {
    add(id,L"BUTTON",t,x,y,w,34,WS_TABSTOP|(id==IDOK?BS_DEFPUSHBUTTON:BS_PUSHBUTTON));
}
void Form::checkbox(int id,const wstring& t,bool checked,int x,int y,int w) {
    add(id,L"BUTTON",t,x,y,w,30,WS_TABSTOP|BS_AUTOCHECKBOX);
    CheckDlgButton(window,id,checked?BST_CHECKED:BST_UNCHECKED);
}
void Form::list(int id,const std::vector<wstring>& data,int x,int y,int w,int h) {
    HWND lb=add(id,L"LISTBOX",L"",x,y,w,h,LBS_NOTIFY|LBS_NOINTEGRALHEIGHT|WS_VSCROLL|WS_HSCROLL|WS_TABSTOP|WS_BORDER);
    int extent=0;
    HDC dc=GetDC(lb);
    auto prev=SelectObject(dc,font);
    for(const auto& entry:data) {
        SendMessageW(lb,LB_ADDSTRING,0,reinterpret_cast<LPARAM>(entry.c_str()));
        SIZE sz{};
        GetTextExtentPoint32W(dc,entry.data(),int(entry.size()),&sz);
        extent=std::max(extent,int(sz.cx)+20);
    }
    SelectObject(dc,prev);
    ReleaseDC(lb,dc);
    SendMessageW(lb,LB_SETHORIZONTALEXTENT,extent,0);
    if(!data.empty()) SendMessageW(lb,LB_SETCURSEL,0,0);
}
wstring Form::get(int id) const {
    wstring s(GetWindowTextLengthW(control(id))+1,L'\0');
    s.resize(GetDlgItemTextW(window,id,s.data(),int(s.size())));
    return s;
}
void Form::error(int id,const wstring& msg) {
    MessageBoxW(window,msg.c_str(),L"请检查输入",MB_OK|MB_ICONWARNING);
    SetFocus(control(id));
    SendDlgItemMessageW(window,id,EM_SETSEL,0,-1);
}
int number(const wstring& text) {
    if(text.empty() || text.size()>7 || text.find_first_not_of(L"0123456789")!=wstring::npos) return -1;
    return std::stoi(text);
}
void tell(HWND p,const wstring& m) { MessageBoxW(p,m.c_str(),L"Cadence",MB_OK|MB_ICONINFORMATION); }
bool ask(HWND p,const wstring& m) {
    return MessageBoxW(p,m.c_str(),L"Cadence",MB_YESNO|MB_ICONQUESTION|MB_DEFBUTTON2)==IDYES;
}

int pick(HWND p,const wstring& title,const wstring& note,const std::vector<wstring>& lines,
         const wstring& ok,bool readOnly) {
    if(lines.empty()) {tell(p,note);return -1;}
    int choice=-1;
    Form{}.run(p,title,740,433,[&](Form& f) {
        f.label(-1,note,22,19,696,49);
        f.list(10,lines,22,72,696,291);
        f.button(IDOK,ok,590,380,128);
        if(!readOnly) f.button(IDCANCEL,L"取消",475,380,100);
    },[&](Form& f,int id,int code) {
        if(id==IDOK || (id==10 && code==LBN_DBLCLK && !readOnly)) {
            choice=int(SendDlgItemMessageW(f.window,10,LB_GETCURSEL,0,0));
            f.finish();
        }
    });
    return choice;
}

bool editor(HWND parent,Session& session,Minute now,int id,Minute when) {
    Item before;
    if(id) {
        const Item* found=findItem(session.book,id);
        if(!found) return false;
        before=*found;
    } else {
        before.start=when;
        before.end=when+60;
    }
    auto refresh=[](Form& f) {
        int k=int(SendDlgItemMessageW(f.window,10,CB_GETCURSEL,0,0));
        bool task=k==int(Kind::Task);
        for(int i:{31,32,33,34,35,36,37})
            ShowWindow(f.control(i),task?SW_SHOW:SW_HIDE);
        for(int i:{30,38,39}) ShowWindow(f.control(i),task?SW_HIDE:SW_SHOW);
        f.set(20,task?L"最早开始日期和时间":L"开始日期和时间");
        f.set(21,task?L"截止日期和时间":L"结束日期和时间");
        f.set(39,k==int(Kind::Exam)?L"开考前预留 60 分钟。闹钟提前量在设置里调整。":
                                     L"只发生一次填 1。每周重复时填写总周数。");
    };
    auto result=Form{}.run(parent,id?L"编辑日程 · Cadence":L"新建日程 · Cadence",534,510,
        [&](Form& f) {
            f.label(-1,L"类型",23,20,115);
            auto combo=f.add(10,L"COMBOBOX",L"",23,47,125,168,CBS_DROPDOWNLIST|WS_TABSTOP|WS_VSCROLL);
            for(int k=0;k<4;++k) {
                auto name=kindText(Kind(k));
                SendMessageW(combo,CB_ADDSTRING,0,reinterpret_cast<LPARAM>(name.c_str()));
            }
            SendMessageW(combo,CB_SETCURSEL,int(before.kind),0);
            f.label(-1,L"名称",166,20,332);
            f.field(11,before.title,166,47,343);
            f.label(-1,L"地点或备注",23,93,468);
            f.field(12,before.place,23,119,486);
            for(int row=0;row<2;++row) {
                Minute t=row?before.end:before.start;
                int y=170+row*53;
                f.label(20+row,L"",23,y,191);
                f.field(13+row*2,dayText(t),215,y-4,170);
                f.field(14+row*2,clockText(t),400,y-4,109);
            }
            f.label(38,L"重复周数（含首周）",23,281,184);
            f.field(30,to_wstring(before.weeks),215,277,110);
            f.label(39,L"",23,331,484,58);
            f.label(31,L"预计用时（分钟）",23,282,170);
            f.field(32,to_wstring(before.minutes?before.minutes:60),175,278,75);
            f.label(33,L"已完成（分钟）",276,282,139);
            f.field(34,to_wstring(before.done),420,278,89);
            f.checkbox(35,L"标星优先",before.important,23,329,124);
            f.checkbox(36,L"允许分段",before.split,169,329,126);
            f.button(37,L"填为全部完成",357,327,152);
            f.label(40,before.source.empty()?L"日期用 2027-01-05 格式，时间用 24 小时制。":
                      L"来源  "+before.source,23,395,489,40);
            if(id) f.button(45,L"删除",23,454,88);
            f.button(IDCANCEL,L"取消",293,454,94);
            f.button(IDOK,L"保存",401,454,108);
            refresh(f);
        },[&](Form& f,int control,int code) {
            if(control==10 && code==CBN_SELCHANGE) {refresh(f); return;}
            if(control==37) {f.set(34,f.get(32));return;}
            if(control==45 && id) {
                if(ask(f.window,L"确定删除「"+before.title+L"」和它的全部重复时段？")) {
                    session.erase(id,now); f.finish();
                }
                return;
            }
            if(control!=IDOK) return;
            Item item=before;
            item.kind=Kind(SendDlgItemMessageW(f.window,10,CB_GETCURSEL,0,0));
            item.title=f.get(11);
            item.place=f.get(12);
            if(item.title.find_first_not_of(L" \t")==wstring::npos) return f.error(11,L"请填写日程名称。");
            for(int row=0;row<2;++row) {
                int idx=13+2*row;
                auto date=parseDay(f.get(idx));
                int time=parseTime(f.get(idx+1));
                if(!date) return f.error(idx,L"日期无效，例如 2027-01-05。");
                if(time<0) return f.error(idx+1,L"请填写 00:00 到 23:59 的时间。");
                (row?item.end:item.start)=*date+time;
            }
            if(item.start>=item.end) return f.error(16,L"结束或截止时间要晚于开始时间。");
            if(item.kind==Kind::Task) {
                item.minutes=number(f.get(32)); item.done=number(f.get(34));
                item.important=IsDlgButtonChecked(f.window,35)==BST_CHECKED;
                item.split=IsDlgButtonChecked(f.window,36)==BST_CHECKED;
                item.weeks=1;
                if(item.minutes<=0 || item.minutes>100000) return f.error(32,L"请填入 1 至 100000 分钟。");
                if(item.done<0 || item.done>item.minutes) return f.error(34,L"已完成时间不能超过预计用时。");
            } else {
                item.weeks=number(f.get(30));
                item.minutes=item.done=0; item.important=false;
                if(item.weeks<1 || item.weeks>104) return f.error(30,L"重复周数请填写 1 至 104。");
            }
            auto status=session.put(item,now);
            if(status==Change::Invalid) return f.error(15,L"请检查日期，单次固定日程最多可跨 366 天。");
            if(status==Change::Locked) {
                if(!ask(f.window,L"这项修改与已锁定的作业冲突。要解锁冲突时段并重新安排吗？")) return;
                session.put(item,now,true);
            }
            f.finish();
        });
    return result==IDOK;
}

bool settings(HWND parent,Session& s,Minute now) {
    Rules r=s.book.rules;
    int* fields[]={&r.begin,&r.finish,&r.lunch,&r.lunchEnd,&r.dinner,&r.dinnerEnd,
                   &r.examLead,&r.startLead,&r.dueLead};
    const wchar_t* titles[]={L"学习时段",L"午休",L"晚饭",L"考试闹钟",L"日程开始",L"作业截止"};
    int result=Form{}.run(parent,L"排程和提醒设置 · Cadence",510,482,[&](Form& f){
        f.label(-1,L"可安排时段和休息时间",24,18,466);
        for(int n=0;n<3;++n) {
            int y=59+n*48;
            f.label(-1,titles[n],24,y,133);
            f.field(10+2*n,clockText(*fields[2*n]),178,y-3,124);
            f.label(-1,L"至",320,y,39);
            f.field(11+2*n,clockText(*fields[2*n+1]),361,y-3,123);
        }
        f.label(-1,L"提前提醒（分钟）",24,211,440);
        for(int n=0;n<3;++n) {
            int y=252+n*46;
            f.label(-1,titles[n+3],24,y,140);
            f.field(16+n,to_wstring(*fields[6+n]),178,y-4,124);
        }
        f.label(-1,L"用餐起止时间相同表示不休息。考试前固定留出一小时。",24,385,465,38);
        f.button(IDCANCEL,L"取消",260,430,104);
        f.button(IDOK,L"保存",380,430,104);
    },[&](Form& f,int id,int){
        if(id!=IDOK) return;
        for(int n=0;n<9;++n) {
            int v=n<6?parseTime(f.get(10+n)):number(f.get(10+n));
            if(v<0 || (n>=6 && (v<1 || v>Day))) return f.error(10+n,n<6?L"时间格式示例为 08:00。":L"提前量请填 1 至 1440 分钟。");
            *fields[n]=v;
        }
        if(!valid(r)) return f.error(10,L"学习结束要晚于开始，休息时间不可倒置。");
        s.book.rules=r; s.rebuild(now); f.finish();
    });
    return result==IDOK;
}
} // namespace ui
