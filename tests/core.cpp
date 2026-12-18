#include "../src/Interface.hpp"
#include "../src/Shortcut.hpp"
#include <cassert>
#include <iostream>
#include <random>
#include <chrono>

using namespace snap;
static void testMask() {
    std::mt19937 rng(38);
    Image first(180,180),second(180,180),a,b;
    for(auto &p:first.pixels) p=rng()|0xff000000;
    for(int w=1;w<=120;w++) for(int h=1;h<=120;h++){
        Rect crop{9,6,w,h};
        int x=rng()%w,y=rng()%h;
        Mark m{Mosaic,{w,h},{x,y}};
        std::vector<Mark> marks{m};
        // Vary every pixel inside the expanded redaction, keeping the
        // visible background (the palette selector) identical.
        second=first;
        auto r=coverage(m,crop.local());
        for(int j=r.y;j<r.bottom();++j) for(int i=r.x;i<r.right();++i)
            second.row(crop.y+j)[crop.x+i]^=0x00ffffff;
        render(first,crop,marks,1,a);
        render(second,crop,marks,1,b);
        assert(a.pixels==b.pixels);
        auto result=verify(a,marks);
        assert(result.valid && verify(b,marks).valid);
        if(w<24 || h<24) assert(result.tiles==0 && result.solids==1);
        else assert(result.tiles>0 && !result.solids);
        for(int j=y;j<h;j++) for(int i=x;i<w;i++){
            assert(a.row(j)[i]==b.row(j)[i]);
            assert((a.row(j)[i]>>24)==255);
        }
        a.row(h-1)[w-1]^=1;
        assert(!verify(a,marks).valid);
        render(first,crop,marks,1,a,nullptr,true);
        render(second,crop,marks,1,b,nullptr,true);
        assert(a.pixels==b.pixels && verify(a,marks,true).valid);
        a.row(h-1)[w-1]^=1;
        assert(!verify(a,marks,true).valid);
    }
    std::vector<Mark> mixed={{Solid,{2,3},{61,58}},{Mosaic,{30,32},{31,33}},
                             {Line,{0,0},{72,72},colors[0]},{Box,{0,9},{62,48},colors[1]}};
    render(first,{0,0,72,72},mixed,1,a);
    auto report=verify(a,mixed);
    assert(report.valid && report.tiles==1 && report.solids==1);
    assert(a.row(0)[0]==colors[0] && a.row(9)[62]==colors[1]);
    auto tone=visibleInk(a,mixed);
    assert(a.row(3)[3]==solidInk && a.row(24)[24]==tone.pattern(1,1));
    a.row(24)[24]^=0xff000000;
    assert(!verify(a,mixed).valid);
    a.row(24)[24]=tone.pattern(1,1);
    a.row(12)[10]^=1;
    assert(!verify(a,mixed).valid);
    std::cout<<"14400 dimensions, differential input, 1-bit tamper, overlap OK\n";
}

static void testMosaicTones(){
    // Same final redactions, including overlapping solid, grid and partial
    // brush pixels. Changing the visible backdrop may change only the palette.
    Mark stroke{Mosaic,{50,90},{250,90}};
    stroke.radius=25;
    stroke.path={stroke.a,stroke.b};
    std::vector<Mark> marks={stroke,{Solid,{38,75},{84,142}},{Mosaic,{150,108},{192,140}}};
    std::vector<Color> edges;
    for(Color bg:{0xfffafafa,0xff191c22,0xffa0ef96,0xfff9e6bc,0xff909090}){
        Image scene(320,200),a,b;
        std::fill(scene.pixels.begin(),scene.pixels.end(),bg);
        render(scene,scene.bounds(),marks,1,a);
        assert(verify(a,marks).valid);
        edges.push_back(a.row(90)[26]);
        assert(a.row(130)[40]==solidInk);
        for(int y=0;y<a.h;++y) for(int x=0;x<a.w;++x){
            int dx=x-std::clamp(x,50,250),dy=y-90;
            bool hidden=dx*dx+dy*dy<=625 || Rect{38,75,46,67}.has({x,y}) ||
                        Rect{144,96,48,48}.has({x,y});
            if(hidden){
                scene.row(y)[x]^=0x00ffffff;
                assert((a.row(y)[x]>>24)==255);
            } else assert(a.row(y)[x]==bg);
        }
        render(scene,scene.bounds(),marks,1,b);
        assert(a.pixels==b.pixels);
        render(scene,scene.bounds(),marks,1,b,nullptr,true);
        assert(verify(b,marks,true).valid && b.pixels!=a.pixels);
        assert(!verify(b,marks,false).valid);
        for(Point p:{Point{26,90},{40,90},{40,130},{180,120}}){
            b.row(p.y)[p.x]^=1;
            assert(!verify(b,marks,true).valid);
            b.row(p.y)[p.x]^=1;
        }
    }
    std::sort(edges.begin(),edges.end());
    assert(std::adjacent_find(edges.begin(),edges.end())==edges.end());

    // At pen-down the ring around the first dot is visible. Cover that
    // entire ring by continuing this stroke or by adding a second stroke.
    for(bool frosted:{false,true}) for(bool separate:{false,true}){
        auto draw=[&](Color secret){
            Image scene(640,400);
            std::fill(scene.pixels.begin(),scene.pixels.end(),0xffffffff);
            for(int y=90;y<=210;++y) std::fill_n(scene.row(y)+140,121,secret);
            Editor e(std::move(scene),1,Privacy{Scope::Original,true});
            e.frosted=frosted;
            e.key('a'); e.key('m'); e.down({200,150});
            Color first=e.flat.row(150)[180];
            if(separate){ e.up({200,150}); first=e.flat.row(150)[180]; e.down({200,150}); }
            for(int y=90;y<=210;y+=30){ e.motion({140,y}); e.motion({260,y}); }
            e.up({260,210});
            assert(e.prepareCopy());
            auto result=e.flat.pixels;
            e.refresh();
            assert(result==e.flat.pixels && e.report.valid);
            if(separate){ e.key('z'); assert(e.flat.row(150)[180]==first); }
            return std::make_pair(first,std::move(result));
        };
        auto a=draw(0xff141414),b=draw(0xfffafafa);
        assert(a.first!=b.first); assert(a.second==b.second);
    }
    std::cout<<"Five opaque palettes, overlapping masks, later strokes, live retint and undo OK\n";
}

static void testFrostSeam(){
    for(Color bg:{0xfffafbfc,0xff21242a,0xffb2e3c1}){
        Image src(360,180),a,b;
        std::fill(src.pixels.begin(),src.pixels.end(),bg);
        Mark stroke{Mosaic,{88,88},{272,88}};
        stroke.path={stroke.a,stroke.b};
        stroke.radius=40;
        render(src,src.bounds(),{stroke},1,a,nullptr,true);
        // Replace even the very last pixel on both sides of the stroke.
        for(int y=48;y<=128;++y) for(int x=48;x<=312;++x){
            int dx=x-std::clamp(x,88,272),dy=y-88;
            if(dx*dx+dy*dy<=1600) src.row(y)[x]=0xffff0044;
        }
        render(src,src.bounds(),{stroke},1,b,nullptr,true);
        assert(a.pixels==b.pixels && verify(b,{stroke},true).valid);
        int changed=0;
        for(int x=88;x<=272;++x){
            assert(b.row(48)[x]==bg && b.row(128)[x]==bg);
            Color center=b.row(88)[x];
            changed+=center!=bg;
            for(int shift:{0,8,16}){
                int delta=int(center>>shift&255)-int(bg>>shift&255);
                assert(std::abs(delta)<=42);
                assert(bg==0xff21242a?delta>=0:delta<=0);
            }
        }
        assert(changed>150);
        b.row(48)[180]^=0x01000000;
        assert(!verify(b,{stroke},true).valid);
    }
    // A dark label immediately above a light chat bubble must not leave
    // a stripe through an otherwise flat replacement.
    Image scene(360,192),clean,withLabel;
    std::fill(scene.pixels.begin(),scene.pixels.end(),0xfffafafa);
    std::vector<Mark> mask={{Mosaic,{48,72},{312,144}}};
    render(scene,scene.bounds(),mask,1,clean,nullptr,true);
    for(int y=48;y<72;++y) std::fill_n(scene.row(y)+168,24,0xff222222);
    render(scene,scene.bounds(),mask,1,withLabel,nullptr,true);
    for(int y=72;y<144;++y)
        assert(std::equal(clean.row(y)+48,clean.row(y)+312,withLabel.row(y)+48));
    std::cout<<"Frost seam: opaque boundary matches flat backgrounds, edge tamper rejected OK\n";
}

static void testEditor(){
    Image original(1200,700);
    original.opaque();
    Editor e(std::move(original),2,Privacy{Scope::Original});
    assert(!e.prepareCopy());
    e.down({-5,-8}); e.up({20,20});
    assert(e.crop.x==0 && e.crop.y==0 && e.key('c')==None && e.key('c',true)==Copy);
    e.key('z');
    auto drag=[&](Point a,Point b){e.down(a);e.motion(b);e.up(b);};
    drag({930,450},{10,15});
    assert(e.crop.w==920 && e.crop.h==435);
    drag({20,40},{30,45});
    assert(e.crop.x==20 && e.crop.y==20);
    drag({20,20},{40,30});
    assert(e.crop.w==900 && e.crop.h==425);
    for(int t=Move;t<None;t++){
        auto b=e.button(Tool(t));
        assert(e.hit({b.x+b.w/2,b.y+b.h/2})==t);
    }
    e.key('r');drag({50,40},{300,90});
    e.key('l');drag({110,100},{110,240});
    e.key('f');drag({100,60},{110,60});
    e.key('s');drag({400,110},{650,158});
    assert(e.prepareCopy() && e.report.tiles>0 && e.report.solids==1);
    assert(e.flat.row(80)[70]==colors[0]);
    e.flat.row(83)[365]^=1;
    assert(!e.prepareCopy());
    e.key('z');
    assert(e.prepareCopy() && e.report.tiles>0 && !e.report.solids);
    e.key('z');e.key('z');e.key('z');
    assert(e.prepareCopy() && e.flat.row(40)[60]==0xff000000);
    e.key('z');assert(e.crop.empty());
    e.key('a');assert(e.crop.w==1200 && e.crop.h==700);
    e.key('f');
    e.down({1199,699});assert(!e.prepareCopy());e.up({1300,800});
    assert(e.prepareCopy() && e.report.tiles==1);
    assert(e.key(27)==Cancel);
    std::cout<<"selection, resize, move, controls, keyboard, undo, copy gate OK\n";
}

static void testBrushGeometry(){
    std::mt19937 rng(184);
    for(int sample=0;sample<240;++sample){
        int w=1+int(rng()%140),h=1+int(rng()%115);
        Image original(w,h),changed(w,h),out,other;
        original.opaque();changed.opaque();
        auto point=[&](){return Point{int(rng()%w),int(rng()%h)};};
        Mark m{Mosaic,{},{}};
        m.radius=1+int(rng()%45);
        m.path={point(),point(),point()};
        if(sample%4==0) m.path.resize(1);
        // Independent full-image reference using integer dot and cross products.
        auto inside=[&](int x,int y){
            auto prev=m.path.front();
            for(auto p:m.path){
                long long dx=p.x-prev.x,dy=p.y-prev.y,u=x-prev.x,v=y-prev.y;
                long long length=dx*dx+dy*dy,dot=u*dx+v*dy,cross=u*dy-v*dx;
                int r2=m.radius*m.radius;
                if(dot<=0 ? u*u+v*v<=r2 : dot>=length ? (u-dx)*(u-dx)+(v-dy)*(v-dy)<=r2 : cross*cross<=r2*length)
                    return true;
                prev=p;
            }
            return false;
        };
        for(int y=0;y<h;++y) for(int x=0;x<w;++x)
            if(inside(x,y)) changed.row(y)[x]=0xffffffff;
        render(original,original.bounds(),{m},1,out);
        render(changed,changed.bounds(),{m},1,other);
        assert(out.pixels==other.pixels && verify(out,{m}).valid);
        for(int y=0;y<h;++y) for(int x=0;x<w;++x)
            assert((out.row(y)[x]!=0xff000000)==inside(x,y));
        render(original,original.bounds(),{m},1,out,nullptr,true);
        render(changed,changed.bounds(),{m},1,other,nullptr,true);
        assert(out.pixels==other.pixels && verify(out,{m},true).valid);
        for(int y=0;y<h;++y) for(int x=0;x<w;++x){
            assert(out.row(y)[x]>>24==255);
            if(!inside(x,y)) assert(out.row(y)[x]==original.row(y)[x]);
        }
    }
    std::cout<<"240 freehand paths: exact coverage and source independence OK\n";
}

static void testBrushRepaint(){
    Editor e(Image(960,640),1,Privacy{Scope::Original,true});
    e.screen.opaque();
    e.down({11,17}); e.up({921,473});
    e.key('m'); e.down({140,143});
    for(Point next: {Point{146,146}, {435,259}, {928,410}, {955,628}, {56,12}, {175,177}}){
        auto previous=e.flat.pixels;
        Rect dirty=e.track(next);
        assert(dirty.w*dirty.h<e.screen.w*e.screen.h);
        for(int y=0;y<e.crop.h;++y) for(int x=0;x<e.crop.w;++x)
            if(previous[y*e.crop.w+x]!=e.flat.row(y)[x]) assert(dirty.has({x+e.crop.x,y+e.crop.y}));
    }
    e.up(e.pointer);
    assert(e.prepareCopy());
    auto live=e.flat.pixels;
    e.refresh();
    assert(live==e.flat.pixels && e.report.valid);
    std::cout<<"Partial redraw covers completed tiles and clipped brush strokes OK\n";
}

static void testBrush(){
    Image original(960,640);
    original.opaque();
    // The padded edge can legitimately match the black background. Use a
    // contrasting secret in the margin to check both padding and undo.
    original.row(130)[430]=0xffff00ff;
    Editor e(std::move(original),1,Privacy{Scope::Original,true});
    e.down({40,40}); e.up({890,490});
    e.key('m');
    assert(e.brushing() && !e.prepareCopy());
    auto choose=[&](int i){
        auto b=e.brushOption(i);
        Point p{b.x+b.w/2,b.y+b.h/2};
        assert(e.clickable(p));
        e.down(p);e.up(p);
    };
    choose(1);assert(!e.brushing());
    choose(0);assert(e.brushing());
    choose(4);assert(e.brushSize==2);
    choose(3);assert(e.brushSize==1 && e.marks.empty());
    e.down({100,100}); e.motion({750,100}); e.motion({750,400});
    assert(!e.prepareCopy() && e.flat.row(60)[390]!=0xff000000);
    e.up({750,400});
    auto live=e.flat.pixels;
    assert(e.prepareCopy() && e.flat.pixels==live && e.marks.size()==1);
    assert(e.report.brushes==1 && e.report.tiles>0);
    choose(6);
    assert(!e.frosted && e.prepareCopy() && e.flat.pixels!=live);
    choose(5);
    assert(e.frosted && e.prepareCopy() && e.flat.pixels==live);
    e.key('g'); assert(!e.frosted && e.report.valid);
    e.key('g'); assert(e.frosted && e.flat.pixels==live);
    assert(e.flat.row(260)[390]==0xff000000);
    for(int x=60;x<=710;++x) assert(e.flat.row(60)[x]!=0xff000000);
    for(int y=60;y<=360;++y) assert(e.flat.row(y)[710]!=0xff000000);
    e.flat.row(60)[390]^=1;
    assert(!e.prepareCopy());
    e.refresh();
    e.flat.row(60)[60-e.brushRadius()]^=1;
    assert(!e.prepareCopy());
    e.refresh();
    e.key('1');
    int radius=e.brushRadius();
    e.down({400,300}); e.up({400,300});
    assert(e.prepareCopy() && e.report.brushes==2);
    assert(e.flat.row(260)[360]!=0xff000000 && e.flat.row(260+radius)[360+radius]==0xff000000);
    e.key('z');assert(e.flat.pixels==live);
    assert(e.flat.row(90)[390]==0xffff00ff);
    e.configure(1); assert(e.flat.row(90)[390]!=0xffff00ff && e.report.valid);
    e.flat.row(90)[390]=0xffff00ff;
    assert(!e.prepareCopy());
    e.configure(2); assert(e.flat.row(60)[849]!=0xff000000);
    e.configure(0); assert(e.flat.pixels==live);
    e.key('z'); assert(e.marks.empty() && !e.prepareCopy());
    e.key('3');
    e.down({41,41}); e.up({950,590});
    assert(e.prepareCopy() && e.flat.row(0)[0]!=0xff000000 && e.flat.row(449)[849]!=0xff000000);
    e.key('f');e.down({80,80});e.up({188,206});
    e.key('m');e.down({210,210});e.up({50,50});
    assert(e.prepareCopy());
    auto result=e.flat.pixels;
    e.refresh();assert(result==e.flat.pixels);
    std::cout<<"Freehand curves, high-speed jumps, dots, overlap, edges, scopes, tampering and undo OK\n";
}

static void testPen(){
    Editor e(Image(960,640),1,Privacy{Scope::Original,true});
    e.screen.opaque();
    e.down({20,20}); e.up({820,460});
    auto click=[&](Rect b){
        Point p{b.x+b.w/2,b.y+b.h/2};
        assert(e.clickable(p));
        e.down(p);e.up(p);
    };
    click(e.button(Pen));
    click(e.brushOption(4));
    assert(e.tool==Pen && e.penSize==2 && e.brushSize==1);
    e.down({70,70});
    assert(!e.prepareCopy());
    auto dirty=e.track({170,70});
    assert(dirty.has({70,67}) && dirty.has({170,73}) && dirty.w<150);
    e.motion({170,70}); e.up({170,170});
    assert(e.marks.size()==1 && e.marks.back().path.size()==3);
    assert(!e.prepareCopy() && e.missingMask && !e.report.masked());
    assert(e.flat.row(52)[100]==colors[0] && e.flat.row(100)[150]==colors[0]);
    assert(e.flat.row(100)[100]==0xff000000);
    click(e.button(Palette));
    e.key('1');e.down({90,110});e.up({90,110});
    assert(e.tool==Pen && e.flat.row(90)[70]==colors[1] && e.flat.row(92)[70]==0xff000000);
    e.down({815,455});e.up({1000,800});
    assert(e.flat.row(439)[799]==colors[1]);
    auto live=e.flat.pixels;
    e.refresh();
    assert(e.flat.pixels==live);
    e.key('z');e.key('z');
    assert(e.marks.size()==1 && e.flat.row(90)[70]==0xff000000 && e.flat.row(52)[100]==colors[0]);
    e.key('z');
    for(int tool:{'m','f','s'}){
        e.key(tool);e.down({150,135});e.up({205,165});
        assert(e.prepareCopy());
        auto masked=e.flat.row(130)[160];
        e.key('b');e.key('2');e.down({70,150});e.track({360,150});
        assert(e.flat.row(130)[160]==masked && e.flat.row(130)[70]==colors[1]);
        e.up({360,150});
        assert(e.prepareCopy() && e.report.masked() && e.flat.row(130)[160]!=colors[1]);
        e.key('z'); e.key('z');
    }
    e.key('z');e.down({100,100});e.up({116,180});
    e.key('f');e.down({100,115});e.up({115,150});
    assert(e.prepareCopy() && e.report.solids==1);
    e.key('b');e.down({108,125});e.motion({108,170});
    assert(e.flat.row(25)[8]==solidInk && e.flat.row(50)[8]==solidInk && e.flat.row(70)[8]==colors[1]);
    e.up({108,170});
    assert(e.prepareCopy());
    std::cout<<"Freehand pen, clipped edges, dot, width, color, undo and mask priority OK\n";
}

static void testAnnotations(){
    Image source(800,600);
    source.opaque();
    Editor e(std::move(source),1,Privacy{Scope::Original});
    e.frosted=false;
    e.key('a'); e.key('w');
    assert(e.tool==Arrow);
    e.down({210,90});e.up({30,90});
    assert(e.flat.row(90)[100]==colors[0] && e.flat.row(95)[44]!=0xff000000);
    e.key('t');assert(e.down({799,599})==Text);
    Image glyph(36,36);
    std::fill(glyph.pixels.begin(),glyph.pixels.end(),0x80800000);
    e.addText(std::move(glyph));
    assert(e.prepareCopy() && e.flat.row(599)[799]==0xff800000);
    e.key('z');assert(e.marks.size()==1);
    e.key('f');e.down({24,68});e.up({232,122});
    e.key('t');assert(e.down({50,76})==Text);
    Image stamp(40,35);
    std::fill(stamp.pixels.begin(),stamp.pixels.end(),0xffffffff);
    e.addText(std::move(stamp));
    assert(e.prepareCopy() && e.report.tiles && e.flat.row(90)[72]==visibleInk(e.flat,e.marks).pattern(3,3));
    e.key('z');e.key('z');assert(e.flat.row(90)[72]==colors[0]);
    e.key('z');assert(e.marks.empty());
    std::cout<<"Arrow, transparent text, clipping, undo and redaction priority OK\n";
}

static void testPrivacy(){
    for(int i=0;i<16;++i) if((i&3)!=3) assert(Privacy::decode(i).code()==i);
    assert(Privacy::decode(99).scope==Scope::Padded);
    Image original(1200,800);
    original.opaque();
    Editor e(std::move(original),2);
    e.down({80,80});e.up({940,550});
    auto click=[&](Rect b){
        Point p{b.x+b.w/2,b.y+b.h/2};
        Tool action=e.down(p);e.up(p);return action;
    };
    click(e.button(Shield)); assert(e.settings && !e.prepareCopy());
    click(e.option(3));click(e.option(4));e.key(27);
    assert(!e.settings && e.privacy.requireMask && e.privacy.review);
    assert(!e.prepareCopy() && e.missingMask && !e.reviewing);
    e.key('r');e.down({100,100});e.up({300,240});
    assert(!e.prepareCopy() && e.missingMask);
    e.key('s');e.down({210,192});e.up({200,180});
    assert(e.flat.row(88)[108]==solidInk && e.flat.row(124)[142]==solidInk);
    assert(e.flat.row(88)[107]!=solidInk && e.flat.row(125)[142]!=solidInk);
    e.key('p');click(e.option(2));
    for(int x=0;x<e.crop.w;++x) assert(e.flat.row(88)[x]==solidInk);
    click(e.option(0));
    assert(e.flat.row(88)[108]!=solidInk && e.flat.row(100)[120]==solidInk);
    e.key('2');e.key('p');
    assert(e.flat.row(88)[107]!=solidInk);
    assert(!e.prepareCopy() && e.reviewing);
    assert(e.key('c')==None && e.reviewing);
    e.key(27);assert(!e.reviewing);
    assert(!e.prepareCopy() && e.reviewing);
    e.flat.row(88)[108]^=1;
    assert(!e.prepareCopy() && !e.report.valid && !e.reviewing);
    e.refresh();
    assert(!e.prepareCopy() && click(e.confirmButton())==Copy && e.prepareCopy());
    e.key('z');assert(!e.prepareCopy() && e.missingMask);
    std::cout<<"Privacy settings, padding, row, undo, review, copy block OK\n";
}

static void testIndependence(){
    std::mt19937 rng(92);
    Image source(145,123),a,b;
    for(auto &p:source.pixels) p=rng()|0xff000000;
    for(int mode=0;mode<3;++mode) for(auto tool:{Solid,Mosaic}) for(int i=0;i<300;++i){
        Rect crop{3,4,1+int(rng()%142),1+int(rng()%119)};
        int x=int(rng()%crop.w),y=int(rng()%crop.h);
        int right=x+1+int(rng()%(crop.w-x)),bottom=y+1+int(rng()%(crop.h-y));
        auto marks=Privacy{Scope(mode)}.adjusted({{tool,{x,y},{right,bottom}},
                   {Line,{0,0},{crop.w,crop.h},colors[1]}},crop.local());
        Image changed=source;
        for(int j=y;j<bottom;++j) for(int k=x;k<right;++k)
            changed.row(j+crop.y)[k+crop.x]^=0x00ffffff;
        render(source,crop,marks,1,a);render(changed,crop,marks,1,b);
        assert(a.pixels==b.pixels && verify(a,marks).valid);
        render(source,crop,marks,1,a,nullptr,true);
        render(changed,crop,marks,1,b,nullptr,true);
        assert(a.pixels==b.pixels && verify(a,marks,true).valid);
    }
    std::vector<uint8_t> bytes(source.pixels.size()*4);
    for(int y=0;y<source.h;++y)
        std::memcpy(bytes.data()+y*source.w*4,source.row(source.h-1-y),source.w*4);
    assert(matchesBottomUp(bytes.data(),bytes.size(),source));
    assert(!matchesBottomUp(bytes.data(),bytes.size()-1,source));
    bytes.back()^=1;
    assert(!matchesBottomUp(bytes.data(),bytes.size(),source));
    std::cout<<"1800 pairs with distinct secrets: identical full outputs. DIB byte checks OK\n";
}

static void testShortcuts(){
    assert(Shortcut{}.label(false)=="Ctrl + Shift + X");
    assert(Shortcut{}.label(true)=="⌃ ⇧ X");
    assert(Shortcut::decode(0,15).code()==Shortcut{}.code());
    assert(Shortcut::decode(-1,15).code()==Shortcut{}.code());
    assert(Shortcut::decode(0x1ff,15).code()==Shortcut{}.code());
    for(int m=0;m<16;++m) for(int i=0;i<Shortcut::count;++i){
        Shortcut s{m,i};
        assert(s.valid(15)==(i>=36 || (m&13)!=0));
        assert(s.valid(7)==(m<8 && (i>=36 || (m&5)!=0)));
        if(s.valid(15)) assert(Shortcut::decode(s.code(),15).code()==s.code());
    }
    assert((Shortcut{Shortcut::Alt,0}.label(false)=="Alt + A"));
    assert((Shortcut{0,47}.label(true)=="F12"));
    std::cout<<"Shortcut validation, defaults, labels and persistence format OK\n";
}

int main(){
    testShortcuts();
    testPen();
    testMask();testMosaicTones();testFrostSeam();testEditor();testAnnotations();testBrush();testBrushGeometry();testBrushRepaint();testPrivacy();testIndependence();
    Image src(3840,2160),out;
    src.opaque();
    std::vector<Mark> marks={{Mosaic,{0,0},{3840,2160}}};
    auto start=std::chrono::steady_clock::now();
    for(int i=0;i<10;++i){
        render(src,src.bounds(),marks,2,out);
        auto check=verify(out,marks);
        assert(check.valid && check.tiles==14400);
    }
    double ms=std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-start).count()/10;
    std::cout<<"4K full mosaic render + verify (10-run mean): "<<ms<<" ms\n";
}
