#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <vector>
#include <memory>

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

enum Tool { Move, Box, Line, Arrow, Text, Palette, Mosaic, Solid, Shield, Undo, Cancel, Copy, None };
struct Mark {
    Tool tool;
    Point a,b;
    Color color=0;
    // Native text shaping runs once. Privacy adjustments share the premultiplied glyph bitmap.
    std::shared_ptr<const Image> glyphs{};
    int radius=0;
    std::vector<Point> path{};
};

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

template<class Visit>
inline void sweep(int w,int h,Point a,Point b,double radius,Visit visit){
    // Slice the round brush sweep into horizontal spans. Each edge lies on
    // an end circle or the common tangent between the two circles.
    if(a.y>b.y) std::swap(a,b);
    double dx=b.x-a.x,dy=b.y-a.y,length=std::hypot(dx,dy);
    double shift=length?radius*dx/length:0;
    for(int y=std::max(0,a.y-int(std::ceil(radius)));y<std::min(h,b.y+int(std::ceil(radius))+1);++y){
        double left=w,right=-1;
        for(auto p:{a,b}){
            int v=y-p.y;
            if(std::abs(v)>radius) continue;
            double half=std::sqrt(radius*radius-v*v);
            left=std::min(left,p.x-half);
            right=std::max(right,p.x+half);
        }
        if(dy){
            if(y>=a.y+shift && y<=b.y+shift) left=a.x+((y-a.y)*dx-radius*length)/dy;
            if(y>=a.y-shift && y<=b.y-shift) right=a.x+((y-a.y)*dx+radius*length)/dy;
        }
        visit(y,std::max(0,int(std::ceil(left-1e-8))),std::min(w,int(std::floor(right+1e-8))+1));
    }
}

inline void stroke(Image &img,Point a,Point b,Color color,double radius) {
    double dx=b.x-a.x,dy=b.y-a.y,len2=dx*dx+dy*dy;
    sweep(img.w,img.h,a,b,radius+.5,[&](int y,int start,int end){
        for(int x=start;x<end;++x){
            double t=len2?std::clamp(((x-a.x)*dx+(y-a.y)*dy)/len2,0.,1.):0;
            double u=x-a.x-dx*t,v=y-a.y-dy*t;
            double alpha=std::clamp(radius+.5-std::sqrt(u*u+v*v),0.,1.);
            auto &pixel=img.row(y)[x];
            Color out=0xff000000;
            for(int shift=0;shift<24;shift+=8)
                out|=Color(((color>>shift)&255)*alpha+((pixel>>shift)&255)*(1-alpha)+.5)<<shift;
            pixel=out;
        }
    });
}

inline void drawArrow(Image &img,const Mark &m,double scale){
    double dx=m.b.x-m.a.x,dy=m.b.y-m.a.y,length=std::hypot(dx,dy);
    if(!length) return;
    double head=std::min(length*.65,16*scale);
    auto offset=[&](double back,double across){
        return Point{int(std::round(m.b.x+(-dx*back-dy*across)/length)),
                     int(std::round(m.b.y+(-dy*back+dx*across)/length))};
    };
    stroke(img,m.a,offset(head*.65,0),m.color,1.5*scale);
    // Taper the arrowhead toward the tip, with a small notch at the base.
    for(int side:{-1,1}){
        for(int i=0;i<=int(std::ceil(head));++i){
            double t=i/std::ceil(head);
            stroke(img,offset(head*(.72+.28*t),side*t*head*.4),m.b,m.color,.6*scale);
        }
    }
}

inline void drawText(Image &img,const Mark &m){
    if(!m.glyphs) return;
    const Image &g=*m.glyphs;
    for(int y=0;y<g.h && y+m.a.y<img.h;++y){
        auto dest=img.row(y+m.a.y)+m.a.x;
        for(int x=0;x<g.w && x+m.a.x<img.w;++x){
            Color source=g.row(y)[x];
            int alpha=source>>24;
            if(!alpha) continue;
            Color out=0xff000000;
            for(int shift=0;shift<24;shift+=8){
                int channel=((source>>shift)&255)+(((dest[x]>>shift)&255)*(255-alpha)+127)/255;
                out|=Color(std::min(255,channel))<<shift;
            }
            dest[x]=out;
        }
    }
}

// One word per row of each tile. The last tile can absorb 23 extra pixels.
static_assert(2*tile<=64);
struct BrushMask {
    int w=0,h=0,nx=0,ny=0;
    std::vector<uint64_t> rows;
    std::vector<int> counts;
    void reset(int width,int height){
        w=width; h=height;
        nx=std::max(1,w/tile); ny=std::max(1,h/tile);
        rows.assign(size_t(nx)*h,0);
        counts.assign(nx*ny,0);
    }
    Rect block(int i,int j) const {
        return {i*tile,j*tile,i+1==nx?w-i*tile:tile,j+1==ny?h-j*tile:tile};
    }
    void span(int y,int x,int end,Image *out){
        int j=std::min(y/tile,ny-1);
        while(x<end){
            int i=std::min(x/tile,nx-1);
            auto r=block(i,j);
            int start=x;
            x=std::min(end,r.right());
            auto &count=counts[j*nx+i];
            if(count<0 || count==r.w*r.h) continue;
            auto &row=rows[size_t(y)*nx+i];
            uint64_t bits=(1ULL<<(x-r.x))-(1ULL<<(start-r.x));
            if(!(bits & ~row)) continue;
            count+=__builtin_popcountll(bits & ~row);
            row|=bits;
            if(!out) continue;
            if(count==r.w*r.h && !small(out->bounds())){
                for(int k=r.y;k<r.bottom();++k) std::fill_n(out->row(k)+r.x,r.w,pattern(i,j));
            } else std::fill(out->row(y)+start,out->row(y)+x,solidInk);
        }
    }
    void segment(Point a,Point b,int radius,Image *out){
        sweep(w,h,a,b,radius,[&](int y,int x,int end){ span(y,x,end,out); });
    }
    void replay(const std::vector<Mark> &marks,Image *out){
        if(w>=tile && h>=tile) for(const auto &m:marks) if(m.tool==Mosaic && !m.radius){
            auto r=coverage(m,{0,0,w,h});
            for(int y=r.y;y<r.bottom();y+=tile) for(int x=r.x;x<r.right();x+=tile)
                counts[cell(y,h)*nx+cell(x,w)]=-1;
        }
        for(const auto &m:marks) if(m.radius){
            if(m.path.size()==1) segment(m.path.front(),m.path.front(),m.radius,out);
            for(size_t n=1;n<m.path.size();++n) segment(m.path[n-1],m.path[n],m.radius,out);
        }
    }
};

inline void render(const Image &screen,Rect crop,const std::vector<Mark> &marks,double scale,Image &out,BrushMask *live=nullptr) {
    out.w=crop.w; out.h=crop.h;
    if(crop.w==screen.w){
        auto first=screen.row(crop.y);
        out.pixels.assign(first,first+size_t(crop.w)*crop.h);
    } else {
        out.pixels.resize(size_t(crop.w)*crop.h);
        for(int y=0;y<out.h;++y) std::copy_n(screen.row(y+crop.y)+crop.x,out.w,out.row(y));
    }
    for(const auto &m:marks){
        auto line=[&](Point a,Point b){ stroke(out,a,b,m.color,1.5*scale); };
        if(m.tool==Line) line(m.a,m.b);
        if(m.tool==Arrow) drawArrow(out,m,scale);
        if(m.tool==Text) drawText(out,m);
        if(m.tool==Box){
            Point c{m.a.x,m.b.y},d{m.b.x,m.a.y};
            line(m.a,c); line(c,m.b); line(m.b,d); line(d,m.a);
        }
    }
    // Redactions always win over annotations. Mosaic wins over solid on overlap.
    for(Tool tool:{Solid,Mosaic}) for(const auto &m:marks) if(m.tool==tool && !m.radius){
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
    if(std::any_of(marks.begin(),marks.end(),[](const Mark &m){return m.radius>0;})){
        BrushMask temporary;
        auto &brush=live?*live:temporary;
        brush.reset(out.w,out.h);
        brush.replay(marks,&out);
    }
}

struct Report {
    bool valid=true;
    int tiles=0,solids=0,brushes=0;
    bool masked() const { return tiles || solids || brushes; }
};
// Verify the flattened buffer by enumerating all grid cells touching the
// requested rectangles, independently of the renderer's edge expansion.
inline Report verify(const Image &out,const std::vector<Mark> &marks) {
    Report report;
    int nx=out.w/tile,ny=out.h/tile;
    std::vector<uint8_t> covered(size_t(nx)*ny);
    for(const auto &m:marks) if(m.tool==Mosaic || m.tool==Solid){
        if(m.radius){
            if(m.tool!=Mosaic || m.radius<0 || m.path.empty()) return {false};
            for(auto p:m.path) if(!out.bounds().has(p)) return {false};
            ++report.brushes;
            continue;
        }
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
    if(report.brushes){
        // Rebuild coverage from the saved gestures, never from the live preview.
        BrushMask brush;
        brush.reset(out.w,out.h);
        brush.replay(marks,nullptr);
        for(int j=0;j<brush.ny;++j) for(int i=0;i<brush.nx;++i){
            int index=j*brush.nx+i;
            if(brush.counts[index]<=0) continue;
            auto r=brush.block(i,j);
            bool full=nx && ny && brush.counts[index]==r.w*r.h;
            if(full){ covered[index]=1; ++report.tiles; }
            Color expected=full?pattern(i,j):solidInk;
            for(int y=r.y;y<r.bottom();++y){
                auto p=out.row(y)+r.x;
                auto bits=brush.rows[size_t(y)*brush.nx+i];
                while(bits){
                    int start=__builtin_ctzll(bits);
                    int end=start+__builtin_ctzll(~(bits>>start));
                    if(!std::all_of(p+start,p+end,[&](Color v){return v==expected;})) return {false};
                    bits &= ~((1ULL<<end)-1);
                }
            }
        }
    }
    if(report.solids) for(const auto &m:marks) if(m.tool==Solid || (m.tool==Mosaic && !m.radius && (!nx||!ny))){
        auto r=between(m.a,m.b);
        for(int y=r.y;y<r.bottom();++y) for(int x=r.x;x<r.right();++x){
            if(nx && ny && covered[cell(y,out.h)*nx+cell(x,out.w)]) continue;
            if(out.row(y)[x]!=solidInk) return {false};
        }
    }
    return report;
}
} // namespace snap
