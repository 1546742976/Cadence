// SPDX-License-Identifier: LicenseRef-MITNC-1.1
#pragma once
#include "view.hpp"
#include <functional>
namespace ui {
// Win32 模态窗口。文本框、下拉框和列表均使用系统原生控件。
struct Form {
    using Build = std::function<void(Form&)>;
    using ActionFn = std::function<void(Form&,int,int)>;
    HWND window = nullptr;
    HFONT font = nullptr;
    float scale = 1;
    int width = 0, height = 0;
    wstring title;
    Build build;
    ActionFn action;
    int run(HWND parent, wstring name, int w, int h, Build init, ActionFn onAction);
    HWND control(int id) const { return GetDlgItem(window,id); }
    HWND add(int id,const wchar_t* type,const wstring& value,int x,int y,int w,int h,DWORD style=0);
    void label(int id,const wstring& text,int x,int y,int w,int h=25);
    void field(int id,const wstring& text,int x,int y,int w);
    void button(int id,const wstring& text,int x,int y,int w);
    void checkbox(int id,const wstring& text,bool checked,int x,int y,int w);
    void list(int id,const std::vector<wstring>& data,int x,int y,int w,int h);
    wstring get(int id) const;
    void set(int id,const wstring& text) {SetDlgItemTextW(window,id,text.c_str());}
    void error(int id, const wstring& msg);
    void finish(int code=IDOK) {EndDialog(window,code);}
};

bool editor(HWND parent,Session& s,Minute now,int id,Minute when);
bool settings(HWND parent,Session& s,Minute now);
int pick(HWND parent,const wstring& title,const wstring& note,
         const std::vector<wstring>& lines,const wstring& ok=L"打开",bool readOnly=false);
bool ask(HWND parent,const wstring& message);
void tell(HWND parent,const wstring& message);
int number(const wstring& text);
} // namespace ui
