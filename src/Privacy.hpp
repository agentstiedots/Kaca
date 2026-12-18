#pragma once
#include "Redact.hpp"
#include <cstring>

namespace snap {
inline bool matchesBottomUp(const uint8_t *data,size_t bytes,const Image &expected){
    size_t stride=size_t(expected.w)*sizeof(Color);
    if(bytes!=stride*expected.h) return false;
    for(int y=0;y<expected.h;++y){
        bytes-=stride;
        if(std::memcmp(data+bytes,expected.row(y),stride)!=0) return false;
    }
    return true;
}

enum class Scope { Original, Padded, Row };

struct Privacy {
    Scope scope=Scope::Padded;
    bool requireMask=false,review=false;

    int code() const { return int(scope) | (requireMask?4:0) | (review?8:0); }
    static Privacy decode(int n) {
        if(n<0 || n>15 || (n&3)==3) return {};
        return {Scope(n&3),bool(n&4),bool(n&8)};
    }

    // Expand once from the original gesture. Repeated mode changes never
    // accumulate padding. Mosaic grid alignment happens after this step.
    std::vector<Mark> adjusted(const std::vector<Mark> &marks,Rect bounds) const {
        auto result=marks;
        if(scope==Scope::Original) return result;
        for(auto &m:result){
            if(m.tool!=Solid && m.tool!=Mosaic) continue;
            if(m.radius){
                m.radius+=12;
                if(scope==Scope::Padded) continue;
                m.a={0,std::max(0,m.a.y-m.radius)};
                m.b={bounds.w,std::min(bounds.h,m.b.y+m.radius+1)};
                m.path.clear();
                m.radius=0;
                continue;
            }
            auto r=between(m.a,m.b);
            m.a=bounds.limit({scope==Scope::Row?0:r.x-12,r.y-12});
            m.b=bounds.limit({scope==Scope::Row?bounds.w:r.right()+12,r.bottom()+12});
        }
        return result;
    }
};
} // namespace snap
