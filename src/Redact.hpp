#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <vector>

namespace snap {
using Color = uint32_t;  // Opaque sRGB, BGRA in little-endian memory
constexpr Color solidInk = 0xff1d2638;
constexpr int tile = 24;

struct Point { int x, y; };
struct Rect {
    int x=0, y=0, w=0, h=0;
    int right() const { return x+w; }
    int bottom() const { return y+h; }
    bool empty() const { return w<=0 || h<=0; }
    bool has(Point p) const { return p.x>=x && p.x<right() && p.y>=y && p.y<bottom(); }
    Point limit(Point p) const {
        return {std::clamp(p.x,x,right()),std::clamp(p.y,y,bottom())};
    }
    Rect local() const { return {0,0,w,h}; }
};
inline Rect between(Point a, Point b) {
    return {std::min(a.x,b.x),std::min(a.y,b.y),std::abs(a.x-b.x),std::abs(a.y-b.y)};
}

struct Image {
    int w=0,h=0;
    std::vector<Color> pixels;
    Image() = default;
    Image(int width,int height):w(width),h(height),pixels(size_t(w)*h) {}
    Color *row(int y) { return pixels.data()+size_t(y)*w; }
    const Color *row(int y) const { return pixels.data()+size_t(y)*w; }
    Rect bounds() const { return {0,0,w,h}; }
    void opaque() { for (auto &p:pixels) p |= 0xff000000; }
};

enum Tool { Move, Box, Line, Mosaic, Solid, Palette, Shield, Undo, Cancel, Copy, None };
struct Mark { Tool tool; Point a,b; Color color=0; };

// Every tile is independent of the source. Edge remainders enlarge the last tile.
inline int cell(int pos,int length) { return std::min(pos/tile,length/tile-1); }
inline Color pattern(int x,int y) {
    constexpr Color shades[]={0xff34445e,0xff687b97,0xff475b79,0xff91a1b7,0xff25344e};
    return shades[(x*3+y*2+(x*y)%7)%5];
}
inline bool small(Rect r) { return r.w<tile || r.h<tile; }
inline Rect coverage(const Mark &m,Rect bounds) {
    auto r=between(m.a,m.b);
    if (m.tool!=Mosaic || small(bounds) || r.empty()) return r;
    auto end=[](int pos,int size){
        int e=(cell(pos-1,size)+1)*tile;
        return size-e<tile ? size : e;
    };
    int x=cell(r.x,bounds.w)*tile, y=cell(r.y,bounds.h)*tile;
    return {x,y,end(r.right(),bounds.w)-x,end(r.bottom(),bounds.h)-y};
}

inline void stroke(Image &img,Point a,Point b,Color color,double radius) {
    // Rasterize only a thin strip along the major axis, including round caps.
    bool swap=std::abs(a.y-b.y)>std::abs(a.x-b.x);
    if(swap){ std::swap(a.x,a.y); std::swap(b.x,b.y); }
    if(a.x>b.x) std::swap(a,b);
    int width=swap?img.h:img.w, height=swap?img.w:img.h;
    double dx=b.x-a.x,dy=b.y-a.y,len2=dx*dx+dy*dy;
    int pad=int(std::ceil(2*radius+2));
    for(int x=std::max(0,a.x-pad);x<std::min(width,b.x+pad+1);++x){
        int mid=a.y+int(dx?dy*std::clamp((x-a.x)/dx,0.,1.):0.);
        for(int y=std::max(0,mid-pad);y<std::min(height,mid+pad+1);++y){
            double t=len2?std::clamp(((x-a.x)*dx+(y-a.y)*dy)/len2,0.,1.):0;
            double u=x-a.x-dx*t,v=y-a.y-dy*t;
            double alpha=std::min(1.,radius+0.5-std::sqrt(u*u+v*v));
            if(alpha<=0) continue;
            auto &pixel=swap?img.row(x)[y]:img.row(y)[x];
            Color out=0xff000000;
            for(int shift=0;shift<24;shift+=8)
                out|=Color(((color>>shift)&255)*alpha+((pixel>>shift)&255)*(1-alpha)+.5)<<shift;
            pixel=out;
        }
    }
}

inline void render(const Image &screen,Rect crop,const std::vector<Mark> &marks,double scale,Image &out) {
    if(out.w!=crop.w || out.h!=crop.h) out=Image(crop.w,crop.h);
    for(int y=0;y<out.h;++y)
        std::copy_n(screen.row(y+crop.y)+crop.x,out.w,out.row(y));
    for(auto m:marks){
        auto line=[&](Point a,Point b){ stroke(out,a,b,m.color,1.5*scale); };
        if(m.tool==Line) line(m.a,m.b);
        if(m.tool==Box){
            Point c{m.a.x,m.b.y},d{m.b.x,m.a.y};
            line(m.a,c); line(c,m.b); line(m.b,d); line(d,m.a);
        }
    }
    // Redactions always win over annotations. Mosaic wins over solid on overlap.
    for(Tool tool:{Solid,Mosaic}) for(auto m:marks) if(m.tool==tool){
        auto r=coverage(m,out.bounds());
        for(int y=r.y;y<r.bottom();++y){
            auto p=out.row(y);
            if(tool==Solid || small(out.bounds())) std::fill_n(p+r.x,r.w,solidInk);
            else for(int x=r.x;x<r.right();){
                int i=cell(x,out.w),end=std::min(r.right(),i*tile+tile);
                if(out.w-end<tile) end=out.w;
                std::fill(p+x,p+end,pattern(i,cell(y,out.h)));
                x=end;
            }
        }
    }
}

struct Report { bool valid=true; int tiles=0,solids=0; };
// Verify the flattened buffer by enumerating all grid cells touching the
// requested rectangles, independently of the renderer's edge expansion.
inline Report verify(const Image &out,const std::vector<Mark> &marks) {
    Report report;
    int nx=out.w/tile,ny=out.h/tile;
    std::vector<uint8_t> covered(size_t(nx)*ny);
    for(auto m:marks) if(m.tool==Mosaic || m.tool==Solid){
        auto r=between(m.a,m.b);
        if(r.empty() || r.x<0 || r.y<0 || r.right()>out.w || r.bottom()>out.h) return {false};
        if(m.tool==Solid || !nx || !ny){ ++report.solids; continue; }
        for(int j=0;j<ny;++j) for(int i=0;i<nx;++i){
            int x0=i*tile,y0=j*tile,x1=i+1==nx?out.w:x0+tile,y1=j+1==ny?out.h:y0+tile;
            if(x1<=r.x || x0>=r.right() || y1<=r.y || y0>=r.bottom()) continue;
            if(x1-x0<24 || y1-y0<24) return {false};
            if(covered[j*nx+i]) continue;
            covered[j*nx+i]=1;
            ++report.tiles;
            for(int y=y0;y<y1;++y) for(int x=x0;x<x1;++x)
                if(out.row(y)[x]!=pattern(i,j)) return {false};
        }
    }
    if(report.solids) for(auto m:marks) if(m.tool==Solid || (m.tool==Mosaic && (!nx||!ny))){
        auto r=between(m.a,m.b);
        for(int y=r.y;y<r.bottom();++y) for(int x=r.x;x<r.right();++x){
            if(nx && ny && covered[cell(y,out.h)*nx+cell(x,out.w)]) continue;
            if(out.row(y)[x]!=solidInk) return {false};
        }
    }
    return report;
}
} // namespace snap
