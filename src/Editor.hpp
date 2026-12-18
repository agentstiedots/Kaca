#pragma once
#include "Privacy.hpp"
#include <string>

namespace snap {
constexpr Color colors[]={0xffff424e,0xff2475ff,0xff00ab76,0xffffb522,0xffffffff,0xff19233a};
struct Editor {
    Image screen,flat;
    double scale;
    Rect crop,previous;
    Point anchor{},pointer{};
    Tool tool=Move;
    enum Drag { Idle, Selecting, Moving, Resizing, Drawing } drag=Idle;
    int color=0;
    bool freehand=true,frosted=true;
    int brushSize=1,penSize=1;
    BrushMask liveBrush;
    std::vector<Mark> marks;
    Report report;
    bool hidden=false,copyError=false;
    Privacy privacy;
    bool settings=false,reviewing=false,missingMask=false,saveError=false;
    bool (*savePrivacy)(Privacy)=nullptr;
    explicit Editor(Image image,double dpi,Privacy prefs={}):screen(std::move(image)),
        scale(std::min({dpi,screen.w/581.,screen.h/330.})),privacy(prefs) {}
    int px(double value) const { return int(std::round(value*scale)); }
    bool ready() const {
        return drag==Idle && !crop.empty() && crop.x>=0 && crop.y>=0 &&
               crop.x<=screen.w-crop.w && crop.y<=screen.h-crop.h;
    }
    Rect toolbar() const {
        int w=px(557),h=px(48),gap=px(10);
        int x=std::clamp(crop.x+(crop.w-w)/2,gap,screen.w-w-gap);
        int y=crop.bottom()+gap;
        if(y+h+gap>screen.h) y=crop.y-h-gap;
        if(y<gap) y=screen.h-h-gap;
        return {x,y,w,h};
    }
    static constexpr int positions[]={7,44,81,118,155,192,229,276,313,350,397,434,475};
    Rect button(Tool t) const {
        auto b=toolbar();
        return {b.x+px(positions[t]),b.y+px(7),px(t==Copy?75:34),px(34)};
    }
    Tool hit(Point p) const {
        if(!ready() || hidden || reviewing || !toolbar().has(p)) return None;
        for(int i=0;i<None;++i) if(button(Tool(i)).has(p)) return Tool(i);
        return None;
    }
    bool brushing() const { return tool==Mosaic && freehand; }
    int baseRadius() const {
        constexpr int radii[]={13,23,38};
        return std::max(1,px(radii[brushSize]));
    }
    int brushRadius() const { return baseRadius()+(privacy.scope==Scope::Original?0:12); }
    Rect brushBar() const {
        if((tool!=Mosaic && tool!=Pen) || !ready() || hidden || settings || reviewing) return {};
        auto b=toolbar();
        int w=px(tool==Pen?118:372),h=px(44),gap=px(6);
        int x=tool==Pen?button(Pen).x+px(17)-w/2:b.x+(b.w-w)/2;
        if(b.y>=crop.bottom() && b.bottom()+h+gap*2<=screen.h) return {x,b.bottom()+gap,w,h};
        if(b.bottom()<=crop.y && b.y>=h+2*gap) return {x,b.y-h-gap,w,h};
        if(b.x>=w+2*gap) return {b.x-w-gap,b.y+px(2),w,h};
        if(b.right()+w+2*gap<=screen.w) return {b.right()+gap,b.y+px(2),w,h};
        return {x,b.y>=h+2*gap?b.y-h-gap:b.bottom()+gap,w,h};
    }
    Rect brushOption(int i) const {
        auto b=brushBar();
        int x=i<2?6+58*i:i<5?(tool==Pen?6:260)+36*(i-2):134+58*(i-5);
        return {b.x+px(x),b.y+px(5),px(i>=2 && i<5?34:56),px(34)};
    }
    bool brushCursor() const {
        return brushing() && privacy.scope!=Scope::Row && !settings && !reviewing &&
            !hidden && crop.has(pointer) && (drag==Drawing || (ready() && !clickable(pointer)));
    }
    Rect panel() const {
        auto b=toolbar();
        int w=px(308),h=px(246),gap=px(10);
        int y=b.bottom()+gap;
        if(y+h+gap>screen.h) y=b.y-h-gap;
        if(y<gap) y=gap;
        int x=b.right()-w;
        if(crop.right()+w+gap*2<=screen.w) x=crop.right()+gap;
        else if(crop.x>=w+gap*2) x=crop.x-w-gap;
        return {x,y,w,h};
    }
    Rect option(int i) const {
        auto b=panel();
        if(i<3) return {b.x+px(16+92*i),b.y+px(51),px(92),px(36)};
        return {b.x+px(12),b.y+px(i==3?122:162),px(284),px(40)};
    }
    Rect confirmButton() const {
        auto b=toolbar();
        return {b.right()-px(109),b.y+px(6),px(103),px(36)};
    }
    bool clickable(Point p) const {
        if(!ready() || hidden) return false;
        if(settings) return panel().has(p);
        return toolbar().has(p) || brushBar().has(p);
    }
    void configure(int index){
        if(index<3) privacy.scope=Scope(index);
        if(index==3) privacy.requireMask=!privacy.requireMask;
        if(index==4) privacy.review=!privacy.review;
        saveError=savePrivacy && !savePrivacy(privacy);
        refresh();
    }
    int corner(Point p) const {
        if(!ready() || !marks.empty() || tool!=Move) return -1;
        for(int i=0;i<4;++i)
            if(std::abs(p.x-(i&1?crop.right():crop.x))<=px(7) &&
               std::abs(p.y-(i&2?crop.bottom():crop.y))<=px(7)) return i;
        return -1;
    }
    void refresh() {
        copyError=missingMask=reviewing=false;
        if(marks.empty()){ flat={}; report={}; return; }
        auto adjusted=privacy.adjusted(marks,crop.local());
        render(screen,crop,adjusted,scale,flat,drag==Drawing && brushing()?&liveBrush:nullptr,frosted);
        if(drag==Idle) report=verify(flat,adjusted,frosted);
    }
    bool prepareCopy() {
        if(!ready() || settings) return false;
        if(marks.empty() && !reviewing) render(screen,crop,marks,scale,flat);
        report=verify(flat,privacy.adjusted(marks,crop.local()),frosted);
        missingMask=privacy.requireMask && !report.masked();
        if(!report.valid || missingMask){ reviewing=false; hidden=false; return false; }
        if(privacy.review && !reviewing){ reviewing=true; hidden=false; return false; }
        reviewing=false;
        return true;
    }
    Tool action(Tool t) {
        if(t==Cancel) return Cancel;
        if(!ready()) return None;
        switch(t){
            case Shield: settings=!settings; hidden=false; break;
            case Palette: color=(color+1)%6; if(tool!=Line && tool!=Box && tool!=Arrow && tool!=Pen && tool!=Text) tool=Box; break;
            case Undo:
                if(!marks.empty()){ marks.pop_back(); refresh(); }
                else { crop={}; tool=Move; refresh(); }
                break;
            case Copy: return Copy;
            case None: break;
            default: if(t!=Move || marks.empty()) tool=t; break;
        }
        return None;
    }
    Tool key(int c,bool copyModifier=false) {
        if(c=='c' && !copyModifier) return None;
        if(settings){
            if(c==27 || c=='p' || c==13) settings=false;
            else if(c>='1' && c<='5') configure(c-'1');
            return None;
        }
        if(reviewing){
            if(c==27) reviewing=false;
            else if(c==13 || c=='c') return Copy;
            return None;
        }
        switch(c){
            case 'p':return action(Shield);
            case 27:return Cancel;
            case 13:case 'c':return action(Copy);
            case 'z':case 8:return action(Undo);
            case 'v':return action(Move);
            case 'r':return action(Box);
            case 'l':return action(Line);
            case 'w':return action(Arrow);
            case 'b':return action(Pen);
            case 't':return action(Text);
            case 'g':
                if(ready()){ tool=Mosaic; frosted=!frosted; refresh(); }
                return None;
            case 'm':case 'f':
                if(ready()){ freehand=c=='m'; tool=Mosaic; }
                return None;
            case '1':case '2':case '3':
                if(ready() && tool==Pen) penSize=c-'1';
                if(ready() && tool==Mosaic){ brushSize=c-'1'; freehand=true; }
                return None;
            case 's':return action(Solid);
            case 'a':
                if(drag==Idle && marks.empty()){crop=screen.bounds();flat={};}
                break;
        }
        return None;
    }
    Point local(Point p) const {
        return crop.local().limit({p.x-crop.x,p.y-crop.y});
    }
    Point textOrigin(int width,int height) const {
        Point p=local(anchor);
        return {std::min(p.x,std::max(0,crop.w-width)),std::min(p.y,std::max(0,crop.h-height))};
    }
    void addText(Image glyphs){
        if(!ready() || glyphs.bounds().empty()) return;
        Point p=textOrigin(glyphs.w,glyphs.h);
        marks.push_back({Text,p,{p.x+glyphs.w,p.y+glyphs.h},colors[color],std::make_shared<Image>(std::move(glyphs))});
        refresh();
    }
    void penSegment(const Mark &m,Point a,Point b){
        stroke(flat,a,b,m.color,m.penRadius,[&](int x,int y){return liveBrush.contains(x,y);});
    }
    Tool down(Point p,bool twice=false){
        if(drag!=Idle) return None;
        p=screen.bounds().limit(p);
        pointer=anchor=p;
        previous=crop;
        if(settings){
            if(hidden || !panel().has(p) || p.y<panel().y+px(42)) settings=false;
            else for(int i=0;i<5;++i) if(option(i).has(p)){ configure(i); break; }
            return None;
        }
        if(reviewing){
            if(!hidden && confirmButton().has(p) && !twice) return Copy;
            reviewing=false;
            return None;
        }
        if(brushBar().has(p)){
            if(tool==Pen){
                for(int i=0;i<3;++i) if(brushOption(i+2).has(p)) penSize=i;
                return None;
            }
            for(int i=0;i<7;++i) if(brushOption(i).has(p)){
                if(i>=5){ frosted=i==5; refresh(); break; }
                freehand=i!=1;
                if(i>=2) brushSize=i-2;
                break;
            }
            return None;
        }
        if(ready() && !hidden && toolbar().has(p)) return action(hit(p));
        if(twice && tool==Move && crop.has(p)) return Copy;
        int i=corner(p);
        if(i>=0){
            anchor={i&1?crop.x:crop.right(),i&2?crop.y:crop.bottom()};
            drag=Resizing;
        } else if(crop.has(p) && tool!=Move){
            if(tool==Text) return Text;
            marks.push_back({tool,local(p),local(p),colors[color]});
            drag=Drawing;
            auto &m=marks.back();
            if(tool==Pen){
                constexpr double radii[]={.8,1.5,3};
                m.penRadius=std::max(.5,radii[penSize]*scale);
                m.path.push_back(m.a);
                if(marks.size()==1) refresh();
                else {
                    copyError=missingMask=false;
                    if(report.masked()) liveBrush.clipPen(crop.local(),privacy.adjusted(marks,crop.local()));
                    penSegment(m,m.a,m.a);
                }
                return None;
            }
            if(brushing()){
                m.radius=baseRadius();
                m.path.push_back(m.a);
                refresh();
                return None;
            }
            motion(p); // A repaint can arrive before the first drag event.
        } else if(marks.empty()){
            if(crop.has(p)) drag=Moving;
            else { drag=Selecting; crop={}; tool=Move; }
        }
        return None;
    }
    // Only repaint the trail between cursor positions. Completing a mosaic tile
    // can recolor its entire area, including up to 23 extra edge pixels.
    Rect track(Point p){
        bool brush=brushCursor();
        Tool hover=hit(pointer);
        Point last=crop.limit(pointer);
        motion(p);
        if(hover!=hit(pointer)) return screen.bounds();
        bool drawingPen=drag==Drawing && tool==Pen;
        if(drawingPen || (drag==Drawing && brushing() && privacy.scope!=Scope::Row) ||
           (drag==Idle && (brush || brushCursor()))){
            auto r=between(last,crop.limit(pointer));
            int pad=drawingPen?int(std::ceil(marks.back().penRadius))+2:brushRadius()+(drag==Drawing?tile*2:px(3)+1);
            return between(screen.bounds().limit({r.x-pad,r.y-pad}),
                           screen.bounds().limit({r.right()+pad+1,r.bottom()+pad+1}));
        }
        return drag==Idle?Rect{}:screen.bounds();
    }
    void motion(Point p) {
        pointer=screen.bounds().limit(p);
        switch(drag){
            case Idle: break;
            case Moving:
                crop.x=std::clamp(previous.x+pointer.x-anchor.x,0,screen.w-crop.w);
                crop.y=std::clamp(previous.y+pointer.y-anchor.y,0,screen.h-crop.h);
                break;
            case Selecting: case Resizing: crop=between(anchor,pointer); break;
            case Drawing:{
                auto &m=marks.back();
                if(m.tool==Pen || m.radius){
                    auto next=local(pointer);
                    next.x=std::min(next.x,crop.w-1);
                    next.y=std::min(next.y,crop.h-1);
                    auto prev=m.path.back();
                    if(next.x==prev.x && next.y==prev.y) break;
                    m.path.push_back(next);
                    m.a={std::min(m.a.x,next.x),std::min(m.a.y,next.y)};
                    m.b={std::max(m.b.x,next.x),std::max(m.b.y,next.y)};
                    if(m.tool==Pen) penSegment(m,prev,next);
                    else if(privacy.scope==Scope::Row) refresh();
                    else liveBrush.segment(prev,next,brushRadius(),&flat);
                    break;
                }
                m.b=local(pointer);
                if(m.tool==Solid || m.tool==Mosaic){
                    // Include both endpoint pixels, even for reverse drags and clicks.
                    auto a=local(anchor);
                    m.a={std::min(a.x,m.b.x),std::min(a.y,m.b.y)};
                    m.b={std::min(crop.w,std::max(a.x,m.b.x)+1),
                         std::min(crop.h,std::max(a.y,m.b.y)+1)};
                }
                refresh();
                break;
            }
        }
    }
    void up(Point p) {
        if(drag==Idle) return;
        motion(p);
        if(crop.empty()) crop=previous;
        bool discard=false;
        if(drag==Drawing){
            auto &m=marks.back();
            auto bounds=between(m.a,m.b);
            discard=(m.tool==Box && bounds.empty()) || (m.tool==Arrow && !bounds.w && !bounds.h);
        }
        drag=Idle;
        // A later point can cover the background that selected the live tint.
        // Re-evaluate against the final union before allowing a copy.
        if(discard) marks.pop_back();
        bool redraw=!liveBrush.rows.empty() || discard || marks.empty();
        liveBrush={};
        if(redraw) refresh();
        else report=verify(flat,privacy.adjusted(marks,crop.local()),frosted);
    }
};
} // namespace snap
