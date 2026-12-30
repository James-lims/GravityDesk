#pragma once
#include "layout.hpp"
#include "context.hpp"
#include "wallpaper.hpp"
#include <d2d1_1.h>
#include <d3d11.h>
#include <dxgi1_2.h>
#include <dcomp.h>
#include <dwrite.h>
#include <wincodec.h>
#include <dwmapi.h>

namespace gd {
using namespace D2D1;
using namespace gravity;
struct Display { RECT frame, work; };
inline BOOL CALLBACK monitorProc(HMONITOR mon,HDC,LPRECT,LPARAM data) {
    MONITORINFO info{sizeof(info)};
    if(GetMonitorInfoW(mon,&info))
        reinterpret_cast<std::vector<Display>*>(data)->push_back({info.rcMonitor,info.rcWork});
    return TRUE;
}

struct MotionLayer {
    ComPtr<ID2D1Factory1> d2;
    ComPtr<IWICImagingFactory> wic;
    ComPtr<IDWriteFactory> write;
    ComPtr<IDWriteTextFormat> font;
    // DirectComposition transparent GPU pass-through pipeline (zero wallpaper capture).
    bool transparent=false;
    ComPtr<ID3D11Device> d3d;
    ComPtr<ID2D1Device> d2dev;
    ComPtr<ID2D1DeviceContext> dc;
    ComPtr<IDXGISwapChain1> swap;
    ComPtr<IDCompositionDevice> dcomp;
    ComPtr<IDCompositionTarget> compTarget;
    ComPtr<IDCompositionVisual> compVisual;
    ComPtr<ID2D1Bitmap1> swapTarget;
    // Opaque fallback pipeline when DirectComposition is unavailable.
    ComPtr<ID2D1HwndRenderTarget> canvas;
    ComPtr<ID2D1SolidColorBrush> brush;
    struct Tile { ComPtr<ID2D1Bitmap> image; };
    std::map<std::wstring,Tile> tiles;
    std::vector<ID2D1Bitmap*> icons;
    struct Background {
        D2D1_RECT_F clip,dest;
        ComPtr<ID2D1Bitmap> image;
    };
    std::vector<Background> papers;
    std::vector<Display> displays;
    POINT origin{};
    D2D1_COLOR_F solid=ColorF(0x203349);
    float scale=1;
    int iconSize=48;
    float line=20;
    D2D1_RECT_F local(RECT r) const {
        return RectF(float(r.left-origin.x),float(r.top-origin.y),float(r.right-origin.x),float(r.bottom-origin.y));
    }
    WallpaperWatch watcher;
    ID2D1RenderTarget* rt() const {
        return transparent ? static_cast<ID2D1RenderTarget*>(dc.Get())
                           : static_cast<ID2D1RenderTarget*>(canvas.Get());
    }
    void applyWallpaper(const Wallpaper& source){
        if(transparent)return;
        std::vector<Background> ready;
        auto mode=source.mode;
        for(const auto& m:source.monitors){
            if(m.pixels.empty())continue;
            ComPtr<ID2D1Bitmap> bmp;
            auto props=BitmapProperties(PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM,D2D1_ALPHA_MODE_PREMULTIPLIED));
            check(canvas->CreateBitmap(SizeU(m.width,m.height),m.pixels.data(),4*m.width,props,&bmp));
            auto bounds=canvas->GetSize();
            auto clip=mode==DWPOS_SPAN?RectF(0,0,bounds.width,bounds.height):local(m.rect);
            auto size=bmp->GetSize();
            float w=clip.right-clip.left,h=clip.bottom-clip.top;
            float x=w/size.width,y=h/size.height;
            if(mode==DWPOS_TILE) {
                ready.push_back({clip,clip,bmp});
                continue;
            }
            if(mode==DWPOS_CENTER) x=y=1;
            else if(mode==DWPOS_FIT) x=y=std::min(x,y);
            else if(mode!=DWPOS_STRETCH) x=y=std::max(x,y);
            float a=clip.left+(w-size.width*x)/2,b=clip.top+(h-size.height*y)/2;
            ready.push_back({clip,RectF(a,b,a+size.width*x,b+size.height*y),bmp});
        }
        papers.swap(ready);
        auto rgb=source.rgb;
        solid=ColorF(GetRValue(rgb)/255.f,GetGValue(rgb)/255.f,GetBValue(rgb)/255.f);
        tiled=mode==DWPOS_TILE;dirty=true;
    }
    void refreshWallpaper(){
        if(transparent)return;
        if(auto update=watcher.take()){
            try{applyWallpaper(*update);}catch(HRESULT){ /* retain the old canvas */ }
        }
    }
    bool tiled=false;
    ComPtr<ID2D1Bitmap> shellIcon(const Entry& e) {
        ComPtr<IShellItemImageFactory> factory;
        ComPtr<IWICBitmap> source;
        HBITMAP bitmap=nullptr;
        if(SUCCEEDED(SHCreateItemFromIDList(e.id.get(),IID_PPV_ARGS(&factory))) &&
           (SUCCEEDED(factory->GetImage({iconSize,iconSize},SIIGBF_INCACHEONLY,&bitmap)) ||
            SUCCEEDED(factory->GetImage({iconSize,iconSize},SIIGBF_ICONONLY,&bitmap))) && bitmap) {
            wic->CreateBitmapFromHBITMAP(bitmap,nullptr,WICBitmapUsePremultipliedAlpha,&source);
            DeleteObject(bitmap);
        }
        if(!source) {
            SHFILEINFOW info{};
            SHGetFileInfoW(reinterpret_cast<LPCWSTR>(e.id.get()),0,&info,sizeof(info),SHGFI_PIDL|SHGFI_ICON);
            HICON icon=info.hIcon?info.hIcon:LoadIconW(nullptr,IDI_APPLICATION);
            auto hr=wic->CreateBitmapFromHICON(icon,&source);
            if(info.hIcon) DestroyIcon(info.hIcon);
            check(hr);
        }
        ComPtr<IWICFormatConverter> converted;
        check(wic->CreateFormatConverter(&converted));
        check(converted->Initialize(source.Get(),GUID_WICPixelFormat32bppPBGRA,
            WICBitmapDitherTypeNone,nullptr,0,WICBitmapPaletteTypeCustom));
        ComPtr<ID2D1Bitmap> out;
        check(rt()->CreateBitmapFromWicBitmap(converted.Get(),&out));
        return out;
    }
    void initCommon(const Desktop& d) {
        origin={}; ClientToScreen(d.list,&origin);
        scale=GetDpiForWindow(d.list)/96.f;
        line=std::round(20*scale);
        iconSize=d.size;
        displays.clear();
        EnumDisplayMonitors(nullptr,nullptr,monitorProc,reinterpret_cast<LPARAM>(&displays));
        if(displays.empty()) throw E_HANDLE;
        check(D2D1CreateFactory(D2D1_FACTORY_TYPE_SINGLE_THREADED,__uuidof(ID2D1Factory1),
            reinterpret_cast<void**>(d2.GetAddressOf())));
        check(CoCreateInstance(CLSID_WICImagingFactory,nullptr,CLSCTX_INPROC_SERVER,IID_PPV_ARGS(&wic)));
        check(DWriteCreateFactory(DWRITE_FACTORY_TYPE_SHARED,__uuidof(IDWriteFactory),reinterpret_cast<IUnknown**>(write.GetAddressOf())));
        check(write->CreateTextFormat(L"Microsoft YaHei UI",nullptr,DWRITE_FONT_WEIGHT_NORMAL,
            DWRITE_FONT_STYLE_NORMAL,DWRITE_FONT_STRETCH_NORMAL,12*scale,L"zh-cn",&font));
        font->SetTextAlignment(DWRITE_TEXT_ALIGNMENT_CENTER);
        font->SetParagraphAlignment(DWRITE_PARAGRAPH_ALIGNMENT_NEAR);
        font->SetWordWrapping(DWRITE_WORD_WRAPPING_CHARACTER);
        ComPtr<IDWriteInlineObject> sign;
        check(write->CreateEllipsisTrimmingSign(font.Get(),&sign));
        DWRITE_TRIMMING trim{DWRITE_TRIMMING_GRANULARITY_CHARACTER,0,0};
        font->SetTrimming(&trim,sign.Get());
    }
    bool tryInitDComp(HWND win,const Desktop& d){
        try{
            UINT flags=D3D11_CREATE_DEVICE_BGRA_SUPPORT;
            check(D3D11CreateDevice(nullptr,D3D_DRIVER_TYPE_HARDWARE,nullptr,flags,nullptr,0,
                D3D11_SDK_VERSION,&d3d,nullptr,nullptr));
            ComPtr<IDXGIDevice> dxgi;check(d3d.As(&dxgi));
            check(d2->CreateDevice(dxgi.Get(),&d2dev));
            check(d2dev->CreateDeviceContext(D2D1_DEVICE_CONTEXT_OPTIONS_NONE,&dc));
            dc->SetDpi(96.f,96.f);
            ComPtr<IDXGIAdapter> adapter;check(dxgi->GetAdapter(&adapter));
            ComPtr<IDXGIFactory2> factory;check(adapter->GetParent(IID_PPV_ARGS(&factory)));
            DXGI_SWAP_CHAIN_DESC1 scd{};
            scd.Width=std::max<LONG>(1,d.bounds.right);
            scd.Height=std::max<LONG>(1,d.bounds.bottom);
            scd.Format=DXGI_FORMAT_B8G8R8A8_UNORM;
            scd.SampleDesc.Count=1;
            scd.BufferUsage=DXGI_USAGE_RENDER_TARGET_OUTPUT;
            scd.BufferCount=2;
            scd.SwapEffect=DXGI_SWAP_EFFECT_FLIP_SEQUENTIAL;
            scd.AlphaMode=DXGI_ALPHA_MODE_PREMULTIPLIED;
            check(factory->CreateSwapChainForComposition(dxgi.Get(),&scd,nullptr,&swap));
            check(DCompositionCreateDevice(dxgi.Get(),IID_PPV_ARGS(&dcomp)));
            check(dcomp->CreateTargetForHwnd(win,TRUE,&compTarget));
            check(dcomp->CreateVisual(&compVisual));
            check(compVisual->SetContent(swap.Get()));
            check(compTarget->SetRoot(compVisual.Get()));
            check(dcomp->Commit());
            ComPtr<IDXGISurface> surface;check(swap->GetBuffer(0,IID_PPV_ARGS(&surface)));
            auto bp=BitmapProperties1(D2D1_BITMAP_OPTIONS_TARGET|D2D1_BITMAP_OPTIONS_CANNOT_DRAW,
                PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM,D2D1_ALPHA_MODE_PREMULTIPLIED));
            check(dc->CreateBitmapFromDxgiSurface(surface.Get(),&bp,&swapTarget));
            dc->SetTarget(swapTarget.Get());
            check(dc->CreateSolidColorBrush(ColorF(0xffffff),&brush));
            transparent=true;
            return true;
        }catch(HRESULT){
            brush.Reset();swapTarget.Reset();compVisual.Reset();compTarget.Reset();
            dcomp.Reset();swap.Reset();dc.Reset();d2dev.Reset();d3d.Reset();
            transparent=false;
            return false;
        }
    }
    void initOpaque(HWND win,const Desktop& d){
        auto props=RenderTargetProperties();
        props.dpiX=props.dpiY=96;
        check(d2->CreateHwndRenderTarget(props,HwndRenderTargetProperties(win,SizeU(d.bounds.right,d.bounds.bottom),
            D2D1_PRESENT_OPTIONS(D2D1_PRESENT_OPTIONS_IMMEDIATELY|D2D1_PRESENT_OPTIONS_RETAIN_CONTENTS)),&canvas));
        check(canvas->CreateSolidColorBrush(ColorF(0xffffff),&brush));
        Wallpaper key;
        try {
            auto source=Wallpaper::read();
            key=source;
            source.decode(wic.Get());applyWallpaper(source);
        }catch(HRESULT){key={};}
        watcher.start(std::move(key));
    }
    HWND hwnd{},listHwnd{},viewHwnd{},rootHwnd{};
    HANDLE guardProc{};
    bool listHidden=false;
    static constexpr UINT desktopChange=WM_APP+62;
    ULONG subscription=0;
    bool itemsChanged=false;
    Context context;
    bool dirty=true,boxing=false;
    RECT box{};
    Selection selected;
    std::vector<bool> marked;
    int hover=-1;
    float progress=0;
    int showCount=0;
    bool visible=false;
    using HandOff=void(*)(void*,HWND,UINT,WPARAM,LPARAM);
    HandOff handoff{};
    void* owner{};
    POINT cell{};
    unsigned frames=0;
    void startGuard(){
        if(guardProc || !listHwnd || !rootHwnd)return;
        wchar_t exe[MAX_PATH]{};
        if(!GetModuleFileNameW(nullptr,exe,MAX_PATH))return;
        auto* base=PathFindFileNameW(exe);
        if(!base || _wcsicmp(base,L"GravityDesk.exe")!=0)return;
        wchar_t cmd[MAX_PATH+96]{};
        swprintf_s(cmd,L"\"%ls\" --guard %lu %llx %llx",exe,GetCurrentProcessId(),
            (unsigned long long)reinterpret_cast<std::uintptr_t>(listHwnd),
            (unsigned long long)reinterpret_cast<std::uintptr_t>(rootHwnd));
        STARTUPINFOW si{sizeof(si)};
        PROCESS_INFORMATION pi{};
        if(CreateProcessW(exe,cmd,nullptr,nullptr,FALSE,CREATE_NO_WINDOW,nullptr,nullptr,&si,&pi)){
            CloseHandle(pi.hThread);
            guardProc=pi.hProcess;
        }
    }
    void stopGuard(){
        if(!guardProc)return;
        TerminateProcess(guardProc,0);
        CloseHandle(guardProc);
        guardProc=nullptr;
    }
    void restoreNativeList(){
        if(listHidden && listHwnd && IsWindow(listHwnd)){
            ShowWindow(listHwnd,SW_SHOW);
            if(rootHwnd && IsWindow(rootHwnd))
                RedrawWindow(rootHwnd,nullptr,nullptr,RDW_INVALIDATE|RDW_ERASE|RDW_UPDATENOW|RDW_ALLCHILDREN);
        }
        listHidden=false;
        stopGuard();
    }
    ~MotionLayer(){
        handoff=nullptr;
        if(subscription)SHChangeNotifyDeregister(subscription);
        if(hwnd && IsWindow(hwnd))DestroyWindow(hwnd);
        restoreNativeList();
    }
    static LRESULT CALLBACK proc(HWND h,UINT msg,WPARAM wp,LPARAM lp){
        auto* layer=reinterpret_cast<MotionLayer*>(GetWindowLongPtrW(h,GWLP_USERDATA));
        if(msg==WM_NCCREATE){
            layer=(MotionLayer*)reinterpret_cast<CREATESTRUCTW*>(lp)->lpCreateParams;
            SetWindowLongPtrW(h,GWLP_USERDATA,(LONG_PTR)layer);
        }
        if(msg==WM_ERASEBKGND)return 1;
        if(msg==desktopChange && layer){
            PIDLIST_ABSOLUTE* ids=nullptr;
            LONG event=0;
            auto lock=SHChangeNotification_Lock(reinterpret_cast<HANDLE>(wp),DWORD(lp),&ids,&event);
            if(lock){
                SHChangeNotification_Unlock(lock);
                layer->itemsChanged=true;
            }
            return 0;
        }
        if(msg==WM_PAINT){
            PAINTSTRUCT ps{};
            BeginPaint(h,&ps);
            if(layer)layer->dirty=true;
            EndPaint(h,&ps);
            return 0;
        }
        LRESULT result=0;
        if(layer && layer->context.route(msg,wp,lp,result))return result;
        if(layer && layer->handoff && (msg==WM_LBUTTONDOWN || msg==WM_RBUTTONDOWN || msg==WM_RBUTTONUP || msg==WM_MOUSELEAVE ||
                msg==WM_MBUTTONDOWN || msg==WM_MOUSEWHEEL || msg==WM_CONTEXTMENU ||
                msg==WM_LBUTTONUP || msg==WM_MOUSEMOVE || msg==WM_CANCELMODE ||
                msg==WM_CAPTURECHANGED || msg==WM_KEYDOWN)){
            layer->handoff(layer->owner,h,msg,wp,lp);
            return 0;
        }
        return DefWindowProcW(h,msg,wp,lp);
    }
    void create(const Desktop& d,void* host,HandOff fn){
        owner=host;handoff=fn;
        listHwnd=d.list;viewHwnd=d.view;rootHwnd=GetAncestor(d.list,GA_ROOT);
        initCommon(d);
        WNDCLASSW wc{};
        wc.hInstance=GetModuleHandleW(nullptr);
        wc.lpfnWndProc=proc;wc.lpszClassName=L"GravityDesk.Motion.3";
        wc.hCursor=LoadCursorW(nullptr,IDC_ARROW);
        if(!RegisterClassW(&wc) && GetLastError()!=ERROR_CLASS_ALREADY_EXISTS)
            throw HRESULT_FROM_WIN32(GetLastError());
        // Try DirectComposition pass-through child on WorkerW/Progman so live
        // wallpapers (e.g. Wallpaper Engine) shine straight through via DWM.
        POINT pos{0,0};
        if(rootHwnd)MapWindowPoints(d.list,rootHwnd,&pos,1);
        if(rootHwnd){
            hwnd=CreateWindowExW(WS_EX_NOREDIRECTIONBITMAP|WS_EX_NOPARENTNOTIFY,
                wc.lpszClassName,L"",WS_CHILD|WS_CLIPSIBLINGS,
                pos.x,pos.y,d.bounds.right,d.bounds.bottom,rootHwnd,nullptr,wc.hInstance,this);
            if(hwnd && !tryInitDComp(hwnd,d)){
                DestroyWindow(hwnd);hwnd=nullptr;
            }
        }
        if(!hwnd){
            hwnd=CreateWindowExW(WS_EX_NOPARENTNOTIFY,wc.lpszClassName,L"",WS_CHILD|WS_CLIPSIBLINGS,
                0,0,d.bounds.right,d.bounds.bottom,d.list,nullptr,wc.hInstance,this);
            if(!hwnd)throw HRESULT_FROM_WIN32(GetLastError());
            initOpaque(hwnd,d);
        }
        rebuild(d);
        PIDLIST_ABSOLUTE root=nullptr;
        if(SUCCEEDED(SHGetSpecialFolderLocation(nullptr,CSIDL_DESKTOP,&root))){
            Owned<ITEMIDLIST> desktop(root);
            SHChangeNotifyEntry entry{root,FALSE};
            subscription=SHChangeNotifyRegister(hwnd,SHCNRF_ShellLevel|SHCNRF_InterruptLevel|SHCNRF_NewDelivery,
                SHCNE_CREATE|SHCNE_DELETE|SHCNE_MKDIR|SHCNE_RMDIR|SHCNE_RENAMEITEM|SHCNE_RENAMEFOLDER,
                desktopChange,1,&entry);
        }
    }
    Tile rasterize(const Entry& e){
        auto pic=shellIcon(e);
        PWSTR name{};
        SHGetNameFromIDList(e.id.get(),SIGDN_NORMALDISPLAY,&name);
        Owned<wchar_t> label(name);
        ComPtr<ID2D1BitmapRenderTarget> surface;
        float width=float(cell.x),height=float(cell.y);
        check(rt()->CreateCompatibleRenderTarget(SizeF(width,height),&surface));
        ComPtr<ID2D1SolidColorBrush> ink;
        check(surface->CreateSolidColorBrush(ColorF(0x000000,.52f),&ink));
        surface->BeginDraw();
        surface->Clear(ColorF(0,0.f));
        surface->SetTextAntialiasMode(D2D1_TEXT_ANTIALIAS_MODE_GRAYSCALE);
        auto sz=pic->GetPixelSize();
        float k=iconSize/float(std::max(sz.width,sz.height));
        float x=std::floor((width-k*sz.width)*.5f);
        float y=2+std::floor((iconSize-k*sz.height)*.5f);
        surface->DrawBitmap(pic.Get(),RectF(x,y,x+sz.width*k,y+sz.height*k));
        if(name){
            ComPtr<IDWriteTextLayout> text;
            if(SUCCEEDED(write->CreateTextLayout(name,UINT(wcslen(name)),font.Get(),width-4,
                std::max(12.f,height-iconSize-6.f),&text))){
                float top=iconSize+4.f;
                for(auto offset:{Point2F(1,top+1),Point2F(3,top+1),Point2F(2,top+2),Point2F(2,top-1)})
                    surface->DrawTextLayout(offset,text.Get(),ink.Get(),D2D1_DRAW_TEXT_OPTIONS_CLIP);
                ink->SetColor(ColorF(0xffffff));
                surface->DrawTextLayout(Point2F(2,top),text.Get(),ink.Get(),D2D1_DRAW_TEXT_OPTIONS_CLIP);
            }
        }
        check(surface->EndDraw());
        Tile tile;
        check(surface->GetBitmap(&tile.image));
        return tile;
    }
    void rebuild(const Desktop& d){
        if(!same(cell,d.spacing) || iconSize!=d.size){tiles.clear();cell=d.spacing;iconSize=d.size;}
        icons.clear();
        std::map<std::wstring,Tile> current;
        for(auto& e:d.entries){
            auto it=tiles.find(e.key);
            Tile& tile=current[e.key];
            tile=it==tiles.end()?rasterize(e):std::move(it->second);
            icons.push_back(tile.image.Get());
        }
        tiles.swap(current);
        mark(d);
    }
    void mark(const Desktop& d){
        marked.clear();
        for(auto& e:d.entries)marked.push_back(selected.count(e.key)!=0);
        dirty=true;
    }
    void hide(){
        if(visible){
            visible=false;
            ShowWindow(hwnd,SW_HIDE);
        }
        restoreNativeList();
    }
    void draw(const World& w,float blend,const wchar_t* hint=nullptr,bool armed=false){
        if(icons.size()!=w.bodies.size())throw E_UNEXPECTED;
        auto* target=rt();
        target->BeginDraw();
        if(transparent){
            target->Clear(ColorF(0,0.f));
        }else{
            target->Clear(solid);
            for(auto& p:papers){
                target->PushAxisAlignedClip(p.clip,D2D1_ANTIALIAS_MODE_ALIASED);
                if(tiled){
                    auto sz=p.image->GetSize();
                    for(float y=p.clip.top;y<p.clip.bottom;y+=sz.height)
                        for(float x=p.clip.left;x<p.clip.right;x+=sz.width)
                            target->DrawBitmap(p.image.Get(),RectF(x,y,x+sz.width,y+sz.height));
                }else target->DrawBitmap(p.image.Get(),p.dest);
                target->PopAxisAlignedClip();
            }
        }
        for(int pass=0;pass<2;pass++) for(size_t i=0;i<icons.size();++i){
            const Body& b=w.bodies[i];
            if(b.pinned!=(pass==1))continue;
            float cx=b.sampled&&!b.resting?std::lerp(b.lastX,b.x,blend):b.x;
            cx+=b.offset;
            float cy=b.sampled&&!b.resting?std::lerp(b.lastY,b.y,blend):b.y;
            float x=cx-cell.x*.5f,y=cy-b.h*.5f;
            if(b.resting || b.delay>w.time){x=std::floor(x);y=std::round(y);}
            float tilt=std::clamp(b.vx/(b.w*1.5f),-6.f,6.f);
            float squash=b.impact*.105f;
            auto pivot=Point2F(cx,std::lerp(y+iconSize*.65f,cy+b.channelSide*b.h*.5f,std::min(1.f,b.flatten*8)));
            float zoom=b.pinned?1.09f:1.f;
            target->SetTransform(Matrix3x2F::Scale((zoom+squash)*(1-b.squeeze),(zoom-squash)*(1-b.flatten),pivot)*Matrix3x2F::Rotation(tilt,pivot));
            if(marked[i] || i==size_t(hover)){
                auto rect=RoundedRect(RectF(x+1,y+1,x+cell.x-1,y+cell.y-1),5,5);
                brush->SetColor(ColorF(0x8dcfff,marked[i]?.43f:.20f));
                target->FillRoundedRectangle(rect,brush.Get());
                brush->SetColor(ColorF(0xe7f5ff,.72f));
                target->DrawRoundedRectangle(rect,brush.Get(),1);
            }
            if(b.pinned){
                brush->SetColor(ColorF(0x15192b,.34f));
                target->FillRoundedRectangle(RoundedRect(RectF(x,y,x+cell.x,y+cell.y),9,9),brush.Get());
            }
            target->DrawBitmap(icons[i],RectF(x,y,x+cell.x,y+cell.y));
        }
        target->SetTransform(Matrix3x2F::Identity());
        if(boxing){
            auto rect=RectF(box.left,box.top,box.right,box.bottom);
            brush->SetColor(ColorF(0x3399ff,.24f));target->FillRectangle(rect,brush.Get());
            brush->SetColor(ColorF(0x4eaaff));target->DrawRectangle(rect,brush.Get());
        }
        if(hint && w.passThrough>=0){
            const Body& t=w.bodies[w.passThrough];
            float cy=t.y-t.h*.5f+iconSize*.5f+2,r=iconSize*.62f;
            brush->SetColor(ColorF(armed?0x73ffc7:0xffffff,.98f));
            target->DrawEllipse(Ellipse(Point2F(t.x,cy),r,r),brush.Get(),3*scale);
            float width=158*scale;
            float x=std::clamp(t.x-width*.5f,t.wall.left,std::max(t.wall.left,t.wall.right-width));
            float y=cy-r-41*scale;
            if(y<t.wall.top)y=cy+r+9*scale;
            auto card=RectF(x,y,x+width,y+30*scale);
            brush->SetColor(ColorF(armed?0x10654d:0x142039,.96f));
            target->FillRoundedRectangle(RoundedRect(card,8*scale,8*scale),brush.Get());
            brush->SetColor(ColorF(0x74ffcc));
            target->FillRectangle(RectF(card.left+5,card.bottom-3,card.left+5+(width-10)*progress,card.bottom-1),brush.Get());
            brush->SetColor(ColorF(0xffffff));card.top+=6*scale;
            target->DrawText(hint,UINT(wcslen(hint)),font.Get(),card,brush.Get());
        }
        check(target->EndDraw());
        if(transparent)check(swap->Present(0,0));
        if(!visible){
            if(transparent && listHwnd && IsWindow(listHwnd) && !listHidden){
                // Hide SysListView32 and flush WorkerW's redirection bitmap
                // BEFORE showing our WS_CLIPSIBLINGS child, otherwise WorkerW's
                // WS_CLIPCHILDREN prevents erasing stale native icons behind us.
                startGuard();
                ShowWindow(listHwnd,SW_HIDE);
                listHidden=true;
                if(viewHwnd && IsWindow(viewHwnd))
                    RedrawWindow(viewHwnd,nullptr,nullptr,RDW_INVALIDATE|RDW_ERASE|RDW_UPDATENOW);
                if(rootHwnd && IsWindow(rootHwnd))
                    RedrawWindow(rootHwnd,nullptr,nullptr,RDW_INVALIDATE|RDW_ERASE|RDW_UPDATENOW);
                DwmFlush();
            }
            visible=true;++showCount;
            SetWindowPos(hwnd,HWND_TOP,0,0,0,0,SWP_SHOWWINDOW|SWP_NOACTIVATE|SWP_NOMOVE|SWP_NOSIZE);
        }
        dirty=false;++frames;
    }
};
}
