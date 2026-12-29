#include "testfile.hpp"
using namespace gd;
#define require(ok) do{if(!(ok)){printf("failure at %d: %s\n",__LINE__,#ok);throw E_FAIL;}}while(0)
int main(){
    OleInitialize(nullptr);setbuf(stdout,nullptr);
    int status=1;
    try{
        if(FindWindowExW(HWND_MESSAGE,nullptr,L"GravityDesk.Layer.1",L"GravityDesk.Control.1") ||
           std::filesystem::exists(recordPath()))return 2;
        GUID id{};check(CoCreateGuid(&id));wchar_t n[50],root[MAX_PATH]{};
        StringFromGUID2(id,n,50);check(SHGetFolderPathW(nullptr,CSIDL_DESKTOPDIRECTORY,nullptr,0,root));
        TestFile f{std::wstring(root)+L"\\GravityDesk-"+n+L".txt"};
        Mode m;m.begin();
        auto canvas=m.layer->hwnd;
        auto pump=[&]{
            MSG msg{};
            while(PeekMessageW(&msg,nullptr,0,0,PM_REMOVE)){
                TranslateMessage(&msg);DispatchMessageW(&msg);
            }
            m.stepInput({0,0},false,false,false);
            require(m.layer->hwnd==canvas && m.layer->showCount==1 && !m.closing);
            Sleep(9);
        };
        auto old=m.d.entries.size();
        auto h=CreateFileW(f.path.c_str(),GENERIC_WRITE,0,nullptr,CREATE_NEW,FILE_ATTRIBUTE_NORMAL,nullptr);
        if(h==INVALID_HANDLE_VALUE)throw E_FAIL;
        CloseHandle(h);f.owned=true;
        SHChangeNotify(SHCNE_CREATE,SHCNF_PATHW|SHCNF_FLUSH,f.path.c_str(),nullptr);
        auto t=GetTickCount64();
        while(m.d.entries.size()==old && GetTickCount64()-t<2000)pump();
        require(m.d.entries.size()==old+1 && !m.w.asleep);
        printf("PASS: desktop update during initial fall in %llu ms\n",GetTickCount64()-t);
        int i=-1;
        for(size_t j=0;j<m.d.entries.size();++j)
            if(!_wcsicmp(f.path.c_str(),m.d.entries[j].key.c_str()))i=int(j);
        require(i>=0);
        m.createAt={240,320};m.createUntil=GetTickCount64()+2500;
        m.layer->selected={m.d.entries[i].key};
        m.keyboard(VK_F2);
        t=GetTickCount64();
        while(!m.editor && GetTickCount64()-t<1500)pump();
        printf("editor %p shell %p focused %lld expected %d editing %d\n",m.editor,FindWindowExW(m.d.list,nullptr,L"Edit",nullptr),SendMessageW(m.d.list,LVM_GETNEXTITEM,WPARAM(-1),LVNI_FOCUSED),i,m.index(m.editing));
        require(m.editor && m.editing==m.d.entries[i].key);
        auto& b=m.w.bodies[i];
        require(b.anchored && b.x==240 && GetWindow(m.d.list,GW_CHILD)==m.editor);
        RECT r{};GetWindowRect(m.editor,&r);
        require(std::abs(m.local({r.left+(r.right-r.left)/2,r.top}).x-240)<2);
        for(int k=0;k<10;++k)pump();
        require(m.w.bodies[i].x==240 && m.w.bodies[i].anchored);
        SendMessageW(m.d.list,LVM_CANCELEDITLABEL,0,0);
        for(int k=0;k<40 && m.editor;++k)pump();
        require(!m.editor && !m.w.bodies[i].anchored);
        puts("PASS: native label editor above the moving canvas, anchor and release");
        auto key=Wallpaper::read();
        require(key.sameSource(Wallpaper::read()));
        key.rgb^=1;
        WallpaperWatch change;change.start(std::move(key));
        t=GetTickCount64();std::unique_ptr<Wallpaper> update;
        while(!(update=change.take()) && GetTickCount64()-t<5000)pump();
        require(update && update->sameSource(Wallpaper::read()));
        const auto same=m.w.bodies;
        m.layer->applyWallpaper(*update);
        require(m.layer->dirty && m.layer->showCount==1 && m.layer->hwnd==canvas);
        for(size_t k=0;k<same.size();++k)require(same[k].x==m.w.bodies[k].x && same[k].y==m.w.bodies[k].y);
        printf("PASS: background thread + D2D refresh on simulated stale wallpaper in %llu ms, %zu images\n",
            GetTickCount64()-t,m.layer->papers.size());
        status=0;
    }catch(HRESULT hr){printf("Update test error %08lx\n",hr);}
    OleUninitialize();return status;
}
