#pragma once
#include "settings.hpp"
#include "panel_art.hpp"
#include <dwmapi.h>
#include <windowsx.h>
#include <vector>
namespace gd {
constexpr UINT actionMessage=WM_APP+20;
enum Action { showPanel=1,toggleGravity,replay,quitApp,applySettings };
struct Panel {
    static constexpr int width=884,height=596;
    enum { home=10,physics,guide,about,mini,hide,reset,windows,firstProfile=20,slider=30 };
    HWND hwnd{},ctrl{};
    Settings settings=Settings::load();
    bool enabled=false,saved=true,hotkey=false;
    int count=0,page=home,hover=0,pressed=0,focus=0;
    float scale=1;
    ULONG_PTR token=0;
    struct Area{int id;Gdiplus::RectF rect;};
    std::vector<Area> areas;
    void add(int id,float x,float y,float w,float h){areas.push_back({id,{x,y,w,h}});}
    int hit(float x,float y)const{
        for(auto& a:areas)if(a.rect.Contains(x,y))return a.id;
        return 0;
    }
    void redraw(){if(hwnd)InvalidateRect(hwnd,nullptr,FALSE);}
    void update(bool on,int amount,bool shortcut){
        if(on==enabled && amount==count && hotkey==shortcut)return;
        count=amount;enabled=on;hotkey=shortcut;redraw();
    }
    bool over(int id)const{return hover==id || pressed==id;}
    void button(art::Paint& p,int id,const wchar_t* text,float x,float y,float w,bool primary=false){
        using namespace art;
        add(id,x,y,w,38);
        if(primary)p.box(x,y,w,38,9,over(id)?0x284bda:accent);
        else p.box(x,y,w,38,9,over(id)?0xf1f5ff:0xffffff,0xdce3ef);
        if(id==replay)p.symbol(0xe72c,x+23,y+19,15,primary?0xffffff:ink);
        p.label(text,x+(id==replay?14:0),y,w-(id==replay?14:0),38,14,primary?0xffffff:ink,true,1);
    }
    void overview(art::Paint& p){
        using namespace art;
        p.grad(228,102,622,178,18,0xf0f5ff,0xd5e1ff,12);
        p.scene(574,107);
        p.label(L"重力模式",253,128,118,31,23,ink,true);
        add(toggleGravity,251,124,170,42);
        p.box(366,133,43,23,11.5f,enabled?(over(toggleGravity)?0x284bdc:accent):0xa5b0c5);
        p.dot(enabled?397:378,144.5f,8.5f,0xffffff);
        std::wstring status=enabled?L"已开启  ·  "+std::to_wstring(count)+L" 个桌面图标":L"已关闭  ·  当前使用系统桌面";
        p.label(status,253,164,315,24,14,0x536686);
        if(enabled)button(p,replay,L"重新下落",254,209,122,true);
        else button(p,toggleGravity,L"开启重力",254,209,112,true);
        p.label(L"物理预设",227,310,119,28,18,ink,true);
        if(settings.selected()<0)p.label(L"自定义",320,310,100,28,13,accent);
        add(physics,730,302,122,44);
        p.label(L"调整参数",733,309,90,28,14,over(physics)?0x203eb8:accent,false,2);
        p.symbol(0xe76c,841,324,12,accent);
        const wchar_t* title[]={L"轻盈",L"标准",L"厚重"};
        const wchar_t* sub[]={L"下落轻缓，弹跳更高",L"平衡重力与弹性",L"下落迅速，更快落稳"};
        for(int i=0;i<3;i++){
            int id=firstProfile+i;float x=228+i*212.f;
            bool chosen=i==settings.selected();
            add(id,x,354,198,112);
            p.box(x,354,198,112,13,chosen?0xf3f6ff:(over(id)?0xf8faff:0xffffff),
                chosen?accent:(over(id)?0xbcccf8:line),chosen?1.7f:1);
            p.preset(i,x+37,390);
            p.label(title[i],x+65,373,76,32,16,ink,true);
            if(chosen){p.dot(x+174,379,9,accent);p.tick(x+174,379,0xffffff);}
            p.label(sub[i],x+16,418,175,27,13,muted);
        }
        bool on=settings.windowCollision;
        add(windows,228,487,622,80);
        p.box(228,487,622,80,13,over(windows)?0xeff4ff:0xf6f8fc);
        p.box(246,507,40,40,11,0xe4edff);
        p.box(256,519,20,16,3,0xe4edff,accent,1.7f);
        p.stroke(257,524,275,524,accent);
        p.label(L"窗口碰撞",301,500,210,28,16,ink,true);
        p.label(L"慢拖让图标滑动，快速挥动窗口可弹开图标",301,529,455,23,13,muted);
        p.box(785,515,43,23,11.5f,on?(over(windows)?0x284bdc:accent):0xa5b0c5);
        p.dot(on?816:797,526.5f,8.5f,0xffffff);
    }
    void tuning(art::Paint& p){
        using namespace art;
        button(p,reset,L"恢复默认",746,50,104);
        p.box(228,104,622,364,15,0xffffff,line);
        const wchar_t* title[]={L"重力强度",L"反弹强度",L"抛掷力度",L"投放等待时间"};
        const wchar_t* desc[]={L"控制图标下落的加速度",L"控制碰撞后的弹跳幅度",L"控制松手后图标的初速度",L"等待越久，越不易误触投放"};
        for(int i=0;i<4;i++){
            float y=149+91.f*i;
            if(i)p.stroke(251,y-45,827,y-45,line,1);
            p.label(title[i],250,y-28,190,30,16,ink,true);
            p.label(desc[i],250,y+2,234,24,13,muted);
            add(slider+i,473,y-22,272,44);
            float ratio=float(settings.value[i]-Settings::low[i])/(Settings::high[i]-Settings::low[i]);
            float x=484+250*ratio;
            p.stroke(484,y,734,y,0xe5eaf5,5);
            if(ratio>0)p.stroke(484,y,x,y,accent,5);
            p.dot(x,y,over(slider+i)?10:8,accent);p.dot(x,y,4,0xffffff);
            p.label(std::to_wstring(settings.value[i])+L"%",751,y-17,76,34,15,accent,true,2);
        }
        if(enabled)button(p,replay,L"重新下落",728,510,122,true);
        else button(p,toggleGravity,L"开启重力",728,510,122,true);
        int v=settings.value[3];
        std::wstring waits=L"应用 "+std::to_wstring(150*v/100)+L" ms     文件夹 "+std::to_wstring(220*v/100)+L" ms     回收站 "+std::to_wstring(300*v/100)+L" ms";
        p.label(waits,227,496,488,29,14,muted);
        p.label(saved?L"参数自动保存，重新下落可查看效果":L"当前设置未能保存，请检查账户权限",227,529,480,25,13,saved?muted:0xc0333d);
    }
    void help(art::Paint& p){
        using namespace art;
        const wchar_t* names[]={L"抓取与抛掷",L"只玩碰撞",L"精准投放",L"取消拖动",L"框选文件",L"退出重力模式"};
        const wchar_t* keys[]={L"左键拖动",L"中键拖动",L"空格 + 拖动",L"Esc",L"拖动空白处",hotkey?L"Ctrl + Alt + G":L"桌面右键"};
        const wchar_t* hints[]={L"松手甩出图标，途中可接住其他图标。",L"推开周围的图标，不会投放文件。",L"对准目标，提示变绿后先松左键。",L"松手前按 Esc，或移开目标取消投放。",L"选中多个图标后，右键访问文件菜单。",L"恢复系统桌面，主程序留在托盘。"};
        p.box(228,102,622,387,14,0xffffff,line);
        for(int i=0;i<6;i++){
            float y=134+i*64.5f;
            if(i)p.stroke(246,y-32,831,y-32,line,1);
            p.label(names[i],246,y-16,132,32,15,ink,true);
            p.label(hints[i],373,y-16,340,32,13,muted);
            p.box(718,y-15,114,30,6,0xf4f6fb,0xe6ebf2);
            p.label(keys[i],718,y-16,114,32,13,0x45526b,false,1);
        }
        p.label(L"投放会执行真实的文件操作。移入回收站前，请先核对目标。",227,513,615,36,14,muted);
    }
    void info(art::Paint& p){
        using namespace art;
        p.grad(228,102,622,155,16,0xf2f6ff,0xe0e8ff);
        p.label(L"GravityDesk",253,124,300,42,27,ink,true,0,L"Segoe UI");
        p.label(L"版本 1.0.0    ·    Windows x64",253,168,300,26,14,muted);
        p.label(L"让桌面图标下落、碰撞，再把它们抛起来。",253,201,495,28,14,ink);
        p.scene(577,96);
        p.label(L"后台运行",227,285,370,32,17,ink,true);
        p.label(L"关闭窗口会收起到托盘。点击托盘图标或再次运行程序即可打开主界面。",227,325,625,30,14,muted);
        p.label(L"使用透明画布直通透视，原生兼容 Wallpaper Engine 等动态壁纸与系统壁纸。",227,357,625,30,14,muted);
        p.stroke(228,426,850,426,line,1);
        p.label(L"退出 GravityDesk",227,455,350,30,16,ink,true);
        p.label(L"停止重力模拟并移除托盘图标，保留已保存的参数。",227,493,475,27,14,muted);
        button(p,quitApp,L"退出程序",741,466,109);
    }
void paint(HDC dc){
        using namespace art;
        RECT r{};GetClientRect(hwnd,&r);
        if(!r.right || !r.bottom)return;
        HDC mem=CreateCompatibleDC(dc);
        HBITMAP bmp=CreateCompatibleBitmap(dc,r.right,r.bottom);
        auto old=SelectObject(mem,bmp);
        {
            Graphics g(mem);g.Clear(rgb(0xffffff));
            g.SetSmoothingMode(SmoothingModeAntiAlias);
            g.SetTextRenderingHint(TextRenderingHintAntiAliasGridFit);
            g.ScaleTransform(scale,scale);
            Paint p{g};areas.clear();
            SolidBrush side(rgb(0xf6f8fc));g.FillRectangle(&side,0,0,193,height);
            p.stroke(193,0,193,height,line,1);
            auto icon=LoadIconW(GetModuleHandleW(nullptr),MAKEINTRESOURCEW(1));
            if(icon){Gdiplus::Bitmap logo(icon);g.DrawImage(&logo,19,24,32,32);}
            p.label(L"GravityDesk",57,19,133,40,18,ink,true,0,L"Segoe UI");
            const wchar_t* names[]={L"桌面概览",L"物理参数",L"操作指南",L"关于"};
            const wchar_t glyph[]={0xe80f,0xe9e9,0xe82d,0xe946};
            for(int i=0;i<4;i++){
                float y=i==3?538:95+i*53.f;
                int id=home+i;
                add(id,13,y,167,44);
                if(page==id||over(id))p.box(13,y,167,44,10,page==id?0xe5edff:0xedf1f8);
                auto color=page==id?accent:0x536079;
                p.symbol(glyph[i],37,y+22,18,color);
                p.label(names[i],56,y,111,44,15,color,page==id);
            }
            p.label(L"v1.0.0",100,538,61,44,12,0x8290a7,false,2);
            p.label(names[page-home],226,43,336,46,25,ink,true);
            add(mini,796,0,44,38);add(hide,840,0,44,38);
            if(over(mini))p.box(796,0,44,38,3,0xf0f3f9);
            if(over(hide))p.box(840,0,44,38,3,0xd84049);
            p.stroke(813,19,823,19,muted,1.3f);
            unsigned c=over(hide)?0xffffff:muted;
            p.stroke(857,14,867,24,c,1.4f);p.stroke(857,24,867,14,c,1.4f);
            if(page==home)overview(p);
            if(page==physics)tuning(p);
            if(page==guide)help(p);
            if(page==about)info(p);
            if(focus)for(auto& a:areas)if(a.id==focus){
                auto t=a.rect;p.box(t.X+2,t.Y+2,t.Width-4,t.Height-4,7,0,0x6786fa,1,0);break;
            }
            if(!saved && page!=physics)p.label(L"参数未保存",590,47,248,35,14,0xc0333d,false,2);
        }
        BitBlt(dc,0,0,r.right,r.bottom,mem,0,0,SRCCOPY);
        SelectObject(mem,old);DeleteObject(bmp);DeleteDC(mem);
    }
    void changed(bool commit){
        if(commit)saved=settings.save();
        PostMessageW(ctrl,actionMessage,applySettings,0);
        redraw();
    }
    void adjust(int id,float x){
        int i=id-slider;
        float v=Settings::low[i]+std::clamp((x-484)/250,0.f,1.f)*(Settings::high[i]-Settings::low[i]);
        int n=int(std::round(v/5))*5;
        if(settings.value[i]!=n){settings.value[i]=n;changed(false);}
    }
    void click(int id){
        if(id>=home && id<=about){page=id;focus=hover=0;redraw();UpdateWindow(hwnd);}
        else if(id==mini)ShowWindow(hwnd,SW_MINIMIZE);
        else if(id==hide)ShowWindow(hwnd,SW_HIDE);
        else if(id>=firstProfile && id<firstProfile+3){settings.setProfile(id-firstProfile);changed(true);}
        else if(id==windows){settings.windowCollision=!settings.windowCollision;changed(true);}
        else if(id==reset){settings.value=Settings{}.value;changed(true);}
        else if(id==toggleGravity || id==replay || id==quitApp)PostMessageW(ctrl,actionMessage,id,0);
    }
    void key(WPARAM k){
        if(k==VK_ESCAPE){click(hide);return;}
        if(k==VK_TAB){
            std::vector<int> order;
            for(auto& a:areas)if(std::find(order.begin(),order.end(),a.id)==order.end())order.push_back(a.id);
            if(order.empty())return;
            int i=int(std::find(order.begin(),order.end(),focus)-order.begin()),n=int(order.size());
            focus=order[(i==n?0:i+(GetKeyState(VK_SHIFT)<0?n-1:1))%n];redraw();
        }
        if(focus>=slider && (k==VK_LEFT || k==VK_RIGHT)){
            auto& v=settings.value[focus-slider];v+=k==VK_LEFT?-5:5;settings.validate();changed(true);
        }
        if(k==VK_RETURN || k==VK_SPACE)click(focus);
    }
    static LRESULT CALLBACK proc(HWND h,UINT msg,WPARAM wp,LPARAM lp){
        auto p=reinterpret_cast<Panel*>(GetWindowLongPtrW(h,GWLP_USERDATA));
        if(msg==WM_NCCREATE){
            p=static_cast<Panel*>(reinterpret_cast<CREATESTRUCTW*>(lp)->lpCreateParams);
            SetWindowLongPtrW(h,GWLP_USERDATA,LONG_PTR(p));p->hwnd=h;
        }
        if(!p)return DefWindowProcW(h,msg,wp,lp);
        float x=GET_X_LPARAM(lp)/p->scale,y=GET_Y_LPARAM(lp)/p->scale;
        switch(msg){
        case WM_ERASEBKGND:return 1;
        case WM_PRINTCLIENT:p->paint(HDC(wp));return 0;
        case WM_PAINT:{PAINTSTRUCT ps{};auto dc=BeginPaint(h,&ps);p->paint(dc);EndPaint(h,&ps);return 0;}
        case WM_NCHITTEST:{
            POINT pt{GET_X_LPARAM(lp),GET_Y_LPARAM(lp)};ScreenToClient(h,&pt);
            if(pt.y<41*p->scale && pt.x<796*p->scale)return HTCAPTION;
            return HTCLIENT;
        }
        case WM_WINDOWPOSCHANGED:
            // The system runs its own message loop during a caption drag.
            if(p->ctrl && p->enabled && p->settings.windowCollision)
                PostMessageW(p->ctrl,WM_TIMER,1,0);
            break;
        case WM_DPICHANGED:{
            auto r=(RECT*)lp;p->size(HIWORD(wp),r->left,r->top);return 0;
        }
        case WM_MOUSEMOVE:{
            if(p->pressed>=slider){p->adjust(p->pressed,x);return 0;}
            TRACKMOUSEEVENT t{sizeof(t),TME_LEAVE,h,0};TrackMouseEvent(&t);
            int id=p->hit(x,y);
            if(p->hover!=id){p->hover=id;p->redraw();}
            SetCursor(LoadCursorW(nullptr,id?IDC_HAND:IDC_ARROW));return 0;
        }
        case WM_MOUSELEAVE:p->hover=0;p->redraw();return 0;
        case WM_LBUTTONDOWN:
            p->focus=0;p->pressed=p->hit(x,y);
            if(p->pressed)SetCapture(h);
            if(p->pressed>=slider)p->adjust(p->pressed,x);
            p->redraw();return 0;
        case WM_CAPTURECHANGED:
            if(p->pressed>=slider)p->changed(true);
            p->pressed=0;p->redraw();return 0;
        case WM_LBUTTONUP:{
            int id=p->pressed;p->pressed=0;
            if(GetCapture()==h)ReleaseCapture();
            if(id>=slider){p->adjust(id,x);p->changed(true);}
            else if(id && id==p->hit(x,y))p->click(id);
            p->redraw();return 0;
        }
        case WM_KEYDOWN:p->key(wp);return 0;
        case WM_CLOSE:p->click(hide);return 0;
        }
        return DefWindowProcW(h,msg,wp,lp);
    }
    void size(UINT dpi,int x,int y,bool center=false){
        MONITORINFO info{sizeof(info)};
        GetMonitorInfoW(MonitorFromPoint({x,y},MONITOR_DEFAULTTONEAREST),&info);
        auto r=info.rcWork;
        scale=std::min({dpi/96.f,(r.right-r.left-24.f)/width,(r.bottom-r.top-24.f)/height});
        int w=int(width*scale),h=int(height*scale);
        if(center){x=(r.left+r.right-w)/2;y=(r.top+r.bottom-h)/2;}
        SetWindowPos(hwnd,nullptr,std::clamp<int>(x,r.left,r.right-w),std::clamp<int>(y,r.top,r.bottom-h),
            w,h,SWP_NOZORDER|SWP_NOACTIVATE);
        redraw();
    }
    void open(HWND owner){
        if(!hwnd){
            ctrl=owner;
            Gdiplus::GdiplusStartupInput init;
            if(Gdiplus::GdiplusStartup(&token,&init,nullptr)!=Gdiplus::Ok)throw E_FAIL;
            WNDCLASSW wc{};wc.lpfnWndProc=proc;wc.lpszClassName=L"GravityDesk.Panel";
            wc.hInstance=GetModuleHandleW(nullptr);wc.hCursor=LoadCursorW(nullptr,IDC_ARROW);
            wc.hIcon=LoadIconW(wc.hInstance,MAKEINTRESOURCEW(1));
            if(!RegisterClassW(&wc) && GetLastError()!=ERROR_CLASS_ALREADY_EXISTS)throw HRESULT_FROM_WIN32(GetLastError());
            POINT pt{};GetCursorPos(&pt);
            hwnd=CreateWindowExW(WS_EX_APPWINDOW,wc.lpszClassName,L"GravityDesk",WS_POPUP|WS_SYSMENU|WS_MINIMIZEBOX,
                pt.x,pt.y,width,height,nullptr,nullptr,wc.hInstance,this);
            if(!hwnd)throw HRESULT_FROM_WIN32(GetLastError());
            size(GetDpiForWindow(hwnd),pt.x,pt.y,true);
            DWORD round=2;DwmSetWindowAttribute(hwnd,33,&round,sizeof(round));
            MARGINS margins{1,1,1,1};DwmExtendFrameIntoClientArea(hwnd,&margins);
        }
        ShowWindow(hwnd,IsIconic(hwnd)?SW_RESTORE:SW_SHOW);SetForegroundWindow(hwnd);UpdateWindow(hwnd);
    }
    ~Panel(){if(hwnd)DestroyWindow(hwnd);if(token)Gdiplus::GdiplusShutdown(token);}
};
}
