// SPDX-License-Identifier: LicenseRef-MITNC-1.1
#include "view.hpp"
#include <algorithm>
#include <array>
#include <cmath>

namespace ui {
using namespace Gdiplus;
using std::to_wstring;
using Box = Gdiplus::RectF;
namespace {
using Ink = unsigned int;
constexpr Ink dark=0x152d35, subtle=0x516770, gray=0x657982, teal=0x087565,
              border=0xdde6e8, white=0xffffff, page=0xf4f7f8, red=0xb84927;
struct Paint { Ink light, stripe, text; };
constexpr Paint colors[] = {
    {0xe8f1ff,0x5184d9,0x204c8c}, {0xffe9df,0xe97146,0x9e3817},
    {0xdcf5ea,0x1e9a78,0x096452}, {0xefeaff,0x9271d8,0x593f94}
};
constexpr const wchar_t* labels[] = {L"课程",L"考试",L"作业",L"活动"};
constexpr const wchar_t* days[] = {L"周一",L"周二",L"周三",L"周四",L"周五",L"周六",L"周日"};

Color color(Ink rgb) { return Color(0xff000000u|rgb); }
struct Canvas {
    Graphics& g;
    void fill(Box r,Ink c,float radius=0) {
        SolidBrush b(color(c));
        if (r.Width<=0 || r.Height<=0) return;
        if (radius<=0) { g.FillRectangle(&b,r); return; }
        float d=std::min({radius*2,r.Width,r.Height});
        GraphicsPath p;
        p.AddArc(r.X,r.Y,d,d,180,90);
        p.AddArc(r.GetRight()-d,r.Y,d,d,270,90);
        p.AddArc(r.GetRight()-d,r.GetBottom()-d,d,d,0,90);
        p.AddArc(r.X,r.GetBottom()-d,d,d,90,90);
        p.CloseFigure();
        g.FillPath(&b,&p);
    }
    void line(float x,float y,float x2,float y2,Ink c,float width=1) {
        Pen p(color(c),width);
        p.SetStartCap(LineCapRound);
        p.SetEndCap(LineCapRound);
        g.DrawLine(&p,x,y,x2,y2);
    }
    void dot(float x,float y,float r,Ink c) {
        SolidBrush b(color(c));
        g.FillEllipse(&b,x-r,y-r,2*r,2*r);
    }
    void text(const wstring& s,Box r,float size,Ink c=dark,bool bold=false,
              StringAlignment align=StringAlignmentNear,bool latin=false) {
        if (s.empty() || r.Width<=1 || r.Height<=1) return;
        Font font(latin?L"Segoe UI":L"Microsoft YaHei UI",size,
                  bold?FontStyleBold:FontStyleRegular,UnitPixel);
        StringFormat f;
        f.SetFormatFlags(StringFormatFlagsNoWrap);
        f.SetAlignment(align);
        f.SetLineAlignment(StringAlignmentCenter);
        f.SetTrimming(StringTrimmingEllipsisCharacter);
        SolidBrush b(color(c));
        g.DrawString(s.c_str(),-1,&font,r,&f,&b);
    }
    void center(const wstring& s,Box r,float size,Ink c=dark,bool bold=false,bool latin=false) {
        text(s,r,size,c,bold,StringAlignmentCenter,latin);
    }
    void logo(float x,float y,float d) {
        fill({x,y,d,d},teal,d*.28f);
        for(int i=0;i<3;++i) {
            float px=x+d*(.28f+.22f*i);
            float top=y+d*(i==0?.45f:i==1?.25f:.34f);
            float bottom=y+d*(i==0?.67f:i==1?.75f:.56f);
            line(px,top,px,bottom,i==2?0x9af4cf:white,d*.107f);
        }
    }
};

wstring until(Minute gap) {
    if (gap<=0) return L"正在进行";
    if (gap>=Day) return to_wstring(gap/Day)+L" 天 "+to_wstring(gap%Day/60)+L" 小时";
    return (gap>=60?to_wstring(gap/60)+L" 小时 ":L"")+to_wstring(gap%60)+L" 分钟";
}
} // namespace

wstring kindText(Kind kind) { return labels[int(kind)]; }
wstring compactDate(Minute day) {
    auto d=dayText(day);
    return to_wstring(std::stoi(d.substr(5,2)))+L"月"+to_wstring(std::stoi(d.substr(8)))+L"日";
}

HICON appIcon() {
    Bitmap b(64,64,PixelFormat32bppARGB);
    { Graphics g(&b); g.SetSmoothingMode(SmoothingModeAntiAlias); Canvas{g}.logo(0,0,64); }
    HICON icon=nullptr;
    b.GetHICON(&icon);
    return icon;
}

int View::locate(int x,int y) const {
    for (int i=int(hits.size())-1;i>=0;--i)
        if (hits[i].box.Contains(x/scale,y/scale)) return i;
    return -1;
}

Session sample(Minute mon) {
    Session s;
    auto add = [&](int d,int hour,int minute,int len,Kind k,wstring title,wstring place) {
        Minute start=mon+Day*d+hour*60+minute;
        Item i{int(s.book.items.size())+1,k,title,start,start+len};
        i.place=place;
        s.book.items.push_back(i);
    };
    add(0,8,0,100,Kind::Course,L"数字电路",L"教学楼 302");
    add(0,10,15,90,Kind::Course,L"概率论",L"教学楼 105");
    add(0,14,0,150,Kind::Course,L"电子实验",L"实验中心");
    add(0,18,45,90,Kind::Event,L"篮球训练",L"体育馆");
    add(1,9,0,100,Kind::Course,L"大学英语",L"教学楼 116");
    add(1,13,30,100,Kind::Course,L"软件基础",L"教学楼 401");
    add(1,16,0,90,Kind::Event,L"小组讨论",L"图书馆");
    add(2,8,0,100,Kind::Course,L"机械设计",L"教学楼 105");
    add(2,14,0,120,Kind::Course,L"信号与系统",L"教学楼 302");
    add(2,19,0,90,Kind::Event,L"项目例会",L"活动室");
    add(3,8,0,100,Kind::Course,L"软件基础",L"教学楼 401");
    add(3,14,0,120,Kind::Exam,L"数字电路",L"教学楼 205");
    add(4,10,0,105,Kind::Course,L"大学英语",L"教学楼 116");
    add(4,15,0,130,Kind::Course,L"机械设计",L"教学楼 105");
    add(5,9,30,120,Kind::Event,L"社团活动",L"大学生活动中心");
    add(6,15,0,120,Kind::Event,L"羽毛球",L"体育馆");
    auto task=[&](wstring name,int day,int length) {
        s.book.items.push_back({int(s.book.items.size())+1,Kind::Task,name,
                                mon+day*Day,mon+day*Day+1320,length});
    };
    task(L"整理错题",2,90);
    task(L"实验报告",2,120);
    task(L"编程作业",3,95);
    task(L"复习讲义",4,90);
    task(L"整理笔记",6,75);
    s.rebuild(mon+2*Day+615);
    return s;
}

void View::paint(Graphics& g,int px,int py,float dpi,const Session& s) {
    hits.clear();
    const auto saved=g.Save();
    scale=std::min({dpi,px/1060.f,py/670.f});
    const float w=px/scale,h=py/scale;
    g.ScaleTransform(scale,scale);
    g.SetSmoothingMode(SmoothingModeAntiAlias);
    g.SetTextRenderingHint(TextRenderingHintAntiAliasGridFit);
    g.Clear(color(page));
    Canvas c{g};
    const float m=24,side=std::clamp(w*.228f,260.f,338.f);
    const float right=w-m-side, calEnd=right-18;
    auto hit=[&](Box r,Action a,int id=0,Minute t=0){
        hits.push_back({r,a,id,t});
        return int(hits.size())-1==hover;
    };
    auto button=[&](Box r,Action a,const wstring& label,bool primary=false) {
        bool hot=hit(r,a);
        c.fill(r,primary?(hot?0x095a50:teal):(hot?0xe4f3ef:0xf3f6f7),9);
        c.center(label,r,14,primary?white:(hot?teal:dark),primary);
    };

    // 顶栏只放常用动作。日期导航紧挨周视图。
    c.fill({0,0,w,74},white);
    c.line(0,74,w,74,border);
    c.logo(m,17,40);
    c.text(L"Cadence",{m+49,12,158,47},25,dark,true,StringAlignmentNear,true);
    if(demo) {
        c.fill({m+176,24,92,26},0xffefdc,13);
        c.center(L"示例 · 未保存",{m+176,24,92,26},12,0x96500c,true);
    }
    button({w-m-463,17,95,40},All,L"全部日程");
    button({w-m-360,17,73,40},Import,L"导入");
    button({w-m-279,17,94,40},Sync,L"一键同步");
    button({w-m-177,17,63,40},Settings,L"设置");
    button({w-m-106,17,106,40},Add,L"＋ 新建日程",true);

    auto month=dayText(week).substr(0,4)+L" 年 "+to_wstring(std::stoi(dayText(week).substr(5,2)))+L" 月";
    c.text(month,{m,82,176,50},20,dark,true);
    if(w>1190 && dayText(week).substr(0,7)!=dayText(week+6*Day).substr(0,7))
        c.text(compactDate(week)+L" – "+compactDate(week+6*Day),{m+321,87,190,40},14,subtle);
    for (int k=0;k<2;++k) {
        Box r{m+165+40*k,91,34,34};
        bool over=hit(r,k?Next:Previous);
        c.fill(r,over?0xd9eeea:white,8);
        float x=r.X+17,y=r.Y+17,dir=k?1.f:-1.f;
        c.line(x-2*dir,y-5,x+3*dir,y,subtle,1.8f);
        c.line(x+3*dir,y,x-2*dir,y+5,subtle,1.8f);
    }
    button({m+244,91,62,34},Today,L"今天");
    for (int k=0;k<4;++k) {
        float x=calEnd-256+65*k;
        c.dot(x,108,4.5f,colors[k].stripe);
        c.text(labels[k],{x+9,93,47,30},13,subtle);
    }
    c.text(L"今日概览",{right,85,138,44},18,dark,true);
    c.text(compactDate(now)+L"  "+clockText(now),{right+92,85,side-92,44},13,subtle,
           false,StringAlignmentFar);
    const float top=141,bottom=h-43;
    c.fill({m,top,calEnd-m,bottom-top},white,14);
    const float x0=m+62,y0=top+60,y1=bottom-14,dx=(calEnd-x0-8)/7;
    Week data=weekView(s,week);
    const float unit=(y1-y0)/(data.last-data.first);
    const Minute today=dayStart(now);
    for (int d=0;d<7;++d) {
        Minute day=week+d*Day;
        bool active=day==today;
        float x=x0+d*dx;
        if (active) c.fill({x,top+6,dx,y1-top-6},0xf0faf7,8);
        else if (d>=5) c.fill({x,y0,dx,y1-y0},0xfafbfc);
        c.center(days[d],{x+dx*.5f-43,top+9,48,38},14,active?teal:subtle,active);
        auto number=to_wstring(std::stoi(dayText(day).substr(8)));
        if (active) c.dot(x+dx*.5f+20,top+28,15,teal);
        c.center(number,{x+dx*.5f+1,top+8,38,39},16,active?white:dark,true,true);
        hit({x,y0,dx,y1-y0},Blank,0,day);
    }
    for(int d=0;d<=7;++d) c.line(x0+d*dx,y0,x0+d*dx,y1,0xe7edef);
    for (int t=data.first;t<=data.last;t+=60) {
        float y=y0+unit*(t-data.first);
        c.line(x0,y,calEnd-8,y,border);
        if (unit*60>=24 || t%120==0)
            c.center(t==Day?L"24:00":clockText(t),{m+2,y-11,58,22},12,subtle,false,true);
    }
    for (auto card : data.cards) {
        auto block=card.block;
        const Item* item=findItem(s.book,block.id);
        auto day=dayStart(block.start);
        float width=dx/card.columns;
        float x=x0+float((day-week)/Day)*dx+width*card.column+3;
        float y=y0+float(block.start-day-data.first)*unit+1.5f;
        float bh=std::max(3.f,unit*float(block.end-block.start)-3);
        Box box{x,y,width-6,bh};
        const auto palette=colors[int(item->kind)];
        const bool over=hit(box,Edit,item->id,block.start);
        c.fill(box,over?palette.stripe:card.travel?0xfff4ec:palette.light,6);
        if (!over && bh>5) c.fill({x,y+1,3,bh-2},palette.stripe,1.5f);
        Ink ink=over?white:palette.text;
        bool locked=std::any_of(s.book.locks.begin(),s.book.locks.end(),[&](auto b){
            return item->id==b.id && block.start==b.start;
        });
        wstring title=card.travel?L"考前出发":item->title;
        if (locked) title=L"锁 · "+title;
        else if (item->important) title=L"★ "+title;
        if (bh>=11) {
            float labelH=std::clamp(bh,18.f,23.f);
            c.text(title,{x+6,y+(bh>=40?3:std::min(0.f,(bh-labelH)/2)),box.Width-10,labelH},
                   bh<23?12:14,ink,true);
        }
        if (bh>=41) c.text(clockText(block.start)+L"–"+clockText(block.end),
                           {x+6,y+22,box.Width-9,19},12,ink,false,StringAlignmentNear,true);
        if (bh>=61) c.text(item->place,{x+6,y+41,box.Width-10,19},12,ink);
    }
    if (today>=week && today<week+Day*7 && now-today>=data.first && now-today<data.last) {
        float x=x0+dx*float((today-week)/Day);
        float y=y0+unit*float(now-today-data.first);
        c.line(x,y,x+dx,y,0xe9583a,1.7f);
        c.dot(x,y,3.7f,0xe9583a);
    }
    if (data.cards.empty()) {
        float x=(x0+calEnd)/2.f,y=(y0+y1)/2.f;
        c.fill({x-183,y-84,366,168},border,16);
        c.fill({x-182,y-83,364,166},white,15);
        c.center(L"这周还没有安排",{x-170,y-68,340,38},19,dark,true);
        c.center(L"添加一门课，或先看看自动排程的效果。",{x-174,y-26,348,30},14,subtle);
        button({x-121,y+21,113,39},Add,L"新建日程",true);
        button({x+7,y+21,114,39},Demo,demo?L"返回个人":L"体验示例");
    }

    // 侧栏始终展示今天，即使正在翻看其他周。
    auto upcoming=events(s.book,now,now+366LL*Day);
    Minute nearest=now+366LL*Day;
    const Item* exam=nullptr;
    for (auto b:upcoming) {
        const Item* i=findItem(s.book,b.id);
        if (i->kind==Kind::Exam && b.start<nearest) { nearest=b.start; exam=i; }
    }
    Box focus{right,top,side,130};
    bool onExam=exam && hit(focus,Edit,exam->id,nearest);
    c.fill(focus,onExam?0x155752:0x103e40,14);
    c.text(L"下一场考试",{right+17,top+11,side-36,26},13,0xabe5d4,true);
    if (exam) {
        c.text(until(nearest-now),{right+16,top+37,side-30,37},24,white,true);
        c.text(exam->title+L"   "+exam->place,{right+17,top+76,side-31,24},14,white,true);
        c.text(compactDate(nearest)+L"  "+clockText(nearest)+L"  ·  "+clockText(nearest-s.book.rules.examLead)+L" 响铃",
               {right+17,top+98,side-30,22},12,0xc0e4e3);
    } else {
        c.text(L"暂无考试",{right+16,top+40,side-30,38},22,white,true);
        c.text(L"添加考试后自动预留出发时间",{right+17,top+83,side-30,30},13,0xc0e4e3);
    }
    const float mid=top+144;
    const float gapY=bottom-std::clamp((bottom-top)*.24f,110.f,166.f);
    c.fill({right,mid,side,gapY-mid-14},white,13);
    Blocks agenda=events(s.book,today,today+Day);
    for(auto block:s.plan.blocks)
        if(block.start<today+Day && block.end>today) agenda.push_back(block);
    std::stable_sort(agenda.begin(),agenda.end(),[](auto a,auto b){return a.start<b.start;});
    c.text(L"今天的日程",{right+15,mid+8,146,36},16,dark,true);
    c.text(to_wstring(agenda.size())+L" 项",{right+side-83,mid+9,65,35},13,subtle,false,StringAlignmentFar);
    const int slots=std::max(1,int((gapY-mid-62)/52));
    int skip=0;
    while(int(agenda.size())-skip>slots && agenda[skip].end<=now) ++skip;
    float y=mid+44;
    if(agenda.empty()) c.text(L"今天没有安排",{right+16,y+2,side-26,32},14,subtle);
    for(int n=skip;n<std::min(int(agenda.size()),skip+slots);++n) {
        const auto b=agenda[n];
        const Item& i=*findItem(s.book,b.id);
        const auto color=colors[int(i.kind)];
        Box r{right+8,y,side-16,50};
        if(hit(r,Edit,i.id,b.start)) c.fill(r,color.light,8);
        c.fill({right+18,y+9,4,32},color.stripe,2);
        c.text(i.title,{right+28,y+2,side-109,24},14,dark,true);
        c.text(clockText(b.start)+L" – "+clockText(b.end)+(i.place.empty()?L"":L"   "+i.place),
               {right+28,y+24,side-38,22},12,subtle);
        const bool current=b.start<=now && now<b.end;
        c.text(current?L"进行中":b.end<=now?L"已结束":kindText(i.kind),
               {right+side-80,y+4,61,22},12,current?teal:color.text,current,StringAlignmentFar);
        y+=52;
    }
    int missed=0;
    for(auto& [k,v]:s.log) if(v<0) ++missed;
    c.fill({right,gapY,side,bottom-gapY},white,13);
    c.text(L"待处理",{right+15,gapY+8,112,34},16,dark,true);
    Box notices{right+side-118,gapY+9,105,32};
    if(hit(notices,Alerts)) c.fill(notices,0xe5f3ee,7);
    c.center(missed?to_wstring(missed)+L" 条错过提醒":L"提醒记录  ›",notices,13,missed?red:teal,true);
    y=gapY+46;
    if(s.plan.missing.empty()) {
        c.dot(right+23,y+14,4,teal);
        c.text(s.book.items.empty()?L"暂无待办作业":L"作业均已安排",{right+32,y,side-45,28},13,subtle);
    }
    for(const auto& [id,n]:s.plan.missing) {
        if (y+26>bottom-5) break;
        Box r{right+9,y,side-18,28};
        if(hit(r,Edit,id)) c.fill(r,0xffeee5,6);
        c.text(findItem(s.book,id)->title,{right+14,y,side-137,28},13,dark);
        c.text(L"还差 "+to_wstring(n)+L" 分钟",{right+side-122,y,105,28},13,red,true,StringAlignmentFar);
        y+=30;
    }
    c.text(L"双击空白处添加日程     ·     单击编辑     ·     右键锁定作业时段     ·     Ctrl + N 新建",
           {m,bottom+3,w-330,36},12,subtle);
    Box demoLink{right,bottom+3,side,36};
    bool hot=hit(demoLink,Demo);
    c.text(demo?L"退出示例，返回个人日程  ›":L"用示例体验一周  ›",demoLink,13,hot?dark:teal,true,StringAlignmentFar);
    g.Restore(saved);
}
} // namespace ui
