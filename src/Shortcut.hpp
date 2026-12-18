#pragma once
#include <string>

namespace snap {
struct Shortcut {
    enum Modifier { Control=1, Shift=2, Alt=4, Command=8 };
    static constexpr int count=48; // A-Z, 0-9, F1-F12
    int modifiers=Control|Shift;
    int key='X'-'A';

    bool valid(int allowed) const {
        return key>=0 && key<count && !(modifiers & ~allowed) &&
               (key>=36 || (modifiers & (Control|Alt|Command)));
    }
    int code() const { return modifiers*256+key; }
    static Shortcut decode(int code,int allowed){
        Shortcut value{code/256,code%256};
        return code>=0 && value.valid(allowed)?value:Shortcut{};
    }
    std::string keyName() const {
        if(key<26) return std::string(1,char('A'+key));
        if(key<36) return std::to_string(key-26);
        return "F"+std::to_string(key-35);
    }
    std::string label(bool mac) const {
        std::string text;
        if(modifiers&Control) text+=mac?"⌃ ":"Ctrl + ";
        if(modifiers&Alt) text+=mac?"⌥ ":"Alt + ";
        if(modifiers&Shift) text+=mac?"⇧ ":"Shift + ";
        if(modifiers&Command) text+="⌘ ";
        return text+keyName();
    }
};
} // namespace snap
