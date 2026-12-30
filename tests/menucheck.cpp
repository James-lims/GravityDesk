#include "../src/layout.hpp"
using namespace gd;

// Ask Explorer's current IShellView. A new Shell folder's default menu can be different.
bool query(Desktop& desktop, bool active, bool invoke){
    ComPtr<IShellView> view;
    check(desktop.folder.As(&view));
    ComPtr<IContextMenu> menu;
    check(view->GetItemObject(SVGIO_BACKGROUND,IID_PPV_ARGS(&menu)));
    HMENU h=CreatePopupMenu();
    check(menu->QueryContextMenu(h,0,1,0x7fff,CMF_NORMAL));
    UINT id=0;
    int total=GetMenuItemCount(h);
    for(int i=0;i<total;i++){
        wchar_t label[256]{};
        GetMenuStringW(h,i,label,256,MF_BYPOSITION);
        if(!wcscmp(label,active?L"退出重力模式":L"开启重力模式"))id=GetMenuItemID(h,i);
    }
    printf("Desktop menu (%d entries) %s: %s\n",total,active?"exit":"start",id?"found":"missing");
    if(id && id<0x8000 && invoke){
        CMINVOKECOMMANDINFO cmd{sizeof(cmd)};
        cmd.hwnd=desktop.view;cmd.lpVerb=MAKEINTRESOURCEA(id-1);cmd.nShow=SW_SHOWNORMAL;
        check(menu->InvokeCommand(&cmd));
    }
    DestroyMenu(h);
    return id && id<0x8000;
}
int main(int argc,char** argv){
    setbuf(stdout,nullptr);
    SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
    CoInitializeEx(nullptr,COINIT_APARTMENTTHREADED);
    int result=1;
    try {
        Desktop desktop;desktop.read();
        bool cycle=argc==2 && !strcmp(argv[1],"--cycle");
        if(!query(desktop,false,cycle))throw E_FAIL;
        if(cycle){
            auto original=positions(desktop); HWND first=nullptr; bool stable=true;
            for(int i=0;i<3;i++){
                Sleep(i==0?1800:2700);
                Desktop moved;moved.read(true);
                int diff=0;
                for(auto& e:moved.entries)if(original.count(e.key) && !same(original.at(e.key),e.pos))diff++;
                printf("Moved %d / %zu\n",diff,original.size());
                HWND root=GetAncestor(moved.list,GA_ROOT);
                HWND layer=FindWindowExW(root,nullptr,L"GravityDesk.Motion.3",nullptr);
                if(!layer)layer=FindWindowExW(moved.list,nullptr,L"GravityDesk.Motion.3",nullptr);
                if(!i)first=layer;
                stable &= first && layer==first && IsWindowVisible(layer) && !diff && moved.entries.size()==original.size();
                if(!query(moved,true,i==2))throw E_FAIL;
            }
            Sleep(1100);
            Desktop end;end.read();
            if(!query(end,false,false))throw E_FAIL;
            int diff=0;
            for(auto& e:end.entries)if(original.count(e.key) && !same(original.at(e.key),e.pos))diff++;
            printf("Changed positions after exit: %d\n",diff);
            if(diff || !stable || IsWindow(first))throw E_FAIL;
            puts("PASS: same visible desktop canvas until explicit exit");
        }
        result=0;
    }catch(HRESULT hr){printf("Error %08lx\n",hr);}
    CoUninitialize();
    return result;
}
