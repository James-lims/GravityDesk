#include "../src/mode.hpp"
#include "../src/panel.hpp"
#include <cassert>
#include <cstdio>
using namespace gd;

static void settle(World& w){
    for(int i=0;i<1800 && !w.asleep;++i)w.tick();
    assert(w.asleep);
    for(auto& b:w.bodies)assert(!w.blocked(b.x,b.y,b));
}
static void movingImpacts(){
    const Box screen{0,0,1280,720},window{300,360,880,560};
    auto hit=[&](Body body,Box target,float elapsed){
        World w;
        w.bodies.push_back(body);
        w.setPlatforms({{1,window}});
        w.setPlatforms({{1,target}},elapsed);
        auto& b=w.bodies.front();
        assert(b.x==body.x && b.y==body.y);
        return b;
    };
    const Box right{340,360,920,560},left{260,360,840,560};
    auto slow=hit({screen,940,470,70,80},right,.08f);
    auto fast=hit({screen,940,470,70,80},right,.04f);
    assert(slow.x==940 && fast.x==940);
    assert(std::abs(slow.vx-820.f)<.1f && std::abs(fast.vx-1640.f)<.1f);
    assert(std::abs(hit({screen,240,470,70,80},left,.04f).vx+1640.f)<.1f);
    assert(std::abs(hit({screen,940,470,70,80,300},right,.04f).vx-1448.f)<.1f);
    assert(hit({screen,940,470,70,80,1400},right,.04f).vx==1400);

    const Box raised{300,320,880,520},lowered{300,400,880,600};
    auto up=hit({screen,500,320,70,80},raised,.04f);
    auto down=hit({screen,500,625,70,80},lowered,.04f);
    assert(up.y==320 && std::abs(up.vy+1530.f)<.1f);
    assert(down.y==625 && std::abs(down.vy-1530.f)<.1f);
    auto passed=hit({screen,940,470,70,80},{1000,360,1110,560},.08f);
    assert(passed.x==940 && passed.vx>0);
    puts("PASS: left, right, roof, underside and swept impacts use relative speed");
}
static void frictionAndRelief(){
    const Box screen{0,0,1280,720};
    World w;
    w.bodies={{screen,550,350,70,80}};
    w.setPlatforms({{1,{260,390,940,620}}});settle(w);
    for(int i=1;i<=20;++i){
        float dx=i*6.f;
        w.setPlatforms({{1,{260+dx,390,940+dx,620}}},2*step);
        w.tick();w.tick();
    }
    auto& icon=w.bodies.front();
    assert(icon.vx>150 && icon.x>575 && icon.x<670 && icon.y==350);
    float before=icon.vx;
    w.setPlatforms({{1,{380,390,1060,620}}},2*step);
    w.tick();
    assert(icon.vx>0 && icon.vx<before);
    puts("PASS: moving roof transfers horizontal speed through sustained friction, then brakes gradually");

    Body a{screen,500,300,70,80,30,40},b{screen,558,300,70,80,110,-20};
    gravity::contact(a,b);
    assert(a.vx==30 && b.vx==110 && a.vy==40 && b.vy==-20);
    a={screen,500,300,70,80,180,40};b={screen,558,300,70,80,30,-20};
    gravity::contact(a,b);
    assert(a.vx<b.vx && std::abs(a.vx+b.vx-210)<.01f);
    assert(std::abs(a.vy-b.vy)<60 && std::abs(a.vy+b.vy-20)<.01f);
    puts("PASS: icon contacts use approaching normal speed and tangential friction only");

    World squeeze;
    squeeze.bodies={{screen,1200,680,70,80},{screen,1200,600,70,80}};
    squeeze.setPlatforms({{1,{950,390,1150,720}}});settle(squeeze);
    squeeze.setPlatforms({{1,{1040,390,1260,720}}},.08f);
    auto& jam=squeeze.bodies.front();
    assert(jam.reliefLeg && jam.y==680 && jam.goalY==350 && jam.reliefLane==1245);
    auto& upper=squeeze.bodies[1];
    assert(upper.reliefLeg && upper.y==600 && upper.goalY==350 && upper.reliefLane==1245);
    bool roseAlongSide=false;
    for(int i=0;i<180 && jam.reliefLeg;++i){
        float x=jam.x,y=jam.y,upperX=upper.x,upperY=upper.y;
        squeeze.tick();
        assert(std::hypot(jam.x-x,jam.y-y)<.361f*jam.w && std::hypot(upper.x-upperX,upper.y-upperY)<.361f*upper.w);
        if(jam.y<640 && jam.y>380 && jam.x>=1244)roseAlongSide=true;
        assert(jam.y>upper.y);
    }
    assert(roseAlongSide && jam.y<=350 && !jam.reliefLeg);
    settle(squeeze);
    puts("PASS: squeezed icons travel upward in order around the side without jumping");
}
static void compression(){
    Box screen{0,0,1280,720};
    for(float sign:{-1.f,1.f})for(int speed:{2,6,12,24})for(int count:{1,4,8,12}){
        auto shelf=[&](float dx){
            return Platform{1,sign>0?Box{400+dx,390,960+dx,720}:Box{320-dx,390,880-dx,720}};
        };
        World w;
        for(int i=0;i<count;++i)
            w.bodies.push_back({screen,sign>0?1245.f-i%4*70:35.f+i%4*70,680.f-i/4*80,70,80});
        w.setPlatforms({shelf(0)});settle(w);
        std::vector<int> mid(count),roof(count);
        for(int i=1;i<=1800;++i){
            auto before=w.bodies;
            float dx=std::min(300.f,float(speed*i));
            w.setPlatforms({shelf(dx)},step);
            for(int j=0;j<count;++j)
                assert(before[j].x==w.bodies[j].x && before[j].y==w.bodies[j].y);
            w.tick();
            for(int j=0;j<count;++j){
                auto& b=w.bodies[j];
                assert(std::hypot(before[j].x-b.x,before[j].y-b.y)<=.361f*b.w);
                if(b.y<510 && b.y>405)mid[j]=1;
                if(b.y<=351)roof[j]=1;
            }
            if(dx==300 && w.asleep)break;
        }
        assert(w.asleep);
        for(int i=0;i<count;++i){
            auto& b=w.bodies[i];
            assert(mid[i] && roof[i] && !w.blocked(b.x,b.y,b) && !w.crowded(b,b.x,b.y,1));
        }
    }
    World reverse;
    reverse.bodies={{screen,1245,680,70,80}};
    reverse.setPlatforms({{1,{950,390,1200,720}}});settle(reverse);
    reverse.setPlatforms({{1,{990,390,1240,720}}},.06f);
    for(int i=0;i<15;++i)reverse.tick();
    auto& a=reverse.bodies[0];
    assert(a.channel && a.y<680 && a.y>500);
    reverse.setPlatforms({{1,{800,390,1050,720}}},.08f);
    assert(!a.channel && !a.reliefLeg);
    settle(reverse);assert(a.y==680);
    puts("PASS: 32 mirrored squeeze scenarios with bounded travel, window reversal releases the queue");
}
static void verticalPressure(){
    Box screen{0,0,1280,720};
    for(float sign:{-1.f,1.f})for(int speed:{2,6,12,24})for(int outlet:{-1,0,1}){
        World w;
        auto slide=[&](float gap){
            float y=sign<0?gap:720-gap-360;
            std::vector<Platform> boxes{{1,{300,y,980,y+360}}};
            if(outlet)boxes.push_back({2,outlet<0?Box{988,0,1280,720}:Box{0,0,292,720}});
            w.setPlatforms(boxes);
        };
        for(int i=0;i<6;++i)w.bodies.push_back({screen,465.f+70*i,sign<0?60.f:680.f,70,80});
        slide(100);settle(w);
        bool left=false,right=false;
        for(int frame=1;frame<=1200;++frame){
            auto prev=w.bodies;
            slide(std::max(30.f,100.f-frame*speed));w.tick();
            for(int i=0;i<6;++i){
                auto& a=w.bodies[i];
                assert(!a.coveredBy && std::hypot(a.x-prev[i].x,a.y-prev[i].y)<.361f*a.w);
                if(a.reliefLeg==5 && a.flatten>.1f){
                    left|=a.x<prev[i].x;right|=a.x>prev[i].x;
                }
            }
            if(frame>40 && w.asleep)break;
        }
        assert(left==(outlet<=0) && right==(outlet>=0));
        settle(w);
        for(auto& b:w.bodies)assert(!w.crowded(b,b.x,b.y,1));
    }
    puts("PASS: 24 top/bottom squeeze scenarios, mirrored open and obstructed exits");
}
static void localPressure(){
    Box screen{0,0,1600,960};
    World w;
    // A separate pile well clear of the moving panel, and a three-row
    // pile below it. Closing the bottom gap must not launch either pile.
    for(int i=0;i<8;i++)w.bodies.push_back({screen,35.f+70*(i%2),920.f-80*(i/2),70,80});
    for(int i=0;i<24;i++)w.bodies.push_back({screen,515.f+70*(i%8),920.f-80*(i/8),70,80});
    auto lower=[&](float y){w.setPlatforms({{3,{410,y,1110,y+400}}},2*step);};
    lower(295);settle(w);
    const auto start=w.bodies;
    bool left=false,right=false;
    for(int frame=0;frame<260;++frame){
        lower(std::min(600.f,295.f+frame*5));w.tick();w.tick();
        for(int i=0;i<8;++i){
            const auto& b=w.bodies[i];
            assert(b.resting && b.x==start[i].x && b.y==start[i].y && !b.reliefLeg);
        }
        for(size_t i=8;i<w.bodies.size();++i){
            auto& b=w.bodies[i];
            assert(!b.coveredBy);
            if(b.reliefLeg==5){
                left|=b.x<start[i].x-30;right|=b.x>start[i].x+30;
            }
        }
    }
    assert(left && right);
    settle(w);
    for(auto& b:w.bodies)assert(!w.crowded(b,b.x,b.y,1));
    for(int frame=0;frame<62;++frame){
        lower(600-frame*5);w.tick();w.tick();
    }
    settle(w);
    for(auto& b:w.bodies)assert(!b.coveredBy);
    lower(600);w.tick();w.setPlatforms({});settle(w);
    for(auto& b:w.bodies)assert(!b.coveredBy);
    puts("PASS: lower edge compression stays local; distant pile fixed and exits clear");
}
static void simulation(){
    Box screen{0,0,1280,720};
    Platform shelf{1,{300,390,880,580}};
    World w;
    w.bodies={{screen,500,200,70,80},{screen,500,55,70,80},{screen,1200,680,70,80}};
    w.setPlatforms({shelf});
    bool bounce=false;
    for(int i=0;i<160;i++){
        w.tick();if(w.bodies[0].vy<0)bounce=true;
    }
    assert(bounce);settle(w);
    auto& base=w.bodies[0];auto& high=w.bodies[1];
    assert(std::abs(base.y-350)<.5f && std::abs(high.y-270)<.5f);
    w.releaseUnsupported();assert(w.asleep);
    w.setPlatforms({{1,{346,360,926,550}}},.03f);
    assert(base.x==500 && high.x==500 && std::abs(base.y-350)<.5f && std::abs(high.y-270)<.5f);
    assert(base.vx>0 && high.vx==0 && base.vy<0 && !w.asleep);
    w.tick();assert(base.x>500 && base.x<546);
    assert(w.bodies[2].resting);
    settle(w);
    World shrinking;
    shrinking.bodies={{screen,500,350,70,80},{screen,500,270,70,80}};
    shrinking.setPlatforms({shelf});settle(shrinking);
    shrinking.setPlatforms({{1,{650,390,880,580}}});
    assert(!shrinking.asleep);settle(shrinking);
    assert(shrinking.bodies[0].y>=679 && shrinking.bodies[1].y>500);
    puts("PASS: roof bounce, local friction, upward contact, shrink release, distant floor unchanged");

    World moving;
    moving.bodies={{screen,500,350,70,80},{screen,500,270,70,80}};
    moving.setPlatforms({shelf});settle(moving);
    moving.setPlatforms({{1,{300,450,880,640}}},.02f);
    assert(moving.bodies[0].y==350 && moving.bodies[1].y==270 && !moving.asleep);
    moving.tick();assert(moving.bodies[0].y>350);
    settle(moving);
    assert(moving.bodies[0].y==410);
    for(int i=1;i<=30;++i){
        float dx=i*14.f;
        moving.setPlatforms({{1,{300+dx,450,880+dx,640}}},2*step);
        moving.tick();moving.tick();
    }
    assert(moving.bodies[0].x<650 && moving.bodies[0].y>410);
    settle(moving);
    assert(moving.bodies[0].y>=679);
    puts("PASS: lowering roof releases stack, fast horizontal drag lets icons fall off");

    World sides;sides.bodies={{screen,214,490,70,80,650},{screen,520,650,70,80,0,-900}};
    sides.setPlatforms({shelf});
    for(int i=0;i<11;i++)sides.tick();
    assert(sides.bodies[0].vx<0 && sides.bodies[1].vy>0);
    World push;push.bodies={{screen,920,680,70,80}};
    push.setPlatforms({{1,{300,390,880,720}}});settle(push);
    push.setPlatforms({{1,{380,390,960,720}}});settle(push);
    assert(push.bodies[0].x>=995);
    World drag;drag.bodies={{screen,500,160,70,80}};
    drag.setPlatforms({shelf});auto& b=drag.bodies[0];b.grab();b.goalY=405;
    for(int i=0;i<30;i++)drag.tick();
    assert(b.pinned && b.y==405);
    b.pinned=false;settle(drag);assert(b.y==350);
    drag.setPlatforms({});settle(drag);assert(b.y==680);
    puts("PASS: side, underside, push, explicit drag, toggle off");

    World crowded;
    for(int i=0;i<30;i++)crowded.bodies.push_back({screen,35.f+i%15*70,680.f-i/15*80,70,80});
    settle(crowded);
    crowded.setPlatforms({{1,{620,0,1280,720}},{2,{550,240,870,420}}});
    settle(crowded);
    for(auto& a:crowded.bodies)assert(!crowded.crowded(a,a.x,a.y,1.f));
    puts("PASS: enabling on a crowded desktop with overlapping windows");
}
static void gravityAndHardness(){
    const Box screen{0,0,1280,720};
    // 1. Elevated window with open space below: side squeeze MUST flow DOWN with gravity.
    {
        World w;
        w.bodies={{screen,1235,310,70,80}};
        w.setPlatforms({{1,{900,160,1180,460}}});
        w.bodies[0].resting=false;
        w.setPlatforms({{1,{960,160,1240,460}}},.05f);
        auto& a=w.bodies[0];
        assert(a.channel==1 && a.reliefLeg==4 && a.flowDir>0 && a.goalY>=499.f);
        bool exitedBottom=false;
        for(int i=0;i<240;++i){
            w.tick();
            assert(a.y>260.f); // never pushed upward against gravity
            if(a.y>=500.f)exitedBottom=true;
        }
        assert(exitedBottom);
        settle(w);
        assert(a.y>=679.f && !a.coveredBy);
    }
    // 2. Elevated window whose bottom corridor is sealed by a second window: falls back to UP.
    {
        World w;
        w.bodies={{screen,1235,310,70,80}};
        w.setPlatforms({{1,{900,160,1180,460}},{2,{1185,465,1280,720}}});
        w.setPlatforms({{1,{960,160,1240,460}},{2,{1185,465,1280,720}}},.05f);
        auto& a=w.bodies[0];
        assert(a.channel==1 && a.reliefLeg==4 && a.flowDir<0 && a.goalY<=121.f);
        settle(w);
        assert(a.y<=121.f && !a.coveredBy);
    }
    // 2b. Mid-flow floor slam: starts squeezing DOWN with gravity, then window hits floor -> flips UP cleanly.
    {
        World w;
        w.bodies={{screen,1235,420,70,80}};
        w.setPlatforms({{1,{900,180,1180,560}}});
        w.bodies[0].resting=false;
        w.setPlatforms({{1,{960,180,1240,560}}},.05f);
        assert(w.bodies[0].flowDir>0);
        for(int i=0;i<5;++i)w.tick();
        w.setPlatforms({{1,{960,340,1240,720}}},.05f);
        assert(w.bodies[0].flowDir<0);
        settle(w);
        assert(w.bodies[0].y<=301.f && !w.bodies[0].coveredBy);
    }
    // 3. Narrower squeeze gap produces dramatically faster outflow speed.
    {
        auto measure=[&](float finalRight,float dt){
            World w;
            w.bodies={{screen,1245,680,70,80}};
            w.setPlatforms({{1,{900,390,1190,720}}});settle(w);
            w.setPlatforms({{1,{900+(finalRight-1190),390,finalRight,720}}},dt);
            float peak=0;
            for(int i=0;i<180 && w.bodies[0].channel;++i){
                float py=w.bodies[0].y;
                w.tick();
                peak=std::max(peak,std::abs(w.bodies[0].y-py)/step);
            }
            return peak;
        };
        float gentle=measure(1220,.10f); // 60px gap, slow push
        float tight=measure(1272,.04f);  // 8px ultra-narrow gap, brisk push
        assert(tight>gentle*2.0f && tight>1600.f);
    }
    // 4. Rigid window hardness: high-speed horizontal sweep pushes free pile without covering.
    {
        World w;
        for(int i=0;i<6;++i)w.bodies.push_back({screen,540.f+i%3*70,680.f-i/3*80,70,80});
        w.setPlatforms({{1,{100,420,480,720}}});settle(w);
        for(int f=1;f<=14;++f){
            float dx=f*36.f; // 4320 px/s rigid sweep!
            w.setPlatforms({{1,{100+dx,420,480+dx,720}}},step);
            w.tick();
            for(auto& b:w.bodies)assert(!b.coveredBy);
        }
        settle(w);
        for(auto& b:w.bodies)assert(!b.coveredBy && !w.blocked(b.x,b.y,b));
    }
    // 5. Multi-column & multi-row pressure propagation (while distant pile stays asleep).
    {
        World w;
        // Distant pile on the left (indices 0..1)
        w.bodies.push_back({screen,35,680,70,80});
        w.bodies.push_back({screen,35,600,70,80});
        // 3 columns x 2 rows jammed on the right (indices 2..7)
        for(int r=0;r<2;++r)for(int c=0;c<3;++c)
            w.bodies.push_back({screen,1245.f-c*70,680.f-r*80,70,80});
        w.setPlatforms({{1,{600,390,1068,720}}});settle(w);
        // Advance window so it ONLY touches column c=2 (x=1105), 140px away from c=0 (x=1245)!
        w.setPlatforms({{1,{620,390,1088,720}}},.03f);
        // All 6 jammed icons across all 3 columns must immediately wake & enter upward flow!
        for(int i=2;i<8;++i)assert(w.bodies[i].channel==1 && w.bodies[i].reliefLeg==4 && w.bodies[i].flowDir<0);
        // Distant left pile must remain completely asleep!
        assert(w.bodies[0].resting && w.bodies[1].resting);
        settle(w);
        assert(w.bodies[0].x==35 && w.bodies[1].x==35);
    }
    {
        World w;
        // Distant pile on the left (index 0)
        w.bodies.push_back({screen,35,680,70,80});
        // 3 rows x 3 columns under window (indices 1..9)
        for(int r=0;r<3;++r)for(int c=0;c<3;++c)
            w.bodies.push_back({screen,560.f+c*70,680.f-r*80,70,80});
        w.setPlatforms({{1,{420,175,880,475}}});settle(w);
        // Lower window onto ONLY top row (y=520); bottom row (y=680) must ALSO receive pressure!
        w.setPlatforms({{1,{420,195,880,495}}},.03f);
        for(int i=1;i<10;++i)assert(w.bodies[i].channel==1 && w.bodies[i].reliefLeg==5);
        assert(w.bodies[0].resting);
        settle(w);
        assert(w.bodies[0].x==35);
    }
    // 6. Startup drop with large stationary windows covering 75% of desktop:
    // ZERO icons may enter anti-gravity roaming (reliefLeg 1..3), and all settle cleanly!
    {
        const Box desk{0,0,2560,1392};
        World w;
        for(int i=0;i<72;++i)
            w.bodies.push_back({desk,37.5f+(i%24)*75.f,49.f+(i/24)*98.f,75,98});
        w.start();
        w.setPlatforms({
            {1,{590,225,2150,1392}},
            {2,{830,610,1714,1206}},
            {3,{1280,0,2560,1392}}
        });
        for(int t=0;t<1800 && !w.asleep;++t){
            w.tick();
            for(const auto& b:w.bodies)assert(b.reliefLeg==0 || b.reliefLeg>=4);
        }
        assert(w.asleep);
        for(const auto& b:w.bodies)assert(!w.blocked(b.x,b.y,b));
    }
    puts("PASS: gravity-first side flow, narrow-gap speedup, rigid sweep hardness, multi-row/column propagation, zero startup roaming");
}
static void windowTest(){
    Desktop d;d.read();
    WindowBoxes boxes;World w;
    auto find=[&](HWND h) -> Platform*{
        boxes.poll(w,d,true);
        for(auto& p:w.platforms)if(p.id==reinterpret_cast<std::uintptr_t>(h))return &p;
        return nullptr;
    };
    Panel p;p.open(nullptr);assert(find(p.hwnd));
    auto frame=*find(p.hwnd);
    RECT r{};GetWindowRect(p.hwnd,&r);
    assert(zone(d.list,{r.left+70,r.top+20})==Zone::edge);
    SetWindowPos(p.hwnd,nullptr,r.left+22,r.top-12,0,0,SWP_NOSIZE|SWP_NOZORDER|SWP_NOACTIVATE);
    DwmFlush();auto moved=find(p.hwnd);assert(moved);
    assert(moved->bounds.left-frame.bounds.left==22 && moved->bounds.top-frame.bounds.top==-12);
    ShowWindow(p.hwnd,SW_MINIMIZE);assert(!find(p.hwnd));
    ShowWindow(p.hwnd,SW_RESTORE);DwmFlush();assert(find(p.hwnd));
    ShowWindow(p.hwnd,SW_HIDE);assert(!find(p.hwnd));
    HWND test=CreateWindowExW(0,L"STATIC",L"GravityDesk window test",WS_OVERLAPPEDWINDOW|WS_VISIBLE,
        100,210,400,210,nullptr,nullptr,GetModuleHandleW(nullptr),nullptr);
    assert(test);DwmFlush();assert(find(test));
    ShowWindow(test,SW_MAXIMIZE);assert(!find(test));
    ShowWindow(test,SW_RESTORE);DwmFlush();assert(find(test));
    DestroyWindow(test);assert(!find(test));
    puts("PASS: live panel move, minimize, restore, hide, ordinary top-level window, maximize and close");
}
int main(){
    SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
    OleInitialize(nullptr);setbuf(stdout,nullptr);
    movingImpacts();frictionAndRelief();compression();verticalPressure();localPressure();simulation();gravityAndHardness();windowTest();
    OleUninitialize();
}


