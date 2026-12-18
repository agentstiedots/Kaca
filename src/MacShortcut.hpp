#pragma once
#include "Shortcut.hpp"

namespace snap {
inline UInt32 macKey(int index) {
    constexpr UInt32 keys[]={
        kVK_ANSI_A,kVK_ANSI_B,kVK_ANSI_C,kVK_ANSI_D,kVK_ANSI_E,kVK_ANSI_F,kVK_ANSI_G,
        kVK_ANSI_H,kVK_ANSI_I,kVK_ANSI_J,kVK_ANSI_K,kVK_ANSI_L,kVK_ANSI_M,kVK_ANSI_N,
        kVK_ANSI_O,kVK_ANSI_P,kVK_ANSI_Q,kVK_ANSI_R,kVK_ANSI_S,kVK_ANSI_T,kVK_ANSI_U,
        kVK_ANSI_V,kVK_ANSI_W,kVK_ANSI_X,kVK_ANSI_Y,kVK_ANSI_Z,
        kVK_ANSI_0,kVK_ANSI_1,kVK_ANSI_2,kVK_ANSI_3,kVK_ANSI_4,kVK_ANSI_5,kVK_ANSI_6,
        kVK_ANSI_7,kVK_ANSI_8,kVK_ANSI_9,kVK_F1,kVK_F2,kVK_F3,kVK_F4,kVK_F5,kVK_F6,
        kVK_F7,kVK_F8,kVK_F9,kVK_F10,kVK_F11,kVK_F12
    };
    static_assert(sizeof(keys)/sizeof(*keys)==Shortcut::count);
    return keys[index];
}

struct MacShortcut {
    Shortcut current;
    EventHotKeyRef active=nullptr;
    UInt32 slot=1;

    bool bind(Shortcut next){
        if(!next.valid(15)) return false;
        if(active && current.code()==next.code()) return true;
        UInt32 flags=0;
        if(next.modifiers&Shortcut::Control) flags|=controlKey;
        if(next.modifiers&Shortcut::Alt) flags|=optionKey;
        if(next.modifiers&Shortcut::Shift) flags|=shiftKey;
        if(next.modifiers&Shortcut::Command) flags|=cmdKey;
        EventHotKeyRef candidate=nullptr;
        // Reserve the replacement before releasing the working shortcut.
        if(RegisterEventHotKey(macKey(next.key),flags,{'Kach',3-slot},GetApplicationEventTarget(),kEventHotKeyExclusive,&candidate)!=noErr)
            return false;
        if(active) UnregisterEventHotKey(active);
        active=candidate;
        slot=3-slot;
        current=next;
        return true;
    }
    ~MacShortcut(){ if(active) UnregisterEventHotKey(active); }
};

inline Shortcut recordedKey(NSEvent *event){
    NSEventModifierFlags flags=event.modifierFlags;
    Shortcut s{0,-1};
    if(flags&NSEventModifierFlagControl) s.modifiers|=Shortcut::Control;
    if(flags&NSEventModifierFlagOption) s.modifiers|=Shortcut::Alt;
    if(flags&NSEventModifierFlagShift) s.modifiers|=Shortcut::Shift;
    if(flags&NSEventModifierFlagCommand) s.modifiers|=Shortcut::Command;
    for(int i=0;i<Shortcut::count;++i)
        if(macKey(i)==event.keyCode){ s.key=i; break; }
    return s;
}
} // namespace snap

@interface ShortcutPanel : NSPanel {
    snap::MacShortcut *binding;
    NSTextField *feedback;
    NSStackView *keys;
    BOOL held,completed;
}
- (instancetype)initWithBinding:(snap::MacShortcut *)shortcut;
@end

@implementation ShortcutPanel
- (BOOL)canBecomeKeyWindow { return YES; }
- (NSTextField *)caption:(NSString *)text frame:(NSRect)frame size:(CGFloat)size weight:(NSFontWeight)weight {
    NSTextField *label=[NSTextField labelWithString:text];
    label.frame=frame;
    label.font=[NSFont systemFontOfSize:size weight:weight];
    [self.contentView addSubview:label];
    return label;
}
- (instancetype)initWithBinding:(snap::MacShortcut *)shortcut {
    self=[super initWithContentRect:NSMakeRect(0,0,396,262)
        styleMask:NSWindowStyleMaskTitled|NSWindowStyleMaskFullSizeContentView
        backing:NSBackingStoreBuffered defer:NO];
    if(!self) return nil;
    binding=shortcut;
    self.title=@"截图快捷键";
    self.titleVisibility=NSWindowTitleHidden;
    self.titlebarAppearsTransparent=YES;
    self.movableByWindowBackground=YES;
    self.releasedWhenClosed=NO;
    self.hidesOnDeactivate=NO;
    self.backgroundColor=NSColor.windowBackgroundColor;
    NSColor *accent=[NSColor colorWithSRGBRed:.37 green:.31 blue:.91 alpha:1];
    NSImageView *icon=[NSImageView imageViewWithImage:[NSImage imageWithSystemSymbolName:@"keyboard" accessibilityDescription:nil]];
    icon.frame=NSMakeRect(24,194,44,44);
    icon.wantsLayer=YES;
    icon.layer.cornerRadius=13;
    icon.layer.backgroundColor=[accent colorWithAlphaComponent:.12].CGColor;
    icon.contentTintColor=accent;
    icon.symbolConfiguration=[NSImageSymbolConfiguration configurationWithPointSize:21 weight:NSFontWeightMedium];
    [self.contentView addSubview:icon];
    [self caption:@"截图快捷键" frame:NSMakeRect(79,214,260,26) size:19 weight:NSFontWeightSemibold];
    NSTextField *hint=[self caption:@"直接按下新组合键，自动保存" frame:NSMakeRect(79,192,285,20) size:13 weight:NSFontWeightRegular];
    hint.textColor=NSColor.secondaryLabelColor;
    NSView *well=[[NSView alloc] initWithFrame:NSMakeRect(24,98,348,78)];
    well.wantsLayer=YES;
    well.layer.cornerRadius=18;
    well.layer.backgroundColor=[accent colorWithAlphaComponent:.065].CGColor;
    well.layer.borderWidth=1;
    well.layer.borderColor=[accent colorWithAlphaComponent:.25].CGColor;
    [self.contentView addSubview:well];
    keys=[NSStackView stackViewWithViews:@[]];
    keys.orientation=NSUserInterfaceLayoutOrientationHorizontal;
    keys.spacing=9;
    keys.translatesAutoresizingMaskIntoConstraints=NO;
    [well addSubview:keys];
    [NSLayoutConstraint activateConstraints:@[
        [keys.centerXAnchor constraintEqualToAnchor:well.centerXAnchor],
        [keys.centerYAnchor constraintEqualToAnchor:well.centerYAnchor constant:1]
    ]];
    feedback=[self caption:@"" frame:NSMakeRect(12,66,372,21) size:12 weight:NSFontWeightMedium];
    feedback.alignment=NSTextAlignmentCenter;
    feedback.textColor=binding->active?NSColor.secondaryLabelColor:NSColor.systemOrangeColor;
    feedback.stringValue=binding->active?@"当前快捷键":@"当前组合不可用，请按下新的快捷键";
    NSButton *reset=[NSButton buttonWithTitle:@"恢复默认" target:self action:@selector(reset:)];
    reset.image=[NSImage imageWithSystemSymbolName:@"arrow.counterclockwise" accessibilityDescription:nil];
    reset.imagePosition=NSImageLeading;
    reset.bordered=NO;
    reset.contentTintColor=accent;
    reset.frame=NSMakeRect(18,19,91,30);
    [self.contentView addSubview:reset];
    NSButton *done=[NSButton buttonWithTitle:@"完成" target:self action:@selector(finish:)];
    done.frame=NSMakeRect(288,19,84,32);
    done.bordered=NO;
    done.wantsLayer=YES;
    done.layer.cornerRadius=16;
    done.layer.backgroundColor=accent.CGColor;
    done.attributedTitle=[[NSAttributedString alloc] initWithString:@"完成"
        attributes:@{NSForegroundColorAttributeName:NSColor.whiteColor,
                     NSFontAttributeName:[NSFont systemFontOfSize:14 weight:NSFontWeightSemibold]}];
    done.controlSize=NSControlSizeLarge;
    done.keyEquivalent=@"\r";
    [self.contentView addSubview:done];
    [self showKeys:binding->current];
    return self;
}
- (void)showKeys:(snap::Shortcut)value {
    for(NSView *view in keys.arrangedSubviews.copy) [view removeFromSuperview];
    NSMutableArray *labels=[NSMutableArray array];
    if(value.modifiers&snap::Shortcut::Control) [labels addObject:@"⌃"];
    if(value.modifiers&snap::Shortcut::Alt) [labels addObject:@"⌥"];
    if(value.modifiers&snap::Shortcut::Shift) [labels addObject:@"⇧"];
    if(value.modifiers&snap::Shortcut::Command) [labels addObject:@"⌘"];
    [labels addObject:value.key<0?@"…":[NSString stringWithUTF8String:value.keyName().c_str()]];
    for(NSString *text in labels){
        NSView *cap=[[NSView alloc] initWithFrame:NSMakeRect(0,0,48,44)];
        cap.wantsLayer=YES;
        cap.layer.cornerRadius=11;
        cap.layer.backgroundColor=NSColor.controlBackgroundColor.CGColor;
        cap.layer.shadowColor=NSColor.blackColor.CGColor;
        cap.layer.shadowOpacity=.14;
        cap.layer.shadowRadius=1.5;
        cap.layer.shadowOffset=CGSizeMake(0,-2);
        NSTextField *glyph=[NSTextField labelWithString:text];
        glyph.font=[NSFont systemFontOfSize:text.length>2?16:21 weight:NSFontWeightMedium];
        glyph.textColor=[text isEqual:@"…"]?NSColor.secondaryLabelColor:NSColor.labelColor;
        glyph.alignment=NSTextAlignmentCenter;
        [glyph sizeToFit];
        glyph.frame=NSMakeRect(0,round((44-glyph.frame.size.height)/2),48,glyph.frame.size.height);
        [cap addSubview:glyph];
        [keys addArrangedSubview:cap];
        [cap.widthAnchor constraintEqualToConstant:48].active=YES;
        [cap.heightAnchor constraintEqualToConstant:44].active=YES;
    }
}
- (void)save:(snap::Shortcut)value {
    held=NO;
    completed=(NSEvent.modifierFlags&(NSEventModifierFlagControl|NSEventModifierFlagOption|NSEventModifierFlagShift|NSEventModifierFlagCommand))!=0;
    if(!binding->bind(value)){
        [self showKeys:binding->current];
        feedback.textColor=NSColor.systemOrangeColor;
        feedback.stringValue=value.valid(15)?@"组合已被占用，请换一组":@"请搭配 ⌃、⌥ 或 ⌘ 按字母或数字，也可按 F1–F12";
        return;
    }
    [NSUserDefaults.standardUserDefaults setInteger:value.code() forKey:@"captureShortcut"];
    [self showKeys:value];
    feedback.textColor=NSColor.systemGreenColor;
    feedback.stringValue=@"✓  已保存，立即生效";
}
- (void)reset:(id)sender { [self save:snap::Shortcut{}]; }
- (void)finish:(id)sender { [NSApp stopModal]; }
- (void)sendEvent:(NSEvent *)event {
    if(event.type==NSEventTypeFlagsChanged){
        auto next=snap::recordedKey(event);
        if(!next.modifiers) completed=NO;
        if(next.modifiers && !completed){
            held=YES;
            next.key=-1;
            [self showKeys:next];
        }else if(held){ held=NO; [self showKeys:binding->current]; }
        return;
    }
    if(event.type==NSEventTypeKeyDown){
        if(event.isARepeat) return;
        if(event.keyCode==kVK_Escape || event.keyCode==kVK_Return || event.keyCode==kVK_ANSI_KeypadEnter)
            [self finish:nil];
        else if(event.keyCode==kVK_Tab) [super sendEvent:event];
        else [self save:snap::recordedKey(event)];
        return;
    }
    [super sendEvent:event];
}
@end

namespace snap {
inline void editShortcut(MacShortcut &shortcut){
    ShortcutPanel *panel=[[ShortcutPanel alloc] initWithBinding:&shortcut];
    [panel center];
    [NSApp activateIgnoringOtherApps:YES];
    [NSApp runModalForWindow:panel];
    [panel orderOut:nil];
}
} // namespace snap
