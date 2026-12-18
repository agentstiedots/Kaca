#import <Cocoa/Cocoa.h>
#import <Carbon/Carbon.h>
#import <ScreenCaptureKit/ScreenCaptureKit.h>
#include <memory>
#include "Interface.hpp"
#include "MacShortcut.hpp"

// SCScreenshotManager ships on macOS 14+. Allow builds with the macOS 13 SDK.
@protocol SingleFrame
+ (void)captureImageWithFilter:(SCContentFilter *)filter configuration:(SCStreamConfiguration *)configuration
             completionHandler:(void (^)(CGImageRef, NSError *))completion;
@end

using namespace snap;
static CGImageRef makeImage(const Image &source) {
    auto space=CGColorSpaceCreateWithName(kCGColorSpaceSRGB);
    auto provider=CGDataProviderCreateWithData(nullptr,source.pixels.data(),source.pixels.size()*4,nullptr);
    auto img=CGImageCreate(source.w,source.h,8,32,source.w*4,space,
        kCGBitmapByteOrder32Little|kCGImageAlphaPremultipliedFirst,provider,nullptr,false,kCGRenderingIntentDefault);
    CGDataProviderRelease(provider);
    CGColorSpaceRelease(space);
    return img;
}
static Image readImage(CGImageRef img,bool flatten=true) {
    if(!img) return {};
    Image out((int)CGImageGetWidth(img),(int)CGImageGetHeight(img));
    auto space=CGColorSpaceCreateWithName(kCGColorSpaceSRGB);
    auto ctx=CGBitmapContextCreate(out.pixels.data(),out.w,out.h,8,out.w*4,space,
        kCGBitmapByteOrder32Little|kCGImageAlphaPremultipliedFirst);
    CGColorSpaceRelease(space);
    if(!ctx) return {};
    CGContextDrawImage(ctx,CGRectMake(0,0,out.w,out.h),img);
    CGContextRelease(ctx);
    if(flatten) out.opaque();
    return out;
}
static NSData *encodePNG(const Image &source) {
    auto img=makeImage(source);
    if(!img) return nil;
    NSBitmapImageRep *rep=[[NSBitmapImageRep alloc] initWithCGImage:img];
    CGImageRelease(img);
    return [rep representationUsingType:NSBitmapImageFileTypePNG properties:@{}];
}
static bool matchesPNG(NSData *data,const Image &expected) {
    NSBitmapImageRep *rep=[NSBitmapImageRep imageRepWithData:data];
    if(!rep || rep.pixelsWide!=expected.w || rep.pixelsHigh!=expected.h) return false;
    return readImage(rep.CGImage,false).pixels==expected.pixels;
}
static bool savePreferences(Privacy p) {
    [NSUserDefaults.standardUserDefaults setInteger:p.code() forKey:@"privacyMode"];
    return true;
}
static NSColor *colorOf(Color col) {
    return [NSColor colorWithSRGBRed:((col>>16)&255)/255. green:((col>>8)&255)/255.
                              blue:(col&255)/255. alpha:(col>>24)/255.];
}
struct MacCanvas: Canvas {
    CGContextRef ctx=NSGraphicsContext.currentContext.CGContext;
    void bitmap(const Image &img,snap::Rect r,snap::Point to) override {
        CGImageRef cg=makeImage(img);
        CGContextSaveGState(ctx);
        CGContextClipToRect(ctx,CGRectMake(to.x,to.y,r.w,r.h));
        CGContextTranslateCTM(ctx,to.x-r.x,to.y-r.y+img.h);
        CGContextScaleCTM(ctx,1,-1);
        CGContextSetInterpolationQuality(ctx,kCGInterpolationNone);
        CGContextDrawImage(ctx,CGRectMake(0,0,img.w,img.h),cg);
        CGContextRestoreGState(ctx);
        CGImageRelease(cg);
    }
    void fill(snap::Rect b,int radius,Color col) override {
        [colorOf(col) setFill];
        NSRect r=NSMakeRect(b.x,b.y,b.w,b.h);
        if(!radius) NSRectFillUsingOperation(r,NSCompositingOperationSourceOver);
        else [[NSBezierPath bezierPathWithRoundedRect:r xRadius:radius yRadius:radius] fill];
    }
    void line(snap::Point a,snap::Point b,double width,Color col) override {
        [colorOf(col) setStroke];
        CGContextSetLineCap(ctx,kCGLineCapRound);
        CGContextSetLineWidth(ctx,width);
        CGContextMoveToPoint(ctx,a.x,a.y);
        CGContextAddLineToPoint(ctx,b.x,b.y);
        CGContextStrokePath(ctx);
    }
    void ring(snap::Point center,int radius,double width,Color col) override {
        [colorOf(col) setStroke];
        CGContextSetLineWidth(ctx,width);
        CGContextStrokeEllipseInRect(ctx,CGRectMake(center.x-radius,center.y-radius,2*radius,2*radius));
    }
    bool symbol(Tool tool,snap::Rect b,double scale,Color color) override {
        static NSString *const icons[]={@"arrow.up.and.down.and.arrow.left.and.right",@"rectangle",
            @"line.diagonal",@"arrow.up.right",@"pencil",@"textformat",nil,nil,@"square.fill",
            @"checkmark.shield",@"arrow.uturn.backward",@"xmark",@"checkmark"};
        if(!icons[tool]) return false;
        NSImage *icon=[NSImage imageWithSystemSymbolName:icons[tool] accessibilityDescription:nil];
        if(!icon) return false;
        auto style=[NSImageSymbolConfiguration configurationWithPointSize:16*scale
            weight:tool==Copy?NSFontWeightBold:NSFontWeightMedium];
        auto tint=[NSImageSymbolConfiguration configurationWithPaletteColors:@[colorOf(color)]];
        icon=[icon imageWithSymbolConfiguration:[style configurationByApplyingConfiguration:tint]];
        NSSize size=icon.size;
        [icon drawInRect:NSMakeRect(round(b.x+(b.w-size.width)/2),round(b.y+(b.h-size.height)/2),size.width,size.height)
                fromRect:NSZeroRect operation:NSCompositingOperationSourceOver fraction:1 respectFlipped:YES hints:nil];
        return true;
    }
    void label(snap::Rect b,const std::string &str,double size,Color col) override {
        NSString *string=[NSString stringWithUTF8String:str.c_str()];
        NSDictionary *attrs=@{NSFontAttributeName:[NSFont systemFontOfSize:size weight:NSFontWeightMedium],
                              NSForegroundColorAttributeName:colorOf(col)};
        NSSize extent=[string sizeWithAttributes:attrs];
        [string drawAtPoint:NSMakePoint(round(b.x+(b.w-extent.width)/2),round(b.y+(b.h-extent.height)/2))
             withAttributes:attrs];
    }
};

static Image textBitmap(NSString *string,const Editor &editor){
    if(![string stringByTrimmingCharactersInSet:NSCharacterSet.whitespaceAndNewlineCharacterSet].length) return {};
    NSDictionary *attrs=@{NSFontAttributeName:[NSFont systemFontOfSize:editor.px(19) weight:NSFontWeightSemibold],
                          NSForegroundColorAttributeName:colorOf(colors[editor.color])};
    NSSize size=[string sizeWithAttributes:attrs];
    int pad=editor.px(2);
    Image image(std::min(editor.crop.w,int(ceil(size.width))+2*pad),
                std::min(editor.crop.h,int(ceil(size.height))+2*pad));
    auto space=CGColorSpaceCreateWithName(kCGColorSpaceSRGB);
    auto ctx=CGBitmapContextCreate(image.pixels.data(),image.w,image.h,8,image.w*4,space,
        kCGBitmapByteOrder32Little|kCGImageAlphaPremultipliedFirst);
    CGColorSpaceRelease(space);
    if(!ctx) return {};
    CGContextTranslateCTM(ctx,0,image.h);
    CGContextScaleCTM(ctx,1,-1);
    [NSGraphicsContext saveGraphicsState];
    NSGraphicsContext.currentContext=[NSGraphicsContext graphicsContextWithCGContext:ctx flipped:YES];
    [string drawAtPoint:NSMakePoint(pad,pad) withAttributes:attrs];
    [NSGraphicsContext restoreGraphicsState];
    CGContextRelease(ctx);
    return image;
}

@interface CaptureWindow : NSWindow
@end
@implementation CaptureWindow
- (BOOL)canBecomeKeyWindow { return YES; }
@end

@interface CaptureView : NSView <NSTextFieldDelegate> {
    NSTextField *input;
    std::unique_ptr<Editor> editor;
}
@property(copy) void (^finish)(BOOL copied);
- (void)loadImage:(CGImageRef)img;
@end
@implementation CaptureView
- (BOOL)isFlipped { return YES; }
- (BOOL)acceptsFirstResponder { return YES; }
- (BOOL)acceptsFirstMouse:(NSEvent *)event { return YES; }
- (Privacy)preferences {
    NSNumber *stored=[NSUserDefaults.standardUserDefaults objectForKey:@"privacyMode"];
    return stored?Privacy::decode(stored.intValue):Privacy{};
}
- (void)loadImage:(CGImageRef)img {
    auto pixels=readImage(img);
    if(pixels.w){
        editor=std::make_unique<Editor>(std::move(pixels),CGImageGetWidth(img)/self.bounds.size.width,[self preferences]);
        editor->savePrivacy=savePreferences;
    }
}
- (BOOL)loaded { return editor!=nullptr; }
- (void)drawRect:(NSRect)rect {
    if(!editor) return;
    [NSGraphicsContext saveGraphicsState];
    MacCanvas canvas;
    CGContextScaleCTM(canvas.ctx,self.bounds.size.width/editor->screen.w,self.bounds.size.height/editor->screen.h);
    draw(canvas,*editor);
    [NSGraphicsContext restoreGraphicsState];
}
- (snap::Point)location:(NSEvent *)ev {
    auto p=[self convertPoint:ev.locationInWindow fromView:nil];
    return editor->screen.bounds().limit({int(std::round(p.x*editor->screen.w/self.bounds.size.width)),
                                        int(std::round(p.y*editor->screen.h/self.bounds.size.height))});
}
- (NSPasteboard *)outputPasteboard { return NSPasteboard.generalPasteboard; }
- (void)positionInput {
    CGFloat units=self.bounds.size.width/editor->screen.w;
    CGFloat width=[input.stringValue sizeWithAttributes:@{NSFontAttributeName:input.font}].width;
    int w=std::min(editor->crop.w,std::max(editor->px(142),int(ceil((width+24)/units))));
    int h=editor->px(32);
    auto p=editor->textOrigin(w,h);
    input.frame=NSMakeRect((editor->crop.x+p.x)*units,(editor->crop.y+p.y)*units,
                           std::max(42.,w*units),h*units);
}
- (void)beginText {
    input=[NSTextField new];
    input.delegate=self;
    input.usesSingleLineMode=YES;
    input.placeholderString=@"输入文字";
    input.font=[NSFont systemFontOfSize:editor->px(19)*self.bounds.size.width/editor->screen.w weight:NSFontWeightSemibold];
    input.textColor=colorOf(colors[editor->color]);
    input.backgroundColor=editor->color==4?NSColor.darkGrayColor:NSColor.whiteColor;
    input.bezelStyle=NSTextFieldRoundedBezel;
    input.focusRingType=NSFocusRingTypeExterior;
    [self positionInput];
    [self addSubview:input];
    [self.window makeFirstResponder:input];
    NSTextView *field=(NSTextView *)input.currentEditor;
    field.automaticTextReplacementEnabled=NO;
    field.automaticSpellingCorrectionEnabled=NO;
    field.continuousSpellCheckingEnabled=NO;
}
- (void)controlTextDidChange:(NSNotification *)notification { [self positionInput]; }
- (void)endText:(BOOL)commit {
    if(!input) return;
    NSString *value=input.currentEditor.string?:input.stringValue;
    input.delegate=nil;
    [input abortEditing];
    [input removeFromSuperview];
    input=nil;
    [self.window makeFirstResponder:self];
    if(commit) editor->addText(textBitmap(value,*editor));
    self.needsDisplay=YES;
}
- (BOOL)control:(NSControl *)control textView:(NSTextView *)view doCommandBySelector:(SEL)command {
    if(command==@selector(insertNewline:) || command==@selector(cancelOperation:)){
        [self endText:command==@selector(insertNewline:)];
        return YES;
    }
    return NO;
}
- (void)applyAction:(Tool)t {
    if(t==Text){ [self beginText]; return; }
    if(t==Cancel){ self.finish(NO); return; }
    if(t==Copy && editor->prepareCopy()){
        NSData *data=encodePNG(editor->flat);
        bool masked=editor->report.masked();
        if(data && (!masked || matchesPNG(data,editor->flat))){
            NSPasteboard *pb=[self outputPasteboard];
            [pb clearContents];
            if([pb setData:data forType:NSPasteboardTypePNG]){ self.finish(YES); return; }
        }
        editor->copyError=true;
    }
    self.needsDisplay=YES;
}
- (void)mouseMoved:(NSEvent *)ev {
    auto p=[self location:ev];
    auto dirty=editor->track(p);
    if(!dirty.empty()){
        double sx=self.bounds.size.width/editor->screen.w,sy=self.bounds.size.height/editor->screen.h;
        [self setNeedsDisplayInRect:NSIntegralRect(NSMakeRect(dirty.x*sx,dirty.y*sy,dirty.w*sx,dirty.h*sy))];
    }
    if(editor->drag!=Editor::Idle) return;
    if(editor->tool==Text && editor->crop.has(p) && !editor->clickable(p)) [NSCursor.IBeamCursor set];
    else if(editor->clickable(p)) [NSCursor.pointingHandCursor set];
    else if(editor->corner(p)>=0) [NSCursor.crosshairCursor set];
    else if(editor->crop.has(p) && editor->tool==Move) [NSCursor.openHandCursor set];
    else [NSCursor.crosshairCursor set];
}
- (void)mouseDown:(NSEvent *)ev {
    auto p=[self location:ev];
    if(input){
        [self endText:YES];
        if(!editor->toolbar().has(p)) return;
    }
    [self applyAction:editor->down(p,ev.clickCount==2)];
}
- (void)mouseDragged:(NSEvent *)ev { [self mouseMoved:ev]; }
- (void)mouseUp:(NSEvent *)ev { editor->up([self location:ev]); self.needsDisplay=YES; }
- (void)rightMouseDown:(NSEvent *)ev { if(input) [self endText:NO]; else [self applyAction:Cancel]; }
- (BOOL)performKeyEquivalent:(NSEvent *)ev {
    if(input){
        if(ev.modifierFlags & NSEventModifierFlagCommand){
            NSText *field=input.currentEditor;
            NSString *key=ev.charactersIgnoringModifiers.lowercaseString;
            if([key isEqual:@"a"]){ [field selectAll:nil]; return YES; }
            if([key isEqual:@"c"]){ [field copy:nil]; return YES; }
            if([key isEqual:@"x"]){ [field cut:nil]; return YES; }
            if([key isEqual:@"v"]){ [field paste:nil]; return YES; }
            if([key isEqual:@"z"]){ [field.undoManager undo]; return YES; }
        }
        return [super performKeyEquivalent:ev];
    }
    if((ev.modifierFlags & NSEventModifierFlagCommand) &&
       [@[@"c",@"z",@"a"] containsObject:ev.charactersIgnoringModifiers.lowercaseString]){
        [self keyDown:ev];
        return YES;
    }
    return [super performKeyEquivalent:ev];
}
- (void)keyDown:(NSEvent *)ev {
    if(ev.isARepeat) return;
    NSString *s=ev.charactersIgnoringModifiers.lowercaseString;
    int key=s.length?[s characterAtIndex:0]:0;
    if(ev.keyCode==53) key=27;
    if(ev.keyCode==36 || ev.keyCode==76) key=13;
    if(ev.keyCode==51) key=8;
    if(ev.keyCode==49) editor->hidden=true;
    [self applyAction:editor->key(key,(ev.modifierFlags & NSEventModifierFlagCommand)!=0)];
}
- (void)keyUp:(NSEvent *)ev {
    if(ev.keyCode==49){editor->hidden=false; self.needsDisplay=YES;}
}
@end

@interface AppDelegate : NSObject<NSApplicationDelegate> {
    MacShortcut shortcut;
    NSMenuItem *captureItem;
}
@property(strong) NSStatusItem *item;
@property(strong) NSMenu *menu;
@property(strong) CaptureWindow *overlay;
@property(strong) NSRunningApplication *previous;
@property BOOL busy;
- (void)start;
@end

static OSStatus hotkey(EventHandlerCallRef,EventRef,void *context) {
    [(__bridge AppDelegate *)context start];
    return noErr;
}

static NSImage *statusIcon() {
    NSImage *icon=[NSApp.applicationIconImage copy];
    icon.size=NSMakeSize(19,19);
    icon.accessibilityDescription=@"Kaca 截图";
    return icon;
}
static BOOL permissionDenied(NSError *error) {
    return [error.domain isEqualToString:SCStreamErrorDomain] && error.code==SCStreamErrorUserDeclined;
}

@implementation AppDelegate
- (void)applicationDidFinishLaunching:(NSNotification *)notification {
    // Only migrate the editing options. macOS manages screen access per app.
    NSUserDefaults *prefs=NSUserDefaults.standardUserDefaults;
    if(![prefs objectForKey:@"privacyMode"]){
        id old=[prefs persistentDomainForName:@"app.fangyin.capture"][@"privacyMode"];
        if([old isKindOfClass:NSNumber.class]) [prefs setObject:old forKey:@"privacyMode"];
    }
    self.item=[NSStatusBar.systemStatusBar statusItemWithLength:NSVariableStatusItemLength];
    self.item.button.image=statusIcon();
    self.item.button.target=self;
    self.item.button.action=@selector(click:);
    [self.item.button sendActionOn:NSEventMaskLeftMouseUp|NSEventMaskRightMouseUp];
    EventTypeSpec type={kEventClassKeyboard,kEventHotKeyPressed};
    InstallApplicationEventHandler(hotkey,1,&type,(__bridge void *)self,nullptr);
    NSNumber *stored=[prefs objectForKey:@"captureShortcut"];
    if(stored) shortcut.current=Shortcut::decode(stored.intValue,15);
    shortcut.bind(shortcut.current);
    self.menu=[[NSMenu alloc] init];
    captureItem=[self.menu addItemWithTitle:@"开始截图" action:@selector(start) keyEquivalent:@""];
    captureItem.target=self;
    captureItem.image=[NSImage imageWithSystemSymbolName:@"viewfinder" accessibilityDescription:nil];
    NSMenuItem *settings=[self.menu addItemWithTitle:@"设置截图快捷键…" action:@selector(changeShortcut:) keyEquivalent:@""];
    settings.target=self;
    settings.image=[NSImage imageWithSystemSymbolName:@"keyboard" accessibilityDescription:nil];
    [self refreshShortcut];
    [self.menu addItem:NSMenuItem.separatorItem];
    NSMenuItem *quit=[self.menu addItemWithTitle:@"退出 Kaca" action:@selector(terminate:) keyEquivalent:@"q"];
    quit.image=[NSImage imageWithSystemSymbolName:@"power" accessibilityDescription:nil];
    dispatch_async(dispatch_get_main_queue(),^{ [self showMenu]; });
}
- (void)refreshShortcut {
    NSString *value=[NSString stringWithUTF8String:shortcut.current.label(true).c_str()];
    if(!shortcut.active) value=[value stringByAppendingString:@"（不可用）"];
    captureItem.title=[@"开始截图     " stringByAppendingString:value];
    self.item.button.toolTip=[NSString stringWithFormat:@"Kaca   %@   ·   右键打开菜单",value];
}
- (void)changeShortcut:(id)sender {
    if(self.busy || self.overlay) return;
    self.busy=YES;
    dispatch_async(dispatch_get_main_queue(),^{
        editShortcut(self->shortcut);
        [self refreshShortcut];
        self.busy=NO;
    });
}
- (void)showMenu {
    [self.menu popUpMenuPositioningItem:nil atLocation:NSMakePoint(0,NSHeight(self.item.button.bounds)+4) inView:self.item.button];
}
- (void)click:(id)sender {
    if(NSApp.currentEvent.type==NSEventTypeRightMouseUp) [self showMenu];
    else [self start];
}
- (BOOL)applicationShouldHandleReopen:(NSApplication *)sender hasVisibleWindows:(BOOL)flag {
    [self start]; return NO;
}
- (void)failure:(BOOL)permission {
    self.previous=nil;
    NSAlert *alert=[NSAlert new];
    alert.messageText=permission?@"系统未允许「Kaca」截屏":@"这次未能截取屏幕";
    alert.informativeText=permission?@"请在「隐私与安全性 → 屏幕与系统音频录制」中允许「Kaca」。若已开启，请点「重试」或按系统提示退出并重新打开应用。":@"请将鼠标移到要截取的显示器上，再试一次。";
    [alert addButtonWithTitle:@"重试"];
    if(permission) [alert addButtonWithTitle:@"打开系统设置"];
    [alert addButtonWithTitle:@"取消"];
    [NSApp activateIgnoringOtherApps:YES];
    NSModalResponse choice=[alert runModal];
    self.busy=NO;
    if(choice==NSAlertFirstButtonReturn) [self start];
    else if(permission && choice==NSAlertSecondButtonReturn)
        [NSWorkspace.sharedWorkspace openURL:[NSURL URLWithString:@"x-apple.systempreferences:com.apple.preference.security?Privacy_ScreenCapture"]];
}
- (void)start {
    if(self.busy || self.overlay) return;
    self.busy=YES;
    self.previous=NSWorkspace.sharedWorkspace.frontmostApplication;
    NSScreen *screen=NSScreen.mainScreen;
    for(NSScreen *candidate in NSScreen.screens)
        if(NSMouseInRect(NSEvent.mouseLocation,candidate.frame,NO)) screen=candidate;
    CGDirectDisplayID display=[screen.deviceDescription[@"NSScreenNumber"] unsignedIntValue];
    CGSize pixels=CGSizeMake(round(screen.frame.size.width*screen.backingScaleFactor),
                             round(screen.frame.size.height*screen.backingScaleFactor));
    dispatch_after(dispatch_time(DISPATCH_TIME_NOW,80*NSEC_PER_MSEC),dispatch_get_main_queue(),^{
        // Let ScreenCaptureKit request and report access once, without a second CoreGraphics prompt.
        [SCShareableContent getShareableContentExcludingDesktopWindows:NO onScreenWindowsOnly:YES completionHandler:^(SCShareableContent *content,NSError *error){
            SCDisplay *target=nil;
            for(SCDisplay *d in content.displays) if(d.displayID==display) target=d;
            if(error || !target){dispatch_async(dispatch_get_main_queue(),^{[self failure:permissionDenied(error)];});return;}
            SCContentFilter *filter=[[SCContentFilter alloc] initWithDisplay:target excludingWindows:@[]];
            SCStreamConfiguration *config=[SCStreamConfiguration new];
            config.width=(size_t)pixels.width;
            config.height=(size_t)pixels.height;
            config.colorSpaceName=kCGColorSpaceSRGB;
            config.showsCursor=NO;
            Class<SingleFrame> capture=(Class<SingleFrame>)NSClassFromString(@"SCScreenshotManager");
            if(!capture){dispatch_async(dispatch_get_main_queue(),^{[self failure:NO];});return;}
            [capture captureImageWithFilter:filter configuration:config completionHandler:^(CGImageRef img,NSError *err){
                if(err || !img){dispatch_async(dispatch_get_main_queue(),^{[self failure:permissionDenied(err)];});return;}
                CGImageRetain(img);
                dispatch_async(dispatch_get_main_queue(),^{
                    [self displayImage:img screen:screen];
                    CGImageRelease(img);
                });
            }];
        }];
    });
}
- (void)displayImage:(CGImageRef)img screen:(NSScreen *)screen {
    self.busy=NO;
    CaptureView *view=[[CaptureView alloc] initWithFrame:NSMakeRect(0,0,screen.frame.size.width,screen.frame.size.height)];
    [view loadImage:img];
    if(!view.loaded){[self failure:NO];return;}
    self.overlay=[[CaptureWindow alloc] initWithContentRect:screen.frame styleMask:NSWindowStyleMaskBorderless backing:NSBackingStoreBuffered defer:NO];
    self.overlay.releasedWhenClosed=NO;
    self.overlay.level=NSScreenSaverWindowLevel;
    self.overlay.collectionBehavior=NSWindowCollectionBehaviorCanJoinAllSpaces|NSWindowCollectionBehaviorFullScreenAuxiliary;
    self.overlay.acceptsMouseMovedEvents=YES;
    self.overlay.contentView=view;
    __weak AppDelegate *weakSelf=self;
    view.finish=^(BOOL copied){
        AppDelegate *app=weakSelf;
        [app.overlay orderOut:nil];
        app.overlay=nil;
        [NSCursor.arrowCursor set];
        if(app.previous && app.previous.processIdentifier!=NSRunningApplication.currentApplication.processIdentifier)
            [app.previous activateWithOptions:NSApplicationActivateIgnoringOtherApps];
        app.previous=nil;
        if(copied){
            app.item.button.image=[NSImage imageWithSystemSymbolName:@"checkmark.circle.fill" accessibilityDescription:@"已复制"];
            dispatch_after(dispatch_time(DISPATCH_TIME_NOW,950*NSEC_PER_MSEC),dispatch_get_main_queue(),^{
                app.item.button.image=statusIcon();
            });
        }
    };
    [NSApp activateIgnoringOtherApps:YES];
    [self.overlay makeKeyAndOrderFront:nil];
    [self.overlay makeFirstResponder:view];
    [NSCursor.crosshairCursor set];
}
@end

#ifndef SNAP_TEST
int main(){
    @autoreleasepool {
        NSApplication *app=NSApplication.sharedApplication;
        AppDelegate *delegate=[AppDelegate new];
        app.delegate=delegate;
        [app setActivationPolicy:NSApplicationActivationPolicyAccessory];
        [app run];
    }
    return 0;
}
#endif
