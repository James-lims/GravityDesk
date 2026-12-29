#include "../src/panel.hpp"
#include <cassert>
#include <cstdio>
using namespace gd;
// Window-level tests do not register a tray entry, save user settings or change the desktop.
int main(){
    SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
    Settings s;
    assert(s.selected()==1);
    s.value={0,999,-5,300};s.validate();
    assert((s.value==std::array<int,4>{40,125,40,200}));
    assert(!s.windowCollision);
    s.windowCollision=true;
    for(int i=0;i<3;i++){s.setProfile(i);assert(s.selected()==i && s.value[3]==200 && s.windowCollision);}
    Panel p;
    p.settings={};p.open(nullptr);HWND h=p.hwnd;
    assert(IsWindowVisible(h) && p.hit(90,105)==Panel::home);
    p.update(true,69,true);UpdateWindow(h);
    assert(p.hit(381,143)==toggleGravity && p.hit(300,220)==replay);
    assert(p.hit(800,526)==Panel::windows);
    for(int i=0;i<3;i++)assert(p.hit(240+i*212,391)==Panel::firstProfile+i);
    p.click(Panel::physics);
    for(int i=0;i<4;i++)assert(p.hit(592,149+i*91)==Panel::slider+i);
    p.adjust(Panel::slider,484);assert(p.settings.value[0]==40);
    p.adjust(Panel::slider,734);assert(p.settings.value[0]==180);
    p.click(Panel::guide);p.click(Panel::about);
    assert(p.hit(789,489)==quitApp);
    SendMessageW(h,WM_CLOSE,0,0);
    assert(!IsWindowVisible(h));
    p.open(nullptr);assert(p.hwnd==h && IsWindowVisible(h));
    puts("PASS: profile and slider bounds, panel controls, navigation, close to tray and reopen");
}
