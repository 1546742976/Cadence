// SPDX-License-Identifier: LicenseRef-MITNC-1.1
#pragma once
#include "week.hpp"
#include <windows.h>
#include <gdiplus.h>

namespace ui {
using namespace planner;
using std::wstring;
enum Action { None, Previous, Next, Today, All, Import, Sync, Settings, Add, Demo, Edit, Blank, Alerts };
struct Hit {
    Gdiplus::RectF box;
    Action action = None;
    int id = 0;
    Minute at = 0;
};
struct View {
    Minute week = 0, now = 0;
    bool demo = false;
    int hover = -1;
    float scale = 1;
    std::vector<Hit> hits;
    int locate(int x,int y) const;
    void paint(Gdiplus::Graphics& g,int pixelsX,int pixelsY,float dpi,const Session& s);
};
wstring kindText(Kind kind);
wstring compactDate(Minute day);
Session sample(Minute mondayStart);
HICON appIcon();
} // namespace ui
