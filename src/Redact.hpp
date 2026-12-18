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

// Visit the capsule between successive samples, including the round end caps.
// A strip along the major axis keeps diagonal sweeps proportional to their length.
template<class Visit>
inline void visitStroke(int w,int h,Point a,Point b,double radius,Visit visit){
    bool swap=std::abs(a.y-b.y)>std::abs(a.x-b.x);
    if(swap){ std::swap(a.x,a.y); std::swap(b.x,b.y); std::swap(w,h); }
    if(a.x>b.x) std::swap(a,b);
    double dx=b.x-a.x,dy=b.y-a.y,len2=dx*dx+dy*dy;
    int pad=int(std::ceil(radius)),strip=int(std::ceil(radius*std::sqrt(2.)))+1;
    for(int x=std::max(0,a.x-pad);x<std::min(w,b.x+pad+1);++x){
        int mid=a.y+int(dx?dy*std::clamp((x-a.x)/dx,0.,1.):0.);
        for(int y=std::max(0,mid-strip);y<std::min(h,mid+strip+1);++y){
            double t=len2?std::clamp(((x-a.x)*dx+(y-a.y)*dy)/len2,0.,1.):0;
            double u=x-a.x-dx*t,v=y-a.y-dy*t;
            double distance2=u*u+v*v;
            if(distance2<=radius*radius+1e-7) visit(swap?y:x,swap?x:y,distance2);
        }
    }
}

inline void stroke(Image &img,Point a,Point b,Color color,double radius) {
    visitStroke(img.w,img.h,a,b,radius+.5,[&](int x,int y,double d2){
        double alpha=std::clamp(radius+.5-std::sqrt(d2),0.,1.);
        auto &pixel=img.row(y)[x];
        Color out=0xff000000;
        for(int shift=0;shift<24;shift+=8)
            out|=Color(((color>>shift)&255)*alpha+((pixel>>shift)&255)*(1-alpha)+.5)<<shift;
        pixel=out;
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

// Paint the exact path with opaque ink. A tile adopts the mosaic pattern only
// once every pixel in it is covered, including when several strokes meet.
struct BrushMask {
    int w=0,h=0,nx=0,ny=0;
    std::vector<uint8_t> ink;
    std::vector<int> counts;

    void reset(int width,int height){
        w=width; h=height; nx=w/tile; ny=h/tile;
        ink.assign(size_t(w)*h,0);
        counts.assign(nx*ny,0);
    }
    Rect block(int i,int j) const {
        return {i*tile,j*tile,i+1==nx?w-i*tile:tile,j+1==ny?h-j*tile:tile};
    }
    void cover(int x,int y,Image *out){
        auto &hit=ink[size_t(y)*w+x];
        if(hit) return;
        hit=1;
        if(nx && ny){
            int i=cell(x,w),j=cell(y,h);
            auto &count=counts[j*nx+i];
            if(count<0) return; // Already protected by a rectangular mosaic.
            auto r=block(i,j);
            if(++count==r.w*r.h && out){
                for(int row=r.y;row<r.bottom();++row)
                    std::fill_n(out->row(row)+r.x,r.w,pattern(i,j));
                return;
            }
        }
        if(out) out->row(y)[x]=solidInk;
    }
    void segment(Point a,Point b,int radius,Image *out){
        visitStroke(w,h,a,b,radius,[&](int x,int y,double){ cover(x,y,out); });
    }
    void replay(const std::vector<Mark> &marks,Image *out){
        if(nx && ny) for(const auto &m:marks) if(m.tool==Mosaic && !m.radius){
            auto r=coverage(m,{0,0,w,h});
            for(int y=r.y;y<r.bottom();y+=tile) for(int x=r.x;x<r.right();x+=tile)
                counts[cell(y,h)*nx+cell(x,w)]=-1;
        }
        for(const auto &m:marks) if(m.radius){
            auto previous=m.path.front();
            for(auto point:m.path){
                segment(previous,point,m.radius,out);
                previous=point;
            }
        }
    }
};

inline void render(const Image &screen,Rect crop,const std::vector<Mark> &marks,double scale,Image &out,BrushMask *live=nullptr) {
    if(out.w!=crop.w || out.h!=crop.h) out=Image(crop.w,crop.h);
    for(int y=0;y<out.h;++y)
        std::copy_n(screen.row(y+crop.y)+crop.x,out.w,out.row(y));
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
        for(int j=0;j<ny;++j) for(int i=0;i<nx;++i){
            auto r=brush.block(i,j);
            if(brush.counts[j*nx+i]==r.w*r.h){ covered[j*nx+i]=1; ++report.tiles; }
        }
        for(int y=0;y<out.h;++y) for(int x=0;x<out.w;++x) if(brush.ink[size_t(y)*out.w+x]){
            Color expected=solidInk;
            if(nx && ny && covered[cell(y,out.h)*nx+cell(x,out.w)]) expected=pattern(cell(x,out.w),cell(y,out.h));
            if(out.row(y)[x]!=expected) return {false};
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
