#pragma once
#include "desktop.hpp"
#include "physics.hpp"
#include <map>
#include <cstdint>
#include <filesystem>

namespace gd {
using namespace gravity;
using Positions=std::map<std::wstring,POINT>;
inline bool same(POINT a, POINT b){return a.x==b.x && a.y==b.y;}
inline DWORD flags(Desktop& d) {
    DWORD f=0;
    check(d.folder->GetCurrentFolderFlags(&f));
    return f;
}
constexpr DWORD arrangeMask=FWF_AUTOARRANGE|FWF_SNAPTOGRID;
inline Positions positions(const Desktop& d){
    Positions p;
    for(auto& e:d.entries) p.emplace(e.key,e.pos);
    if(p.size()!=d.entries.size()) throw E_UNEXPECTED;
    return p;
}
inline std::filesystem::path recordPath(){
    PWSTR text=nullptr;
    check(SHGetKnownFolderPath(FOLDERID_LocalAppData,0,nullptr,&text));
    Owned<wchar_t> root(text);
    auto dir=std::filesystem::path(text)/L"GravityDesk";
    std::filesystem::create_directories(dir);
    return dir/L"layout-v2.bin";
}
struct Snapshot {
    DWORD originalFlags{};
    Positions original;
    void capture(Desktop& d) {
        original=positions(d);
        originalFlags=flags(d);
    }
    // Read-only compatibility for layouts left by versions 0.2 through 0.4.
    bool load() {
        auto path=recordPath();
        if(!std::filesystem::exists(path))return false;
        std::unique_ptr<FILE,decltype(&fclose)> f(_wfopen(path.c_str(),L"rb"),fclose);
        if(!f) throw E_ACCESSDENIED;
        auto read=[&](void* data,size_t n){if(fread(data,1,n,f.get())!=n)throw E_FAIL;};
        DWORD header[3];
        read(header,sizeof(header));
        if(header[0]!=0x32444753 || header[2]>50000)throw E_FAIL;
        original.clear(); originalFlags=header[1];
        for(DWORD i=0;i<header[2];i++) {
            POINT p{}; DWORD size;
            read(&p,sizeof(p)); read(&size,sizeof(size));
            if(!size || size>32768)throw E_FAIL;
            std::wstring key(size,0);
            read(key.data(),size*sizeof(wchar_t));original.emplace(key,p);
        }
        return true;
    }
};
struct Update {
    std::vector<PCUITEMID_CHILD> ids;
    std::vector<POINT> points;
    void add(const Entry& e,POINT p){
        ids.push_back(ILFindLastID(e.id.get()));points.push_back(p);
    }
    void submit(Desktop& d) {
        if(!ids.empty())
            check(d.folder->SelectAndPositionItems(UINT(ids.size()),ids.data(),points.data(),SVSI_POSITIONITEM));
    }
};
inline POINT iconPosition(const Body& b,int size){
    return {LONG(std::lround(b.x-size*.5f)),LONG(std::lround(b.y-b.h*.5f+2))};
}
inline Body makeBody(const Desktop& d, POINT p){
    POINT origin{}; ClientToScreen(d.list,&origin);
    POINT center{origin.x+p.x+d.size/2,origin.y+p.y+d.size/2};
    MONITORINFO mi{sizeof(mi)};
    if(!GetMonitorInfoW(MonitorFromPoint(center,MONITOR_DEFAULTTONEAREST),&mi)) throw E_HANDLE;
    RECT r=mi.rcWork; OffsetRect(&r,-origin.x,-origin.y);
    float w=float(std::max<LONG>(d.spacing.x,d.size+4));
    float h=float(std::max<LONG>(d.spacing.y,d.size+18));
    if(r.right-r.left<w || r.bottom-r.top<h) throw E_INVALIDARG;
    Box wall{float(r.left),float(r.top),float(r.right),float(r.bottom)};
    return {wall,p.x+d.size*.5f,p.y+h*.5f-2,w,h};
}
inline void restore(const Snapshot& snap) {
    Desktop d; d.read(true);
    Update back;
    std::vector<POINT> used;
    std::vector<const Entry*> newcomers;
    for(auto& e:d.entries){
        auto it=snap.original.find(e.key);
        if(it==snap.original.end()){ newcomers.push_back(&e);continue; }
        auto p=it->second;
        used.push_back(p);
        if(!same(e.pos,p)) back.add(e,p);
    }
    // Newly created items must not cover a restored icon.
    for(auto* e:newcomers){
        Body b=makeBody(d,e->pos);
        auto free=[&](POINT p){
            for(auto q:used)if(std::abs(p.x-q.x)<b.w-1 && std::abs(p.y-q.y)<b.h-1)return false;
            return true;
        };
        POINT to=e->pos;
        if(!free(to)) {
            bool placed=false;
            for(float x=b.wall.left+b.w/2;x<=b.wall.right-b.w/2&&!placed;x+=b.w)
                for(float y=b.wall.top+b.h/2;y<=b.wall.bottom-b.h/2;y+=b.h){
                    b.x=x;b.y=y;POINT p=iconPosition(b,d.size);
                    if(free(p)){to=p;placed=true;break;}
                }
            if(placed)back.add(*e,to);
        }
        used.push_back(to);
    }
    back.submit(d);
    if((flags(d)&arrangeMask)!=(snap.originalFlags&arrangeMask))
        check(d.folder->SetCurrentFolderFlags(arrangeMask,snap.originalFlags&arrangeMask));
    if(!(flags(d)&FWF_AUTOARRANGE)){
        for(size_t i=0;i<back.ids.size();++i){
            POINT p{};
            if(SUCCEEDED(d.folder->GetItemPosition(back.ids[i],&p)) && !same(p,back.points[i]))
                throw HRESULT_FROM_WIN32(ERROR_RETRY);
        }
    }
}
}

