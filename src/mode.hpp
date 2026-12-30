#pragma once
#include "layout.hpp"
#include "settings.hpp"
#include "window_boxes.hpp"
#include "drag.hpp"
#include "motion.hpp"
#include <chrono>

namespace gd {
using Clock=std::chrono::steady_clock;
struct Mode {
    Desktop d;
    World w;
    Snapshot layout;
    Effect fx;
    std::unique_ptr<MotionLayer> layer;
    ComPtr<Incoming> incoming;
    POINT dropped{},boxStart{};
    Selection baseSelection;
    ULONGLONG outsideSince=0,dropUntil=0;
    ~Mode(){if(active)finish();}

    Clock::time_point prev;
    double remainder=0;
    bool active=false,closing=false;
    ULONGLONG refreshAt{},recycleUntil{};
    POINT recycleCenter{};
    std::wstring toRecycle;



    int retries=0;
    void begin(){
        if(layout.load()){
            restore(layout);
            std::filesystem::remove(recordPath());
            return;
        }
        d.read();
        layout.capture(d);
        if(d.entries.empty())throw HRESULT_FROM_WIN32(ERROR_NOT_FOUND);
        layer=std::make_unique<MotionLayer>();
        layer->create(d,this,onInput);
        cacheKinds();
        SHELLFLAGSTATE prefs{};SHGetSettings(&prefs,SSF_DOUBLECLICKINWEBVIEW);
        singleOpen=!prefs.fDoubleClickInWebView;
        incoming.Attach(new Incoming);
        check(RegisterDragDrop(layer->hwnd,incoming.Get()));
        active=true;
        restart();
        simulate();
    }
    void finish(){
        if(!active)return;
        closing=true;active=false;
        closeInlineEditor();
        cancelLeft();
        if(layer){
            RevokeDragDrop(layer->hwnd);
            layer->hide();
        }
        incoming.Reset();fx.finish();
    }
    Settings prefs;
    WindowBoxes windows;
    void configure(const Settings& s){
        bool changed=prefs.windowCollision!=s.windowCollision;
        prefs=s;
        w.strength=s.value[0]*.01f;w.rebound=s.value[1]*.01f;
        if(active && changed){
            if(s.windowCollision)windows.poll(w,d,true);
            else w.setPlatforms({});
            layer->dirty=true;
        }
    }
    void restart(){
        w=World{};configure(prefs);
        for(auto& e:d.entries){
            auto it=layout.original.find(e.key);
            w.bodies.push_back(makeBody(d,it==layout.original.end()?e.pos:it->second));
        }
        w.start();
        if(prefs.windowCollision)windows.poll(w,d,true);
        layer->dirty=true;
        prev=Clock::now();remainder=0;
        refreshAt=GetTickCount64()+150;nextFullScan=refreshAt+6000;
    }
    bool animating()const{return layer && (!w.asleep || layer->dirty || fx.sprite || leftActive() || layer->boxing);}
    int held=-1;
    bool middleDown=false;
    float grabX=0,grabY=0,flickX=0,flickY=0;
    Clock::time_point grabbedAt{};
    POINT lastGrab{};
    void grab(POINT p){
        for(int i=int(w.bodies.size())-1;i>=0;--i){
            Body& b=w.bodies[i];
            if(std::abs(p.x-b.x)>b.w*.5f || std::abs(p.y-b.y)>b.h*.5f)continue;
            held=i;grabX=b.x-p.x;grabY=b.y-p.y;
            lastGrab=p;flickX=flickY=0;
            grabbedAt=Clock::now();b.grab();
            w.releaseUnsupported();w.wake();
            prev=grabbedAt;remainder=0;
            return;
        }
    }
    void pull(POINT p){
        if(held<0 || same(p,lastGrab))return;
        auto now=Clock::now();
        auto& b=w.bodies[held];
        float dt=std::max(.003f,std::chrono::duration<float>(now-grabbedAt).count());
        float memory=std::exp(-dt/.03f);
        flickX=memory*flickX+(1-memory)*(p.x-lastGrab.x)/dt;
        flickY=memory*flickY+(1-memory)*(p.y-lastGrab.y)/dt;
        b.goalX=p.x+grabX;b.goalY=p.y+grabY;
        lastGrab=p;grabbedAt=now;
    }
    void letGo(){
        if(held<0)return;
        auto& b=w.bodies[held];
        bool fast=Clock::now()-grabbedAt<std::chrono::milliseconds(72);
        b.vx=fast?std::clamp(flickX*prefs.value[2]*.01f,-1750.f,1750.f):0;
        b.vy=fast?std::clamp(flickY*prefs.value[2]*.01f,-1750.f,1750.f):0;
        b.lifted=b.pinned=false;held=-1;w.wake();
    }
    struct Pointer {
        HWND owner{};
        int index=-1;
        POINT start{},last{};
        bool dragged=false,armed=false,shown=false;
        Body original{};
        ULONGLONG dwell=0;
    } pointer;
    std::map<std::wstring,Drop> kinds;
    std::wstring lastKey;
    ULONGLONG lastClick=0;
    POINT clickPoint{};
    bool shellBusy=false;

    bool singleOpen=false;
    ULONGLONG nextFullScan=0;
    void cacheKinds(){
        for(auto& e:d.entries)if(!kinds.count(e.key))kinds.emplace(e.key,kind(e));
    }
    int bodyAt(POINT p)const{
        for(int i=int(w.bodies.size())-1;i>=0;--i){
            auto& b=w.bodies[i];
            if(std::abs(p.x-b.x)<=b.w*.5f && std::abs(p.y-b.y)<=b.h*.5f)return i;
        }
        return -1;
    }

    bool leftActive()const{return pointer.index>=0;}
    void beginLeft(HWND h,POINT p,int i){
        outsideSince=0;pointer={};pointer.owner=h;pointer.index=i;
        pointer.start=pointer.last=p;pointer.original=w.bodies[i];
        SetCapture(h);
        // Catch moving objects immediately, before the first move arrives.
        if(!w.asleep)grab(p);
    }
    void clearAim(){
        if(w.passThrough>=0 && w.passThrough<int(w.bodies.size())){
            w.bodies[w.passThrough].anchored=false;
            w.releaseUnsupported();
        }
        w.passThrough=-1;pointer.dwell=0;pointer.armed=pointer.shown=false;
        if(layer)layer->progress=0;
    }
    Drop aimKind()const{return kinds.at(d.entries[w.passThrough].key);}
    void aim(POINT p,ULONGLONG now,bool lift=false){
        if(!leftActive()||held<0)return;
        auto& g=pointer;
        w.bodies[held].lifted=lift;
        float speed=lift?0.f:std::hypot(flickX,flickY);
        // Retain an acquired target across small cursor jitters. An actual sweep
        // can break away and trade momentum again before release.
        if(w.passThrough>=0){
            const auto& t=w.bodies[w.passThrough];
            if(std::abs(t.x-p.x)>t.w*.64f || std::abs(t.y-p.y)>t.h*.64f || speed>1150.f)
                clearAim();
        }
        if(w.passThrough<0 && speed<800.f){
            float best=1e8f;
            for(int i=0;i<int(w.bodies.size());++i){
                auto& b=w.bodies[i];
                if(i==held || b.coveredBy || b.reliefLeg || !sameWall(b,w.bodies[held]) || b.delay>w.time ||
                   (!lift && !b.resting && std::hypot(b.vx,b.vy)>45.f) ||
                   kinds.at(d.entries[i].key)==Drop::none)continue;
                float dx=b.x-p.x,dy=b.y-p.y;
                float distance=std::hypot(dx/b.w,dy/b.h);
                float approach=dx*flickX+dy*flickY;
                if(distance>1.35f || (distance>.64f && (approach<=0 || speed<8)))continue;
                float cross=lift?0.f:std::abs(dx*flickY-dy*flickX)/(speed+1);
                if(distance>.64f && cross>b.w*.55f)continue;
                float score=distance+.25f*cross/b.w;
                if(score<best){best=score;w.passThrough=i;}
            }
            if(w.passThrough>=0)w.bodies[w.passThrough].anchored=true;
        }
        if(w.passThrough<0)return;
        auto& t=w.bodies[w.passThrough];
        bool inside=std::abs(p.x-t.x)<=t.w*.55f && std::abs(p.y-t.y)<=t.h*.55f;
        if(!inside || speed>740.f){
            g.dwell=0;g.armed=g.shown=false;
            if(layer)layer->progress=0;
            return;
        }
        if(!g.dwell)g.dwell=now;
        DWORD delay=aimKind()==Drop::recycle?300:(aimKind()==Drop::folder?220:150);
        delay=delay*prefs.value[3]/100;
        if(layer)layer->progress=std::min(1.f,float(now-g.dwell)/delay);
        g.armed=now-g.dwell>=delay;
    }
    const wchar_t* hint()const{
        if(w.passThrough<0)return nullptr;
        switch(aimKind()){
            case Drop::recycle:return pointer.armed?L"松开移入回收站":L"回收站 · 停留确认";
            case Drop::application:return pointer.armed?L"松开用此应用打开":L"应用 · 停留打开";
            default:return pointer.armed?L"松开投放到文件夹":L"文件夹 · 停留投放";
        }
    }
    void moveLeft(POINT p,ULONGLONG now){
        if(!leftActive())return;
        auto& g=pointer;
        if(!g.dragged){
            if(abs(p.x-g.start.x)<GetSystemMetrics(SM_CXDRAG) &&
               abs(p.y-g.start.y)<GetSystemMetrics(SM_CYDRAG))return;
            if(held<0)grab(g.start);
            if(held!=g.index){cancelLeft();return;}
            g.dragged=true;lastClick=0;
        }
        pull(p);
        if(same(p,lastGrab) && Clock::now()-grabbedAt>std::chrono::milliseconds(52))flickX=flickY=0;
        POINT screen=p;ClientToScreen(d.list,&screen);
        if(zone(d.list,screen)==Zone::desktop)
            aim(p,now,(GetAsyncKeyState(VK_SPACE)&0x8000)!=0);
        else{
            clearAim();
            w.bodies[held].lifted=true;
        }
        g.last=p;
    }

    Pointer detach(){
        outsideSince=0;Pointer old=pointer;pointer={};clearAim();
        if(old.owner && GetCapture()==old.owner)ReleaseCapture();
        return old;
    }
    void returnSource(const Pointer& g){
        letGo();
        auto& b=w.bodies[g.index];
        b=g.original;b.resting=false;b.pinned=false;
        b.vx=b.vy=b.launch=b.delay=0;
        b.sampled=false;w.wake();
    }
    void cancelLeft(){
        if(!leftActive())return;
        auto g=detach();
        if(held>=0)returnSource(g);
    }
    void finishLeft(POINT p){
        if(!leftActive())return;
        moveLeft(p,GetTickCount64());
        if(!leftActive())return;
        int dest=pointer.shown && pointer.armed?w.passThrough:-1;
        auto g=detach();
        if(!g.dragged){
            if(held>=0)letGo();
            auto& e=d.entries[g.index];
            auto now=GetTickCount64();
            bool open=singleOpen || (lastKey==e.key && now-lastClick<=GetDoubleClickTime()
                && abs(p.x-clickPoint.x)<=GetSystemMetrics(SM_CXDOUBLECLK)
                && abs(p.y-clickPoint.y)<=GetSystemMetrics(SM_CYDOUBLECLK));
            clickPoint=p;lastKey=e.key;lastClick=open?0:now;
            clickItem(d,g.index,open);
            return;
        }
        if(dest<0){letGo();return;}
        POINT screen=p;ClientToScreen(d.list,&screen);
        if(!onDesktop(screen)){letGo();return;}
        auto& source=d.entries[g.index];auto& target=d.entries[dest];
        Drop action=kinds.at(target.key);
        POINT center=iconPosition(w.bodies[dest],d.size);
        center.x+=d.size/2;center.y+=d.size/2;ClientToScreen(d.list,&center);
        returnSource(g);
        shellBusy=true;
        Icon image;image.get(source);
        if(deliver(source,target,screen,action)){
            if(action==Drop::recycle){
                recycleCenter=center;toRecycle=source.key;recycleUntil=GetTickCount64()+6000;
                std::swap(pendingIcon.value,image.value);
            }else fx.play(center,d.size,action,image);
        }
        shellBusy=false;
        refreshAt=0;prev=Clock::now();
        sync(GetTickCount64());
    }
    void transfer(){
        // Do not hide the canvas while Windows owns the cross-window drag.
        const auto g=detach();
        auto& carried=w.bodies[held];
        carried.lifted=true;
        shellBusy=true;incoming->outgoing=true;
        auto& source=d.entries[g.index];
        auto data=dataFor(source);
        ComPtr<Outgoing> drag;
        drag.Attach(new Outgoing(d.list));
        if(data && (GetAsyncKeyState(VK_LBUTTON)&0x8000)){
            DWORD result=0;
            HRESULT hr=DoDragDrop(data.Get(),drag.Get(),DROPEFFECT_COPY|DROPEFFECT_MOVE|DROPEFFECT_LINK,&result);
            if(hr==DRAGDROP_S_DROP && result){
                Icon image;image.get(source);
                POINT pt{};GetCursorPos(&pt);
                fx.play(pt,d.size,Drop::application,image);
            }
        }
        incoming->outgoing=false;shellBusy=false;
        outsideSince=0;refreshAt=0;prev=Clock::now();
        if(drag->returned && (GetAsyncKeyState(VK_LBUTTON)&0x8000)){
            POINT p{};GetCursorPos(&p);
            pointer=g;pointer.owner=layer->hwnd;pointer.dwell=0;
            pointer.armed=pointer.shown=false;SetCapture(layer->hwnd);
            auto& b=w.bodies[held];b.lifted=false;b.grab();
            b.goalX=local(p).x+grabX;b.goalY=local(p).y+grabY;
            lastGrab=local(p);grabbedAt=Clock::now();flickX=flickY=0;
            w.releaseUnsupported();w.wake();
        }else returnSource(g);
    }
    void mark(bool shell=true){
        layer->mark(d);
        if(shell)selectShell(d,layer->selected);
    }
    void startBox(POINT p,WPARAM keys){
        baseSelection=(keys&MK_CONTROL)?layer->selected:Selection{};
        boxStart=p;layer->boxing=true;
        SetCapture(layer->hwnd);updateBox(p);
    }
    void updateBox(POINT p){
        auto& r=layer->box;
        r={std::min(p.x,boxStart.x),std::min(p.y,boxStart.y),std::max(p.x,boxStart.x),std::max(p.y,boxStart.y)};
        layer->selected=baseSelection;
        for(size_t i=0;i<w.bodies.size();++i){
            auto& b=w.bodies[i];
            if(r.left<b.x+b.w*.48f && r.right>b.x-b.w*.48f &&
               r.top<b.y+b.h*.45f && r.bottom>b.y-b.h*.45f && r.right>r.left && r.bottom>r.top)
                layer->selected.insert(d.entries[i].key);
        }
        mark(false);
    }
    void endBox(){
        layer->boxing=false;
        if(GetCapture()==layer->hwnd)ReleaseCapture();
        mark();
    }
    // In transparent pass-through mode d.list is hidden, so we host a native
    // Win32 EDIT popup (full Chinese IME) and commit via IShellFolder::SetNameOf.
    // In opaque fallback mode we track Explorer's own sibling Edit control.
    HWND editor{};
    bool ownEditor=false;
    int inlineAction=0;
    WNDPROC oldEditProc{};
    HFONT editFont{};
    std::wstring editing,editInitial,renameFrom;
    POINT createAt{},nativeSlot{};
    ULONGLONG createUntil=0,renameUntil=0;
    Body beforeRename{};
    static LRESULT CALLBACK editProc(HWND h,UINT msg,WPARAM wp,LPARAM lp){
        auto* m=reinterpret_cast<Mode*>(GetWindowLongPtrW(h,GWLP_USERDATA));
        if(m && msg==WM_KEYDOWN){
            if(wp==VK_RETURN){m->inlineAction=1;return 0;}
            if(wp==VK_ESCAPE){m->inlineAction=-1;return 0;}
            if(wp=='A' && GetKeyState(VK_CONTROL)<0){SendMessageW(h,EM_SETSEL,0,-1);return 0;}
        }
        if(m && msg==WM_CHAR && (wp==VK_RETURN || wp==VK_ESCAPE))return 0;
        if(m && msg==WM_KILLFOCUS && !m->inlineAction)m->inlineAction=1;
        return m && m->oldEditProc ? CallWindowProcW(m->oldEditProc,h,msg,wp,lp) : DefWindowProcW(h,msg,wp,lp);
    }
    void closeInlineEditor(){
        if(ownEditor && editor && IsWindow(editor)){
            SetWindowLongPtrW(editor,GWLP_USERDATA,0);
            DestroyWindow(editor);
        }
        if(editFont){DeleteObject(editFont);editFont=nullptr;}
        if(ownEditor){editor=nullptr;ownEditor=false;inlineAction=0;oldEditProc=nullptr;}
    }
    void cancelInlineEditor(){
        if(!ownEditor)return;
        inlineAction=-1;
        trackEditor(GetTickCount64());
    }
    void editLabel(int i){
        if(i<0 || i>=int(d.entries.size()))return;
        if(!(layer && layer->transparent)){
            PCUITEMID_CHILD item=ILFindLastID(d.entries[i].id.get());
            d.folder->SelectAndPositionItems(1,&item,nullptr,SVSI_EDIT|SVSI_FOCUSED|SVSI_DESELECTOTHERS);
            return;
        }
        closeInlineEditor();
        auto& e=d.entries[i];
        PWSTR raw{};
        if(FAILED(SHGetNameFromIDList(e.id.get(),SIGDN_PARENTRELATIVEEDITING,&raw)) || !raw)
            if(FAILED(SHGetNameFromIDList(e.id.get(),SIGDN_NORMALDISPLAY,&raw)) || !raw)return;
        Owned<wchar_t> label(raw);
        auto& b=w.bodies[i];
        if(GetTickCount64()<createUntil){
            b=makeBody(d,{createAt.x-d.size/2,createAt.y-d.size/2});
            b.clamp();createUntil=0;
        }
        b.grab();b.pinned=false;b.anchored=true;b.sampled=false;
        editing=e.key;editInitial=raw;inlineAction=0;
        layer->selected={editing};mark(false);w.releaseUnsupported();w.wake();
        float sc=layer->scale;
        LONG width=LONG(std::max<float>(float(layer->cell.x)+28.f*sc,124.f*sc));
        LONG height=LONG(std::round(24.f*sc));
        auto lx=LONG(std::clamp(b.x-width*.5f,b.wall.left,std::max(b.wall.left,b.wall.right-width)));
        auto ly=LONG(std::clamp(b.y-b.h*.5f+d.size+3,b.wall.top,std::max(b.wall.top,b.wall.bottom-height)));
        POINT sp{lx,ly};ClientToScreen(d.list,&sp);
        editor=CreateWindowExW(WS_EX_TOOLWINDOW,L"EDIT",raw,
            WS_POPUP|WS_BORDER|WS_VISIBLE|ES_CENTER|ES_AUTOHSCROLL,
            sp.x,sp.y,width,height,layer->hwnd,nullptr,GetModuleHandleW(nullptr),nullptr);
        if(!editor){b.anchored=false;editing.clear();return;}
        ownEditor=true;
        editFont=CreateFontW(-LONG(std::round(12*sc)),0,0,0,FW_NORMAL,FALSE,FALSE,FALSE,
            DEFAULT_CHARSET,OUT_DEFAULT_PRECIS,CLIP_DEFAULT_PRECIS,CLEARTYPE_QUALITY,
            DEFAULT_PITCH|FF_DONTCARE,L"Microsoft YaHei UI");
        if(editFont)SendMessageW(editor,WM_SETFONT,WPARAM(editFont),TRUE);
        SetWindowLongPtrW(editor,GWLP_USERDATA,LONG_PTR(this));
        oldEditProc=reinterpret_cast<WNDPROC>(SetWindowLongPtrW(editor,GWLP_WNDPROC,LONG_PTR(editProc)));
        int selEnd=int(editInitial.size());
        DWORD attrs=GetFileAttributesW(e.key.c_str());
        if(attrs==INVALID_FILE_ATTRIBUTES || !(attrs&FILE_ATTRIBUTE_DIRECTORY)){
            auto dot=editInitial.find_last_of(L'.');
            if(dot!=std::wstring::npos && dot>0)selEnd=int(dot);
        }
        SetForegroundWindow(editor);
        SetFocus(editor);
        SendMessageW(editor,EM_SETSEL,0,selEnd);
    }
    void trackEditor(ULONGLONG now){
        if(ownEditor){
            if(!editor || !IsWindow(editor))inlineAction=-1;
            if(!inlineAction)return;
            int action=inlineAction;
            std::wstring nextName;
            if(action>0 && editor && IsWindow(editor)){
                int len=GetWindowTextLengthW(editor);
                if(len>0){
                    nextName.resize(len);
                    GetWindowTextW(editor,nextName.data(),len+1);
                }
            }
            closeInlineEditor();
            int old=index(editing);
            std::wstring oldKey=editing;
            std::wstring prevName=editInitial;
            editing.clear();editInitial.clear();
            if(old>=0){
                auto& b=w.bodies[old];
                b.anchored=b.resting=false;
                beforeRename=b;nativeSlot=d.entries[old].pos;
                if(action>0 && !nextName.empty() && nextName!=prevName){
                    ComPtr<IShellFolder> parent;
                    if(SUCCEEDED(d.folder->GetFolder(IID_PPV_ARGS(&parent)))){
                        PCUITEMID_CHILD child=ILFindLastID(d.entries[old].id.get());
                        PITEMID_CHILD renamedId=nullptr;
                        shellBusy=true;
                        HRESULT hr=parent->SetNameOf(layer->hwnd,child,nextName.c_str(),SHGDN_INFOLDER,&renamedId);
                        shellBusy=false;
                        if(renamedId)CoTaskMemFree(renamedId);
                        if(SUCCEEDED(hr)){
                            renameFrom=oldKey;renameUntil=now+2000;
                        }
                    }
                }
                w.wake();refreshAt=0;
            }
            return;
        }
        auto h=FindWindowExW(d.list,nullptr,L"Edit",nullptr);
        if(h && !IsWindowVisible(h))h=nullptr;
        if(!h && !editor)return;
        if(h!=editor){
            int old=index(editing);
            if(old>=0){
                auto& b=w.bodies[old];
                b.anchored=b.resting=false;
                beforeRename=b;nativeSlot=d.entries[old].pos;
                renameFrom=editing;renameUntil=now+1600;
                w.wake();refreshAt=0;
            }
            editing.clear();editor=nullptr;
            if(!h)return;
            int count=0;
            if(FAILED(d.folder->ItemCount(SVGIO_ALLVIEW,&count)) || count!=int(d.entries.size())){
                refreshAt=0;return;
            }
            int i=int(SendMessageW(d.list,LVM_GETNEXTITEM,WPARAM(-1),LVNI_FOCUSED));
            if(i<0 || i>=int(d.entries.size())){refreshAt=0;return;}
            if(HWND(SendMessageW(d.list,LVM_GETEDITCONTROL,0,0))!=h)return;
            editor=h;editing=d.entries[i].key;
            auto& b=w.bodies[i];
            if(now<createUntil){
                b=makeBody(d,{createAt.x-d.size/2,createAt.y-d.size/2});
                b.clamp();createUntil=0;
            }
            b.grab();b.pinned=false;b.anchored=true;b.sampled=false;
            layer->selected={editing};mark(false);w.releaseUnsupported();w.wake();
        }
        int i=index(editing);
        if(i<0)return;
        auto& b=w.bodies[i];
        RECT r{};if(!GetWindowRect(h,&r))return;
        LONG width=r.right-r.left,height=r.bottom-r.top;
        POINT current=local({r.left,r.top});
        auto x=LONG(std::clamp(b.x-width*.5f,b.wall.left,std::max(b.wall.left,b.wall.right-width)));
        auto y=LONG(std::clamp(b.y-b.h*.5f+d.size+3,b.wall.top,std::max(b.wall.top,b.wall.bottom-height)));
        if(current.x!=x || current.y!=y || GetWindow(d.list,GW_CHILD)!=h)
            SetWindowPos(h,HWND_TOP,x,y,0,0,SWP_NOACTIVATE|SWP_NOSIZE);
    }
    void context(POINT p){
        auto i=bodyAt(p);
        if(i<0)layer->selected.clear();
        else if(!layer->selected.count(d.entries[i].key))layer->selected={d.entries[i].key};
        mark();simulate();
        POINT screen=p;ClientToScreen(layer->hwnd,&screen);
        shellBusy=true;
        try{
            createUntil=0;
            if(layer->context.show(d,layer->selected,layer->hwnd,screen)){
                createAt=p;createUntil=GetTickCount64()+3000;
            }
        }
        catch(HRESULT){MessageBeep(MB_ICONWARNING);}
        shellBusy=false;refreshAt=0;prev=Clock::now();layer->dirty=true;
    }
    void keyboard(WPARAM key){
        if(key==VK_ESCAPE){cancelLeft();if(layer->boxing)endBox();return;}
        if(leftActive()||layer->boxing)return;
        if(key=='A' && GetKeyState(VK_CONTROL)<0){
            for(auto& e:d.entries)layer->selected.insert(e.key);
            mark();return;
        }
        if(key==VK_F2 && layer->selected.size()==1){
            editLabel(index(*layer->selected.begin()));return;
        }
        if(key==VK_RETURN && layer->selected.size()==1){
            int i=index(*layer->selected.begin());if(i>=0)clickItem(d,i,true);return;
        }
        if((GetKeyState(VK_CONTROL)<0 && (key=='C'||key=='X'||key=='V'||key=='Z')) ||
            (key==VK_DELETE && !layer->selected.empty()) || key==VK_F5){
            selectShell(d,layer->selected);
            PostMessageW(d.list,WM_KEYDOWN,key,1);
            PostMessageW(d.list,WM_KEYUP,key,0xc0000001);
            refreshAt=0;
        }
    }
    static void onInput(void* host,HWND h,UINT msg,WPARAM wp,LPARAM lp)noexcept{
        auto& m=*static_cast<Mode*>(host);
        if(m.shellBusy || m.closing || !m.active)return;
        POINT p{GET_X_LPARAM(lp),GET_Y_LPARAM(lp)};
        try{
            if(msg==WM_KEYDOWN){m.keyboard(wp);return;}
            if(msg==WM_CAPTURECHANGED || msg==WM_CANCELMODE){
                if(m.pointer.owner==h)m.cancelLeft();
                if(m.layer->boxing)m.endBox();
                return;
            }
            if(msg==WM_MOUSELEAVE){m.layer->hover=-1;m.layer->dirty=true;return;}
            if(msg==WM_MOUSEMOVE){
                if(m.layer->boxing){m.updateBox(p);return;}
                if(m.leftActive() && (wp&MK_LBUTTON)){
                    m.moveLeft(p,GetTickCount64());
                }else if(!m.leftActive()){
                    int i=m.bodyAt(p);
                    if(m.layer->hover!=i){m.layer->hover=i;m.layer->dirty=true;}
                    TRACKMOUSEEVENT t{sizeof(t),TME_LEAVE,h,0};TrackMouseEvent(&t);
                }
                return;
            }
            if(msg==WM_LBUTTONUP){
                if(m.layer->boxing){m.updateBox(p);m.endBox();}
                else m.finishLeft(p);
                return;
            }
            if(m.leftActive() || m.layer->boxing)return;
            if(msg==WM_RBUTTONUP){m.context(p);return;}
            if(msg==WM_CONTEXTMENU){
                if(lp==-1)GetCursorPos(&p);
                ScreenToClient(h,&p);m.context(p);return;
            }
            if(msg==WM_MBUTTONDOWN){m.middleDown=true;if(m.held<0)m.grab(p);return;}
            if(msg==WM_LBUTTONDOWN && m.held<0){
                SetFocus(h);
                int i=m.bodyAt(p);
                if(i<0){m.startBox(p,wp);return;}
                const auto& key=m.d.entries[i].key;
                if(wp&(MK_CONTROL|MK_SHIFT)){
                    if(!(wp&MK_CONTROL) || !m.layer->selected.erase(key))m.layer->selected.insert(key);
                    m.mark();return;
                }
                m.layer->selected={key};m.mark(false);m.beginLeft(h,p,i);
                return;
            }
            if(msg==WM_MOUSEWHEEL && (wp&MK_CONTROL)){
                PostMessageW(m.d.list,msg,wp,lp);m.refreshAt=0;
            }
        }catch(...){m.shellBusy=false;m.cancelLeft();MessageBeep(MB_ICONWARNING);}
    }

    POINT local(POINT p)const{ScreenToClient(d.list,&p);return p;}
    bool onDesktop(POINT screen)const{
        HWND under=WindowFromPoint(screen);
        return (layer && under==layer->hwnd) || under==d.list || under==d.view || IsChild(d.list,under);
    }
    int index(const std::wstring& key)const{
        for(int i=0;i<int(d.entries.size());i++)if(d.entries[i].key==key)return i;
        return -1;
    }

    Icon pendingIcon;
    void sync(ULONGLONG now){
        Desktop next;
        next.read(layer && layer->transparent);
        if(leftActive() || held>=0 || closing)return;
        if(d.list!=next.list || !EqualRect(&d.bounds,&next.bounds)){closing=true;return;}

        bool resize=next.size!=d.size || !same(next.spacing,d.spacing);
        bool dirty=resize||next.entries.size()!=d.entries.size();
        std::map<std::wstring,size_t> old;
        for(size_t i=0;i<d.entries.size();i++)old.emplace(d.entries[i].key,i);
        int added=-1;
        bool renamed=now<renameUntil && !resize &&
            std::none_of(next.entries.begin(),next.entries.end(),[&](auto& e){return e.key==renameFrom;});
        std::vector<Body> revised;
        for(auto& e:next.entries){
            auto it=old.find(e.key);
            if(!resize && it!=old.end()){
                revised.push_back(w.bodies[it->second]);
                continue;
            }
            auto b=makeBody(next,e.pos);
            if(it==old.end())added=added==-1?int(revised.size()):-2;
            if(renamed && same(e.pos,nativeSlot)){
                b=beforeRename;renameUntil=0;
                if(layer->selected.erase(renameFrom))layer->selected.insert(e.key);
            }else if(it==old.end() && now<createUntil){
                b=makeBody(next,{createAt.x-next.size/2,createAt.y-next.size/2});b.clamp();
            }else if(it==old.end() && now<dropUntil){
                b=makeBody(next,{dropped.x-next.size/2,dropped.y-next.size/2});b.clamp();
            }
            revised.push_back(b);dirty=true;
        }
        bool indexOrderChanged=!dirty && !std::equal(next.entries.begin(),next.entries.end(),d.entries.begin(),[](auto& a,auto& b){return a.key==b.key;});
        d=std::move(next);w.bodies=std::move(revised);
        if(layer){
            if(indexOrderChanged || dirty || !refreshAt){layer->hover=-1;layer->rebuild(d);cacheKinds();}
        }
        if(dirty){w.releaseUnsupported();w.wake();prev=Clock::now();remainder=0;}
        if(now<createUntil && added>=0 && !editor && !FindWindowExW(d.list,nullptr,L"Edit",nullptr)){
            editLabel(added);
        }
        confirmRecycle(now);
        refreshAt=now+(now<createUntil?45:150);nextFullScan=now+6000;
    }
    void confirmRecycle(ULONGLONG now){
        if(!toRecycle.empty()){
            if(now<=recycleUntil && index(toRecycle)<0){
                fx.play(recycleCenter,d.size,Drop::recycle,pendingIcon);
                toRecycle.clear();
            }else if(now>recycleUntil){toRecycle.clear();pendingIcon.clear();}
        }
    }
    void simulate(){
        if(closing || !layer)return;
        layer->refreshWallpaper();
        if(prefs.windowCollision)windows.poll(w,d);
        auto t=Clock::now();
        bool wasMoving=!w.asleep;
        if(wasMoving){
            remainder+=std::min(.05,std::chrono::duration<double>(t-prev).count());
            while(remainder>=step){w.tick();remainder-=step;}
        }
        prev=t;
        if(wasMoving || layer->dirty || !layer->visible){
            layer->draw(w,w.asleep?1.f:float(remainder/step),hint(),pointer.armed);
            pointer.shown=pointer.armed && hint()!=nullptr;
        }
    }
    void tick(){
        POINT p{};GetCursorPos(&p);
        stepInput(p,(GetAsyncKeyState(VK_LBUTTON)&0x8000)!=0,
            (GetAsyncKeyState(VK_RBUTTON)&0x8000)!=0,(GetAsyncKeyState(VK_MBUTTON)&0x8000)!=0);
    }
    void stepInput(POINT p,bool down,bool right,bool middle){
        if(shellBusy)return;
        if(!IsWindow(d.list) || (!(layer && layer->transparent) && !IsWindowVisible(d.list)) || !IsWindow(layer->hwnd)){closing=true;return;}
        ULONGLONG now=GetTickCount64();
        fx.frame();
        if(leftActive()){
            if(GetAsyncKeyState(VK_ESCAPE)&0x8000)cancelLeft();
            else if(!down)finishLeft(local(p));
            else{
                moveLeft(local(p),now);
                if(pointer.dragged && zone(d.list,p)==Zone::application){
                    if(!outsideSince)outsideSince=now;
                    if(now-outsideSince>=110){transfer();return;}
                }else outsideSince=0;
            }
            simulate();return;
        }
        outsideSince=0;
        if(layer->boxing && !down)endBox();
        if(middle && !middleDown && !down && !right && onDesktop(p))grab(local(p));
        middleDown=middle;
        if(held>=0){
            pull(local(p));
            if(!middle||down||right)letGo();
            else{simulate();return;}
        }
        if(incoming && incoming->changed){
            incoming->changed=false;refreshAt=0;
            dropped=local({incoming->last.x,incoming->last.y});dropUntil=now+3000;
        }
        if(editor)trackEditor(now);
        if(layer->itemsChanged){
            layer->itemsChanged=false;
            refreshAt=0;
        }
        if(!layer->boxing && !leftActive() && now>=refreshAt){
            int count=0;
            bool scan=!refreshAt || now>=nextFullScan || !toRecycle.empty() ||
                FAILED(d.folder->ItemCount(SVGIO_ALLVIEW,&count)) || count!=int(d.entries.size());
            if(scan){
                try{sync(now);}
                catch(HRESULT hr){
                    if(hr!=HRESULT_FROM_WIN32(ERROR_RETRY))throw;
                    refreshAt=now+100;nextFullScan=now;
                }
            }
            else refreshAt=now+(now<createUntil?45:150);
        }
        if(!editor && !layer->boxing)trackEditor(now);
        simulate();
    }
};
}
