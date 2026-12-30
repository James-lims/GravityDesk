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
        printf("editor %p own=%d transparent=%d editing=%d\n",m.editor,(int)m.ownEditor,(int)m.layer->transparent,m.index(m.editing));
        require(m.editor && m.editing==m.d.entries[i].key);
        auto& b=m.w.bodies[i];
        require(b.anchored && b.x==240);
        if(!m.ownEditor)require(GetWindow(m.d.list,GW_CHILD)==m.editor);
        RECT r{};GetWindowRect(m.editor,&r);
        require(std::abs(m.local({r.left+(r.right-r.left)/2,r.top}).x-240)<2);
        for(int k=0;k<10;++k)pump();
        require(m.w.bodies[i].x==240 && m.w.bodies[i].anchored);
        if(m.ownEditor)m.cancelInlineEditor();
        else SendMessageW(m.d.list,LVM_CANCELEDITLABEL,0,0);
        for(int k=0;k<40 && m.editor;++k)pump();
        require(!m.editor && !m.w.bodies[i].anchored);
        puts("PASS: inline label editor above the moving canvas, anchor and release");
        auto key=Wallpaper::read();
        require(key.sameSource(Wallpaper::read()));
        key.rgb^=1;
        WallpaperWatch change;change.start(std::move(key));
        t=GetTickCount64();std::unique_ptr<Wallpaper> update;
        while(!(update=change.take()) && GetTickCount64()-t<5000)pump();
        require(update && update->sameSource(Wallpaper::read()));
        const auto same=m.w.bodies;
        m.layer->applyWallpaper(*update);
        require(m.layer->showCount==1 && m.layer->hwnd==canvas);
        for(size_t k=0;k<same.size();++k)require(same[k].x==m.w.bodies[k].x && same[k].y==m.w.bodies[k].y);
        printf("PASS: background wallpaper watch ok in %llu ms (transparent=%d)\n",
            GetTickCount64()-t,(int)m.layer->transparent);
        // Verify Shell background "New -> Text Document" actually creates a desktop item
        // when HMENU stays alive through InvokeCommand (regression guard for DestroyMenu order).
        {
            Context ctx;
            ctx.build(m.d,{},m.layer->hwnd);
            HMENU pop=CreatePopupMenu();require(pop!=nullptr);
            check(ctx.menu->QueryContextMenu(pop,0,1,0x7fff,CMF_NORMAL|CMF_CANRENAME));
            UINT txtId=0;
            for(int k=0;k<GetMenuItemCount(pop);++k){
                wchar_t cap[128]{};GetMenuStringW(pop,k,cap,128,MF_BYPOSITION);
                HMENU sub=GetSubMenu(pop,k);
                if(!sub || (!wcsstr(cap,L"新建") && !wcsstr(cap,L"New")))continue;
                LRESULT lr=0;ctx.route(WM_INITMENUPOPUP,WPARAM(sub),MAKELPARAM(k,FALSE),lr);
                for(int j=0;j<GetMenuItemCount(sub);++j){
                    wchar_t sc[128]{};GetMenuStringW(sub,j,sc,128,MF_BYPOSITION);
                    if(wcsstr(sc,L"文本文档") || wcsstr(sc,L"Text Document")){
                        txtId=GetMenuItemID(sub,j);break;
                    }
                }
            }
            require(txtId>0 && Context::createsItem(pop,txtId));
            std::set<std::wstring> before;
            for(auto& e:std::filesystem::directory_iterator(root))before.insert(e.path().wstring());
            m.createAt={300,320};m.createUntil=GetTickCount64()+3000;
            CMINVOKECOMMANDINFOEX cmd{sizeof(cmd)};
            cmd.fMask=CMIC_MASK_UNICODE|CMIC_MASK_PTINVOKE;
            cmd.hwnd=m.layer->hwnd;cmd.ptInvoke={300,320};
            cmd.lpVerb=MAKEINTRESOURCEA(txtId-1);cmd.lpVerbW=MAKEINTRESOURCEW(txtId-1);
            cmd.nShow=SW_SHOWNORMAL;
            check(ctx.menu->InvokeCommand(reinterpret_cast<CMINVOKECOMMANDINFO*>(&cmd)));
            DestroyMenu(pop);
            ctx.menu.Reset();ctx.two.Reset();ctx.three.Reset();
            std::wstring created;
            t=GetTickCount64();
            while(created.empty() && GetTickCount64()-t<2500){
                pump();
                for(auto& e:std::filesystem::directory_iterator(root))
                    if(!before.count(e.path().wstring())){created=e.path().wstring();break;}
            }
            require(!created.empty());
            TestFile createdGuard{created,true};
            t=GetTickCount64();
            int idx=-1;
            while(idx<0 && GetTickCount64()-t<2500){
                pump();
                for(size_t j=0;j<m.d.entries.size();++j)
                    if(!_wcsicmp(created.c_str(),m.d.entries[j].key.c_str()))idx=int(j);
            }
            require(idx>=0);
            if(m.editor){
                if(m.ownEditor)m.cancelInlineEditor();
                else SendMessageW(m.d.list,LVM_CANCELEDITLABEL,0,0);
                for(int k=0;k<30 && m.editor;++k)pump();
            }
            printf("PASS: Shell New -> Text Document created and synced as desktop icon (%d)\n",idx);
        }
        HWND listHwnd=m.d.list;
        m.finish();
        require(IsWindowVisible(listHwnd));
        puts("PASS: native desktop list restored visible on teardown");
        status=0;
    }catch(HRESULT hr){printf("Update test error %08lx\n",hr);}
    OleUninitialize();return status;
}
