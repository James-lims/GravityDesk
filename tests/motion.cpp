#include "../src/mode.hpp"
using namespace gd;
static double ms(Clock::time_point t){
    return std::chrono::duration<double,std::milli>(Clock::now()-t).count();
}
static void require(bool ok){if(!ok)throw E_FAIL;}
int main(){
    setbuf(stdout,nullptr);
    SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
    OleInitialize(nullptr);
    int result=1;
    {
        Mode m;
        try{
            if(FindWindowExW(HWND_MESSAGE,nullptr,L"GravityDesk.Layer.1",L"GravityDesk.Control.1")
                || std::filesystem::exists(recordPath()))return 2;
            auto boot=Clock::now();m.begin();
            HWND canvas=m.layer->hwnd;
            auto steady=[&](){return m.layer->showCount==1 && m.layer->hwnd==canvas && IsWindowVisible(canvas);};
            printf("Startup %.2fms, %zu icons\n",ms(boot),m.d.entries.size());
            std::vector<double> frame,work;
            unsigned changes=0;
            auto start=Clock::now();
            for(int i=0;!m.w.asleep && ms(start)<12000;++i){
                MSG msg{};
                while(PeekMessageW(&msg,nullptr,0,0,PM_REMOVE)){
                    TranslateMessage(&msg);DispatchMessageW(&msg);
                }
                auto before=Clock::now();
                m.tick();
                work.push_back(ms(before));
                if(i==10)require(m.animating() && IsWindowVisible(m.layer->hwnd));
                if(!m.w.asleep)require(steady());
                if(std::any_of(m.w.bodies.begin(),m.w.bodies.end(),[](auto& b){return std::abs(b.impact)>.2f;}))changes++;
                check(DwmFlush());
                frame.push_back(ms(before));
            }
            printf("Duration %.0fms, draws %u, impact frames %u, canvas shows %d\n",
                   ms(start),m.layer->frames,changes,m.layer->showCount);
            auto report=[](const char* label,std::vector<double> samples){
                std::sort(samples.begin(),samples.end());
                printf("%s ms: median %.2f p95 %.2f max %.2f\n",label,samples[samples.size()/2],
                    samples[samples.size()*95/100],samples.back());
            };
            report("Simulation + draw",work);report("Including DWM wait",frame);
            require(m.w.asleep && steady() && !m.animating());
            auto idleStart=Clock::now();
            while(ms(idleStart)<7000){
                MSG msg{};while(PeekMessageW(&msg,nullptr,0,0,PM_REMOVE)){TranslateMessage(&msg);DispatchMessageW(&msg);}
                Sleep(40);m.tick();require(steady() && m.w.asleep);
            }
            puts("PASS: same canvas after seven idle seconds");
            m.sync(GetTickCount64());
            require(m.w.asleep);
            // Drive actual left-button messages into our own windows; no synthetic
            // system input. Select two icons on an exposed section of this desktop.
            auto screen=[&](POINT p){ClientToScreen(m.d.list,&p);return p;};
            auto windowAt=[&](POINT p){return WindowFromPoint(screen(p));};
            auto pt=[&](int i){auto& b=m.w.bodies[i];return POINT{LONG(b.x),LONG(b.y-b.h/2+m.d.size/2+2)};};
            auto send=[&](HWND h,UINT msg,POINT p){
                SendMessageW(h,msg,msg==WM_LBUTTONUP?0:MK_LBUTTON,MAKELPARAM(p.x,p.y));
            };
            int first=-1,second=-1,eligible=0,native=0;
            for(int i=0;i<int(m.w.bodies.size());i++){
                auto p=pt(i);
                if(windowAt(p)==m.d.list)++native;
                if(windowAt(p)!=canvas)continue;
                ++eligible;
                if(p.y>400 && m.onDesktop(screen({p.x,p.y-260})) &&
                   (first<0 || p.y<pt(first).y))first=i;
            }
            printf("At rest: %d exposed icon hit regions, %d missed\n",eligible,native);
            require(native==0);
            if(first>=0){
                // Disable all real file verbs for this simulated gesture.
                for(auto& pair:m.kinds)pair.second=Drop::none;
                HWND idle=canvas;
                POINT p=pt(first);
                MONITORINFO info{sizeof(info)};
                require(GetMonitorInfoW(MonitorFromPoint(screen(p),MONITOR_DEFAULTTONEAREST),&info));
                if(info.rcMonitor.bottom>info.rcWork.bottom){
                    POINT task{screen(p).x,info.rcMonitor.bottom-2};
                    require(zone(m.d.list,task)==Zone::edge);
                    send(canvas,WM_LBUTTONDOWN,p);
                    send(canvas,WM_MOUSEMOVE,m.local(task));
                    auto over=Clock::now();
                    while(ms(over)<240){
                        m.stepInput(task,true,false,false);
                        require(m.leftActive() && m.held==first && !m.outsideSince && steady());
                        DwmFlush();
                    }
                    send(canvas,WM_MOUSEMOVE,p);
                    m.stepInput(screen(p),true,false,false);
                    require(m.held==first && !m.outsideSince && steady());
                    send(canvas,WM_LBUTTONUP,p);
                    require(!m.leftActive());
                    puts("PASS: taskbar round trip, no OLE transfer");
                    for(int j=0;j<800 && !m.w.asleep;++j)m.w.tick();
                    p=pt(first);
                }
                auto before=m.layer->frames;
                auto click=Clock::now();
                send(idle,WM_LBUTTONDOWN,p);
                require(m.leftActive() && GetCapture()==idle);
                for(int i=1;i<=36;i++){
                    POINT where{p.x,p.y-7*i};
                    send(idle,WM_MOUSEMOVE,where);
                    m.stepInput(screen(where),true,false,false);
                    require(m.held==first && m.animating() && steady());
                    if(i==1)printf("First left-drag frame: %.2fms\n",ms(click));
                    DwmFlush();
                }
                send(idle,WM_LBUTTONUP,{p.x,p.y-252});
                require(m.held==-1 && m.w.bodies[first].vy<0);
                HWND moving=m.layer->hwnd;
                int direction=0,neighbor=-1;
                for(int i=0;i<int(m.w.bodies.size()) && second<0;i++){
                    if(i==first || windowAt(pt(i))!=moving)continue;
                    for(int j=0;j<int(m.w.bodies.size());j++){
                        if(j==first || j==i || windowAt(pt(j))!=moving)continue;
                        int dx=pt(j).x-pt(i).x;
                        if(std::abs(pt(j).y-pt(i).y)>4 || abs(dx)>105 || abs(dx)<65)continue;
                        int sign=dx>0?1:-1;
                        if(!m.onDesktop(screen({pt(j).x+sign*40,pt(j).y})))continue;
                        second=i;direction=sign;neighbor=j;break;
                    }
                }
                require(second>=0);
                POINT q=pt(second);
                float startHeight=m.w.bodies[first].y,startNeighbor=m.w.bodies[neighbor].x;
                float displacement=0,lift=0;
                send(moving,WM_LBUTTONDOWN,q);
                require(m.held==second);
                for(int i=1;i<=75;i++){
                    POINT where{q.x+direction*std::min(75,i*2),q.y};
                    send(moving,WM_MOUSEMOVE,where);
                    m.stepInput(screen(where),true,false,false);
                    require(m.held==second && steady() && m.animating());
                    lift=std::max(lift,std::abs(m.w.bodies[first].y-startHeight));
                    displacement=std::max(displacement,std::abs(m.w.bodies[neighbor].x-startNeighbor));
                    DwmFlush();
                }
                printf("While holding second icon: first traveled %.1fpx, neighbor displaced %.1fpx, %u draws, no handoff\n",
                    lift,displacement,m.layer->frames-before);
                require(lift>30 && displacement>4);
                send(moving,WM_LBUTTONUP,{q.x+direction*75,q.y});
                require(!m.leftActive() && m.held<0);
            }else{
                puts("No exposed icon available for the two-drag test");
                throw E_FAIL;
            }

            require(steady());
            m.startBox({0,0},0);m.updateBox({m.d.bounds.right,m.d.bounds.bottom});
            require(m.layer->selected.size()==m.d.entries.size());
            m.layer->selected.clear();m.endBox();
            auto verify=[&](bool allowHidden){
                Desktop d;d.read(allowHidden);require(d.entries.size()==m.layout.original.size());
                for(auto& e:d.entries)require(same(m.layout.original.at(e.key),e.pos));
                require(flags(d)==m.layout.originalFlags);
            };
            verify(m.layer->transparent);m.finish();verify(false);
            puts("PASS: persistent layer, live collisions, marquee, original layout unchanged");
            result=0;
        }catch(HRESULT hr){printf("Motion test error %08lx\n",hr);}
        catch(...){puts("Unexpected failure");}
        if(m.active)m.finish();
    }
    OleUninitialize();
    return result;
}
