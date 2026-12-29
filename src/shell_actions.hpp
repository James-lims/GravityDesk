#pragma once
#include "renderer.hpp"
namespace gd {
inline ComPtr<IDataObject> dataFor(const Entry& source){
    ComPtr<IDataObject> data;
    ComPtr<IShellItem> item;
    if(SUCCEEDED(SHCreateItemFromIDList(source.id.get(),IID_PPV_ARGS(&item))))
        item->BindToHandler(nullptr,BHID_DataObject,IID_PPV_ARGS(&data));
    return data;
}
inline bool deliver(const Entry& src,const Entry& dest,POINT screen,Drop kind){
    if(src.key==dest.key || kind==Drop::none)return false;
    auto data=dataFor(src);
    ComPtr<IShellItem> item;
    ComPtr<IDropTarget> target;
    if(!data || FAILED(SHCreateItemFromIDList(dest.id.get(),IID_PPV_ARGS(&item))) ||
        FAILED(item->BindToHandler(nullptr,BHID_SFUIObject,IID_PPV_ARGS(&target))))return false;
    POINTL pt{screen.x,screen.y};
    // No direct filesystem operation, no Shift+Delete. The exact Shell target must opt in.
    DWORD allowed=kind==Drop::recycle?DROPEFFECT_MOVE:
                  (DROPEFFECT_COPY|DROPEFFECT_MOVE|DROPEFFECT_LINK);
    DWORD effect=allowed;
    if(FAILED(target->DragEnter(data.Get(),MK_LBUTTON,pt,&effect)))return false;
    if(!(effect&allowed)){target->DragLeave();return false;}
    effect=allowed;
    if(FAILED(target->DragOver(MK_LBUTTON,pt,&effect)) || !(effect&allowed)){
        target->DragLeave();return false;
    }
    effect=allowed;
    // Shell folders can complete an optimized move and return DROPEFFECT_NONE
    // to prevent the caller deleting the source a second time. Never retry it.
    HRESULT hr=target->Drop(data.Get(),0,pt,&effect);
    return hr==S_OK && ((effect&allowed) || kind==Drop::recycle ||
        (kind==Drop::folder && GetFileAttributesW(src.key.c_str())==INVALID_FILE_ATTRIBUTES));
}
inline void clickItem(Desktop& d,int i,bool open){
    auto& e=d.entries[i];
    PCUITEMID_CHILD item=ILFindLastID(e.id.get());
    d.folder->SelectAndPositionItems(1,&item,nullptr,SVSI_SELECT|SVSI_DESELECTOTHERS|SVSI_FOCUSED|SVSI_ENSUREVISIBLE);
    if(!open)return;
    SHELLEXECUTEINFOW info{sizeof(info)};
    info.hwnd=d.list;
    info.fMask=SEE_MASK_IDLIST|SEE_MASK_NOASYNC;
    info.lpIDList=e.id.get();
    info.nShow=SW_SHOWNORMAL;
    ShellExecuteExW(&info);
}
}
