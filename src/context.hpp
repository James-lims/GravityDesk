#pragma once
#include "desktop.hpp"
#include <set>
namespace gd {
using Selection=std::set<std::wstring>;
inline std::vector<PCUITEMID_CHILD> children(const Desktop& d,const Selection& selection){
    std::vector<PCUITEMID_CHILD> out;
    for(auto& e:d.entries)if(selection.count(e.key))out.push_back(ILFindLastID(e.id.get()));
    return out;
}
inline void selectShell(Desktop& d,const Selection& selection){
    auto ids=children(d,selection);
    if(ids.empty())d.folder->SelectItem(-1,SVSI_DESELECTOTHERS);
    else d.folder->SelectAndPositionItems(UINT(ids.size()),ids.data(),nullptr,SVSI_SELECT|SVSI_DESELECTOTHERS|SVSI_FOCUSED);
}
struct Context {
    ComPtr<IContextMenu> menu;
    ComPtr<IContextMenu2> two;
    ComPtr<IContextMenu3> three;
    void build(const Desktop& d,const Selection& selection,HWND owner){
        menu.Reset();two.Reset();three.Reset();
        auto ids=children(d,selection);
        if(ids.empty()){
            ComPtr<IShellView> view;
            check(d.folder.As(&view));
            check(view->GetItemObject(SVGIO_BACKGROUND,IID_PPV_ARGS(&menu)));
        }else{
            ComPtr<IShellFolder> parent;
            check(d.folder->GetFolder(IID_PPV_ARGS(&parent)));
            check(parent->GetUIObjectOf(owner,UINT(ids.size()),ids.data(),IID_IContextMenu,nullptr,
                  reinterpret_cast<void**>(menu.GetAddressOf())));
        }
        menu.As(&three);menu.As(&two);
    }
    bool route(UINT msg,WPARAM wp,LPARAM lp,LRESULT& result){
        if(msg!=WM_INITMENUPOPUP && msg!=WM_DRAWITEM && msg!=WM_MEASUREITEM && msg!=WM_MENUCHAR)return false;
        if(three)return three->HandleMenuMsg2(msg,wp,lp,&result)==S_OK;
        if(two){result=0;return two->HandleMenuMsg(msg,wp,lp)==S_OK;}
        return false;
    }
    static bool createsItem(HMENU popup,UINT id){
        for(int i=0;i<GetMenuItemCount(popup);++i){
            wchar_t caption[128]{};
            GetMenuStringW(popup,i,caption,128,MF_BYPOSITION);
            if(!wcsstr(caption,L"新建") && !wcsstr(caption,L"New"))continue;
            if(GetMenuItemID(popup,i)==id)return true;
            auto sub=GetSubMenu(popup,i);
            if(sub)for(int j=0;j<GetMenuItemCount(sub);++j){
                if(GetMenuItemID(sub,j)!=id)continue;
                GetMenuStringW(sub,j,caption,128,MF_BYPOSITION);
                return !wcsstr(caption,L"快捷方式") && !wcsstr(caption,L"Shortcut");
            }
        }
        return false;
    }
    bool show(const Desktop& d,const Selection& selection,HWND owner,POINT p){
        build(d,selection,owner);
        HMENU popup=CreatePopupMenu();
        if(!popup)throw E_FAIL;
        struct MenuGuard{ HMENU h; ~MenuGuard(){ if(h)DestroyMenu(h); } } guard{popup};
        auto hr=menu->QueryContextMenu(popup,0,1,0x7fff,CMF_NORMAL|CMF_CANRENAME);
        if(FAILED(hr))throw hr;
        int id=TrackPopupMenuEx(popup,TPM_RIGHTBUTTON|TPM_RETURNCMD,p.x,p.y,owner,nullptr);
        bool creating=id>0 && selection.empty() && createsItem(popup,id);
        // Keep the HMENU alive across InvokeCommand: Shell's New menu extension
        // reads submenu item metadata while executing the command.
        if(id>0){
            CMINVOKECOMMANDINFOEX cmd{sizeof(cmd)};
            cmd.fMask=CMIC_MASK_UNICODE|CMIC_MASK_PTINVOKE;
            cmd.hwnd=owner;cmd.ptInvoke=p;
            cmd.lpVerb=MAKEINTRESOURCEA(id-1);cmd.lpVerbW=MAKEINTRESOURCEW(id-1);
            cmd.nShow=SW_SHOWNORMAL;
            hr=menu->InvokeCommand(reinterpret_cast<CMINVOKECOMMANDINFO*>(&cmd));
        }
        menu.Reset();two.Reset();three.Reset();
        return creating && SUCCEEDED(hr);
    }
};
}
