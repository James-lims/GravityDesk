#pragma once
#include <algorithm>
#include <vector>
#include <numeric>
#include <cmath>
#include <cstdint>

namespace gravity {
constexpr float step=1.f/120;
struct Box {
    float left,top,right,bottom;
    bool operator==(const Box&)const=default;
};
struct Platform {
    std::uintptr_t id;
    Box bounds;
    float roofSpeed=0,topSpeed=0,bottomSpeed=0;
    bool operator==(const Platform& p)const{return id==p.id && bounds==p.bounds;}
};
// Unit mass icons, infinite mass for a held icon or an application window.
// The contact normal points out of the second object, towards the first.
constexpr float frictionCoefficient=.36f;
struct Impulse {float x=0,y=0,normal=0;};
inline Impulse impactImpulse(float dvx,float dvy,float nx,float ny,float h,float rebound){
    const float closing=-(dvx*nx+dvy*ny);
    if(closing<=0)return {};
    float restitution=(nx!=0?.64f:.53f)*rebound*std::clamp((closing-.42f*h)/(.78f*h),0.f,1.f);
    float j=closing*(1+restitution);
    float limit=frictionCoefficient*j;
    float tangent=std::clamp(dvx*ny-dvy*nx,-limit,limit);
    return {nx*j-ny*tangent,ny*j+nx*tangent,j};
}
struct Body {
    Box wall;
    float x,y,w,h;
    float vx=0,vy=0,delay=0,launch=0;
    bool pinned=false,supported=false,resting=false;
    bool anchored=false, lifted=false;
    float impact=0;
    float lastX=0,lastY=0;
    bool sampled=false;
    float goalX=0,goalY=0;
    float reliefLane=0;
    int reliefLeg=0;
    std::uintptr_t channel=0;
    float channelSide=0,flowSpeed=0,channelWidth=0;
    float squeeze=0,offset=0,flatten=0;
    // Under an advancing edge with no nearby outlet. Stay at the point of
    // contact until this window uncovers the icon, then resume gravity.
    std::uintptr_t coveredBy=0;
    float stillTime=0;
    void cover(std::uintptr_t id){
        coveredBy=id;channel=0;reliefLeg=0;
        vx=vy=launch=impact=squeeze=offset=flatten=0;
        resting=true;supported=false;
    }
    void grab(){
        coveredBy=0;stillTime=0;
        goalX=x;goalY=y;
        vx=vy=delay=launch=0;
        channel=0;reliefLeg=0;squeeze=offset=flatten=0;resting=supported=false;pinned=true;
    }
    void relieve(float lane,float targetX,float targetY){
        channel=0;reliefLane=lane;goalX=targetX;goalY=targetY;vx=vy=0;
        reliefLeg=1;resting=supported=false;
    }
    void advanceRelief(){
        // Reach the side first, rise along it, then enter the free space.
        // The speed bound keeps the entire route visible between frames.
        float tx=reliefLeg<=2?reliefLane:goalX;
        float ty=reliefLeg==1?y:goalY;
        float dx=tx-x,dy=ty-y,len=std::hypot(dx,dy);
        float advance=std::min(w,h)*7.5f*step;
        if(len<=advance){
            x=tx;y=ty;
            if(++reliefLeg>3)reliefLeg=0;
        }else{
            x+=dx*advance/len;y+=dy*advance/len;
        }
    }
    void follow(){
        float dx=goalX-x,dy=goalY-y;
        float length=std::hypot(dx,dy);
        float f=std::min(1.f,std::min(w,h)*.30f/std::max(.01f,length));
        x+=dx*f;y+=dy*f;clamp();
        vx=(x-lastX)/step;vy=(y-lastY)/step;
    }
    void clamp(){
        x=std::clamp(x,wall.left+w/2,wall.right-w/2);
        y=std::clamp(y,wall.top+h/2,wall.bottom-h/2);
    }
    void strike(float speed,bool side){
        if(speed<1.6f*h)return;
        float magnitude=std::min(1.f,speed/(10*h));
        if(magnitude>std::abs(impact))impact=side?-magnitude:magnitude;
    }
    void constrain(float rebound=1){
        if(pinned || resting || anchored)return;
        if((x-w/2<=wall.left && vx<0)||(x+w/2>=wall.right && vx>0)){
            strike(std::abs(vx),true);
            vx=std::abs(vx)>w*.4f?-vx*.62f*rebound:0;
        }
        if(y-h/2<=wall.top && vy<0)vy*=-.46f*rebound;
        if(y+h/2>=wall.bottom && vy>0){
            strike(vy,false);
            vy=vy>h*1.18f?-vy*.48f*rebound:0;
            vx*=vy==0?.952f:.91f;
            supported=vy==0;
        }
        clamp();
    }
};
inline bool sameWall(const Body& a,const Body& b){
    return a.wall.left==b.wall.left && a.wall.top==b.wall.top;
}
inline void contact(Body& a,Body& b,float rebound=1){
    if(a.lifted || b.lifted || a.reliefLeg || b.reliefLeg || a.coveredBy || b.coveredBy)return;
    if(a.resting && b.resting)return;
    float dx=b.x-a.x,px=(a.w+b.w)*.5f-std::abs(dx);
    if(px<=0)return;
    float dy=b.y-a.y,py=(a.h+b.h)*.5f-std::abs(dy);
    if(py<=0 || (a.pinned && b.pinned))return;
    bool side=px<py;
    float nx=side?(dx<0?-1.f:1.f):0,ny=side?0:(dy<0?-1.f:1.f);
    float closing=(a.vx-b.vx)*nx+(a.vy-b.vy)*ny;
    // Tiny corrections inside a stack should not wake distant sleeping objects.
    if((a.resting||b.resting) && (closing>45 || std::min(px,py)>2.f)){
        if(!a.anchored)a.resting=false;
        if(!b.anchored)b.resting=false;
    }
    bool fixedA=a.pinned||a.resting||a.anchored;
    bool fixedB=b.pinned||b.resting||b.anchored;
    if(fixedA&&fixedB)return;
    float wa=fixedA?0.f:fixedB?1.f:.5f;
    if(!side && !fixedA && !fixedB){
        if(dy>0 && b.supported)wa=1;
        if(dy<0 && a.supported)wa=0;
    }
    // Fix overlap separately, without giving a stationary or separating
    // pair an artificial rebound. Deep overlap is corrected progressively.
    float wb=1-wa,d=std::min({px,py,.20f*std::min({a.w,a.h,b.w,b.h})});
    a.x-=wa*nx*d;a.y-=wa*ny*d;b.x+=wb*nx*d;b.y+=wb*ny*d;
    if(closing<=0)return;
    a.strike(closing,side);b.strike(closing,side);
    auto j=impactImpulse(a.vx-b.vx,a.vy-b.vy,-nx,-ny,std::min(a.h,b.h),rebound);
    a.vx+=wa*j.x;a.vy+=wa*j.y;b.vx-=wb*j.x;b.vy-=wb*j.y;
    if(!side && j.normal<=closing){
        if(dy>0 && b.supported)a.supported=true;
        if(dy<0 && a.supported)b.supported=true;
    }
}
struct World {
    std::vector<Body> bodies;
    std::vector<Platform> platforms;
    int passThrough=-1;
    float strength=1,rebound=1;
    float time=0,quiet=0,roofMotionUntil=0,nextPressureCheck=0;
    bool asleep=false;
    bool localOnly=false;
    void wake(){quiet=0;asleep=false;}
    void start(){
        wake();time=roofMotionUntil=nextPressureCheck=0;
        std::vector<size_t> order(bodies.size());
        std::iota(order.begin(),order.end(),0);
        std::stable_sort(order.begin(),order.end(),[&](auto i,auto j){
            auto& a=bodies[i];auto& b=bodies[j];
            return a.y==b.y?a.x<b.x:a.y>b.y;
        });
        float gap=std::min(.09f,2.65f/std::max(1.f,float(order.size())));
        for(size_t i=0;i<order.size();i++){
            Body& b=bodies[order[i]];b.clamp();b.delay=i*gap;
            // A small, repeatable drift toward open space breaks perfectly aligned columns.
            float mid=(b.wall.left+b.wall.right)/2;
            float offset=(mid-b.x)/(b.wall.right-b.wall.left);
            b.launch=offset*b.w*3.2f;
            b.vx=b.vy=b.impact=0;b.resting=b.pinned=b.supported=false;
            b.channel=b.coveredBy=0;b.stillTime=0;b.reliefLeg=0;b.sampled=false;
        }
    }
    static bool onTop(const Body& a,const Box& r){
        return std::abs(a.y+a.h*.5f-r.top)<1.25f &&
               a.x+a.w*.5f>r.left+.01f && a.x-a.w*.5f<r.right-.01f;
    }
    bool blocked(float x,float y,const Body& a)const{
        for(const auto& p:platforms){
            auto& r=p.bounds;
            if(x+a.w*.5f>r.left+.001f && x-a.w*.5f<r.right-.001f &&
               y+a.h*.5f>r.top+.001f && y-a.h*.5f<r.bottom-.001f)return true;
        }
        return false;
    }
    void easeTo(Body& a,float x,float y){
        float lane=x,nearest=1e30f;
        for(const auto& p:platforms){
            const auto& r=p.bounds;
            if(y+a.h*.5f>r.top+.01f || a.y+a.h*.5f<=r.top || a.y-a.h*.5f>=r.bottom)continue;
            for(float edge:{r.left-a.w*.5f,r.right+a.w*.5f}){
                float side=std::clamp(edge,a.wall.left+a.w*.5f,a.wall.right-a.w*.5f);
                float distance=std::abs(a.x-side);
                if(distance<nearest && distance<a.w*2){nearest=distance;lane=side;}
            }
        }
        a.relieve(lane,x,y);
    }
    // A narrowing side corridor can be bounded by a screen edge or another
    // application. Keep the body in that corridor while pressure drives it up.
    float corridorEnd(const Body& a,const Platform& wall,float side)const{
        float edge=side>0?wall.bounds.right:wall.bounds.left;
        float end=side>0?a.wall.right:a.wall.left;
        for(auto& p:platforms){
            if(p.id==wall.id || p.bounds.top>=a.y+a.h*.5f || p.bounds.bottom<=a.y-a.h*.5f)continue;
            float other=side>0?p.bounds.left:p.bounds.right;
            if((other-edge)*side>=0 && (end-other)*side>0)end=other;
        }
        return end;
    }
    bool riseAtPinchedSide(Body& a,float speed=0){
        float best=1e30f,side=0,lane=0,roof=0,gap=0;
        std::uintptr_t id=0;
        for(auto& p:platforms){
            auto& r=p.bounds;
            if(r.top-a.h<a.wall.top || a.y+a.h*.5f<=r.top || a.y-a.h*.5f>=r.bottom)continue;
            for(float sign:{1.f,-1.f}){
                float edge=sign>0?r.right:r.left;
                float end=corridorEnd(a,p,sign),width=(end-edge)*sign;
                float distance=(a.x-edge)*sign;
                if(width< -a.w || distance< -a.w || distance>a.w*.55f)continue;
                if(width>a.w+.01f){
                    if(speed*sign<=0 || width>a.w*6 || a.y+a.h*.5f<r.top+a.h*.5f)continue;
                    // A row can jam before the gap closes. Let the icon in
                    // contact with the moving face peel off into the outlet.
                    float occupied=a.w;
                    for(auto& b:bodies)if(&b!=&a && !b.coveredBy && !b.reliefLeg && !b.lifted && sameWall(a,b) &&
                       std::abs(b.y-a.y)<a.h*.6f && (b.x-a.x)*sign>0 && (end-b.x)*sign>0)
                        occupied+=b.w;
                    if(occupied<width+.01f)continue;
                }
                if(std::abs(distance)>=best)continue;
                float x=width<a.w?end-sign*a.w*.5f:edge+sign*a.w*.5f;
                float top=r.top-a.h*.5f;
                // A second window may cover the first outlet. Continue up the
                // connected face instead of crossing through the second window.
                for(size_t i=0;i<platforms.size();++i){
                    float old=top;
                    for(auto& q:platforms)if(q.id!=p.id && x+a.w*.5f>q.bounds.left &&
                       x-a.w*.5f<q.bounds.right && top+a.h*.5f>q.bounds.top &&
                       top-a.h*.5f<q.bounds.bottom)top=q.bounds.top-a.h*.5f;
                    if(top==old)break;
                }
                if(top<a.wall.top+a.h*.5f || x<a.wall.left+a.w*.5f || x>a.wall.right-a.w*.5f)continue;
                best=std::abs(distance);side=sign;lane=x;roof=top;id=p.id;gap=width;
            }
        }
        if(!id)return false;
        a.channel=id;a.channelSide=side;a.channelWidth=gap;a.reliefLane=lane;a.goalX=lane;a.goalY=roof;
        a.flowSpeed=std::clamp(a.h*5.f+std::abs(speed)*.48f,a.h*5.f,a.h*11.f);
        a.reliefLeg=4;a.resting=a.supported=false;
        a.vx=0;a.vy=std::clamp(a.vy,-a.flowSpeed,0.f);
        return true;
    }
    // A top/bottom edge shortens a column. Only the body touching the
    // moving face joins the sideways stream. Other columns stay asleep.
    float verticalGap(const Body& a,const Platform& p,float sign)const{
        float face=sign>0?p.bounds.bottom:p.bounds.top;
        float gap=(sign>0?a.wall.bottom-face:face-a.wall.top);
        for(const auto& q:platforms){
            if(q.id==p.id || a.x+a.w*.5f<=q.bounds.left || a.x-a.w*.5f>=q.bounds.right)continue;
            float dist=(sign>0?q.bounds.top-face:face-q.bounds.bottom);
            if(dist>=0)gap=std::min(gap,dist);
        }
        return gap;
    }
    bool findOutlet(Body& a,const Platform& p,float gap,float preferred=0)const{
        auto& r=p.bounds;
        float sign=a.channelSide;
        float edge=sign>0?r.bottom:r.top;
        float y=std::clamp(edge+sign*(std::min(a.h,gap)-a.h*.5f),a.wall.top+a.h*.5f,a.wall.bottom-a.h*.5f);
        float dir=preferred?preferred:(a.x<(r.left+r.right)*.5f?-1.f:1.f);
        for(float side:{dir,-dir}){
            float x=side>0?r.right+a.w*.5f:r.left-a.w*.5f;
            if(x<a.wall.left+a.w*.5f || x>a.wall.right-a.w*.5f || blocked(x,y,a))continue;
            a.goalX=x;a.goalY=y;a.reliefLane=side;
            return true;
        }
        return false;
    }
    bool slideAtPinchedEdge(Body& a,const Platform& p,float sign,float speed,bool trapped=false){
        float gap=verticalGap(a,p,sign);
        if(gap>a.h*6)return false;
        float need=a.h;
        for(auto& b:bodies)if(&b!=&a && !b.coveredBy && !b.reliefLeg && !b.lifted &&
            sameWall(a,b) && std::abs(b.x-a.x)<a.w*.55f && (b.y-a.y)*sign>0 &&
            (b.y-(sign>0?p.bounds.bottom:p.bounds.top))*sign<gap)need+=b.h;
        if(gap>=need-.1f && !trapped)return false;
        a.channelSide=sign;
        if(!findOutlet(a,p,gap)){a.cover(p.id);return true;}
        a.channel=p.id;a.channelWidth=gap;a.reliefLeg=5;
        a.flowSpeed=std::clamp(a.w*5.f+std::abs(speed)*.55f,a.w*5.f,a.w*12.f);
        a.resting=a.supported=false;
        a.vy=0;a.vx=a.reliefLane*std::clamp(a.vx*a.reliefLane,0.f,a.flowSpeed);
        return true;
    }
    // At a busy corner, make a short turn into the nearest open row.
    // Reserve the landing so consecutive arrivals don't push a whole pile.
    bool turnAtCorner(Body& a,float dir){
        if(!crowded(a,a.x,a.y,1,true))return false;
        for(int ring=1;ring<=int((a.wall.bottom-a.wall.top)/a.h)+3;++ring){
            for(int across=std::min(2,ring);across>=0;--across){
                float x=a.x+dir*across*a.w;
                float y=a.y-(ring-across)*a.h*a.channelSide;
                if(x-a.w*.5f<a.wall.left || x+a.w*.5f>a.wall.right ||
                   y-a.h*.5f<a.wall.top || y+a.h*.5f>a.wall.bottom ||
                   blocked(x,y,a) || crowded(a,x,y,1,true))continue;
                a.relieve(a.x,x,y);
                return true;
            }
        }
        return false;
    }
    void advanceSideways(Body& a,const Platform& p){
        float sign=a.channelSide,gap=verticalGap(a,p,sign);
        if(gap>std::max(a.h,a.channelWidth)+1 || !overlapsX(a,p.bounds)){
            a.channel=0;a.reliefLeg=0;a.vx*=.4f;return;
        }
        if(!findOutlet(a,p,gap,a.reliefLane)){a.cover(p.id);return;}
        a.channelWidth=gap;
        a.flatten+=.30f*(std::clamp(1-gap/a.h,0.f,.72f)-a.flatten);
        float dir=a.reliefLane;
        float speed=std::clamp(a.vx*dir+a.w*84.f*step,0.f,a.flowSpeed);
        float move=std::min(speed*step,std::abs(a.goalX-a.x));
        for(auto& b:bodies)if(&b!=&a && b.channel==a.channel && b.reliefLeg==5 &&
            b.channelSide==sign && b.reliefLane==dir && std::abs(a.y-b.y)<a.h*.75f &&
            ((b.x-a.x)*dir>0 || (a.x==b.x && &b<&a))){
            move=std::min(move,std::max(0.f,(b.x-a.x)*dir-(a.w+b.w)*.47f));
        }
        a.vx=dir*speed;
        a.x+=dir*move;
        a.y+=std::clamp(a.goalY-a.y,-a.h*.095f,a.h*.095f);
        a.clamp();
        if(std::abs(a.goalX-a.x)<.01f){
            a.channel=0;a.reliefLeg=0;
            if(turnAtCorner(a,dir))return;
            a.vx=dir*std::min(a.w*1.6f,speed*.25f);
            a.vy=-sign*std::min(speed*.2f,a.h*1.4f);
        }
    }
    static bool overlapsX(const Body& a,const Box& r){
        return a.x+a.w*.5f>r.left && a.x-a.w*.5f<r.right;
    }
    void advanceFlow(Body& a){
        auto p=std::find_if(platforms.begin(),platforms.end(),[&](auto& q){return q.id==a.channel;});
        if(p==platforms.end()){a.channel=0;a.reliefLeg=0;return;}
        if(a.reliefLeg==5){advanceSideways(a,*p);return;}
        float edge=a.channelSide>0?p->bounds.right:p->bounds.left;
        float end=corridorEnd(a,*p,a.channelSide);
        float gap=(end-edge)*a.channelSide;
        if(gap>std::max(a.w,a.channelWidth)+1){
            a.channel=0;a.reliefLeg=0;a.vy*=.4f;return;
        }
        a.channelWidth=gap;
        a.goalX=a.reliefLane=gap<a.w?end-a.channelSide*a.w*.5f:edge+a.channelSide*a.w*.5f;
        // Compress the visible tile toward the exposed strip while rising.
        float pressure=std::clamp(1-gap/a.w,0.f,.72f);
        a.squeeze+=.30f*(pressure-a.squeeze);
        a.offset=a.channelSide*a.squeeze*a.w*.5f;
        a.vy=std::max(-a.flowSpeed,a.vy-a.h*84.f*step);
        float dy=a.vy*step;
        for(auto& b:bodies)if(&b!=&a && b.channel==a.channel && b.reliefLeg==4 && b.channelSide==a.channelSide &&
            (b.y<a.y || (b.y==a.y && &b<&a)) && std::abs(a.x-b.x)<a.w){
            float gap=a.y-b.y-(a.h+b.h)*.5f;
            dy=std::max(dy,-std::max(0.f,gap));
        }
        float dx=std::clamp(a.reliefLane-a.x,-a.w*.095f,a.w*.095f);
        a.x+=dx;a.y+=dy;a.clamp();
        if(a.y<=a.goalY+.01f){
            a.channel=0;a.reliefLeg=0;
            a.vx=-a.channelSide*std::min(a.w*2.4f,a.flowSpeed*.27f);
            a.vy=-std::min(a.flowSpeed*.24f,a.h*1.75f);
        }
    }

    // Choose a free face of the union. This avoids bouncing between overlapping
    // windows, or forcing an icon into a gap narrower than its body.
    bool resolveWindow(Body& a){
        if(platforms.empty() || a.lifted || a.pinned || a.anchored || a.reliefLeg || a.coveredBy || !blocked(a.x,a.y,a))return false;
        float hw=a.w*.5f,hh=a.h*.5f;
        float best=1e30f,tx=a.x,ty=a.y;
        auto check=[&](float x,float y){
            if(x-hw<a.wall.left || x+hw>a.wall.right || y-hh<a.wall.top || y+hh>a.wall.bottom)return;
            float dx=x-a.x,dy=y-a.y,d=dx*dx+dy*dy;
            if(d>=best || blocked(x,y,a))return;
            best=d;tx=x;ty=y;
        };
        for(auto& p:platforms){
            const auto& r=p.bounds;
            check(a.x,r.top-hh);check(r.left-hw,a.y);
            check(r.right+hw,a.y);check(a.x,r.bottom+hh);
        }
        if(best==1e30f){
            for(auto& p:platforms)for(auto& q:platforms)
                for(float x:{p.bounds.left-hw,p.bounds.right+hw})
                    for(float y:{q.bounds.top-hh,q.bounds.bottom+hh})check(x,y);
            if(best==1e30f)return false; // no exposed cell on this display
        }
        a.resting=false;
        if(std::hypot(tx-a.x,ty-a.y)>std::min(a.w,a.h)*.38f){
            float speed=a.vx;
            a.vx=a.vy=0;
            if(!riseAtPinchedSide(a,speed)){
                if(localOnly && best>1.65f*1.65f*a.h*a.h){
                    for(auto& p:platforms)if(overlaps(a,p.bounds)){
                        // A fast diagonal sweep can catch an already compressed
                        // stack behind the new face, missing a fresh crossing.
                        if(time<=roofMotionUntil){
                            float dir=(a.y>(p.bounds.top+p.bounds.bottom)*.5f)?1.f:-1.f;
                            float speedY=dir>0?p.bottomSpeed:p.topSpeed;
                            float depth=dir>0?p.bounds.bottom-a.y:a.y-p.bounds.top;
                            if(speedY*dir>0 && depth<2*a.h && slideAtPinchedEdge(a,p,dir,speedY,true))return true;
                        }
                        a.cover(p.id);return true;
                    }
                }
                if(!crowded(a,tx,ty,.25f,true) || !makeRoom(a,true))easeTo(a,tx,ty);
            }
            return true;
        }
        float nx=tx>a.x?1.f:tx<a.x?-1.f:0.f;
        float ny=ty>a.y?1.f:ty<a.y?-1.f:0.f;
        if(nx)wallImpulse(a,nx,0,0,0);
        if(ny){
            float surface=0;
            if(ny<0 && time<=roofMotionUntil)for(auto& p:platforms)
                if(std::abs(p.bounds.top-ty-hh)<.01f && tx+hw>p.bounds.left && tx-hw<p.bounds.right){
                    surface=p.roofSpeed;break;
                }
            wallImpulse(a,0,ny,surface,0);
            a.supported=ny<0 && std::abs(a.vy)<.01f;
        }
        a.x=tx;a.y=ty;
        return true;
    }
    // A newly exposed edge may have to accommodate an entire column that was
    // behind a window. Find the next free spot instead of compressing all of
    // these icons into one immovable row between the edge and the screen.
    bool crowded(const Body& a,float x,float y,float slack,bool reserve=false)const{
        for(auto& b:bodies)if(&b!=&a && !b.lifted && !b.coveredBy && sameWall(a,b)){
            auto overlaps=[&](float bx,float by){
                return std::abs(x-bx)<(a.w+b.w)*.5f-slack && std::abs(y-by)<(a.h+b.h)*.5f-slack;
            };
            if(overlaps(b.x,b.y) || (reserve && b.reliefLeg && b.reliefLeg!=5 && overlaps(b.goalX,b.goalY)))return true;
        }
        return false;
    }
    bool makeRoom(Body& a,bool forced=false){
        if(a.resting || a.coveredBy || a.pinned || a.anchored || a.lifted || a.reliefLeg || (!forced && !crowded(a,a.x,a.y,1.f)))return false;
        float best=1e30f,tx=a.x,ty=a.y;
        auto tryAt=[&](float x,float y){
            float dx=x-a.x,dy=y-a.y,dist=dx*dx+dy*dy;
            if(localOnly && (std::abs(dx)>a.w*1.4f || std::abs(dy)>a.h*1.1f))return;
            if(dist>=best || x-a.w*.5f<a.wall.left || x+a.w*.5f>a.wall.right ||
                y-a.h*.5f<a.wall.top || y+a.h*.5f>a.wall.bottom ||
                blocked(x,y,a) || crowded(a,x,y,.25f,true))return;
            best=dist;tx=x;ty=y;
        };
        for(auto& b:bodies)if(&a!=&b && sameWall(a,b)){
            float x=b.reliefLeg?b.goalX:b.x,y=b.reliefLeg?b.goalY:b.y;
            tryAt(x,y-(a.h+b.h)*.5f);
            tryAt(x+(a.w+b.w)*.5f,y);tryAt(x-(a.w+b.w)*.5f,y);
        }
        for(auto& p:platforms)tryAt(a.x,p.bounds.top-a.h*.5f);
        if(best==1e30f && !localOnly){
            for(float y=a.wall.bottom-a.h*.5f;y>=a.wall.top+a.h*.5f;y-=a.h)
                for(float x=a.wall.left+a.w*.5f;x<=a.wall.right-a.w*.5f;x+=a.w)tryAt(x,y);
        }
        if(best==1e30f)return false;
        a.vx=a.vy=0;easeTo(a,tx,ty);
        return true;
    }
    static bool overlaps(const Body& a,const Box& r){
        return a.x+a.w*.5f>r.left && a.x-a.w*.5f<r.right &&
            a.y+a.h*.5f>r.top && a.y-a.h*.5f<r.bottom;
    }
    struct WindowMotion {Box from,to;std::uintptr_t id;};
    struct WindowHit {
        float time=2,face=0,speed=0,tangentSpeed=0,normal=0;
        bool side=false;
        std::uintptr_t id=0;
    };
    WindowHit firstWindowHit(const Body& a,const std::vector<WindowMotion>& motion,float dt)const{
        WindowHit hit;
        const float hw=a.w*.5f,hh=a.h*.5f;
        for(const auto& [from,to,id]:motion){
            // Sweep every edge through the icon's expanded bounds. Use the
            // first crossed face, even if the window has already passed it.
            auto consider=[&](float start,float end,float normal,bool side){
                float center=side?a.x:a.y;
                float oldGap=(center-start)*normal,newGap=(center-end)*normal;
                if(oldGap<-.01f || newGap>.001f || newGap>=oldGap)return;
                float t=std::clamp(oldGap/(oldGap-newGap),0.f,1.f);
                if(t>=hit.time)return;
                float cross=side?a.y:a.x,extent=side?hh:hw;
                float low=side?std::lerp(from.top,to.top,t):std::lerp(from.left,to.left,t);
                float high=side?std::lerp(from.bottom,to.bottom,t):std::lerp(from.right,to.right,t);
                if(cross+extent<=low || cross-extent>=high)return;
                float tangent=side?(to.top-from.top+to.bottom-from.bottom):(to.left-from.left+to.right-from.right);
                hit={t,end,(end-start)/dt,tangent*.5f/dt,normal,side,id};
            };
            consider(from.left-hw,to.left-hw,-1,true);
            consider(from.right+hw,to.right+hw,1,true);
            consider(from.top-hh,to.top-hh,-1,false);
            consider(from.bottom+hh,to.bottom+hh,1,false);
        }
        return hit;
    }
    void wallImpulse(Body& a,float nx,float ny,float wx,float wy){
        auto impulse=impactImpulse(a.vx-wx,a.vy-wy,nx,ny,a.h,rebound);
        if(!impulse.normal)return;
        float limit=std::min(a.w,a.h)*.36f/step;
        a.strike(-(a.vx-wx)*nx-(a.vy-wy)*ny,nx!=0);
        a.vx=std::clamp(a.vx+impulse.x,-limit,limit);
        a.vy=std::clamp(a.vy+impulse.y,-limit,limit);
    }
    bool applyWindowHit(Body& a,const WindowHit& hit){
        if(!hit.normal)return false;
        if(!hit.side)for(auto& p:platforms)
            if(p.id==hit.id && slideAtPinchedEdge(a,p,hit.normal,hit.speed))return true;
        if(hit.side && riseAtPinchedSide(a,hit.speed))return true;
        if(hit.side)wallImpulse(a,hit.normal,0,hit.speed,hit.tangentSpeed);
        else wallImpulse(a,0,hit.normal,hit.tangentSpeed,hit.speed);
        a.supported=false;
        return true;
    }
    void setPlatforms(std::vector<Platform> next,float elapsed=step){
        if(next==platforms){
            roofMotionUntil=0;
            return;
        }
        auto old=std::move(platforms);platforms=std::move(next);
        const float dt=std::clamp(elapsed,step,.12f);
        roofMotionUntil=time+std::clamp(1.5f*dt,2*step,.12f);
        std::vector<WindowMotion> motion;
        for(const auto& from:old){
            auto to=std::find_if(platforms.begin(),platforms.end(),[&](const auto& p){return p.id==from.id;});
            if(to==platforms.end() || from.bounds==to->bounds)continue;
            motion.push_back({from.bounds,to->bounds,to->id});
            to->topSpeed=(to->bounds.top-from.bounds.top)/dt;
            to->bottomSpeed=(to->bounds.bottom-from.bounds.bottom)/dt;
            float left=to->bounds.left-from.bounds.left,right=to->bounds.right-from.bounds.right;
            if(std::abs(left-right)<=1.f)to->roofSpeed=(left+right)*.5f/dt;
            else if(left*right>0)to->roofSpeed=std::copysign(std::min(std::abs(left),std::abs(right)),left)/dt;
        }
        // Only the initial desktop layout may distribute a newly covered
        // column across the screen. Subsequent drags stay local.
        if(!motion.empty())localOnly=true;
        if(platforms.empty())localOnly=false;
        // Window samples only change forces and support. All position changes
        // are deferred to the fixed-step integrator, including large sweeps.
        for(auto& a:bodies){
            if(a.delay>time || a.pinned || a.anchored || a.lifted)continue;
            if(a.coveredBy){
                auto covering=std::find_if(platforms.begin(),platforms.end(),[&](auto& p){return p.id==a.coveredBy;});
                if(covering!=platforms.end() && overlaps(a,covering->bounds))continue;
                a.coveredBy=0;a.resting=false;a.stillTime=0;wake();
            }
            if(a.channel){
                auto p=std::find_if(platforms.begin(),platforms.end(),[&](auto& q){return q.id==a.channel;});
                if(a.reliefLeg==5){
                    if(p!=platforms.end() && overlapsX(a,p->bounds) &&
                       verticalGap(a,*p,a.channelSide)<=std::max(a.h,a.channelWidth)+1)continue;
                    a.vx*=.4f;
                }else if(p!=platforms.end() && a.y+a.h*.5f>p->bounds.top && a.y-a.h*.5f<p->bounds.bottom){
                    float edge=a.channelSide>0?p->bounds.right:p->bounds.left;
                    float gap=(corridorEnd(a,*p,a.channelSide)-edge)*a.channelSide;
                    if(gap<=std::max(a.w,a.channelWidth)+1 && gap>=-a.w){
                        a.goalY=std::max(a.wall.top+a.h*.5f,p->bounds.top-a.h*.5f);
                        continue;
                    }
                }
                a.reliefLeg=0;a.channel=0;a.vy*=.4f;
            }
            if(a.reliefLeg){
                bool nearby=std::abs(a.goalX-a.x)<=1.4f*a.w && std::abs(a.goalY-a.y)<=1.1f*a.h;
                if((nearby || !localOnly) && !platforms.empty() && !blocked(a.goalX,a.goalY,a))continue;
                a.reliefLeg=0;wake();
            }
            bool hit=applyWindowHit(a,firstWindowHit(a,motion,dt));
            if(a.coveredBy)continue;
            bool slide=std::any_of(platforms.begin(),platforms.end(),[&](auto& p){return p.roofSpeed!=0 && onTop(a,p.bounds);});
            if(hit || slide || blocked(a.x,a.y,a)){a.resting=false;a.stillTime=0;wake();}
        }
        releaseUnsupported();
    }
    void releaseUnsupported(){
        // Traverse from the floor up. A moved icon only frees the stack it used to support.
        std::vector<size_t> order(bodies.size());
        std::iota(order.begin(),order.end(),0);
        std::sort(order.begin(),order.end(),[&](auto i,auto j){return bodies[i].y>bodies[j].y;});
        for(auto i:order){
            auto& a=bodies[i];
            if(!a.resting || a.coveredBy || a.anchored || stableBase(a))continue;
            a.resting=a.supported=false;a.stillTime=0;wake();
        }
    }
    bool stableBase(const Body& a)const{
        if(a.y+a.h*.5f>=a.wall.bottom-1)return true;
        for(auto& p:platforms)if(onTop(a,p.bounds))return true;
        for(auto& b:bodies)if(b.resting && !b.coveredBy && sameWall(a,b) &&
            std::abs(b.y-a.y-(a.h+b.h)*.5f)<1.25f &&
            std::abs(b.x-a.x)<(a.w+b.w)*.5f-.01f)return true;
        return false;
    }
    void tick(){
        if(asleep)return;
        time+=step;bool moving=false;
        for(auto& a:bodies){
            a.lastX=a.x;a.lastY=a.y;a.sampled=true;
            a.impact*=.84f;
            if(a.reliefLeg!=5)a.flatten*=.78f;
            if(a.reliefLeg!=4){a.squeeze*=.78f;a.offset*=.78f;}
            a.supported=a.resting && !a.coveredBy;
            if(a.channel){advanceFlow(a);moving=true;continue;}
            if(a.reliefLeg){a.advanceRelief();moving=true;continue;}
            if(a.resting||a.anchored)continue;
            if(a.pinned){a.follow();moving=true;continue;}
            if(a.delay>time){moving=true;continue;}
            if(a.launch!=0){a.vx=a.launch;a.launch=0;}
            float limit=std::min(a.w,a.h)*.36f/step;
            a.vy=std::clamp(a.vy+step*18.5f*strength*a.h,-limit,limit);
            a.vx=std::clamp(a.vx*.998f,-limit,limit);
            a.x+=a.vx*step;a.y+=a.vy*step;a.constrain(rebound);resolveWindow(a);
        }
        for(int pass=0;pass<12;++pass){
            for(size_t i=0;i<bodies.size();++i){
                auto& a=bodies[i];
                if(a.delay>time)continue;
                for(size_t j=i+1;j<bodies.size();++j){
                    auto& b=bodies[j];
                    if((a.pinned && int(j)==passThrough)||(b.pinned && int(i)==passThrough))continue;
                    if(b.delay<=time && sameWall(a,b))contact(a,b,rebound);
                }
                if(!a.reliefLeg)a.constrain(rebound);
                if(!a.resting)resolveWindow(a);
            }
        }
        // Contact iterations may accumulate a large separation correction
        // during compression. Limit the combined travel for the entire tick.
        if(!platforms.empty())for(auto& a:bodies){
            if(a.pinned || a.anchored || a.resting)continue;
            float dist=std::hypot(a.x-a.lastX,a.y-a.lastY);
            float cap=std::min(a.w,a.h)*.36f;
            if(dist>cap){
                a.x=a.lastX+(a.x-a.lastX)*cap/dist;
                a.y=a.lastY+(a.y-a.lastY)*cap/dist;
                moving=true;
            }
        }
        // Let each supported icon settle independently, even while the user
        // continues dragging the window on the other side of the desktop.
        if(localOnly)for(auto& a:bodies){
            if(a.resting || a.anchored || a.pinned || a.delay>time)continue;
            if(a.reliefLeg || std::abs(a.vx)>2 || std::abs(a.vy)>a.h*.25f ||
               std::abs(a.x-a.lastX)>.05f || std::abs(a.y-a.lastY)>.05f || !stableBase(a)){
                a.stillTime=0;continue;
            }
            a.stillTime+=step;
            if(a.stillTime>.16f && !crowded(a,a.x,a.y,1.f) && !blocked(a.x,a.y,a)){
                a.resting=true;a.vx=a.vy=a.impact=a.stillTime=0;
            }
        }
        // A compressed stack can carry residual solver velocity without moving.
        for(auto& a:bodies)if(std::abs(a.vx)>2 ||
            (std::abs(a.vy)>a.h*.24f && std::abs(a.y-a.lastY)>.01f))moving=true;
        quiet=moving?0:quiet+step;
        if(!platforms.empty() && time>=nextPressureCheck){
            nextPressureCheck=time+.12f;
            for(auto& a:bodies){
                if(a.resting || a.delay>time || a.reliefLeg || a.pinned || a.anchored || a.lifted)continue;
                if(crowded(a,a.x,a.y,.10f*std::min(a.w,a.h)) && makeRoom(a))quiet=0;
            }
        }
        if(quiet>.22f){
            if(!platforms.empty()){
                bool repaired=false;
                for(auto& a:bodies)repaired|=makeRoom(a);
                if(repaired){releaseUnsupported();wake();return;}
            }
            for(auto& a:bodies){a.vx=a.vy=a.impact=0;a.resting=true;}
            asleep=true;
        }
    }
};
}

