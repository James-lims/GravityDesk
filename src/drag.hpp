#pragma once
#include "shell_actions.hpp"
#include <atomic>

namespace gd {
// Treat work-area edges and the entire taskbar as part of the physics surface.
// No filesystem drag is started merely because the mouse left the list view.
enum class Zone { desktop, edge, application };
inline Zone zone(HWND list,POINT screen){
    MONITORINFO info{sizeof(info)};
    auto mon=MonitorFromPoint(screen,MONITOR_DEFAULTTONULL);
    if(!mon || !GetMonitorInfoW(mon,&info) || !PtInRect(&info.rcWork,screen))return Zone::edge;
    HWND h=WindowFromPoint(screen);
    if(!h || h==list || IsChild(list,h) || h==GetParent(list))return Zone::desktop;
    HWND root=GetAncestor(h,GA_ROOT);
    if(root==GetAncestor(list,GA_ROOT))return Zone::desktop;
    wchar_t cls[128]{};
    GetClassNameW(root,cls,128);
    for(auto shell:{L"GravityDesk.Panel",L"Shell_TrayWnd",L"Shell_SecondaryTrayWnd",L"Progman",L"WorkerW",
                    L"TaskListThumbnailWnd",L"NotifyIconOverflowWindow",L"SysDragImage",
                    L"#32768",L"Xaml_WindowedPopupClass"})
        if(!_wcsicmp(cls,shell))return Zone::edge;
    return Zone::application;
}
struct Outgoing final:IDropSource {
    std::atomic<ULONG> refs{1};
    HWND list;
    bool returned=false;
    explicit Outgoing(HWND h):list(h){}
    HRESULT STDMETHODCALLTYPE QueryInterface(REFIID id,void** p)override{
        if(!p)return E_POINTER;
        *p=nullptr;
        if(id!=IID_IUnknown && id!=IID_IDropSource)return E_NOINTERFACE;
        *p=static_cast<IDropSource*>(this);AddRef();return S_OK;
    }
    ULONG STDMETHODCALLTYPE AddRef()override{return ++refs;}
    ULONG STDMETHODCALLTYPE Release()override{ULONG n=--refs;if(!n)delete this;return n;}
    HRESULT STDMETHODCALLTYPE QueryContinueDrag(BOOL escape,DWORD keys)override{
        if(escape)return DRAGDROP_S_CANCEL;
        POINT pt{};GetCursorPos(&pt);
        if(zone(list,pt)!=Zone::application){returned=true;return DRAGDROP_S_CANCEL;}
        return keys&MK_LBUTTON?S_OK:DRAGDROP_S_DROP;
    }
    HRESULT STDMETHODCALLTYPE GiveFeedback(DWORD)override{return DRAGDROP_S_USEDEFAULTCURSORS;}
};
inline bool desktopSource(IDataObject* data){
    if(!data)return true;
    FORMATETC format{CF_HDROP,nullptr,DVASPECT_CONTENT,-1,TYMED_HGLOBAL};
    STGMEDIUM medium{};
    if(FAILED(data->GetData(&format,&medium)))return false;
    HDROP files=reinterpret_cast<HDROP>(medium.hGlobal);
    bool reject=false;
    wchar_t dir[MAX_PATH]{},pub[MAX_PATH]{};
    SHGetFolderPathW(nullptr,CSIDL_DESKTOPDIRECTORY,nullptr,0,dir);
    SHGetFolderPathW(nullptr,CSIDL_COMMON_DESKTOPDIRECTORY,nullptr,0,pub);
    UINT count=DragQueryFileW(files,0xffffffff,nullptr,0);
    for(UINT i=0;i<count&&!reject;i++){
        wchar_t p[MAX_PATH]{};
        UINT len=DragQueryFileW(files,i,p,MAX_PATH);
        if(len && len<MAX_PATH && PathRemoveFileSpecW(p))
            reject=!_wcsicmp(p,dir)||!_wcsicmp(p,pub);
    }
    ReleaseStgMedium(&medium);
    return reject;
}
// Only incoming drags from outside the desktop can be delegated to the real desktop folder.
struct Incoming final:IDropTarget {
    std::atomic<ULONG> refs{1};
    ComPtr<IDropTarget> target;
    bool outgoing=false,changed=false;
    POINTL last{};
    HRESULT STDMETHODCALLTYPE QueryInterface(REFIID id,void** p)override{
        if(!p)return E_POINTER;
        *p=nullptr;
        if(id!=IID_IUnknown && id!=IID_IDropTarget)return E_NOINTERFACE;
        *p=static_cast<IDropTarget*>(this);AddRef();return S_OK;
    }
    ULONG STDMETHODCALLTYPE AddRef()override{return ++refs;}
    ULONG STDMETHODCALLTYPE Release()override{ULONG n=--refs;if(!n)delete this;return n;}
    HRESULT STDMETHODCALLTYPE DragEnter(IDataObject* data,DWORD keys,POINTL p,DWORD* effect)override{
        DragLeave();
        if(!outgoing && !desktopSource(data)){
            ComPtr<IShellItem> folder;
            if(SUCCEEDED(SHGetKnownFolderItem(FOLDERID_Desktop,KF_FLAG_DEFAULT,nullptr,IID_PPV_ARGS(&folder))) &&
                SUCCEEDED(folder->BindToHandler(nullptr,BHID_SFUIObject,IID_PPV_ARGS(&target))))
                return target->DragEnter(data,keys,p,effect);
        }
        *effect=DROPEFFECT_NONE;return S_OK;
    }
    HRESULT STDMETHODCALLTYPE DragOver(DWORD keys,POINTL p,DWORD* effect)override{
        if(target && !outgoing)return target->DragOver(keys,p,effect);
        *effect=DROPEFFECT_NONE;return S_OK;
    }
    HRESULT STDMETHODCALLTYPE DragLeave()override{
        if(target)target->DragLeave();
        target.Reset();return S_OK;
    }
    HRESULT STDMETHODCALLTYPE Drop(IDataObject* data,DWORD keys,POINTL p,DWORD* effect)override{
        if(outgoing || !target || desktopSource(data)){
            DragLeave();*effect=DROPEFFECT_NONE;return S_OK;
        }
        auto dest=std::move(target);
        HRESULT hr=dest->Drop(data,keys,p,effect);
        if(hr==S_OK){changed=true;last=p;}
        return hr;
    }
};
}
