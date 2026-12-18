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
bool editingShortcut=false;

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
void selectShortcut(HWND dialog,Shortcut value){
    for(int i=0;i<3;++i) CheckDlgButton(dialog,201+i,(value.modifiers&(1<<i))?BST_CHECKED:BST_UNCHECKED);
    SendDlgItemMessage(dialog,204,CB_SETCURSEL,value.key,0);
}
INT_PTR CALLBACK shortcutDialog(HWND dialog,UINT msg,WPARAM wp,LPARAM){
    if(msg==WM_INITDIALOG){
        for(int i=0;i<Shortcut::count;++i){
            auto label=Shortcut{0,i}.keyName();
            std::wstring name(label.begin(),label.end());
            SendDlgItemMessage(dialog,204,CB_ADDSTRING,0,reinterpret_cast<LPARAM>(name.c_str()));
        }
        selectShortcut(dialog,shortcut);
        return TRUE;
    }
    if(msg!=WM_COMMAND) return FALSE;
    switch(LOWORD(wp)){
        case 206:
            selectShortcut(dialog,Shortcut{});
            SetDlgItemText(dialog,205,L"默认组合为 Ctrl + Shift + X，点保存生效。");
            return TRUE;
        case IDOK:{
            Shortcut value{0,int(SendDlgItemMessage(dialog,204,CB_GETCURSEL,0,0))};
            for(int i=0;i<3;++i) if(IsDlgButtonChecked(dialog,201+i)==BST_CHECKED) value.modifiers|=1<<i;
            if(!value.valid(7)){
                SetDlgItemText(dialog,205,L"字母和数字需搭配 Ctrl 或 Alt。");
            } else if(!bindShortcut(GetParent(dialog),value,true)){
                SetDlgItemText(dialog,205,L"组合已占用或无法保存，请换一组。原设置已保留。");
            } else {
                updateTip();
                Shell_NotifyIcon(NIM_MODIFY,&tray);
                EndDialog(dialog,IDOK);
            }
            return TRUE;
        }
        case IDCANCEL: EndDialog(dialog,IDCANCEL); return TRUE;
    }
    return FALSE;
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
    if(t==Cancel){ finish(window); return; }
    if(t==Copy && editor->prepareCopy()){
        if(copyImage(window,editor->flat,editor->report.tiles || editor->report.solids)){finish(window);return;}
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
    AppendMenu(popup,MF_GRAYED,0,L"拖选区域，回车复制，Ctrl + V 粘贴");
    AppendMenu(popup,MF_GRAYED,0,L"R 矩形    L 直线    M 马赛克    S 实色");
    AppendMenu(popup,MF_GRAYED,0,L"选区后按 P 设置遮挡范围和复制保护");
    AppendMenu(popup,MF_GRAYED,0,L"左键截图，右键菜单");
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
        editingShortcut=true;
        DialogBox(GetModuleHandle(nullptr),MAKEINTRESOURCE(101),window,shortcutDialog);
        editingShortcut=false;
    }
}
LRESULT CALLBACK process(HWND window,UINT msg,WPARAM wp,LPARAM lp){
    static const UINT restart=RegisterWindowMessage(L"TaskbarCreated");
    Point p{GET_X_LPARAM(lp),GET_Y_LPARAM(lp)};
    if(restart && msg==restart){Shell_NotifyIcon(NIM_ADD,&tray);return 0;}
    switch(msg){
        case WM_HOTKEY:
            if(editingShortcut) return 0;
            if(!editor) previous=GetForegroundWindow();
            start(window); return 0;
        case trayMsg:
            if(editor || editingShortcut) return 0;
            if(lp==WM_LBUTTONUP){previous=GetForegroundWindow();SetTimer(window,1,100,nullptr);}
            if(lp==WM_RBUTTONUP) menu(window);
            return 0;
        case WM_TIMER: KillTimer(window,wp); start(window);return 0;
        case WM_ERASEBKGND: return 1;
        case WM_PAINT:{
            PAINTSTRUCT ps;
            auto dc=BeginPaint(window,&ps);
            if(editor){
                { WinCanvas canvas(buffer);draw(canvas,*editor); }
                BitBlt(dc,0,0,editor->screen.w,editor->screen.h,buffer,0,0,SRCCOPY);
            }
            EndPaint(window,&ps); return 0;
        }
        case WM_LBUTTONDOWN: case WM_LBUTTONDBLCLK:
            if(editor){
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
                auto hover=editor->hit(editor->pointer);
                editor->motion(p);
                if(editor->drag!=Editor::Idle || hover!=editor->hit(p)) InvalidateRect(window,nullptr,FALSE);
                auto cursor=editor->clickable(p)?IDC_HAND:
                    editor->tool==Move && editor->crop.has(p)?IDC_SIZEALL:IDC_CROSS;
                SetCursor(LoadCursor(nullptr,cursor));
            }
            return 0;
        case WM_RBUTTONDOWN: case WM_DISPLAYCHANGE:
            if(editor) finish(window);
            return 0;
        case WM_KEYDOWN:
            if(editor && !(lp&(1<<30))){
                if(wp>'Z') return 0;
                if(wp==VK_SPACE) editor->hidden=true;
                apply(window,editor->key(wp>='A' && wp<='Z'?int(wp)+32:int(wp)));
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
        WS_POPUP,0,0,0,0,nullptr,nullptr,instance,nullptr);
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
    while(GetMessage(&msg,nullptr,0,0)>0){TranslateMessage(&msg);DispatchMessage(&msg);}
    gp::GdiplusShutdown(token);
    return 0;
}
