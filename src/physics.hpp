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
    float roofSpeed=0,topSpeed=0,bottomSpeed=0,leftSpeed=0,rightSpeed=0;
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
    float channelSide=0,flowDir=0,flowSpeed=0,channelWidth=0;
    float laneFrac=1,packedSpan=0;
    float squeeze=0,offset=0,flatten=0;
    // Only used when every exit around a covering window is physically sealed.
    std::uintptr_t coveredBy=0;
    float stillTime=0;
    void cover(std::uintptr_t id){
        coveredBy=id;channel=0;reliefLeg=0;flowDir=0;laneFrac=1;packedSpan=0;
        vx=vy=launch=impact=squeeze=offset=flatten=0;
        resting=true;supported=false;
    }
    void grab(){
        coveredBy=0;stillTime=0;
        goalX=x;goalY=y;
        vx=vy=delay=launch=0;
        channel=0;reliefLeg=0;flowDir=0;laneFrac=1;packedSpan=0;
        squeeze=offset=flatten=0;resting=supported=false;pinned=true;
    }
    void relieve(float lane,float targetX,float targetY){
        channel=0;flowDir=0;packedSpan=0;
        reliefLane=lane;goalX=targetX;goalY=targetY;vx=vy=0;
        reliefLeg=1;resting=supported=false;
    }
    void advanceRelief(){
        // Reach the side first, travel along it, then enter the free space.
        float tx=reliefLeg<=2?reliefLane:goalX;
        float ty=reliefLeg==1?y:goalY;
        float dx=tx-x,dy=ty-y,len=std::hypot(dx,dy);
        float advance=std::min(w,h)*12.f*step;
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
    // pair an artificial rebound. Progressive cap lets chains resolve rigidly.
    float wb=1-wa,d=std::min({px,py,.32f*std::min({a.w,a.h,b.w,b.h})});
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
    float time=0,quiet=0,roofMotionUntil=0,windowTravelCap=0;
    int repairTries=0;
    bool asleep=false;
    bool localOnly=false;
    void wake(){quiet=0;asleep=false;}
    void start(){
        wake();time=roofMotionUntil=windowTravelCap=0;repairTries=0;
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
            b.channel=b.coveredBy=0;b.stillTime=0;b.reliefLeg=0;b.flowDir=0;
            b.laneFrac=1;b.packedSpan=0;b.sampled=false;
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
    static bool overlaps(const Body& a,const Box& r){
        return a.x+a.w*.5f>r.left && a.x-a.w*.5f<r.right &&
            a.y+a.h*.5f>r.top && a.y-a.h*.5f<r.bottom;
    }
    static bool overlapsX(const Body& a,const Box& r){
        return a.x+a.w*.5f>r.left && a.x-a.w*.5f<r.right;
    }
    // Continuity-driven squeeze speed: shrinking a narrow gap or compressing
    // multiple rows/columns strongly amplifies outflow velocity.
    float squeezeFlowSpeed(const Body& a,float unit,float gap,float packed,float pushSpeed,bool withGravity)const{
        float effPacked=std::max(unit,packed);
        float safeGap=std::max(gap,unit*.14f);
        float compRatio=std::clamp(effPacked/safeGap,1.f,5.5f);
        float tight=std::clamp(1.f-gap/unit,0.f,1.f);
        float base=unit*(withGravity?7.5f:5.5f);
        float narrowBurst=unit*(15.f*tight*tight+7.5f*tight);
        float pushDrive=std::max(0.f,pushSpeed)*std::clamp(.65f*compRatio,.65f,3.6f);
        float ceiling=std::min(a.w,a.h)*.34f/step;
        return std::clamp(base+narrowBurst+pushDrive,base,ceiling);
    }
    // A narrowing side corridor can be bounded by a screen edge or another
    // application. Keep the body in that corridor while pressure drives it out.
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
    static float corridorLaneX(const Body& a,float edge,float end,float sign,float gap,float laneFrac){
        if(gap<=a.w)return std::clamp(end-sign*a.w*.5f,a.wall.left+a.w*.5f,a.wall.right-a.w*.5f);
        float nearX=edge+sign*a.w*.5f,farX=end-sign*a.w*.5f;
        float x=nearX+(farX-nearX)*std::clamp(laneFrac,0.f,1.f);
        return std::clamp(x,a.wall.left+a.w*.5f,a.wall.right-a.w*.5f);
    }
    // Gravity favors escaping downward along a pinched side corridor. Upward
    // escape is the fallback when the bottom exit is blocked by the floor,
    // another window, or a floor-to-window stack.
    bool sideExit(const Body& a,const Platform& p,float sign,float x,float& outY,float& outDir,float extraBelow=0)const{
        const auto& r=p.bounds;
        float edge=sign>0?r.right:r.left;
        float bottom=r.bottom+a.h*.5f;
        for(size_t i=0;i<platforms.size();++i){
            float old=bottom;
            for(const auto& q:platforms)if(q.id!=p.id && x+a.w*.5f>q.bounds.left &&
                x-a.w*.5f<q.bounds.right && bottom+a.h*.5f>q.bounds.top &&
                bottom-a.h*.5f<q.bounds.bottom)bottom=q.bounds.bottom+a.h*.5f;
            if(bottom==old)break;
        }
        bool bottomOpen=false;
        if(bottom<=a.wall.bottom-a.h*.5f+.01f){
            float underSpace=a.wall.bottom-r.bottom;
            float packedBelow=extraBelow;
            for(const auto& b:bodies)if(&b!=&a && !b.coveredBy && !b.lifted && sameWall(a,b) &&
                b.y+b.h*.5f>r.bottom-a.h*.25f && std::abs(b.x-x)<a.w*.75f && !b.channel)
                packedBelow+=b.h;
            float underX=std::clamp(edge-sign*a.w*.5f,a.wall.left+a.w*.5f,a.wall.right-a.w*.5f);
            bool spillOpen=!blocked(underX,bottom,a) && !crowded(a,underX,bottom,.2f);
            bottomOpen=(packedBelow+a.h*.85f<=underSpace) || spillOpen;
        }
        float top=r.top-a.h*.5f;
        for(size_t i=0;i<platforms.size();++i){
            float old=top;
            for(const auto& q:platforms)if(q.id!=p.id && x+a.w*.5f>q.bounds.left &&
                x-a.w*.5f<q.bounds.right && top+a.h*.5f>q.bounds.top &&
                top-a.h*.5f<q.bounds.bottom)top=q.bounds.top-a.h*.5f;
            if(top==old)break;
        }
        bool topOpen=(top>=a.wall.top+a.h*.5f-.01f);
        if(bottomOpen){outDir=1.f;outY=bottom;return true;}
        if(topOpen){outDir=-1.f;outY=top;return true;}
        return false;
    }
    bool flowAtPinchedSide(Body& a,float speed=0){
        float best=1e30f,side=0,lane=0,exitY=0,dir=0,gap=0,packed=a.w,frac=1.f;
        std::uintptr_t id=0;
        for(auto& p:platforms){
            auto& r=p.bounds;
            if(a.y+a.h*.5f<=r.top+a.h*.25f || a.y-a.h*.5f>=r.bottom-a.h*.25f)continue;
            for(float sign:{1.f,-1.f}){
                float edge=sign>0?r.right:r.left;
                float end=corridorEnd(a,p,sign),width=(end-edge)*sign;
                float distance=(a.x-edge)*sign;
                if(width<-a.w || distance<-a.w || distance>width+a.w*.5f)continue;
                float occupied=a.w;
                for(auto& b:bodies)if(&b!=&a && !b.coveredBy && !b.lifted && sameWall(a,b) &&
                    std::abs(b.y-a.y)<a.h*.65f && (b.x-edge)*sign>=-b.w*.5f && (end-b.x)*sign>=-b.w*.5f)
                    occupied+=b.w;
                bool pinched=(width<=a.w+.01f) || (occupied>=width-.05f*a.w && width<=a.w*8);
                if(!pinched)continue;
                if(width>a.w+.01f && speed*sign<=0 && distance>a.w*.55f)continue;
                float candFrac=width<=a.w?1.f:std::clamp((distance-a.w*.5f)/std::max(1.f,width-a.w),0.f,1.f);
                float x=corridorLaneX(a,edge,end,sign,width,candFrac);
                float candY=0,candDir=0;
                if(!sideExit(a,p,sign,x,candY,candDir))continue;
                if(std::abs(distance)>=best)continue;
                best=std::abs(distance);side=sign;lane=x;exitY=candY;dir=candDir;
                id=p.id;gap=width;packed=std::max(a.w,occupied);frac=candFrac;
            }
        }
        if(!id)return false;
        a.channel=id;a.channelSide=side;a.flowDir=dir;a.channelWidth=gap;
        a.laneFrac=frac;a.packedSpan=packed;
        a.reliefLane=lane;a.goalX=lane;a.goalY=exitY;
        a.flowSpeed=squeezeFlowSpeed(a,a.h,gap,packed,std::abs(speed),dir>0);
        a.reliefLeg=4;a.resting=a.supported=false;a.stillTime=0;
        a.vx=0;
        a.vy=dir>0?std::clamp(a.vy,0.f,a.flowSpeed):std::clamp(a.vy,-a.flowSpeed,0.f);
        return true;
    }
    // A top/bottom edge shortens a column. Pressure propagates through stacked rows.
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
        float farY=edge+sign*gap;
        float y;
        if(gap<=a.h)y=edge+sign*(gap-a.h*.5f);
        else{
            float nearY=edge+sign*a.h*.5f,endY=farY-sign*a.h*.5f;
            y=nearY+(endY-nearY)*std::clamp(a.laneFrac,0.f,1.f);
        }
        y=std::clamp(y,a.wall.top+a.h*.5f,a.wall.bottom-a.h*.5f);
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
        float edge=sign>0?p.bounds.bottom:p.bounds.top;
        for(auto& b:bodies)if(&b!=&a && !b.coveredBy && !b.lifted &&
            sameWall(a,b) && std::abs(b.x-a.x)<a.w*.60f && (b.y-edge)*sign>=-b.h*.5f &&
            (b.y-edge)*sign<gap+b.h*.5f)need+=b.h;
        if(gap>=need-.1f && !trapped)return false;
        a.channelSide=sign;
        a.laneFrac=gap<=a.h?1.f:std::clamp(((a.y-edge)*sign-a.h*.5f)/std::max(1.f,gap-a.h),0.f,1.f);
        if(!findOutlet(a,p,gap)){a.cover(p.id);return true;}
        a.channel=p.id;a.channelWidth=gap;a.packedSpan=std::max(a.h,need);a.reliefLeg=5;
        a.flowSpeed=squeezeFlowSpeed(a,a.w,gap,a.packedSpan,std::abs(speed),false);
        a.resting=a.supported=false;a.stillTime=0;
        a.vy=0;a.vx=a.reliefLane*std::clamp(a.vx*a.reliefLane,0.f,a.flowSpeed);
        return true;
    }
    // Propagate horizontal pressure across connected multi-column piles.
    void propagateSidePressure(const Platform& p,float sign,float pushSpeed){
        const auto& r=p.bounds;
        float edge=sign>0?r.right:r.left;
        std::vector<size_t> cand;
        for(size_t i=0;i<bodies.size();++i){
            const auto& b=bodies[i];
            if(b.delay>time || b.pinned || b.anchored || b.lifted || b.coveredBy)continue;
            if(b.y+b.h*.5f<=r.top+b.h*.25f || b.y-b.h*.5f>=r.bottom-b.h*.25f)continue;
            float end=corridorEnd(b,p,sign);
            if((b.x-edge)*sign<-b.w*1.15f || (end-b.x)*sign<-b.w*.5f)continue;
            cand.push_back(i);
        }
        if(cand.empty())return;
        std::vector<int> hop(bodies.size(),-1);
        std::vector<size_t> queue;
        for(size_t i:cand){
            const auto& b=bodies[i];
            bool touching=(b.x-edge)*sign<=b.w*.68f;
            bool inChan=(b.channel==p.id && b.reliefLeg==4 && b.channelSide==sign);
            if(touching || inChan){hop[i]=0;queue.push_back(i);}
        }
        if(queue.empty())return;
        for(size_t head=0;head<queue.size();++head){
            size_t ui=queue[head];
            const auto& u=bodies[ui];
            for(size_t vi:cand){
                if(hop[vi]>=0)continue;
                const auto& v=bodies[vi];
                if(!sameWall(u,v))continue;
                float dx=(v.x-u.x)*sign,dy=std::abs(v.y-u.y);
                bool ahead=(dx>-u.w*.15f && dx<=(u.w+v.w)*.64f && dy<(u.h+v.h)*.72f);
                bool stacked=(std::abs(v.x-u.x)<(u.w+v.w)*.58f && dy<=(u.h+v.h)*.62f);
                if(ahead || stacked){hop[vi]=hop[ui]+1;queue.push_back(vi);}
            }
        }
        // Check if this connected cluster is jammed against the far wall/window.
        bool jammed=false;
        float maxW=0;
        for(size_t i:queue)maxW=std::max(maxW,bodies[i].w);
        std::vector<float> rowPacked(queue.size(),0.f);
        float tightestGap=1e30f;
        bool touchesEnd=false;
        for(size_t qi=0;qi<queue.size();++qi){
            const auto& u=bodies[queue[qi]];
            float end=corridorEnd(u,p,sign);
            float g=(end-edge)*sign;
            tightestGap=std::min(tightestGap,g);
            if((end-u.x)*sign<=u.w*.85f)touchesEnd=true;
            float sum=0;
            for(size_t qj=0;qj<queue.size();++qj){
                const auto& v=bodies[queue[qj]];
                if(sameWall(u,v) && std::abs(v.y-u.y)<u.h*.65f)sum+=v.w;
            }
            rowPacked[qi]=sum;
            if(g<=u.w*1.02f || (touchesEnd && g<=sum+.15f*u.w && g<=u.w*8))jammed=true;
        }
        if(jammed){
            // Pick one coherent gravity-first exit direction for the jammed cluster.
            const auto& ref=bodies[queue.front()];
            float refEnd=corridorEnd(ref,p,sign);
            float refGap=(refEnd-edge)*sign;
            float refX=corridorLaneX(ref,edge,refEnd,sign,refGap,1.f);
            float exitY=0,dir=0;
            if(!sideExit(ref,p,sign,refX,exitY,dir))return;
            for(size_t qi=0;qi<queue.size();++qi){
                Body& a=bodies[queue[qi]];
                float end=corridorEnd(a,p,sign);
                float g=(end-edge)*sign;
                bool wasIn=(a.channel==p.id && a.reliefLeg==4 && a.channelSide==sign);
                float frac=wasIn?a.laneFrac:(g<=a.w?1.f:std::clamp(((a.x-edge)*sign-a.w*.5f)/std::max(1.f,g-a.w),0.f,1.f));
                float lane=corridorLaneX(a,edge,end,sign,g,frac);
                float bodyExitY=exitY;
                if(dir>0){
                    bodyExitY=r.bottom+a.h*.5f;
                    for(size_t k=0;k<platforms.size();++k){
                        float old=bodyExitY;
                        for(const auto& q:platforms)if(q.id!=p.id && lane+a.w*.5f>q.bounds.left &&
                            lane-a.w*.5f<q.bounds.right && bodyExitY+a.h*.5f>q.bounds.top &&
                            bodyExitY-a.h*.5f<q.bounds.bottom)bodyExitY=q.bounds.bottom+a.h*.5f;
                        if(bodyExitY==old)break;
                    }
                    bodyExitY=std::min(bodyExitY,a.wall.bottom-a.h*.5f);
                }else{
                    bodyExitY=r.top-a.h*.5f;
                    for(size_t k=0;k<platforms.size();++k){
                        float old=bodyExitY;
                        for(const auto& q:platforms)if(q.id!=p.id && lane+a.w*.5f>q.bounds.left &&
                            lane-a.w*.5f<q.bounds.right && bodyExitY+a.h*.5f>q.bounds.top &&
                            bodyExitY-a.h*.5f<q.bounds.bottom)bodyExitY=q.bounds.top-a.h*.5f;
                        if(bodyExitY==old)break;
                    }
                    bodyExitY=std::max(bodyExitY,a.wall.top+a.h*.5f);
                }
                float packed=std::max(a.w,rowPacked[qi]);
                float spd=squeezeFlowSpeed(a,a.h,g,packed,pushSpeed,dir>0);
                a.channel=p.id;a.channelSide=sign;a.flowDir=dir;a.channelWidth=g;
                a.laneFrac=frac;a.packedSpan=packed;
                a.reliefLane=lane;a.goalX=lane;a.goalY=bodyExitY;
                a.flowSpeed=std::max(a.flowSpeed*.9f,spd);
                a.reliefLeg=4;a.resting=a.supported=false;a.stillTime=0;
                a.vx=0;
                if(dir>0)a.vy=std::clamp(a.vy,0.f,a.flowSpeed);
                else a.vy=std::clamp(a.vy,-a.flowSpeed,0.f);
            }
            wake();
        }else if(pushSpeed>15.f){
            // Free-space domino push: wake the touching chain and transmit push down it.
            for(size_t i:queue){
                Body& a=bodies[i];
                a.resting=false;a.stillTime=0;
                if(hop[i]>=1){
                    float limit=std::min(a.w,a.h)*.36f/step;
                    float target=std::min(pushSpeed*std::pow(.88f,float(hop[i])),limit);
                    if(a.vx*sign<target)a.vx=sign*target;
                }
            }
            wake();
        }
    }
    // Propagate vertical pressure across connected multi-row stacks under/above a window.
    void propagateEdgePressure(const Platform& p,float sign,float pushSpeed){
        const auto& r=p.bounds;
        float edge=sign>0?r.bottom:r.top;
        std::vector<size_t> cand;
        for(size_t i=0;i<bodies.size();++i){
            const auto& b=bodies[i];
            if(b.delay>time || b.pinned || b.anchored || b.lifted || b.coveredBy)continue;
            if(!overlapsX(b,r))continue;
            float gap=verticalGap(b,p,sign);
            if((b.y-edge)*sign<-b.h*1.1f || (b.y-edge)*sign>gap+b.h*.5f)continue;
            cand.push_back(i);
        }
        if(cand.empty())return;
        std::vector<int> hop(bodies.size(),-1);
        std::vector<size_t> queue;
        for(size_t i:cand){
            const auto& b=bodies[i];
            bool touching=(b.y-edge)*sign<=b.h*.68f;
            bool inChan=(b.channel==p.id && b.reliefLeg==5 && b.channelSide==sign);
            if(touching || inChan){hop[i]=0;queue.push_back(i);}
        }
        if(queue.empty())return;
        for(size_t head=0;head<queue.size();++head){
            size_t ui=queue[head];
            const auto& u=bodies[ui];
            for(size_t vi:cand){
                if(hop[vi]>=0)continue;
                const auto& v=bodies[vi];
                if(!sameWall(u,v))continue;
                float dy=(v.y-u.y)*sign,dx=std::abs(v.x-u.x);
                bool stacked=(dy>-u.h*.15f && dy<=(u.h+v.h)*.64f && dx<(u.w+v.w)*.64f);
                bool beside=(std::abs(v.y-u.y)<(u.h+v.h)*.58f && dx<=(u.w+v.w)*.62f);
                if(stacked || beside){hop[vi]=hop[ui]+1;queue.push_back(vi);}
            }
        }
        // Check per-column jamming; if any column is compressed, propagate slide to its rows.
        bool anyJammed=false;
        std::vector<float> colPacked(queue.size(),0.f);
        std::vector<bool> rowJammed(queue.size(),false);
        for(size_t qi=0;qi<queue.size();++qi){
            const auto& u=bodies[queue[qi]];
            float gap=verticalGap(u,p,sign);
            float sum=0;
            for(size_t qj=0;qj<queue.size();++qj){
                const auto& v=bodies[queue[qj]];
                if(sameWall(u,v) && std::abs(v.x-u.x)<u.w*.62f)sum+=v.h;
            }
            colPacked[qi]=sum;
            if(gap<=u.h*6 && (gap<sum-.05f*u.h || gap<=u.h*1.02f)){
                rowJammed[qi]=true;anyJammed=true;
            }
        }
        if(anyJammed){
            for(size_t qi=0;qi<queue.size();++qi){
                Body& a=bodies[queue[qi]];
                float gap=verticalGap(a,p,sign);
                if(gap>a.h*6)continue;
                if(!rowJammed[qi] && gap>=colPacked[qi]+.15f*a.h)continue;
                bool wasIn=(a.channel==p.id && a.reliefLeg==5 && a.channelSide==sign);
                float prevDir=wasIn?a.reliefLane:0.f;
                a.channelSide=sign;
                if(!wasIn)a.laneFrac=gap<=a.h?1.f:std::clamp(((a.y-edge)*sign-a.h*.5f)/std::max(1.f,gap-a.h),0.f,1.f);
                if(!findOutlet(a,p,gap,prevDir)){a.cover(p.id);continue;}
                float packed=std::max(a.h,colPacked[qi]);
                float spd=squeezeFlowSpeed(a,a.w,gap,packed,pushSpeed,false);
                a.channel=p.id;a.channelWidth=gap;a.packedSpan=packed;a.reliefLeg=5;
                a.flowSpeed=std::max(a.flowSpeed*.9f,spd);
                a.resting=a.supported=false;a.stillTime=0;
                a.vy=0;a.vx=a.reliefLane*std::clamp(a.vx*a.reliefLane,0.f,a.flowSpeed);
            }
            wake();
        }else if(pushSpeed>15.f){
            // Free vertical push: wake stacked rows cleanly without overwriting vx.
            for(size_t i:queue){
                bodies[i].resting=false;bodies[i].stillTime=0;
            }
            wake();
        }
    }
    // At a busy bottom/top corner, turn tightly into the adjacent stack beside the window
    // without launching icons on long anti-gravity paths across open desktop space.
    bool turnAtCorner(Body& a,float dir){
        if(!crowded(a,a.x,a.y,1,true))return false;
        for(int ring=1;ring<=4;++ring){
            for(int across=0;across<=std::min(1,ring);++across){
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
        float releaseLim=std::max({a.h,a.packedSpan,a.channelWidth})+1.5f;
        if(gap>releaseLim || !overlapsX(a,p.bounds)){
            a.channel=0;a.reliefLeg=0;a.packedSpan=0;a.vx*=.4f;return;
        }
        if(!findOutlet(a,p,gap,a.reliefLane)){a.cover(p.id);return;}
        a.channelWidth=gap;
        float push=(time<=roofMotionUntil)?(sign>0?p.bottomSpeed:-p.topSpeed):0.f;
        a.flowSpeed=std::max(a.flowSpeed*.94f,squeezeFlowSpeed(a,a.w,gap,a.packedSpan,push,false));
        float tight=std::clamp(1.f-gap/std::max(a.h,a.packedSpan),0.f,1.f);
        a.flatten+=.30f*(std::min(.52f,tight*.72f)-a.flatten);
        float dir=a.reliefLane;
        float accel=a.w*(100.f+300.f*tight)*step;
        float speed=std::clamp(a.vx*dir+accel,0.f,a.flowSpeed);
        float move=std::min(speed*step,std::abs(a.goalX-a.x));
        for(auto& b:bodies)if(&b!=&a && b.channel==a.channel && b.reliefLeg==5 &&
            b.channelSide==sign && b.reliefLane==dir && std::abs(a.y-b.y)<a.h*.72f &&
            ((b.x-a.x)*dir>0 || (a.x==b.x && &b<&a))){
            move=std::min(move,std::max(0.f,(b.x-a.x)*dir-(a.w+b.w)*.47f));
        }
        // Wake sleeping icons still under the window blocking the sliding row.
        for(auto& b:bodies)if(&b!=&a && !b.channel && !b.coveredBy && !b.lifted && !b.pinned && !b.anchored &&
            sameWall(a,b) && overlapsX(b,p.bounds) && std::abs(b.y-a.y)<a.h*.72f &&
            (b.x-a.x)*dir>0 && (b.x-a.x)*dir<(a.w+b.w)*.65f){
            b.resting=false;b.stillTime=0;
            float nudge=std::min(speed*.30f,a.w*1.6f);
            if(b.vx*dir<nudge)b.vx=dir*nudge;
        }
        a.vx=dir*speed;
        a.x+=dir*move;
        a.y+=std::clamp(a.goalY-a.y,-a.h*.22f,a.h*.22f);
        a.clamp();
        if(std::abs(a.goalX-a.x)<.01f){
            a.channel=0;a.reliefLeg=0;a.packedSpan=0;
            if(turnAtCorner(a,dir))return;
            a.vx=dir*std::min(a.w*1.8f,speed*.22f);
            a.vy=-sign*std::min(speed*.15f,a.h*1.2f);
        }
    }
    void advanceFlow(Body& a){
        auto p=std::find_if(platforms.begin(),platforms.end(),[&](auto& q){return q.id==a.channel;});
        if(p==platforms.end()){a.channel=0;a.reliefLeg=0;a.flowDir=0;a.packedSpan=0;return;}
        if(a.reliefLeg==5){advanceSideways(a,*p);return;}
        float sign=a.channelSide;
        float edge=sign>0?p->bounds.right:p->bounds.left;
        float end=corridorEnd(a,*p,sign);
        float gap=(end-edge)*sign;
        float releaseLim=std::max({a.w,a.packedSpan,a.channelWidth})+1.5f;
        if(gap>releaseLim){
            a.channel=0;a.reliefLeg=0;a.flowDir=0;a.packedSpan=0;a.vy*=.4f;return;
        }
        a.channelWidth=gap;
        a.goalX=a.reliefLane=corridorLaneX(a,edge,end,sign,gap,a.laneFrac);
        // Re-validate exit if the window reaches the floor or the space beneath fills up.
        if(a.flowDir==0)a.flowDir=-1.f;
        if(a.flowDir>0 && (p->bounds.bottom+a.h>a.wall.bottom+.01f || a.y>p->bounds.bottom-a.h*1.25f)){
            float newY=0,newDir=0;
            if(sideExit(a,*p,sign,a.reliefLane,newY,newDir) && newDir!=a.flowDir){
                a.flowDir=newDir;a.goalY=newY;a.vy=0;
            }
        }
        float push=(time<=roofMotionUntil)?(sign>0?p->rightSpeed:-p->leftSpeed):0.f;
        a.flowSpeed=std::max(a.flowSpeed*.94f,squeezeFlowSpeed(a,a.h,gap,a.packedSpan,push,a.flowDir>0));
        // Compress the visible tile toward the exposed strip while flowing.
        float tight=std::clamp(1.f-gap/std::max(a.w,a.packedSpan),0.f,1.f);
        float singleTight=std::clamp(1.f-gap/a.w,0.f,1.f);
        a.squeeze+=.30f*(std::min(.58f,tight*.72f)-a.squeeze);
        a.offset=sign*singleTight*a.squeeze*a.w*.5f;
        float accel=a.h*(100.f+320.f*tight)*step+(a.flowDir>0?step*18.5f*strength*a.h:0.f);
        float speed=std::clamp(a.vy*a.flowDir+accel,0.f,a.flowSpeed);
        float move=std::min(speed*step,std::max(0.f,(a.goalY-a.y)*a.flowDir));
        for(auto& b:bodies)if(&b!=&a && b.channel==a.channel && b.reliefLeg==4 &&
            b.channelSide==sign && b.flowDir==a.flowDir && std::abs(a.x-b.x)<a.w*.78f &&
            ((b.y-a.y)*a.flowDir>0 || (b.y==a.y && &b<&a))){
            float clearance=(b.y-a.y)*a.flowDir-(a.h+b.h)*.5f;
            move=std::min(move,std::max(0.f,clearance));
        }
        float dx=std::clamp(a.reliefLane-a.x,-a.w*.24f,a.w*.24f);
        a.vy=a.flowDir*speed;
        a.x+=dx;a.y+=a.flowDir*move;a.clamp();
        if((a.y-a.goalY)*a.flowDir>=-.01f){
            float dir=a.flowDir;
            a.channel=0;a.reliefLeg=0;a.flowDir=0;a.packedSpan=0;
            if(dir<0){
                a.vx=-sign*std::min(a.w*2.4f,a.flowSpeed*.24f);
                a.vy=-std::min(a.flowSpeed*.24f,a.h*2.5f);
            }else{
                a.vx=-sign*std::min(a.w*1.6f,a.flowSpeed*.14f);
                a.vy=std::min(a.flowSpeed*.45f,a.h*5.0f);
            }
        }
    }

    // Choose a free face of the union. Solid windows never swallow icons when
    // any exterior escape exists; only a fully sealed trap may cover an icon.
    bool resolveWindow(Body& a,bool firstPass=false){
        if(platforms.empty() || a.lifted || a.pinned || a.anchored || a.reliefLeg || a.coveredBy || !blocked(a.x,a.y,a))return false;
        // First check if this icon is actually pinched between a window and a boundary.
        if(localOnly){
            for(auto& p:platforms)if(overlaps(a,p.bounds)){
                float speedX=std::abs(p.rightSpeed)>std::abs(p.leftSpeed)?p.rightSpeed:p.leftSpeed;
                if(flowAtPinchedSide(a,time<=roofMotionUntil?speedX:a.vx))return true;
                float dir=(a.y>(p.bounds.top+p.bounds.bottom)*.5f)?1.f:-1.f;
                float speedY=time<=roofMotionUntil?(dir>0?p.bottomSpeed:p.topSpeed):a.vy;
                float gap=verticalGap(a,p,dir);
                if(gap<=a.h*1.05f && slideAtPinchedEdge(a,p,dir,speedY,true))return true;
            }
        }
        float hw=a.w*.5f,hh=a.h*.5f;
        float bestScore=1e30f,bestDist2=1e30f,tx=a.x,ty=a.y;
        float faceVx=0,faceVy=0;
        auto check=[&](float x,float y,float vx,float vy,bool aligned){
            if(x-hw<a.wall.left || x+hw>a.wall.right || y-hh<a.wall.top || y+hh>a.wall.bottom)return;
            float dx=x-a.x,dy=y-a.y,d2=dx*dx+dy*dy;
            float score=aligned?d2*.42f:d2;
            if(score>=bestScore || blocked(x,y,a))return;
            bestScore=score;bestDist2=d2;tx=x;ty=y;faceVx=vx;faceVy=vy;
        };
        const bool movingNow=time<=roofMotionUntil;
        for(auto& p:platforms){
            const auto& r=p.bounds;
            float roof=movingNow?p.roofSpeed:0;
            float ts=movingNow?p.topSpeed:0,bs=movingNow?p.bottomSpeed:0;
            float ls=movingNow?p.leftSpeed:0,rs=movingNow?p.rightSpeed:0;
            check(a.x,r.top-hh,roof,ts,ts<-40.f);
            check(r.left-hw,a.y,ls,0,ls<-40.f);
            check(r.right+hw,a.y,rs,0,rs>40.f);
            check(a.x,r.bottom+hh,0,bs,bs>40.f);
        }
        if(bestDist2==1e30f){
            for(auto& p:platforms)for(auto& q:platforms)
                for(float x:{p.bounds.left-hw,p.bounds.right+hw})
                    for(float y:{q.bounds.top-hh,q.bounds.bottom+hh})check(x,y,0,0,false);
            if(bestDist2==1e30f){
                for(auto& p:platforms)if(overlaps(a,p.bounds)){a.cover(p.id);return true;}
                return false;
            }
        }
        a.resting=false;a.stillTime=0;
        // On initial enable (!localOnly), icons that start buried behind a
        // stationary window step straight out behind the opaque window to the
        // nearest open exit on that window's own edge, then immediately hand off
        // to real gravity and contact physics — never roaming across open space.
        float dist=std::sqrt(bestDist2);
        if(!localOnly && (dist>std::min(a.w,a.h)*.38f || crowded(a,tx,ty,1.f))){
            if(firstPass){
                if(crowded(a,tx,ty,1.f) && std::abs(tx-a.x)>std::abs(ty-a.y)){
                    for(int k=1;k<=int((a.wall.bottom-a.wall.top)/a.h);++k){
                        float cy=ty-k*a.h;
                        if(cy-hh<a.wall.top)break;
                        if(!blocked(tx,cy,a) && !crowded(a,tx,cy,1.f)){ty=cy;break;}
                    }
                }
                a.x=a.lastX;a.y=a.lastY;
                float rdx=tx-a.x,rdy=ty-a.y,rdist=std::hypot(rdx,rdy);
                float stepOut=std::min(a.w,a.h)*.34f;
                if(rdist<=stepOut || rdist<.001f){
                    a.x=tx;a.y=ty;
                    float nx=rdist>.001f?rdx/rdist:0.f,ny=rdist>.001f?rdy/rdist:0.f;
                    a.vx=nx*a.w*1.8f;
                    a.vy=ny<0?-a.h*1.4f:ny*a.h*.8f;
                }else{
                    a.x+=rdx*stepOut/rdist;a.y+=rdy*stepOut/rdist;
                    a.vx=a.vy=0;
                }
            }
            return true;
        }
        // Rigid solid projection: push the icon cleanly onto the window face
        // and transfer face velocity so a moving window never swallows icons.
        float nx=tx>a.x?1.f:tx<a.x?-1.f:0.f;
        float ny=ty>a.y?1.f:ty<a.y?-1.f:0.f;
        if(nx)wallImpulse(a,nx,0,faceVx,0);
        if(ny){
            wallImpulse(a,0,ny,faceVx,faceVy);
            a.supported=ny<0 && std::abs(a.vy)<.01f;
        }
        a.x=tx;a.y=ty;
        // Wake any sleeping icon directly in front of the projected position so
        // the contact solver cascades the rigid push immediately.
        for(auto& b:bodies)if(&b!=&a && b.resting && !b.coveredBy && !b.anchored && sameWall(a,b) &&
            std::abs(b.x-a.x)<(a.w+b.w)*.52f && std::abs(b.y-a.y)<(a.h+b.h)*.52f){
            b.resting=false;b.stillTime=0;
        }
        return true;
    }
    bool crowded(const Body& a,float x,float y,float slack,bool reserve=false)const{
        for(auto& b:bodies)if(&b!=&a && !b.lifted && !b.coveredBy && sameWall(a,b)){
            auto hit=[&](float bx,float by){
                return std::abs(x-bx)<(a.w+b.w)*.5f-slack && std::abs(y-by)<(a.h+b.h)*.5f-slack;
            };
            if(hit(b.x,b.y) || (reserve && b.reliefLeg && b.reliefLeg!=5 && hit(b.goalX,b.goalY)))return true;
        }
        return false;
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
        float limit=std::max(std::min(a.w,a.h)*.36f/step,std::hypot(wx,wy)*1.15f);
        a.strike(-(a.vx-wx)*nx-(a.vy-wy)*ny,nx!=0);
        a.vx=std::clamp(a.vx+impulse.x,-limit,limit);
        a.vy=std::clamp(a.vy+impulse.y,-limit,limit);
    }
    bool applyWindowHit(Body& a,const WindowHit& hit){
        if(!hit.normal)return false;
        if(!hit.side)for(auto& p:platforms)
            if(p.id==hit.id && slideAtPinchedEdge(a,p,hit.normal,hit.speed))return true;
        if(hit.side && flowAtPinchedSide(a,hit.speed))return true;
        if(hit.side)wallImpulse(a,hit.normal,0,hit.speed,hit.tangentSpeed);
        else wallImpulse(a,0,hit.normal,hit.tangentSpeed,hit.speed);
        a.supported=false;
        return true;
    }
    void setPlatforms(std::vector<Platform> next,float elapsed=step){
        if(next==platforms){
            roofMotionUntil=0;windowTravelCap=0;
            return;
        }
        auto old=std::move(platforms);platforms=std::move(next);
        repairTries=0;
        const float dt=std::clamp(elapsed,step,.12f);
        roofMotionUntil=time+std::clamp(1.5f*dt,2*step,.12f);
        std::vector<WindowMotion> motion;
        float maxEdgeTick=0;
        for(const auto& from:old){
            auto to=std::find_if(platforms.begin(),platforms.end(),[&](const auto& p){return p.id==from.id;});
            if(to==platforms.end() || from.bounds==to->bounds)continue;
            motion.push_back({from.bounds,to->bounds,to->id});
            to->topSpeed=(to->bounds.top-from.bounds.top)/dt;
            to->bottomSpeed=(to->bounds.bottom-from.bounds.bottom)/dt;
            to->leftSpeed=(to->bounds.left-from.bounds.left)/dt;
            to->rightSpeed=(to->bounds.right-from.bounds.right)/dt;
            float left=to->bounds.left-from.bounds.left,right=to->bounds.right-from.bounds.right;
            if(std::abs(left-right)<=1.f)to->roofSpeed=(left+right)*.5f/dt;
            else if(left*right>0)to->roofSpeed=std::copysign(std::min(std::abs(left),std::abs(right)),left)/dt;
            float edgeSpeed=std::max({std::abs(to->leftSpeed),std::abs(to->rightSpeed),
                                      std::abs(to->topSpeed),std::abs(to->bottomSpeed)});
            maxEdgeTick=std::max(maxEdgeTick,edgeSpeed*step);
        }
        windowTravelCap=maxEdgeTick;
        // Only the initial desktop layout may distribute a newly covered
        // column across the screen. Subsequent drags stay local.
        if(!motion.empty())localOnly=true;
        if(platforms.empty())localOnly=false;
        // Window samples only change forces, channels and support. All position
        // changes are deferred to the fixed-step integrator.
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
                    float lim=std::max({a.h,a.packedSpan,a.channelWidth})+1.5f;
                    if(p!=platforms.end() && overlapsX(a,p->bounds) &&
                       verticalGap(a,*p,a.channelSide)<=lim)continue;
                    a.vx*=.4f;
                }else if(p!=platforms.end() && a.y+a.h*.5f>p->bounds.top && a.y-a.h*.5f<p->bounds.bottom){
                    float edge=a.channelSide>0?p->bounds.right:p->bounds.left;
                    float end=corridorEnd(a,*p,a.channelSide);
                    float gap=(end-edge)*a.channelSide;
                    float lim=std::max({a.w,a.packedSpan,a.channelWidth})+1.5f;
                    if(gap<=lim && gap>=-a.w){
                        a.goalX=a.reliefLane=corridorLaneX(a,edge,end,a.channelSide,gap,a.laneFrac);
                        if(a.flowDir>0){
                            if(p->bounds.bottom+a.h<=a.wall.bottom+.01f){
                                a.goalY=std::min(a.wall.bottom-a.h*.5f,p->bounds.bottom+a.h*.5f);
                                continue;
                            }
                            float newY=0,newDir=0;
                            if(sideExit(a,*p,a.channelSide,a.reliefLane,newY,newDir)){
                                a.flowDir=newDir;a.goalY=newY;a.vy=0;continue;
                            }
                        }else{
                            a.goalY=std::max(a.wall.top+a.h*.5f,p->bounds.top-a.h*.5f);
                            continue;
                        }
                    }
                }
                a.reliefLeg=0;a.channel=0;a.flowDir=0;a.packedSpan=0;a.vy*=.4f;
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
        // Propagate multi-column and multi-row squeeze/push chains from every moving face.
        for(const auto& p:platforms){
            if(p.rightSpeed>1.f)propagateSidePressure(p,1.f,p.rightSpeed);
            if(p.leftSpeed<-1.f)propagateSidePressure(p,-1.f,-p.leftSpeed);
            if(p.bottomSpeed>1.f)propagateEdgePressure(p,1.f,p.bottomSpeed);
            if(p.topSpeed<-1.f)propagateEdgePressure(p,-1.f,-p.topSpeed);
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
            float limit=std::max(std::min(a.w,a.h)*.36f/step,time<=roofMotionUntil?windowTravelCap*1.15f/step:0.f);
            a.vy=std::clamp(a.vy+step*18.5f*strength*a.h,-limit,limit);
            a.vx=std::clamp(a.vx*.998f,-limit,limit);
            a.x+=a.vx*step;a.y+=a.vy*step;a.constrain(rebound);resolveWindow(a,true);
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
        // during compression. Keep travel bounded smoothly while still allowing
        // pushed icons to stay ahead of a fast-moving rigid window.
        if(!platforms.empty())for(auto& a:bodies){
            if(a.pinned || a.anchored || a.resting)continue;
            float dist=std::hypot(a.x-a.lastX,a.y-a.lastY);
            float cap=std::max(std::min(a.w,a.h)*.36f,time<=roofMotionUntil?windowTravelCap*1.05f:0.f);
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
        for(auto& a:bodies)if((!a.coveredBy && !a.pinned && !a.anchored && blocked(a.x,a.y,a)) ||
            std::abs(a.vx)>2 || (std::abs(a.vy)>a.h*.24f && std::abs(a.y-a.lastY)>.01f))moving=true;
        quiet=moving?0:quiet+step;
        if(quiet>.22f){
            if(!platforms.empty() && repairTries<8){
                // If any icons remain slightly overlapped after settling near a window,
                // wake them with a short physical separation nudge instead of anti-gravity rails.
                bool nudged=false;
                for(auto& a:bodies){
                    if(a.coveredBy || a.pinned || a.anchored || a.lifted || a.reliefLeg)continue;
                    if(!crowded(a,a.x,a.y,1.f))continue;
                    float pushX=0,pushY=0;
                    for(const auto& b:bodies)if(&b!=&a && !b.coveredBy && !b.lifted && sameWall(a,b) &&
                        std::abs(a.x-b.x)<(a.w+b.w)*.5f-1.f && std::abs(a.y-b.y)<(a.h+b.h)*.5f-1.f){
                        pushX+=(a.x>=b.x?1.f:-1.f);
                        pushY+=(a.y<=b.y?-1.f:1.f);
                    }
                    a.resting=false;a.stillTime=0;
                    a.vx+=(pushX>=0?1.f:-1.f)*a.w*1.6f;
                    a.vy=std::min(a.vy,-a.h*2.2f+(pushY>0?a.h*.5f:0.f));
                    nudged=true;
                }
                if(nudged){++repairTries;releaseUnsupported();wake();return;}
            }
            for(auto& a:bodies){a.vx=a.vy=a.impact=0;a.resting=true;}
            asleep=true;
        }
    }
};
}
