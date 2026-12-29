#include "../src/mode.hpp"
#include <cassert>
using namespace gd;

// Exercise only the visual response. Do not invoke a verb or actually recycle anything.
int main(){
    SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
    OleInitialize(nullptr);
    {
        Mode m;
        m.d.read();
        POINT pos{m.d.bounds.right/2,m.d.bounds.bottom/2};
        ClientToScreen(m.d.list,&pos);
        Icon image;
        image.get(m.d.entries.front());
        assert(image.value);
        m.fx.play(pos,m.d.size,Drop::application,image);
        assert(m.fx.sprite && IsWindowVisible(m.fx.sprite));
        assert((GetWindowLongPtrW(m.fx.sprite,GWL_EXSTYLE)&WS_EX_TRANSPARENT)!=0);
        assert(WindowFromPoint(pos)!=m.fx.sprite);
        for(int i=0;i<30;i++){m.fx.frame();Sleep(16);}
        assert(!m.fx.sprite);
        // An item still present after a cancelled drop must never be animated away.
        for(auto& e:m.d.entries)m.w.bodies.push_back(makeBody(m.d,e.pos));
        m.pendingIcon.get(m.d.entries.front());
        m.recycleCenter=pos;
        m.toRecycle=m.d.entries.front().key;
        m.recycleUntil=GetTickCount64()+4000;
        // This test checks the pending transition without changing desktop settings.
        auto now=GetTickCount64();
        m.confirmRecycle(now);
        assert(!m.fx.sprite);
        m.toRecycle=L"GravityDesk::test-only-missing-source";
        m.confirmRecycle(now);
        assert(m.fx.sprite && m.fx.type==Drop::recycle);
        for(int i=0;i<40;i++){m.fx.frame();Sleep(16);}
        assert(!m.fx.sprite);
        puts("PASS: click-through shrink, cancelled recycle, crumple, automatic teardown");
        int available[4]{},total[4]{};
        for(auto& e:m.d.entries){
            auto kindId=int(kind(e));
            if(!kindId)continue;
            ++total[kindId];
            ComPtr<IShellItem> item;
            ComPtr<IDropTarget> target;
            if(SUCCEEDED(SHCreateItemFromIDList(e.id.get(),IID_PPV_ARGS(&item))) &&
               SUCCEEDED(item->BindToHandler(nullptr,BHID_SFUIObject,IID_PPV_ARGS(&target))))++available[kindId];
        }
        for(int i=1;i<=3;i++)printf("Shell target class %d: %d/%d exposed IDropTarget\n",i,available[i],total[i]);
        if(m.d.entries.size()>=3){
            m.w.bodies={{{0,0,1280,549},200,500,75,98},{{0,0,1280,549},400,500,75,98}};
            m.w.bodies[1].resting=true;
            m.held=m.pointer.index=0;m.w.bodies[0].pinned=true;
            for(auto type:{Drop::application,Drop::folder,Drop::recycle}){
                m.kinds[m.d.entries[1].key]=type;
                int delay=type==Drop::application?150:type==Drop::folder?220:300;
                m.flickX=1400;m.aim({400,500},900);assert(m.w.passThrough<0);
                m.flickX=180;m.aim({310,500},975);
                assert(m.w.passThrough==1 && m.w.bodies[1].anchored);
                m.aim({400,500},1000);
                m.aim({399,497},999+delay);assert(!m.pointer.armed);
                m.aim({400,500},1000+delay);
                assert(m.pointer.armed && !m.pointer.shown);
                m.aim({595,477},1405);
                assert(!m.pointer.armed && m.w.passThrough==-1 && !m.w.bodies[1].anchored);
                m.flickX=0;m.flickY=220;m.aim({400,380},1500);
                assert(m.w.passThrough==1);m.clearAim();m.flickY=0;
            }
            puts("PASS: fast sweep, side and top lock, 150/220/300ms dwell, cancellation");
            m.w.bodies.push_back({{0,0,1280,549},325,500,75,98});
            m.w.bodies[2].resting=true;
            m.kinds[m.d.entries[2].key]=Drop::application;
            auto& held=m.w.bodies[0];held.grab();
            m.flickX=1700;
            for(int i=0;i<=40;i++){
                LONG x=200+5*i;held.goalX=float(x);
                m.aim({x,477},2000+8*i,true);
                m.w.tick();
            }
            m.aim({400,477},2700,true);
            assert(m.w.passThrough==1 && m.pointer.armed && !m.pointer.shown);
            assert(m.w.bodies[1].x==400 && m.w.bodies[2].x==325);
            m.clearAim();m.letGo();assert(!held.lifted);
            puts("PASS: space-drag through adjacent targets, final target armed, no displacement");
        }
    }
    OleUninitialize();
}

