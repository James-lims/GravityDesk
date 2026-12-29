#include "../src/mode.hpp"
using namespace gd;
int main(){
    SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
    OleInitialize(nullptr);
    int result=1;
    try {
        Desktop d;d.read();if(d.entries.empty())throw E_FAIL;
        Snapshot before;before.capture(d);
        for(auto selection:{Selection{},Selection{d.entries[0].key}}){
            Context ctx;ctx.build(d,selection,d.list);
            HMENU popup=CreatePopupMenu();
            auto hr=ctx.menu->QueryContextMenu(popup,0,1,0x7fff,CMF_NORMAL);
            int count=GetMenuItemCount(popup);DestroyMenu(popup);
            printf("Shell context (%zu items selected): %d entries\n",selection.size(),count);
            if(FAILED(hr)||count<=0)throw E_FAIL;
        }
        Desktop end;end.read();
        for(auto& e:end.entries)if(!same(before.original.at(e.key),e.pos))throw E_FAIL;
        if(end.entries.size()!=before.original.size() || flags(end)!=before.originalFlags)throw E_FAIL;
        puts("PASS: desktop read, real context menus, unchanged flags and positions");
        result=0;
    }catch(HRESULT hr){printf("Error %08lx\n",hr);}catch(...){puts("Test failed");}
    OleUninitialize();return result;
}
