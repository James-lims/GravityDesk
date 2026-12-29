#include "../src/physics.hpp"
#include <cassert>
#include <cstdio>
using namespace gravity;

static void settle(World& w) {
    for(int i=0;i<1800 && !w.asleep;i++)w.tick();
    assert(w.asleep);
    for(auto& a:w.bodies){
        assert(a.x>=a.wall.left+a.w/2 && a.x<=a.wall.right-a.w/2);
        assert(a.y>=a.wall.top+a.h/2 && a.y<=a.wall.bottom-a.h/2);
        for(auto& b:w.bodies)if(&a!=&b)
            assert(std::min((a.w+b.w)*.5f-std::abs(a.x-b.x),(a.h+b.h)*.5f-std::abs(a.y-b.y))<1.f);
    }
}
int main(){
    Box screen{0,0,1280,720};
    for(float gravity:{.4f,.55f,1.f,1.55f,1.8f})for(float rebound:{0.f,.65f,1.f,1.1f,1.25f}){
        World trial;trial.strength=gravity;trial.rebound=rebound;
        for(int i=0;i<28;i++)trial.bodies.push_back({{0,0,2560,1392},37.5f+i/14*75,49.f+i%14*98,75,98});
        trial.start();settle(trial);
    }
    puts("PASS: 25 gravity and bounce combinations settled");
    Body a{screen,200,300,70,72,500},b{screen,260,300,70,72};
    contact(a,b);
    assert(b.vx>a.vx && b.x-a.x>=70 && std::abs(a.vx+b.vx-500)<.01);
    a.y=690;a.vy=350;a.constrain();
    assert(a.y==684 && a.vy<0);
    for(int count:{1,8,26,60,78,110}){
        World w;
        for(int i=0;i<count;i++)w.bodies.push_back({{0,0,2560,1392},37.5f+i/14*75,49.f+i%14*98,75,98});
        w.start();
        w.tick();
        if(count>1)assert(w.bodies[0].y==49);
        settle(w);
        printf("%d icons settled in %.2fs\n",count,w.time);
    }
    World w;
    w.bodies={{screen,96,684,72,72},{screen,320,684,72,72},{screen,1100,684,72,72},{screen,1100,612,72,72}};
    for(auto& body:w.bodies)body.resting=true;
    w.bodies[0].grab();
    w.releaseUnsupported();
    // Drag through a neighbor at 720 px/s. The far stack must stay perfectly still.
    for(int i=1;i<=34;i++){
        w.bodies[0].goalX=96+i*6.f;
        w.tick();
        assert(w.bodies[2].x==1100 && w.bodies[3].y==612);
        assert(w.bodies[2].resting && w.bodies[3].resting);
    }
    assert(w.bodies[1].x>320 && w.bodies[1].vx>0);
    w.bodies[0].pinned=false;w.bodies[0].vx=0;
    settle(w);
    w.bodies[2].grab();w.releaseUnsupported();
    assert(!w.bodies[3].resting && w.bodies[1].resting);
    w.bodies[2].goalX=850;
    for(int i=0;i<20;i++)w.tick();
    assert(w.bodies[3].y>612);
    puts("PASS: rebound, momentum transfer, live push, stable distant stack and lost support");
}
