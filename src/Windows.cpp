#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#define UNICODE
#define _UNICODE
#define _WIN32_WINNT 0x0a00
#include <windows.h>
#include <windowsx.h>
#include <shellapi.h>
#include <objidl.h>
#include <gdiplus.h>
#include <memory>
#include "Interface.hpp"
#include "Shortcut.hpp"

namespace {
using namespace snap;
namespace gp=Gdiplus;
constexpr UINT trayMsg=WM_APP+1;
NOTIFYICONDATAW tray{};
HWND previous=nullptr;
std::unique_ptr<Editor> editor;
HDC buffer=nullptr;
HBITMAP surface=nullptr;
HGDIOBJ oldSurface=nullptr;

constexpr wchar_t prefKey[]=L"Software\\FangYin";
Shortcut shortcut;
int shortcutId=0;
HWND settingsWindow=nullptr;
std::string feedback;

void updateTip(){
    auto label=shortcut.label(false);
    std::wstring tip=L"Kaca   "+std::wstring(label.begin(),label.end())+
        (shortcutId?L"   ·   右键菜单":L"（不可用）");
    lstrcpynW(tray.szTip,tip.c_str(),128);
}
bool bindShortcut(HWND window,Shortcut next,bool save){
    if(!next.valid(7)) return false;
    if(shortcutId && next.code()==shortcut.code()) return true;
    UINT mods=MOD_NOREPEAT;
    if(next.modifiers&Shortcut::Control) mods|=MOD_CONTROL;
    if(next.modifiers&Shortcut::Shift) mods|=MOD_SHIFT;
    if(next.modifiers&Shortcut::Alt) mods|=MOD_ALT;
    int k=next.key;
    UINT vk=k<26?'A'+k:k<36?'0'+k-26:VK_F1+k-36;
    int newId=shortcutId==1?2:1;
    if(!RegisterHotKey(window,newId,mods,vk)) return false;
    DWORD code=next.code();
    if(save && RegSetKeyValueW(HKEY_CURRENT_USER,prefKey,L"CaptureShortcut",REG_DWORD,&code,sizeof(code))!=ERROR_SUCCESS){
        UnregisterHotKey(window,newId);
        return false;
    }
    if(shortcutId) UnregisterHotKey(window,shortcutId);
    shortcutId=newId;
    shortcut=next;
    return true;
}
Privacy loadPreferences(){
    DWORD code=0,bytes=sizeof(code);
    auto status=RegGetValueW(HKEY_CURRENT_USER,prefKey,L"PrivacyMode",RRF_RT_REG_DWORD,
                             nullptr,&code,&bytes);
    return status==ERROR_SUCCESS?Privacy::decode(int(code)):Privacy{};
}
bool savePreferences(Privacy p){
    DWORD code=p.code();
    return RegSetKeyValueW(HKEY_CURRENT_USER,prefKey,L"PrivacyMode",REG_DWORD,&code,sizeof(code))==ERROR_SUCCESS;
}

struct WinCanvas : Canvas {
    gp::Graphics g;
    explicit WinCanvas(HDC dc):g(dc) {
        g.SetSmoothingMode(gp::SmoothingModeAntiAlias);
        g.SetInterpolationMode(gp::InterpolationModeNearestNeighbor);
        g.SetTextRenderingHint(gp::TextRenderingHintAntiAliasGridFit);
    }
    void bitmap(const Image &img,Rect src,Point dest) override {
        gp::Bitmap bmp(img.w,img.h,img.w*4,PixelFormat32bppRGB,(BYTE*)img.pixels.data());
        g.SetPixelOffsetMode(gp::PixelOffsetModeHalf);
        g.DrawImage(&bmp,gp::Rect(dest.x,dest.y,src.w,src.h),src.x,src.y,src.w,src.h,gp::UnitPixel);
        g.SetPixelOffsetMode(gp::PixelOffsetModeDefault);
    }
    void fill(Rect r,int radius,Color color) override {
        gp::SolidBrush brush{gp::Color(color)};
        if(!radius){ g.FillRectangle(&brush,r.x,r.y,r.w,r.h);return; }
        gp::GraphicsPath path;
        int d=std::min({radius*2,r.w,r.h});
        path.AddArc(r.x,r.y,d,d,180,90);
        path.AddArc(r.right()-d,r.y,d,d,270,90);
        path.AddArc(r.right()-d,r.bottom()-d,d,d,0,90);
        path.AddArc(r.x,r.bottom()-d,d,d,90,90);
        path.CloseFigure();
        g.FillPath(&brush,&path);
    }
    void line(Point a,Point b,double width,Color color) override {
        gp::Pen pen{gp::Color(color),float(width)};
        pen.SetLineCap(gp::LineCapRound,gp::LineCapRound,gp::DashCapRound);
        g.DrawLine(&pen,a.x,a.y,b.x,b.y);
    }
    void ring(Point center,int radius,double width,Color color) override {
        gp::Pen pen{gp::Color(color),float(width)};
        g.DrawEllipse(&pen,center.x-radius,center.y-radius,2*radius,2*radius);
    }
    void label(Rect r,const std::string &s,double size,Color color) override {
        WCHAR text[160]{};
        MultiByteToWideChar(CP_UTF8,0,s.c_str(),-1,text,160);
        gp::Font font(L"Microsoft YaHei UI",float(size),gp::FontStyleRegular,gp::UnitPixel);
        gp::Font fallback(L"Segoe UI",float(size),gp::FontStyleRegular,gp::UnitPixel);
        gp::SolidBrush brush{gp::Color(color)};
        gp::StringFormat fmt;
        fmt.SetAlignment(gp::StringAlignmentCenter);
        fmt.SetLineAlignment(gp::StringAlignmentCenter);
        fmt.SetFormatFlags(gp::StringFormatFlagsNoWrap);
        g.DrawString(text,-1,font.IsAvailable()?&font:&fallback,
                     gp::PointF(r.x+r.w*.5f,r.y+r.h*.5f),&fmt,&brush);
    }
};

void recordShortcut(Shortcut value){
    if(!value.valid(7)){
        feedback="请按 Ctrl 或 Alt 加字母、数字，或按 F1–F12";
    } else if(!bindShortcut(GetWindow(settingsWindow,GW_OWNER),value,true)){
        feedback="此组合不可用，已保留原快捷键";
    } else {
        updateTip();
        Shell_NotifyIcon(NIM_MODIFY,&tray);
        feedback="已保存，立即生效";
    }
    InvalidateRect(settingsWindow,nullptr,FALSE);
}
bool recordKey(const MSG &msg){
    if(msg.message!=WM_KEYDOWN && msg.message!=WM_SYSKEYDOWN) return false;
    auto vk=msg.wParam;
    if(vk==VK_ESCAPE || vk==VK_RETURN || vk==VK_TAB || vk==VK_SPACE ||
       (vk==VK_F4 && GetKeyState(VK_MENU)<0)) return false;
    if((msg.lParam&(1<<30)) || vk==VK_CONTROL || vk==VK_SHIFT || vk==VK_MENU) return true;
    int modifiers=(GetKeyState(VK_CONTROL)<0?Shortcut::Control:0) |
                  (GetKeyState(VK_SHIFT)<0?Shortcut::Shift:0) |
                  (GetKeyState(VK_MENU)<0?Shortcut::Alt:0);
    int key=vk>='A' && vk<='Z'?int(vk-'A'):vk>='0' && vk<='9'?int(vk-'0')+26:
            vk>=VK_F1 && vk<=VK_F12?int(vk-VK_F1)+36:-1;
    recordShortcut({modifiers,key});
    return true;
}

INT_PTR CALLBACK shortcutDialog(HWND dialog,UINT msg,WPARAM wp,LPARAM lp){
    if(msg==WM_INITDIALOG){
        feedback=shortcutId?"直接按下新组合键，自动保存":"当前组合不可用，请按下新的快捷键";
        return TRUE;
    }
    if(msg==WM_PAINT){
        PAINTSTRUCT ps;
        auto dc=BeginPaint(dialog,&ps);
        RECT bounds;
        GetClientRect(dialog,&bounds);
        {
            WinCanvas c(dc);
            int w=bounds.right,h=bounds.bottom;
            double scale=w/390.;
            c.fill({0,0,w,h},0,0xfff8f8fc);
            c.label({0,0,w,h/4},"截图快捷键",18*scale,ink);
            c.fill({w/16,h/4,w*7/8,h/3},int(15*scale),mist);
            int count=1+!!(shortcut.modifiers&1)+!!(shortcut.modifiers&2)+!!(shortcut.modifiers&4);
            int x=(w-count*w/6)/2;
            auto cap=[&](const std::string &name){
                Rect key{x+w/100,h/4+h/17,w/6-w/50,h/3-2*(h/17)};
                c.fill(key,int(10*scale),white);
                c.label(key,name,16*scale,ink);
                x+=w/6;
            };
            if(shortcut.modifiers&Shortcut::Control) cap("Ctrl");
            if(shortcut.modifiers&Shortcut::Alt) cap("Alt");
            if(shortcut.modifiers&Shortcut::Shift) cap("Shift");
            cap(shortcut.keyName());
            c.label({0,h*7/12,w,h/5},feedback,13*scale,blue);
        }
        EndPaint(dialog,&ps);
        return TRUE;
    }
    if(msg==WM_DRAWITEM){
        auto item=reinterpret_cast<DRAWITEMSTRUCT *>(lp);
        WinCanvas c(item->hDC);
        Rect r{0,0,int(item->rcItem.right),int(item->rcItem.bottom)};
        bool done=item->CtlID==IDOK;
        c.fill(r,0,0xfff8f8fc);
        c.fill(r,r.h/2,(item->itemState&ODS_SELECTED)?0xffc8c4fa:done?blue:mist);
        c.label(r,done?"完成":"恢复默认",r.h*.44,done?white:blue);
        return TRUE;
    }
    if(msg==WM_COMMAND && LOWORD(wp)==206){recordShortcut({});return TRUE;}
    if(msg==WM_CLOSE || (msg==WM_COMMAND && (LOWORD(wp)==IDOK || LOWORD(wp)==IDCANCEL))){
        DestroyWindow(dialog);
        return TRUE;
    }
    if(msg==WM_DESTROY) settingsWindow=nullptr;
    return FALSE;
}

HWND textInput=nullptr;
HFONT inputFont=nullptr;
void beginText(HWND window){
    int width=std::min(editor->crop.w,editor->px(260)),height=editor->px(32);
    auto p=editor->textOrigin(width,height);
    textInput=CreateWindowEx(WS_EX_CLIENTEDGE,L"EDIT",L"",WS_CHILD|WS_VISIBLE|ES_AUTOHSCROLL,
        editor->crop.x+p.x,editor->crop.y+p.y,std::max(width,40),height,window,nullptr,GetModuleHandle(nullptr),nullptr);
    if(!textInput) return;
    inputFont=CreateFont(-editor->px(19),0,0,0,FW_SEMIBOLD,FALSE,FALSE,FALSE,DEFAULT_CHARSET,
        OUT_DEFAULT_PRECIS,CLIP_DEFAULT_PRECIS,ANTIALIASED_QUALITY,DEFAULT_PITCH,L"Microsoft YaHei UI");
    SendMessage(textInput,WM_SETFONT,(WPARAM)inputFont,TRUE);
    SetFocus(textInput);
}
Image textBitmap(const std::wstring &text){
    gp::Font font(L"Microsoft YaHei UI",float(editor->px(19)),gp::FontStyleBold,gp::UnitPixel);
    gp::Font fallback(L"Segoe UI",float(editor->px(19)),gp::FontStyleBold,gp::UnitPixel);
    const gp::Font *use=font.IsAvailable()?&font:&fallback;
    gp::RectF bounds;
    {
        gp::Graphics g(buffer);
        if(g.MeasureString(text.c_str(),-1,use,gp::PointF(0,0),&bounds)!=gp::Ok) return {};
    }
    int w=std::min(editor->crop.w,int(std::ceil(bounds.Width)));
    int h=std::min(editor->crop.h,int(std::ceil(bounds.Height)));
    if(w<=0 || h<=0) return {};
    Image img(w,h);
    gp::Bitmap bitmap(w,h,w*4,PixelFormat32bppPARGB,(BYTE*)img.pixels.data());
    gp::Graphics g(&bitmap);
    g.SetTextRenderingHint(gp::TextRenderingHintAntiAliasGridFit);
    gp::SolidBrush brush{gp::Color(colors[editor->color])};
    if(g.DrawString(text.c_str(),-1,use,gp::PointF(0,0),&brush)!=gp::Ok) return {};
    return img;
}
void endText(HWND window,bool commit){
    if(!textInput) return;
    std::wstring text(GetWindowTextLength(textInput)+1,L'\0');
    text.resize(GetWindowText(textInput,text.data(),int(text.size())));
    DestroyWindow(textInput);
    textInput=nullptr;
    DeleteObject(inputFont);
    inputFont=nullptr;
    if(commit && text.find_first_not_of(L" \t\r\n")!=std::wstring::npos) editor->addText(textBitmap(text));
    SetFocus(window);
    InvalidateRect(window,nullptr,FALSE);
}

BITMAPINFO format(int width,int height) {
    BITMAPINFO info{};
    auto &h=info.bmiHeader;
    h.biSize=sizeof(h);
    h.biWidth=width;
    h.biHeight=height;
    h.biPlanes=1;
    h.biBitCount=32;
    h.biCompression=BI_RGB;
    return info;
}

bool copyImage(HWND window,const Image &img,bool masked){
    SIZE_T stride=img.w*4;
    auto header=format(img.w,img.h).bmiHeader;
    HGLOBAL handle=GlobalAlloc(GMEM_MOVEABLE|GMEM_ZEROINIT,sizeof(header)+stride*img.h);
    if(!handle) return false;
    auto ptr=static_cast<BYTE*>(GlobalLock(handle));
    if(!ptr){ GlobalFree(handle); return false; }
    memcpy(ptr,&header,sizeof(header));
    for(int y=0;y<img.h;++y) memcpy(ptr+sizeof(header)+y*stride,img.row(img.h-y-1),stride);
    if(masked){
        auto stored=reinterpret_cast<const BITMAPINFOHEADER *>(ptr);
        bool ok=stored->biSize==sizeof(header) && stored->biWidth==img.w && stored->biHeight==img.h &&
                stored->biPlanes==1 && stored->biBitCount==32 && stored->biCompression==BI_RGB;
        if(!ok || !matchesBottomUp(ptr+sizeof(header),stride*img.h,img)){
            GlobalUnlock(handle); GlobalFree(handle); return false;
        }
    }
    GlobalUnlock(handle);
    for(int i=0;i<5;++i){
        if(OpenClipboard(window)){
            bool ok=EmptyClipboard() && SetClipboardData(CF_DIB,handle);
            CloseClipboard();
            if(!ok) GlobalFree(handle);
            return ok;
        }
        Sleep(10);
    }
    GlobalFree(handle);
    return false;
}
void releaseBuffer(){
    if(oldSurface) SelectObject(buffer,oldSurface);
    if(surface) DeleteObject(surface);
    if(buffer) DeleteDC(buffer);
    oldSurface=nullptr; surface=nullptr; buffer=nullptr;
}
void finish(HWND window){
    endText(window,false);
    ReleaseCapture();
    ShowWindow(window,SW_HIDE);
    editor.reset();
    releaseBuffer();
    if(previous && previous!=window && IsWindow(previous)) SetForegroundWindow(previous);
}
void start(HWND window){
    if(editor){ SetForegroundWindow(window); return; }
    POINT p;
    GetCursorPos(&p);
    MONITORINFO m{};
    m.cbSize=sizeof(m);
    if(!GetMonitorInfo(MonitorFromPoint(p,MONITOR_DEFAULTTOPRIMARY),&m)) return;
    auto r=m.rcMonitor;
    int w=r.right-r.left,h=r.bottom-r.top;
    HDC desktop=GetDC(nullptr);
    buffer=CreateCompatibleDC(desktop);
    auto info=format(w,-h);
    void *bits=nullptr;
    surface=CreateDIBSection(desktop,&info,DIB_RGB_COLORS,&bits,nullptr,0);
    oldSurface=SelectObject(buffer,surface);
    bool ok=bits && oldSurface && BitBlt(buffer,0,0,w,h,desktop,r.left,r.top,SRCCOPY|CAPTUREBLT);
    GdiFlush();
    ReleaseDC(nullptr,desktop);
    if(!ok){
        releaseBuffer();
        MessageBox(window,L"未能截取屏幕，请重试。",L"Kaca",MB_ICONWARNING);
        return;
    }
    Image image(w,h);
    memcpy(image.pixels.data(),bits,size_t(w)*h*4);
    image.opaque();
    SetWindowPos(window,HWND_TOPMOST,r.left,r.top,w,h,SWP_NOACTIVATE);
    editor=std::make_unique<Editor>(std::move(image),GetDpiForWindow(window)/96.,loadPreferences());
    editor->savePrivacy=savePreferences;
    ShowWindow(window,SW_SHOW);
    SetForegroundWindow(window);
    SetFocus(window);
    InvalidateRect(window,nullptr,FALSE);
}
void apply(HWND window,Tool t){
    if(t==Text){ beginText(window); return; }
    if(t==Cancel){ finish(window); return; }
    if(t==Copy && editor->prepareCopy()){
        if(copyImage(window,editor->flat,editor->report.masked())){finish(window);return;}
        editor->copyError=true;
    }
    InvalidateRect(window,nullptr,FALSE);
}
void menu(HWND window){
    POINT p; GetCursorPos(&p);
    HMENU popup=CreatePopupMenu();
    AppendMenu(popup,MF_GRAYED,0,L"Kaca   ·   不可逆像素擦除");
    auto label=shortcut.label(false);
    std::wstring startText=L"开始截图\t"+std::wstring(label.begin(),label.end());
    if(!shortcutId) startText+=L"（不可用）";
    AppendMenu(popup,MF_STRING,1,startText.c_str());
    AppendMenu(popup,MF_STRING,3,L"设置截图快捷键…");
    AppendMenu(popup,MF_SEPARATOR,0,nullptr);
    AppendMenu(popup,MF_STRING,2,L"退出 Kaca");
    previous=GetForegroundWindow();
    SetForegroundWindow(window);
    int cmd=TrackPopupMenu(popup,TPM_RETURNCMD|TPM_RIGHTBUTTON,p.x,p.y,0,window,nullptr);
    DestroyMenu(popup);
    PostMessage(window,WM_NULL,0,0);
    if(cmd==1) SetTimer(window,1,120,nullptr);
    else if(cmd==2) DestroyWindow(window);
    else if(cmd==3){
        settingsWindow=CreateDialog(GetModuleHandle(nullptr),MAKEINTRESOURCE(101),window,shortcutDialog);
        if(settingsWindow){ShowWindow(settingsWindow,SW_SHOW);SetForegroundWindow(settingsWindow);}
    }
}
LRESULT CALLBACK process(HWND window,UINT msg,WPARAM wp,LPARAM lp){
    static const UINT restart=RegisterWindowMessage(L"TaskbarCreated");
    Point p{GET_X_LPARAM(lp),GET_Y_LPARAM(lp)};
    if(restart && msg==restart){Shell_NotifyIcon(NIM_ADD,&tray);return 0;}
    switch(msg){
        case WM_HOTKEY:
            if(settingsWindow) return 0;
            if(!editor) previous=GetForegroundWindow();
            start(window); return 0;
        case trayMsg:
            if(editor || settingsWindow) return 0;
            if(lp==WM_LBUTTONUP){previous=GetForegroundWindow();SetTimer(window,1,100,nullptr);}
            if(lp==WM_RBUTTONUP) menu(window);
            return 0;
        case WM_TIMER: KillTimer(window,wp); start(window);return 0;
        case WM_ERASEBKGND: return 1;
        case WM_PAINT:{
            PAINTSTRUCT ps;
            auto dc=BeginPaint(window,&ps);
            if(editor){
                auto r=ps.rcPaint;
                int w=r.right-r.left,h=r.bottom-r.top;
                {
                    WinCanvas canvas(buffer);
                    canvas.g.SetClip(gp::Rect(r.left,r.top,w,h));
                    draw(canvas,*editor);
                }
                BitBlt(dc,r.left,r.top,w,h,buffer,r.left,r.top,SRCCOPY);
            }
            EndPaint(window,&ps); return 0;
        }
        case WM_LBUTTONDOWN: case WM_LBUTTONDBLCLK:
            if(editor){
                if(textInput){
                    endText(window,true);
                    if(!editor->toolbar().has(p)) return 0;
                }
                Tool result=editor->down(p,msg==WM_LBUTTONDBLCLK);
                if(editor->drag!=Editor::Idle) SetCapture(window);
                apply(window,result);
            }
            return 0;
        case WM_LBUTTONUP:
            if(editor){ editor->up(p);ReleaseCapture();InvalidateRect(window,nullptr,FALSE); }
            return 0;
        case WM_MOUSEMOVE:
            if(editor){
                auto dirty=editor->track(p);
                RECT r{dirty.x,dirty.y,dirty.right(),dirty.bottom()};
                if(!dirty.empty()) InvalidateRect(window,&r,FALSE);
                auto cursor=editor->clickable(p)?IDC_HAND:
                    editor->tool==Text && editor->crop.has(p)?IDC_IBEAM:
                    editor->tool==Move && editor->crop.has(p)?IDC_SIZEALL:IDC_CROSS;
                SetCursor(LoadCursor(nullptr,cursor));
            }
            return 0;
        case WM_RBUTTONDOWN:
            if(textInput){ endText(window,false); return 0; }
            [[fallthrough]];
        case WM_DISPLAYCHANGE:
            if(editor) finish(window);
            return 0;
        case WM_KEYDOWN:
            if(editor && !(lp&(1<<30))){
                if(wp>'Z') return 0;
                if(wp==VK_SPACE) editor->hidden=true;
                apply(window,editor->key(wp>='A' && wp<='Z'?int(wp)+32:int(wp),GetKeyState(VK_CONTROL)<0));
            }
            return 0;
        case WM_KEYUP:
            if(editor && wp==VK_SPACE){editor->hidden=false;InvalidateRect(window,nullptr,FALSE);}
            return 0;
        case WM_CLOSE: if(editor) finish(window);else DestroyWindow(window);return 0;
        case WM_DESTROY:
            if(shortcutId) UnregisterHotKey(window,shortcutId);
            Shell_NotifyIcon(NIM_DELETE,&tray);
            releaseBuffer();
            PostQuitMessage(0);return 0;
    }
    return DefWindowProc(window,msg,wp,lp);
}
} // namespace

int WINAPI WinMain(HINSTANCE instance,HINSTANCE,LPSTR,int){
    SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
    HWND other=FindWindow(L"FangYinCaptureWindow",nullptr);
    if(other){PostMessage(other,WM_HOTKEY,1,0);return 0;}
    ULONG_PTR token;
    gp::GdiplusStartupInput input;
    if(gp::GdiplusStartup(&token,&input,nullptr)!=gp::Ok) return 1;
    WNDCLASS wc{};
    wc.style=CS_DBLCLKS;
    wc.hInstance=instance;
    wc.lpszClassName=L"FangYinCaptureWindow";
    wc.lpfnWndProc=process;
    wc.hIcon=LoadIcon(instance,MAKEINTRESOURCE(1));
    RegisterClass(&wc);
    HWND window=CreateWindowEx(WS_EX_TOPMOST|WS_EX_TOOLWINDOW,wc.lpszClassName,L"Kaca",
        WS_POPUP|WS_CLIPCHILDREN,0,0,0,0,nullptr,nullptr,instance,nullptr);
    if(!window) return 1;
    DWORD stored=0,bytes=sizeof(stored);
    if(RegGetValueW(HKEY_CURRENT_USER,prefKey,L"CaptureShortcut",RRF_RT_REG_DWORD,nullptr,&stored,&bytes)==ERROR_SUCCESS)
        shortcut=Shortcut::decode(int(stored),7);
    bindShortcut(window,shortcut,false);
    tray.cbSize=sizeof(tray);
    tray.hWnd=window;
    tray.uID=1;
    tray.uFlags=NIF_ICON|NIF_TIP|NIF_MESSAGE;
    tray.hIcon=wc.hIcon;
    tray.uCallbackMessage=trayMsg;
    updateTip();
    Shell_NotifyIcon(NIM_ADD,&tray);
    menu(window);
    MSG msg;
    while(GetMessage(&msg,nullptr,0,0)>0){
        if(settingsWindow && (msg.hwnd==settingsWindow || IsChild(settingsWindow,msg.hwnd))){
            if(recordKey(msg) || IsDialogMessage(settingsWindow,&msg)) continue;
        }
        if(textInput && msg.hwnd==textInput && msg.message==WM_KEYDOWN){
            if(msg.wParam==VK_RETURN || msg.wParam==VK_ESCAPE){
                endText(window,msg.wParam==VK_RETURN);
                continue;
            }
            if(msg.wParam=='A' && GetKeyState(VK_CONTROL)<0){
                SendMessage(textInput,EM_SETSEL,0,-1);
                continue;
            }
        }
        TranslateMessage(&msg);
        DispatchMessage(&msg);
    }
    gp::GdiplusShutdown(token);
    return 0;
}
