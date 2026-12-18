#define SNAP_TEST
#include "../src/Mac.mm"
#include <cassert>
#include <iostream>

@interface TestView : CaptureView
@property(strong) NSPasteboard *testBoard;
- (BOOL)matchesOutput:(const Image &)image;
@end
@implementation TestView
- (BOOL)matchesOutput:(const Image &)image {
    auto marks=editor->privacy.adjusted(editor->marks,editor->crop.local());
    Image changed=editor->screen,other;
    for(int x=556;x<=788;++x) for(int y=302;y<=350;++y)
        changed.row(y+editor->crop.y)[x+editor->crop.x]^=0x00ffffff;
    render(changed,editor->crop,marks,editor->scale,other,nullptr,editor->frosted);
    return image.pixels==editor->flat.pixels && image.pixels==other.pixels &&
           verify(image,marks,editor->frosted).valid;
}
- (NSPasteboard *)outputPasteboard {return self.testBoard;}
- (Privacy)preferences {return Privacy{Scope::Padded,true,true};}
@end

static void driveView(const Image &scene){
    assert([NSClassFromString(@"SCScreenshotManager") respondsToSelector:@selector(captureImageWithFilter:configuration:completionHandler:)]);
    NSRect frame=NSMakeRect(0,0,800,490);
    CaptureWindow *window=[[CaptureWindow alloc] initWithContentRect:frame styleMask:NSWindowStyleMaskBorderless backing:NSBackingStoreBuffered defer:NO];
    TestView *view=[[TestView alloc] initWithFrame:frame];
    view.testBoard=[NSPasteboard pasteboardWithUniqueName];
    window.contentView=view;
    auto cg=makeImage(scene);
    [view loadImage:cg];
    CGImageRelease(cg);
    __block BOOL copied=NO;
    view.finish=^(BOOL success){ copied=success; };
    auto mouse=[&](NSEventType type,int x,int y){
        return [NSEvent mouseEventWithType:type location:NSMakePoint(x,490-y) modifierFlags:0 timestamp:0
                              windowNumber:window.windowNumber context:nil eventNumber:1 clickCount:1 pressure:1];
    };
    auto key=[&](NSString *s,NSEventModifierFlags flags) {
        return [NSEvent keyEventWithType:NSEventTypeKeyDown location:NSZeroPoint modifierFlags:flags timestamp:0
                 windowNumber:window.windowNumber context:nil characters:s charactersIgnoringModifiers:s isARepeat:NO keyCode:0];
    };
    [view mouseDown:mouse(NSEventTypeLeftMouseDown,74,94)];
    [view mouseUp:mouse(NSEventTypeLeftMouseUp,726,370)];
    [view.testBoard setString:@"unchanged" forType:NSPasteboardTypeString];
    assert([view performKeyEquivalent:key(@"c",NSEventModifierFlagCommand)]);
    assert(!copied && [[view.testBoard stringForType:NSPasteboardTypeString] isEqualToString:@"unchanged"]);
    [view keyDown:key(@"t",0)];
    [view mouseDown:mouse(NSEventTypeLeftMouseDown,118,119)];
    NSTextField *entry=(NSTextField *)view.subviews.lastObject;
    assert(entry && entry.currentEditor);
    NSTextView *field=(NSTextView *)entry.currentEditor;
    [field insertText:@"注释 Kaca" replacementRange:NSMakeRange(NSNotFound,0)];
    [field doCommandBySelector:@selector(insertNewline:)];
    assert(!view.subviews.count && !copied);
    [view keyDown:key(@"t",0)];
    [view mouseDown:mouse(NSEventTypeLeftMouseDown,118,180)];
    [(NSTextView *)[(NSTextField *)view.subviews.lastObject currentEditor] doCommandBySelector:@selector(cancelOperation:)];
    assert(!view.subviews.count);
    [view keyDown:key(@"w",0)];
    [view mouseDown:mouse(NSEventTypeLeftMouseDown,407,195)];
    [view mouseUp:mouse(NSEventTypeLeftMouseUp,380,195)];
    [view keyDown:key(@"m",0)];
    [view mouseDown:mouse(NSEventTypeLeftMouseDown,468,257)];
    [view display];
    [view mouseDragged:mouse(NSEventTypeLeftMouseDragged,400,254)];
    [view mouseUp:mouse(NSEventTypeLeftMouseUp,352,257)];
    [view keyDown:key(@"b",0)];
    [view mouseDown:mouse(NSEventTypeLeftMouseDown,215,310)];
    [view mouseDragged:mouse(NSEventTypeLeftMouseDragged,235,330)];
    [view mouseUp:mouse(NSEventTypeLeftMouseUp,275,290)];
    assert([view performKeyEquivalent:key(@"c",NSEventModifierFlagCommand)]);
    assert(!copied && [[view.testBoard stringForType:NSPasteboardTypeString] isEqualToString:@"unchanged"]);
    [view keyDown:key(@"c",0)];
    assert(!copied && [[view.testBoard stringForType:NSPasteboardTypeString] isEqualToString:@"unchanged"]);
    [view keyDown:key(@"\r",0)];
    assert(copied);
    auto rep=[NSBitmapImageRep imageRepWithData:[view.testBoard dataForType:NSPasteboardTypePNG]];
    assert(rep.pixelsWide==1304 && rep.pixelsHigh==552);
    auto check=readImage(rep.CGImage);
    int red=0;
    for(int y=50;y<110;++y) for(int x=88;x<300;++x) red+=check.row(y)[x]==colors[0];
    assert(red>50 && check.row(202)[625]==colors[0]);
    assert(check.row(452)[302]==colors[0] && check.row(432)[362]==colors[0]);
    assert(check.row(0)[0]==scene.row(188)[148]);
    assert([view matchesOutput:check]);
    for(int x=556;x<=788;++x) for(int y=302;y<=350;++y)
        assert((check.row(y)[x]>>24)==255);
    [view.testBoard releaseGlobally];
    std::cout<<"NSWindow, 2x selection, reverse drag, Cmd+C and private clipboard OK\n";
}

static Image paint(int w,int h,void (^drawBlock)(MacCanvas &)) {
    Image img(w,h);
    auto space=CGColorSpaceCreateWithName(kCGColorSpaceSRGB);
    auto ctx=CGBitmapContextCreate(img.pixels.data(),w,h,8,w*4,space,
        kCGBitmapByteOrder32Little|kCGImageAlphaPremultipliedFirst);
    CGColorSpaceRelease(space);
    CGContextTranslateCTM(ctx,0,h); CGContextScaleCTM(ctx,1,-1);
    [NSGraphicsContext saveGraphicsState];
    NSGraphicsContext.currentContext=[NSGraphicsContext graphicsContextWithCGContext:ctx flipped:YES];
    MacCanvas c;
    drawBlock(c);
    [NSGraphicsContext restoreGraphicsState];
    CGContextRelease(ctx);
    return img;
}
int main(){
    @autoreleasepool {
        [NSApplication sharedApplication];
        assert(macKey(Shortcut{}.key)==kVK_ANSI_X);
        auto event=[NSEvent keyEventWithType:NSEventTypeKeyDown location:NSZeroPoint
            modifierFlags:NSEventModifierFlagOption|NSEventModifierFlagCommand timestamp:0 windowNumber:0
            context:nil characters:@"k" charactersIgnoringModifiers:@"k" isARepeat:NO keyCode:kVK_ANSI_K];
        assert(recordedKey(event).key==10 && recordedKey(event).modifiers==12);
        for(int i=0;i<Shortcut::count;++i)
            for(int j=0;j<i;++j) assert(macKey(i)!=macKey(j));
        auto scene=paint(1600,980,^(MacCanvas &c){
            c.fill({0,0,1600,980},0,0xffe0e9f7);
            c.fill({90,40,1420,938},46,white);
            c.fill({90,40,1420,88},36,0xfff5f7fa);
            c.fill({90,90,1420,40},0,0xfff5f7fa);
            for(int i=0;i<3;i++) c.fill({130+i*39,76,22,22},11,colors[i==0?0:i==1?3:2]);
            c.label({600,55,400,65},"项目群   (8)",28,ink);
            auto avatar=[&](int y,Color bg,const char *name){
                c.fill({194,y,80,80},26,bg);
                c.label({194,y,80,80},name,32,white);
            };
            avatar(234,0xff637ec1,"林");
            c.fill({308,234,536,80},22,0xffeff3f9);
            c.label({308,234,536,80},"周五的拍摄改到下午三点啦。",34,ink);
            c.fill({308,336,740,80},22,0xffeff3f9);
            c.label({308,336,740,80},"场地确认后发到项目群，记得带相机。",34,ink);
            avatar(474,0xff157b6e,"夏");
            c.fill({308,474,700,80},22,0xffeff3f9);
            c.label({308,474,700,80},"好的，我的电话是     138 0000 1234",34,ink);
            c.fill({976,612,314,80},22,0xffdcf7eb);
            c.label({976,612,314,80},"收到，周五见！",34,ink);
            c.fill({1324,612,80,80},26,0xff2a60df);
            c.label({1324,612,80,80},"陈",32,white);
            c.fill({90,788,1420,2},0,0xffe7edf5);
        });
        driveView(scene);
        Editor e(std::move(scene),2,Privacy{Scope::Padded,true,true});
        e.down({148,188});e.up({1452,740});
        e.key('r');e.down({298,222});e.up({854,324});
        e.key('l');e.down({766,398});e.up({910,398});
        e.key('w');e.down({1030,251});e.up({877,280});
        e.key('t');assert(e.down({1045,216})==Text);
        e.addText(textBitmap(@"时间有变",e));
        e.key('m');e.down({700,516});e.motion({820,508});e.up({944,514});
        e.motion({1038,508});
        Editor *editor=&e;
        auto ui=paint(1600,980,^(MacCanvas &c){draw(c,*editor);});
        [encodePNG(ui) writeToFile:@"build/preview.png" atomically:YES];
        e.key('p');
        auto panel=paint(1600,980,^(MacCanvas &c){draw(c,*editor);});
        [encodePNG(panel) writeToFile:@"build/privacy.png" atomically:YES];
        e.key('p');
        assert(!e.prepareCopy() && e.reviewing);
        auto review=paint(1600,980,^(MacCanvas &c){draw(c,*editor);});
        [encodePNG(review) writeToFile:@"build/review.png" atomically:YES];
        assert(e.prepareCopy());
        auto data=encodePNG(e.flat);
        assert(data.length);
        assert(matchesPNG(data,e.flat));
        // Change the source *only* under the gesture, then compare the entire
        // encoded clipboard payload, including all non-pixel parts of the PNG.
        Image other=e.screen,redacted;
        for(int y=490;y<=539;++y) for(int x=678;x<=966;++x) other.row(y)[x]^=0x00ffffff;
        render(other,e.crop,e.privacy.adjusted(e.marks,e.crop.local()),e.scale,redacted,nullptr,e.frosted);
        assert([encodePNG(redacted) isEqualToData:data]);
        std::cout<<"Different contents under the mask produced byte-identical PNGs\n";
        Image changed=e.flat;
        changed.row(324)[600]^=1;
        assert(!matchesPNG(encodePNG(changed),e.flat));
        changed.row(324)[600]=0;
        assert(!matchesPNG(encodePNG(changed),e.flat));
        auto pb=[NSPasteboard pasteboardWithUniqueName];
        assert([pb setData:data forType:NSPasteboardTypePNG]);
        auto png=[pb dataForType:NSPasteboardTypePNG];
        assert([data isEqualToData:png]);
        auto rep=[NSBitmapImageRep imageRepWithData:png];
        auto readback=readImage(rep.CGImage);
        assert(readback.pixels==e.flat.pixels);
        assert(verify(readback,e.privacy.adjusted(e.marks,e.crop.local()),e.frosted).valid);
        [pb releaseGlobally];
        std::cout<<"PNG round trip via private macOS pasteboard: exact pixels, "<<e.report.tiles<<" tiles OK\n";
    }
}
