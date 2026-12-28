// SPDX-License-Identifier: LicenseRef-MITNC-1.1
#include "../src/view.hpp"
#include <iostream>
#include <filesystem>
#include <algorithm>
int main() {
    std::filesystem::create_directories(L"build");
    Gdiplus::GdiplusStartupInput input;
    ULONG_PTR gdip=0;
    if (GdiplusStartup(&gdip,&input,nullptr)!=Gdiplus::Ok) return 1;
    CLSID png={0x557cf406,0x1a04,0x11d3,{0x9a,0x73,0x00,0x00,0xf8,0x1e,0xf3,0x2e}};
    {
        ui::View v;
        v.demo=true;
        v.week=*planner::parseDay(L"2026-12-28");
        v.now=v.week+planner::Day*2+620;
        auto s=ui::sample(v.week);
        auto render=[&](int width,int height,float scale,const wchar_t* target){
            Gdiplus::Bitmap b(width,height,PixelFormat32bppARGB);
            { Gdiplus::Graphics g(&b); v.paint(g,width,height,scale,s); }
            // 小窗口、大字体和空周都应能点击到所有主操作。
            for(auto action:{ui::Previous,ui::Next,ui::Today,ui::All,ui::Import,ui::Sync,
                             ui::Settings,ui::Add,ui::Demo,ui::Alerts}) {
                auto found=std::find_if(v.hits.begin(),v.hits.end(),[&](const auto& hit){
                    return hit.action==action;
                });
                if (found==v.hits.end()) std::exit(3);
                auto box=found->box;
                int x=int((box.X+box.Width/2)*v.scale);
                int y=int((box.Y+box.Height/2)*v.scale);
                int index=v.locate(x,y);
                if (x<0 || x>=width || y<0 || y>=height || index<0 ||
                    v.hits[index].action!=action) std::exit(4);
            }
            if(b.Save(target,&png,nullptr)!=Gdiplus::Ok) std::exit(2);
            std::cout<<"[PASS] "<<width<<" x "<<height<<" at "<<scale<<"x\n";
        };
        render(1440,900,1,L"build/preview.png");
        render(1060,670,1,L"build/small.png");
        render(1920,1080,1.5f,L"build/large.png");
        s={};
        v.demo=false;
        render(1180,730,1,L"build/blank.png");
    }
    Gdiplus::GdiplusShutdown(gdip);
}
