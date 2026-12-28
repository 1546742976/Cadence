// SPDX-License-Identifier: LicenseRef-MITNC-1.1
#include "browser.hpp"
#include <windows.h>
#include <initguid.h>
#include <uiautomationclient.h>
#include <wrl/client.h>
#include <cwchar>

namespace planner {
using Microsoft::WRL::ComPtr;
using std::wstring;
namespace {
// 不主动打开、切换或操作任何页面。先限定浏览器、窗口标题，再核对文档域名。
BOOL CALLBACK findWindows(HWND window,LPARAM data) {
    if(!IsWindowVisible(window) || IsIconic(window)) return TRUE;
    wchar_t cls[96]{},title[512]{};
    GetClassNameW(window,cls,96);
    if(wcscmp(cls,L"Chrome_WidgetWin_1")!=0 && wcscmp(cls,L"MozillaWindowClass")!=0) return TRUE;
    GetWindowTextW(window,title,512);
    for(auto word:{L"南航",L"教务",L"南京航空航天",L"个人课表",L"考试安排",L"学习通",
                   L"超星",L"作业列表",L"考试列表",L"飞天",L"云课堂",L"课次",L"课程表",L"我的课表"})
        if(wcsstr(title,word)!=nullptr) {
            reinterpret_cast<std::vector<HWND>*>(data)->push_back(window);
            break;
        }
    return TRUE;
}
Portal sourceOf(IUIAutomationElement* document) {
    VARIANT url;
    VariantInit(&url);
    Portal result=Portal::Unknown;
    if(SUCCEEDED(document->GetCurrentPropertyValue(UIA_ValueValuePropertyId,&url)) &&
       url.vt==VT_BSTR && url.bstrVal) result=portalFor(url.bstrVal);
    VariantClear(&url);
    return result;
}
wstring pageText(IUIAutomationElement* document) {
    ComPtr<IUIAutomationTextPattern> text;
    if(FAILED(document->GetCurrentPatternAs(UIA_TextPatternId,IID_IUIAutomationTextPattern,
                reinterpret_cast<void**>(text.GetAddressOf()))) || !text) return {};
    ComPtr<IUIAutomationTextRange> range;
    if(FAILED(text->get_DocumentRange(&range)) || !range) return {};
    BSTR raw=nullptr;
    if(FAILED(range->GetText(160000,&raw)) || !raw) return {};
    wstring result(raw,SysStringLen(raw));
    SysFreeString(raw);
    return result;
}

std::vector<Page> scan() {
    std::vector<HWND> browsers;
    EnumWindows(findWindows,reinterpret_cast<LPARAM>(&browsers));
    std::vector<Page> pages;
    if(browsers.empty()) return pages;
    ComPtr<IUIAutomation> ui;
    if(FAILED(CoCreateInstance(CLSID_CUIAutomation,nullptr,CLSCTX_INPROC_SERVER,IID_IUIAutomation,
                               reinterpret_cast<void**>(ui.GetAddressOf())))) return pages;
    VARIANT type;
    VariantInit(&type);
    type.vt=VT_I4;
    type.lVal=UIA_DocumentControlTypeId;
    ComPtr<IUIAutomationCondition> isDocument;
    if(FAILED(ui->CreatePropertyCondition(UIA_ControlTypePropertyId,type,&isDocument))) return pages;
    for(HWND window:browsers) {
        ComPtr<IUIAutomationElement> root,doc;
        if(FAILED(ui->ElementFromHandle(window,&root)) || !root) continue;
        if(FAILED(root->FindFirst(TreeScope_Descendants,isDocument.Get(),&doc)) || !doc) continue;
        BOOL hidden=TRUE;
        if(FAILED(doc->get_CurrentIsOffscreen(&hidden)) || hidden) continue;
        auto source=sourceOf(doc.Get());
        if(source==Portal::Unknown) continue;
        BSTR name=nullptr;
        doc->get_CurrentName(&name);
        bool login=name && (wcsstr(name,L"登录") || wcsstr(name,L"身份认证"));
        SysFreeString(name);
        if(login) continue;
        auto text=pageText(doc.Get());
        if(sourceOf(doc.Get())==source && !text.empty()) pages.push_back({source,std::move(text)});
    }
    return pages;
}
} // namespace

std::vector<Page> readCampusWindows() {
    auto hr=CoInitializeEx(nullptr,COINIT_MULTITHREADED);
    if(FAILED(hr)) return {};
    auto pages=scan();
    CoUninitialize();
    return pages;
}
} // namespace planner
