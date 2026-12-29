#pragma once
#include "desktop.hpp"
#include "physics.hpp"
#include <dwmapi.h>
#include <chrono>

namespace gd {
// Collect geometry only. No input hooks or changes to other applications.
struct WindowBoxes {
    using Time=std::chrono::steady_clock;
    Time::time_point last{},sampled{},movingUntil{};
    HWND desktop{};
    POINT origin{};
    RECT bounds{};
    std::vector<gravity::Platform> found;
    bool failed=false;
    static BOOL CALLBACK visit(HWND h,LPARAM ctx) noexcept {
        auto& self=*reinterpret_cast<WindowBoxes*>(ctx);
        try{self.add(h);}catch(...){self.failed=true;return FALSE;}
        return TRUE;
    }
    void add(HWND h){
        if(h==desktop || !IsWindowVisible(h) || IsIconic(h) || IsZoomed(h))return;
        auto ex=GetWindowLongPtrW(h,GWL_EXSTYLE);
        if(ex&(WS_EX_TOOLWINDOW|WS_EX_TRANSPARENT|WS_EX_NOACTIVATE))return;
        auto style=GetWindowLongPtrW(h,GWL_STYLE);
        if(!(style&(WS_CAPTION|WS_THICKFRAME|WS_SYSMENU)) && !(ex&WS_EX_APPWINDOW))return;
        if(GetWindow(h,GW_OWNER) && !(ex&WS_EX_APPWINDOW))return;
        wchar_t cls[128]{};GetClassNameW(h,cls,128);
        for(auto name:{L"Progman",L"WorkerW",L"Shell_TrayWnd",L"Shell_SecondaryTrayWnd",
                L"#32768",L"Windows.UI.Core.CoreWindow",L"TaskListThumbnailWnd"})
            if(!_wcsicmp(cls,name))return;
        DWORD cloak=0;
        if(SUCCEEDED(DwmGetWindowAttribute(h,DWMWA_CLOAKED,&cloak,sizeof(cloak))) && cloak)return;
        RECT r{};
        if(FAILED(DwmGetWindowAttribute(h,DWMWA_EXTENDED_FRAME_BOUNDS,&r,sizeof(r))) &&
            !GetWindowRect(h,&r))return;
        if(r.right-r.left<64 || r.bottom-r.top<40)return;
        MONITORINFO mi{sizeof(mi)};
        if(!GetMonitorInfoW(MonitorFromRect(&r,MONITOR_DEFAULTTONULL),&mi))return;
        const auto& work=mi.rcWork;
        if(r.left<=work.left+2 && r.right>=work.right-2 && r.top<=work.top+2 && r.bottom>=work.bottom-2)return;
        OffsetRect(&r,-origin.x,-origin.y);
        RECT part{};if(!IntersectRect(&part,&bounds,&r))return;
        found.push_back({reinterpret_cast<std::uintptr_t>(h),{float(r.left),float(r.top),float(r.right),float(r.bottom)}});
    }
    void poll(gravity::World& world,const Desktop& d,bool force=false){
        auto now=Time::now();
        bool fast=(GetAsyncKeyState(VK_LBUTTON)&0x8000) || now<movingUntil;
        if(!force && now-last<std::chrono::milliseconds(fast?9:110))return;
        last=now;
        desktop=GetAncestor(d.list,GA_ROOT);origin={};ClientToScreen(d.list,&origin);bounds=d.bounds;
        failed=false;found.clear();
        if(!EnumWindows(visit,reinterpret_cast<LPARAM>(this)) || failed)return;
        auto elapsed=sampled==Time::time_point{}?gravity::step:std::chrono::duration<float>(now-sampled).count();
        sampled=now;
        std::sort(found.begin(),found.end(),[](auto& a,auto& b){return a.id<b.id;});
        if(found!=world.platforms){
            movingUntil=now+std::chrono::milliseconds(220);
        }
        world.setPlatforms(found,elapsed);
    }
};
}
