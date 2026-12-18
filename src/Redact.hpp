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

enum Tool { Move, Box, Line, Arrow, Pen, Text, Palette, Mosaic, Solid, Shield, Undo, Cancel, Copy, None };
struct Mark {
    Tool tool;
    Point a,b;
    Color color=0;
    // Native text shaping runs once. Privacy adjustments share the premultiplied glyph bitmap.
    std::shared_ptr<const Image> glyphs{};
    int radius=0; // Privacy brush only.
    std::vector<Point> path{};
    double penRadius=0;
};

// Edge remainders enlarge the last tile.
inline int cell(int pos,int length) { return std::min(pos/tile,length/tile-1); }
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

// A conservative exclusion box for each mark. It also contains the tangents
// between brush caps. Never use the image under a redaction as a texture.
inline Rect protectedBox(const Mark &m,Rect bounds){
    if(!m.radius || m.path.empty()) return coverage(m,bounds);
    int x=bounds.w,y=bounds.h,u=0,v=0;
    for(auto p:m.path){
        x=std::min(x,p.x); y=std::min(y,p.y);
        u=std::max(u,p.x); v=std::max(v,p.y);
    }
    return {x-m.radius,y-m.radius,u-x+2*m.radius+1,v-y+2*m.radius+1};
}

// Inpaint a coarse field from visible surroundings. Shade this synthetic
// surface only. No edge alpha, no blurred text and no sampling outside the crop.
struct Frost {
    int w=0,h=0;
    std::vector<Color> field;
    std::vector<Color> mist;
    bool uniform=false;

    // The ramp modulates contrast, never opacity. It has no role in
    // determining which pixels are erased or may supply background color.
    int stride=0;
    std::vector<uint8_t> depth;
    void buildEdge(Rect bounds,const std::vector<Mark> &marks){
        for(const auto &m:marks) if(m.tool==Mosaic && !m.radius){
            auto r=coverage(m,bounds);
            if(r.w==bounds.w && r.h==bounds.h) return;
        }
        // Sample the union every four pixels. One extra row/column makes
        // interpolation at the right and bottom edges safe.
        stride=(bounds.w+3)/4+1;
        int rows=(bounds.h+3)/4+1;
        depth.assign(stride*rows,0);
        auto span=[&](int y,int first,int end){
            if(y%4 || first>=end) return;
            auto p=depth.data()+(y/4)*stride;
            std::fill(p+(first+3)/4,p+(end+3)/4,10);
        };
        for(const auto &m:marks) if(m.tool==Mosaic){
            if(m.radius){
                for(size_t i=0;i<m.path.size();++i)
                    sweep(bounds.w,bounds.h,m.path[i?i-1:0],m.path[i],m.radius,span);
            } else {
                auto r=coverage(m,bounds);
                if(r.x<0 || r.y<0 || r.right()>bounds.w || r.bottom()>bounds.h) continue;
                for(int y=r.y;y<r.bottom();++y) span(y,r.x,r.right());
            }
        }
        // Two passes measure distance to visible background. Crop boundaries
        // are not seams, and overlapping strokes have no internal border.
        for(int j=0;j<rows-1;++j) for(int i=0;i<stride-1;++i){
            auto p=&depth[j*stride+i];
            if(*p) *p=std::min({10,i?p[-1]+1:10,j?p[-stride]+1:10});
        }
        for(int j=rows-2;j>=0;--j){
            auto row=depth.data()+j*stride;
            for(int i=stride-2;i>=0;--i){
                auto p=row+i;
                if(*p) *p=std::min({int(*p),i<stride-2?p[1]+1:10,j<rows-2?p[stride]+1:10});
            }
            row[stride-1]=row[stride-2];
        }
        std::copy_n(depth.data()+(rows-2)*stride,stride,depth.data()+(rows-1)*stride);
    }
    int strength(int x,int y) const {
        if(depth.empty()) return 256;
        auto p=depth.data()+(y/4)*stride+x/4;
        int dx=x%4,dy=y%4;
        int d=(p[0]*(4-dx)+p[1]*dx)*(4-dy)+(p[stride]*(4-dx)+p[stride+1]*dx)*dy;
        // Smoothstep between 4 and 36 px inside the union.
        int t=std::clamp((d-16)*2,0,256);
        return t*t*(768-2*t)/65536;
    }

    // Interpolate opaque RGB with an 8-bit fixed-point weight.
    static Color mix(Color a,Color b,int t){
        constexpr Color rb=0xff00ff,g=0xff00;
        return 0xff000000 | ((((a&rb)*(256-t)+(b&rb)*t)>>8)&rb)
                          | ((((a&g)*(256-t)+(b&g)*t)>>8)&g);
    }
    void build(const Image &src,const std::vector<Mark> &marks,bool drawing=false){
        if(std::none_of(marks.begin(),marks.end(),[](const Mark &m){return m.tool==Mosaic;})) return;
        depth.clear();
        if(!drawing) buildEdge(src.bounds(),marks);
        w=(src.w+tile-1)/tile; h=(src.h+tile-1)/tile;
        field.assign(w*h,0);
        for(const auto &m:marks) if(m.tool==Mosaic || m.tool==Solid){
            auto r=protectedBox(m,src.bounds());
            for(int j=std::max(0,r.y/tile);j<h && j*tile<r.bottom();++j)
                for(int i=std::max(0,r.x/tile);i<w && i*tile<r.right();++i)
                    field[j*w+i]=1; // exclude the whole cell, including partial coverage
        }
        // Median taps suppress isolated strokes of nearby unmasked text.
        for(int j=0;j<h;++j) for(int i=0;i<w;++i){
            auto &p=field[j*w+i];
            if(p){ p=0; continue; }
            Color taps[9];
            int n=0;
            for(int y:{4,12,20}) for(int x:{4,12,20})
                taps[n++]=src.row(std::min(j*tile+y,src.h-1))[std::min(i*tile+x,src.w-1)];
            std::nth_element(taps,taps+4,taps+9);
            p=taps[4]|0xff000000;
        }
        auto original=field;
        // Suppress single-cell outliers before extending color into the mask.
        for(int j=0;j<h;++j) for(int i=0;i<w;++i){
            int pos=j*w+i;
            if(!field[pos]) continue;
            Color taps[9]; int n=0;
            for(int y=std::max(0,j-1);y<=std::min(h-1,j+1);++y)
                for(int x=std::max(0,i-1);x<=std::min(w-1,i+1);++x)
                    if(auto c=field[y*w+x]) taps[n++]=c;
            std::nth_element(taps,taps+n/2,taps+n);
            original[pos]=taps[n/2];
        }
        field=original;
        // Fill missing runs from opposing edges, favoring the shorter span.
        std::vector<int> distance(w*h);
        auto extend=[&](int base,int step,int count,bool vertical){
            for(int a=0;a<count;){
                if(original[base+a*step]){ ++a; continue; }
                int b=a+1;
                while(b<count && !original[base+b*step]) ++b;
                Color left=a?original[base+(a-1)*step]:0;
                Color right=b<count?original[base+b*step]:0;
                if(left || right) for(int k=a;k<b;++k){
                    int pos=base+k*step;
                    Color c=left && right?mix(left,right,256*(k-a+1)/(b-a+1)):left|right;
                    int nearest=std::min(left?k-a+1:count,right?b-k:count);
                    if(vertical && field[pos]){
                        int other=distance[pos];
                        c=mix(field[pos],c,int(256LL*other*other/(other*other+nearest*nearest)));
                    }
                    field[pos]=c;
                    distance[pos]=nearest;
                }
                a=b;
            }
        };
        for(int j=0;j<h;++j) extend(j*w,1,w,false);
        for(int i=0;i<w;++i) extend(i,w,h,true);
        for(auto &p:field) if(!p) p=0xffcdd7e4;
        // Generate a soft, low-contrast layer on the safe field. Varying the
        // tint by position gives depth without silhouettes of the original.
        uniform=std::all_of(field.begin(),field.end(),[&](Color p){return p==field.front();});
        mist.resize(field.size());
        for(int j=0;j<h;++j) for(int i=0;i<w;++i){
            Color bg=field[j*w+i];
            int light=((bg>>16&255)+2*(bg>>8&255)+(bg&255))/4;
            Color tint=mix(0xffe6edf9,0xff233045,std::clamp((light-92)*3,0,256));
            mist[j*w+i]=mix(bg,tint,12+int(grain(i,j)>>27));
        }
    }

    static uint32_t grain(uint32_t x,uint32_t y){
        uint32_t v=x*0x9e3779b9u+y*0x85ebca6bu+0x621b31adu;
        v=(v^(v>>16))*0x7feb352du;
        return v^(v>>13);
    }

    Color pixel(int x,int y) const {
        int u=std::clamp(x-tile/2,0,(w-1)*tile),v=std::clamp(y-tile/2,0,(h-1)*tile);
        int i=u/tile,j=v/tile,dx=256*(u%tile)/tile,dy=256*(v%tile)/tile;
        auto smooth=[](int p){return p*p*(768-2*p)>>16;};
        dx=smooth(dx); dy=smooth(dy);
        int next=std::min(i+1,w-1);
        auto sample=[&](const std::vector<Color> &layer){
            auto row=[&](int k){return mix(layer[k*w+i],layer[k*w+next],dx);};
            return mix(row(j),row(std::min(j+1,h-1)),dy);
        };
        int t=strength(x,y);
        Color soft=sample(mist);
        // Fine matte grain. The fade interpolates two opaque generated colors.
        soft=mix(soft,(grain(x,y)&1)?0xffffffff:0xff000000,2);
        if(t==256) return soft;
        return mix(uniform?field.front():sample(field),soft,t);
    }
};

// Pick one opaque palette. Neither the covered pixels nor their averages
// are inputs. Partial brush tiles use one flat tone, never a tiny mosaic.
struct MosaicInk {
    Color edge, shades[5];
    Color pattern(int x,int y) const { return shades[(x*3+y*2+(x*y)%7)%5]; }
};
inline const MosaicInk &visibleInk(const Image &image,const std::vector<Mark> &marks){
    static constexpr MosaicInk inks[]={
        {0xffccd4de,{0xffbec9d6,0xffdbe2eb,0xffc5cfdb,0xffe1e7ee,0xffb4c1cf}}, // pearl
        {0xff404751,{0xff353c46,0xff4d5561,0xff39424d,0xff545d68,0xff303743}}, // graphite
        {0xffa8d6bb,{0xff98cdaa,0xffb8e3c8,0xffa1d1b4,0xffc3e8d0,0xff90c5a4}}, // mint
        {0xffdacbb9,{0xffcebea9,0xffe7d9c8,0xffd4c5b1,0xffede1d1,0xffc9b9a4}}, // sand
        {0xff939da7,{0xff818c97,0xffa5aeb8,0xff8a949e,0xffb0b8c1,0xff798591}}  // neutral
    };
    // Enclose ALL requested masks (including padding, grid expansion and
    // round caps). Only the strip outside this box can vote on the palette.
    int left=image.w,top=image.h,right=0,bottom=0;
    bool mosaic=false;
    for(const auto &m:marks){
        if(m.tool!=Mosaic && m.tool!=Solid) continue;
        mosaic|=m.tool==Mosaic;
        auto r=protectedBox(m,image.bounds());
        left=std::min(left,r.x); top=std::min(top,r.y);
        right=std::max(right,r.right()); bottom=std::max(bottom,r.bottom());
    }
    if(!mosaic) return inks[0];
    int votes[5]={};
    auto vote=[&](int x,int y){
        if(!image.bounds().has({x,y})) return;
        Color c=image.row(y)[x];
        int r=c>>16&255,g=c>>8&255,b=c&255,light=(r+2*g+b)/4;
        int tone=light<95?1:g>r+16 && g>b+6?2:r>b+18 && r>=g?3:light>174?0:4;
        ++votes[tone];
    };
    for(int x=std::max(0,left);x<std::min(image.w,right);x+=8){
        vote(x,top-3); vote(x,bottom+2);
    }
    for(int y=std::max(0,top);y<std::min(image.h,bottom);y+=8){
        vote(left-3,y); vote(right+2,y);
    }
    return inks[std::max_element(votes,votes+5)-votes];
}

template<class Skip>
inline void stroke(Image &img,Point a,Point b,Color color,double radius,Skip skip) {
    double dx=b.x-a.x,dy=b.y-a.y,len2=dx*dx+dy*dy;
    sweep(img.w,img.h,a,b,radius+.5,[&](int y,int start,int end){
        for(int x=start;x<end;++x){
            if(skip(x,y)) continue;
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

inline void stroke(Image &img,Point a,Point b,Color color,double radius) {
    stroke(img,a,b,color,radius,[](int,int){return false;});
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
    const MosaicInk *ink=nullptr;
    Frost frost;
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
            bits &= ~row;
            if(!bits) continue;
            count+=__builtin_popcountll(bits);
            row|=bits;
            if(!out) continue;
            if(frost.w){
                while(bits){
                    int k=r.x+__builtin_ctzll(bits);
                    out->row(y)[k]=frost.pixel(k,y);
                    bits&=bits-1;
                }
            } else if(count==r.w*r.h && !small(out->bounds())){
                for(int k=r.y;k<r.bottom();++k) std::fill_n(out->row(k)+r.x,r.w,ink->pattern(i,j));
            } else std::fill(out->row(y)+start,out->row(y)+x,ink->edge);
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
    // Reuse the coverage bits to clip live pen strokes without re-rendering
    // the screenshot and frost on every mouse event.
    void clipPen(Rect bounds,const std::vector<Mark> &marks){
        reset(bounds.w,bounds.h);
        replay(marks,nullptr);
        for(const auto &m:marks) if(m.tool==Solid || (m.tool==Mosaic && !m.radius && small(bounds))){
            auto r=coverage(m,bounds);
            for(int y=r.y;y<r.bottom();++y) span(y,r.x,r.right(),nullptr);
        }
    }
    bool contains(int x,int y) const {
        if(rows.empty()) return false;
        int i=std::min(x/tile,nx-1),j=std::min(y/tile,ny-1);
        return counts[j*nx+i]<0 || (rows[size_t(y)*nx+i] & (1ULL<<(x-i*tile)));
    }
};

inline void render(const Image &screen,Rect crop,const std::vector<Mark> &marks,double scale,Image &out,BrushMask *live=nullptr,bool frosted=false) {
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
        if(m.tool==Pen) for(size_t i=0;i<m.path.size();++i)
            stroke(out,m.path[i?i-1:0],m.path[i],m.color,m.penRadius);
        if(m.tool==Text) drawText(out,m);
        if(m.tool==Box){
            Point c{m.a.x,m.b.y},d{m.b.x,m.a.y};
            line(m.a,c); line(c,m.b); line(m.b,d); line(d,m.a);
        }
    }
    const auto &ink=visibleInk(out,marks);
    BrushMask temporary;
    auto &brush=live?*live:temporary;
    if(frosted) brush.frost.build(out,marks,live!=nullptr);
    else brush.frost={};
    // Redactions always win over annotations. Mosaic wins over solid on overlap.
    for(Tool tool:{Solid,Mosaic}) for(const auto &m:marks) if(m.tool==tool && !m.radius){
        auto r=coverage(m,out.bounds());
        for(int y=r.y;y<r.bottom();++y){
            auto p=out.row(y);
            if(tool==Solid || small(out.bounds())) std::fill_n(p+r.x,r.w,solidInk);
            else if(frosted){
                for(int x=r.x;x<r.right();++x) p[x]=brush.frost.pixel(x,y);
            } else for(int x=r.x;x<r.right();){
                int i=cell(x,out.w),end=std::min(r.right(),i*tile+tile);
                if(out.w-end<tile) end=out.w;
                std::fill(p+x,p+end,ink.pattern(i,cell(y,out.h)));
                x=end;
            }
        }
    }
    if(std::any_of(marks.begin(),marks.end(),[](const Mark &m){return m.radius>0;})){
        brush.ink=&ink;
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
inline Report verify(const Image &out,const std::vector<Mark> &marks,bool frosted=false) {
    Report report;
    const auto &ink=visibleInk(out,marks);
    Frost frost;
    if(frosted) frost.build(out,marks);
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
                if(out.row(y)[x]!=(frosted?frost.pixel(x,y):ink.pattern(i,j))) return {false};
        }
    }
    BrushMask brush;
    if(report.brushes){
        // Rebuild coverage from the saved gestures, never from the live preview.
        brush.reset(out.w,out.h);
        brush.replay(marks,nullptr);
        for(int j=0;j<brush.ny;++j) for(int i=0;i<brush.nx;++i){
            int index=j*brush.nx+i;
            if(brush.counts[index]<=0) continue;
            auto r=brush.block(i,j);
            bool full=nx && ny && brush.counts[index]==r.w*r.h;
            if(full){ covered[index]=1; ++report.tiles; }
            Color expected=full?ink.pattern(i,j):ink.edge;
            for(int y=r.y;y<r.bottom();++y){
                auto p=out.row(y)+r.x;
                auto bits=brush.rows[size_t(y)*brush.nx+i];
                while(bits){
                    int start=__builtin_ctzll(bits);
                    int end=start+__builtin_ctzll(~(bits>>start));
                    if(frosted){
                        for(int x=start;x<end;++x) if(p[x]!=frost.pixel(r.x+x,y)) return {false};
                    } else if(!std::all_of(p+start,p+end,[&](Color v){return v==expected;})) return {false};
                    bits &= ~((1ULL<<end)-1);
                }
            }
        }
    }
    if(report.solids) for(const auto &m:marks) if(m.tool==Solid || (m.tool==Mosaic && !m.radius && (!nx||!ny))){
        auto r=between(m.a,m.b);
        for(int y=r.y;y<r.bottom();++y) for(int x=r.x;x<r.right();++x){
            if(nx && ny && covered[cell(y,out.h)*nx+cell(x,out.w)]) continue;
            // Brush pixels on top of a solid were already checked above.
            if(report.brushes){
                int i=std::min(x/tile,brush.nx-1);
                if(brush.rows[size_t(y)*brush.nx+i] & (1ULL<<(x-i*tile))) continue;
            }
            if(out.row(y)[x]!=solidInk) return {false};
        }
    }
    return report;
}
} // namespace snap
