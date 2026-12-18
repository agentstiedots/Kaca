#pragma once
#include "Editor.hpp"

namespace snap {
struct Canvas {
    virtual void bitmap(const Image &,Rect source,Point dest)=0;
    virtual void fill(Rect r,int radius,Color color)=0;
    virtual void line(Point a,Point b,double width,Color color)=0;
    virtual void ring(Point center,int radius,double width,Color color)=0;
    virtual void label(Rect r,const std::string &s,double size,Color color)=0;
    virtual bool symbol(Tool,Rect,double,Color){ return false; }
    virtual ~Canvas()=default;
};

constexpr Color white=0xffffffff, ink=0xff23314a, blue=0xff6052ec, mist=0xffeceaff, mint=0xff9afad5;
inline void privacyPanel(Canvas &c,const Editor &e){
    auto p=e.panel();
    auto px=[&](int v){return e.px(v);};
    auto rect=[&](int x,int y,int w,int h){return Rect{p.x+px(x),p.y+px(y),px(w),px(h)};};
    auto text=[&](Rect r,const char *s,int size,Color col){c.label(r,s,size*e.scale,col);};
    constexpr Color muted=0xff536782;
    for(int i=8;i>0;--i) c.fill(rect(-i,3-i,308+2*i,238+2*i),px(16+i),0x0904193d);
    c.fill(p,px(16),white);
    text(rect(13,6,72,34),"隐私设置",15,ink);
    c.fill(rect(90,12,108,22),px(7),0xffe0f6ef);
    text(rect(90,12,108,22),"不可逆像素擦除",12,0xff076957);
    text(rect(248,6,52,34),"完成",13,blue);
    c.fill(rect(16,48,276,36),px(10),0xffedf2f8);
    const char *modes[]={"原范围","扩边 12 px","整行遮挡"};
    for(int i=0;i<3;++i){
        bool chosen=int(e.privacy.scope)==i;
        if(chosen) c.fill(e.option(i),px(10),blue);
        text(e.option(i),modes[i],13,chosen?white:muted);
    }
    const char *details[]={"涂抹沿笔迹覆盖，框选补齐完整色块",
                           "四周多遮 12 像素，减少边缘残留",
                           "遮住选区整行，上下各多遮 12 像素"};
    text(rect(0,85,308,32),details[int(e.privacy.scope)],12,muted);
    c.fill(rect(18,118,272,1),0,0xffe5eaf2);
    for(int i=0;i<2;++i){
        bool on=i?e.privacy.review:e.privacy.requireMask;
        auto row=e.option(i+3);
        text({p.x+px(13),row.y,px(116),row.h},i?"复制前预览成图":"未打码禁止复制",14,ink);
        c.fill({p.x+px(252),row.y+px(9),px(38),px(22)},px(11),on?blue:0xffabb7c9);
        c.fill({p.x+px(on?271:255),row.y+px(12),px(16),px(16)},px(8),white);
    }
    text(rect(0,202,308,30),e.saveError?"设置未能保存，仅对本次有效":"应用于本图全部遮挡和后续截图",12,e.saveError?0xffb33328:muted);
}
inline void brushControls(Canvas &c,const Editor &e){
    auto bar=e.brushBar();
    if(bar.empty()) return;
    auto px=[&](double v){return e.px(v);};
    for(int i=5;i>0;--i){
        int d=px(i);
        c.fill({bar.x-d,bar.y-d+px(2),bar.w+2*d,bar.h+2*d},px(15+i),0x09071938);
    }
    c.fill(bar,px(15),0xfffdfdff);
    c.fill({bar.x+px(126),bar.y+px(12),std::max(1,px(1)),px(20)},0,0xffdce3ef);
    for(int i=0;i<5;++i){
        auto b=e.brushOption(i);
        bool selected=i<2?(i==0)==e.freehand:(e.freehand && i-2==e.brushSize);
        if(i<2){
            if(selected) c.fill(b,px(11),blue);
            c.label(b,i?"框选":"涂抹",13*e.scale,selected?white:ink);
        } else {
            Point center{b.x+b.w/2,b.y+b.h/2};
            int radius=px(4+(i-2)*3);
            if(selected) c.ring(center,px(14),1.6*e.scale,blue);
            c.fill({center.x-radius,center.y-radius,2*radius,2*radius},radius,selected?blue:0xff8892a6);
        }
    }
}
inline void draw(Canvas &c,const Editor &e) {
    auto px=[&](double v){return e.px(v);};
    auto &s=e.screen;
    auto r=e.crop;
    auto pill=[&](Rect box,const std::string &text,Color fg=white,Color bg=0xf019253b){
        c.fill(box,px(9),bg);
        c.label(box,text,12*e.scale,fg);
    };
    if(e.reviewing){
        c.fill(s.bounds(),0,0xff111a2b);
        c.bitmap(e.flat,e.flat.bounds(),{r.x,r.y});
        if(e.hidden) return;
        auto bar=e.toolbar();
        c.fill(bar,px(14),0xff22324c);
        c.label({bar.x,bar.y,bar.w-px(112),bar.h},"检查边缘与上下文    空格隐藏    Esc 返回",13*e.scale,white);
        pill(e.confirmButton(),"确认复制  ↵",white,blue);
        return;
    }
    c.bitmap(s,s.bounds(),{0,0});
    c.fill(s.bounds(),0,0x80101c31);
    if(r.empty()){
        int w=px(280);
        pill({(s.w-w)/2,px(58),w,px(36)},"拖动选择区域     A 全屏     Esc 退出");
        return;
    }
    if(!e.marks.empty()) c.bitmap(e.flat,e.flat.bounds(),{r.x,r.y});
    else c.bitmap(s,r,{r.x,r.y});
    int edge=std::max(1,px(1.5));
    auto outline=[&](int d,int width,Color color){
        int x=r.x-d,y=r.y-d,w=r.w+2*d,h=r.h+2*d;
        c.fill({x,y,w,width},0,color); c.fill({x,y+h-width,w,width},0,color);
        c.fill({x,y,width,h},0,color); c.fill({x+w-width,y,width,h},0,color);
    };
    outline(edge+1,edge+1,white);
    outline(edge,edge,blue);
    if(e.brushCursor()){
        int radius=e.brushRadius();
        c.ring(e.pointer,radius,3*e.scale,0xa01d2038);
        c.ring(e.pointer,radius,1.5*e.scale,white);
    }
    if(e.hidden || e.drag==Editor::Drawing) return;
    if(e.marks.empty() && e.tool==Move){
        for(int x:{r.x,r.right()}) for(int y:{r.y,r.bottom()}){
            c.fill({x-px(4),y-px(4),px(8),px(8)},px(3),blue);
            c.fill({x-px(2),y-px(2),px(4),px(4)},px(1),white);
        }
    }
    auto bar=e.toolbar();
    bool inside=bar.y>=r.y && bar.y<r.bottom();
    std::string size=std::to_string(r.w)+" × "+std::to_string(r.h);
    Color text=white;
    int width=px(116);
    if(e.ready()){
        if(!e.report.valid) { size="遮挡校验失败，已阻止复制"; text=0xffffb5ae; width=px(185); }
        else if(e.missingMask){ size="尚未打码，按 M 或 S 遮挡后再复制"; text=0xffffcf92; width=px(234); }
        else if(e.copyError) { size="成图检查或复制失败，请重试"; text=0xffffb5ae; width=px(198); }
        else if(e.brushing() && e.privacy.scope==Scope::Row){
            size+="    整行模式 · 按 P 调整范围";
            width=px(288);
        } else if(e.report.brushes){
            size+="    ✓  "+std::to_string(e.report.brushes)+" 笔涂抹 · 遮挡已校验";
            text=mint; width=px(295);
        } else if(e.report.tiles || e.report.solids){
            size+="    ✓  ";
            if(e.report.tiles) size+=std::to_string(e.report.tiles)+" 块 ≥ 24×24";
            if(e.report.tiles && e.report.solids) size+="  +  ";
            if(e.report.solids) size+="实色";
            size+=" 已校验"; text=mint;
            width=px(e.report.tiles?(e.report.solids?318:276):225);
        } else if(e.brushing() && e.privacy.scope!=Scope::Row){
            size+="    拖动涂抹 · 1 / 2 / 3 换粗细";
            width=px(285);
        } else if(e.tool==Mosaic || e.tool==Solid) {
            size+=e.privacy.scope==Scope::Row?"    整行遮挡":e.privacy.scope==Scope::Padded?"    扩边 12 px":"    原范围";
            size+=e.tool==Solid?" · 实色":small(r)?" · 小图改用实色":" · ≥ 24×24";
            width=px(285);
        } else if(e.tool==Text){ size+="    点击选区输入文字"; width=px(240);
        } else if(e.privacy.requireMask){ size+="    需打码后复制"; width=px(217);
        } else if(inside){ size+="    按住空格隐藏工具栏"; width=px(255); }
    }
    // Keep the verification message outside the export area whenever possible.
    int sy=r.y-px(38);
    auto brush=e.brushBar();
    if(e.ready() && bar.y<r.y) sy=(!brush.empty()?std::min(brush.y,bar.y):bar.y)-px(38);
    if(sy<px(5)){
        int below=(e.ready() && bar.y>=r.bottom()?std::max(bar.bottom(),brush.bottom()):r.bottom())+px(10);
        sy=below+px(35)<=s.h?below:r.y+px(10);
    }
    if(sy+px(29)>s.h) sy=std::max(px(5),bar.y-px(38));
    pill({std::clamp(r.x,px(7),s.w-width-px(7)),sy,width,px(28)},size,text);
    if(!e.ready()) return;
    for(int i=6;i>0;--i){
        int d=px(i);
        c.fill({bar.x-d,bar.y-d+px(3),bar.w+2*d,bar.h+2*d},px(18+i),0x08071938);
    }
    c.fill(bar,px(18),0xfffdfdff);
    for(int offset:{241,367}){
        c.fill({bar.x+px(offset),bar.y+px(15),std::max(1,px(1)),px(22)},0,0xffdce3ef);
    }
    Tool hover=e.hit(e.pointer);
    for(int i=0;i<None;++i){
        auto t=Tool(i);
        auto b=e.button(t);
        bool selected=e.tool==t || (t==Shield && e.settings), disabled=t==Move && !e.marks.empty();
        Color pen=disabled?0xffabb6c8:t==Copy?white:selected?blue:ink;
        if(t==Shield) pen=0xff087b67;
        if(t==Copy || selected || (hover==t && !disabled))
            c.fill(b,px(12),t==Copy?(hover==t?0xff4737d7:blue):selected?mist:0xffedf1f8);
        auto pt=[&](double x,double y){ return Point{b.x+b.w/2+px(x),b.y+b.h/2+px(y)}; };
        auto ln=[&](double x,double y,double u,double v,double weight=1.85){
            c.line(pt(x,y),pt(u,v),weight*e.scale,pen);
        };
        auto square=[&](double x,double y,int w,int radius,Color color){
            auto p=pt(x,y); c.fill({p.x,p.y,px(w),px(w)},px(radius),color);
        };
        if(c.symbol(t,b,e.scale,pen)) continue;
        switch(t){
            case Move:
                ln(0,-9,0,9); ln(-9,0,9,0);
                for(int j:{-1,1}){ ln(0,j*9,3,j*6);ln(0,j*9,-3,j*6);ln(j*9,0,j*6,3);ln(j*9,0,j*6,-3); }
                break;
            case Box: ln(-8,-7,8,-7);ln(-8,7,8,7);ln(-8,-7,-8,7);ln(8,-7,8,7);break;
            case Line: ln(-7,7,7,-7,2.3); square(-9,5,4,2,pen); square(5,-9,4,2,pen);break;
            case Arrow: ln(-8,8,7,-7,2.2);ln(-4,-7,7,-7,2.2);ln(7,-7,7,4,2.2);break;
            case Text: ln(-7,-7,7,-7);ln(0,-7,0,8);ln(-3,8,3,8);ln(-7,-7,-7,-4);ln(7,-7,7,-4);break;
            case Mosaic:
                for(int y=-1;y<=1;++y) for(int x=-1;x<=1;++x)
                    square(x*6-2.5,y*6-2.5,5,1,(x+y)%2?0xff98accb:pen);
                break;
            case Solid: square(-8,-8,16,4,pen);break;
            case Shield:
                ln(-8,-6,0,-9);ln(0,-9,8,-6);ln(-8,-6,-7,3);ln(8,-6,7,3);
                ln(-7,3,-4,7);ln(7,3,4,7);ln(-4,7,0,9);ln(4,7,0,9);
                ln(-3,0,-1,2);ln(-1,2,4,-3);break;
            case Palette: square(-10,-10,20,10,0xffc4cfe3);square(-9,-9,18,9,white);square(-7,-7,14,7,colors[e.color]);break;
            case Undo: ln(-8,-3,-3,-8);ln(-8,-3,-3,2);ln(-8,-3,4,-3);ln(4,-3,7,0);ln(7,0,7,4);ln(7,4,4,7);ln(4,7,-2,7);break;
            case Cancel: ln(-6,-6,6,6);ln(-6,6,6,-6);break;
            case Copy: ln(-8,0,-2,6,2.6);ln(-2,6,9,-6,2.6);break;
            default: break;
        }
    }
    if(e.settings){privacyPanel(c,e);return;}
    brushControls(c,e);
    if(hover!=None && !(hover==Mosaic && e.tool==Mosaic)){
        static const char *names[]={"移动选区  V","矩形  R","直线  L","箭头  W","文字  T","切换颜色","马赛克  M","实色遮挡  S","隐私设置  P","撤销  Z","取消  Esc","复制  Enter"};
        int w=px(112),y=bar.y-px(37);
        if(bar.bottom()+px(40)<s.h && bar.y>=r.bottom()) y=bar.bottom()+px(7);
        if(y<0) y=bar.bottom()+px(7);
        int x=std::clamp(e.button(hover).x+px(18)-w/2,px(5),s.w-w-px(5));
        if(std::abs(y-sy)<px(32)) y=bar.y<r.y?bar.bottom()+px(7):bar.y-px(37);
        if(!brush.empty() && y<brush.bottom() && y+px(29)>brush.y && x<brush.right() && x+w>brush.x)
            y=brush.y>bar.y?bar.y-px(37):bar.bottom()+px(7);
        pill({x,y,w,px(29)},hover==Move && !e.marks.empty()?"标注后已锁定":hover==Undo && e.marks.empty()?"重选区域  Z":names[hover]);
    }
}
} // namespace snap
