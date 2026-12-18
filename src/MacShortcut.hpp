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
        if(RegisterEventHotKey(macKey(next.key),flags,{'Kach',3-slot},GetApplicationEventTarget(),0,&candidate)!=noErr)
            return false;
        if(active) UnregisterEventHotKey(active);
        active=candidate;
        slot=3-slot;
        current=next;
        return true;
    }
    ~MacShortcut(){ if(active) UnregisterEventHotKey(active); }
};

inline void editShortcut(MacShortcut &shortcut){
    NSAlert *dialog=[NSAlert new];
    dialog.messageText=@"截图快捷键";
    dialog.informativeText=@"选择修饰键和一个主键。功能键可单独使用。";
    [dialog addButtonWithTitle:@"保存"];
    [dialog addButtonWithTitle:@"取消"];
    [dialog addButtonWithTitle:@"恢复默认"];
    NSView *panel=[[NSView alloc] initWithFrame:NSMakeRect(0,0,324,82)];
    NSArray *names=@[@"⌃ Ctrl",@"⇧ Shift",@"⌥ Alt",@"⌘ Cmd"];
    NSMutableArray<NSButton *> *buttons=[NSMutableArray array];
    for(int i=0;i<4;++i){
        NSButton *button=[NSButton checkboxWithTitle:names[i] target:nil action:nil];
        button.frame=NSMakeRect(i*81,54,81,24);
        [buttons addObject:button];
        [panel addSubview:button];
    }
    NSPopUpButton *key=[[NSPopUpButton alloc] initWithFrame:NSMakeRect(0,16,104,30) pullsDown:NO];
    for(int i=0;i<Shortcut::count;++i){
        std::string title=Shortcut{0,i}.keyName();
        [key addItemWithTitle:[NSString stringWithUTF8String:title.c_str()]];
    }
    [panel addSubview:key];
    dialog.accessoryView=panel;
    Shortcut proposed=shortcut.current;
    [NSApp activateIgnoringOtherApps:YES];
    for(;;){
        for(int i=0;i<4;++i) buttons[i].state=(proposed.modifiers&(1<<i))?NSControlStateValueOn:NSControlStateValueOff;
        [key selectItemAtIndex:proposed.key];
        NSModalResponse result=[dialog runModal];
        if(result==NSAlertThirdButtonReturn){proposed=Shortcut{};dialog.informativeText=@"默认组合为 ⌃ ⇧ X，点保存生效。";continue;}
        if(result!=NSAlertFirstButtonReturn) return;
        proposed={0,int(key.indexOfSelectedItem)};
        for(int i=0;i<4;++i) if(buttons[i].state==NSControlStateValueOn) proposed.modifiers|=1<<i;
        if(!proposed.valid(15)){dialog.informativeText=@"字母和数字需搭配 Ctrl、Alt 或 Cmd。";continue;}
        if(!shortcut.bind(proposed)){dialog.informativeText=@"组合已占用或不可用，请换一组。原设置已保留。";continue;}
        [NSUserDefaults.standardUserDefaults setInteger:proposed.code() forKey:@"captureShortcut"];
        return;
    }
}
} // namespace snap
