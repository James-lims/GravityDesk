#pragma once
#define NOMINMAX
#ifndef UNICODE
#define UNICODE
#endif
#ifndef _UNICODE
#define _UNICODE
#endif
#define _WIN32_WINNT 0x0A00
#include <windows.h>
#include <windowsx.h>
#include <shlobj.h>
#include <shlwapi.h>
#include <exdisp.h>
#include <shlguid.h>
#include <wrl/client.h>
#include <memory>
#include <vector>
#include <string>
#include <algorithm>
#include <cstdio>
#include <stdexcept>
using Microsoft::WRL::ComPtr;
inline void check(HRESULT hr) { if (FAILED(hr)) throw hr; }
struct FreeTask { void operator()(void* p) const { CoTaskMemFree(p); } };
template<class T> using Owned = std::unique_ptr<T,FreeTask>;

struct Entry {
    Owned<ITEMIDLIST> id;
    std::wstring key;
    POINT pos;
};
struct Desktop {
    ComPtr<IFolderView2> folder;
    HWND view{}, list{};
    int size = 48;
    POINT spacing{};
    RECT bounds{};
    std::vector<Entry> entries;
    void read(bool allowHidden=false) {
        entries.clear();
        ComPtr<IShellWindows> windows;
        check(CoCreateInstance(CLSID_ShellWindows,nullptr,CLSCTX_LOCAL_SERVER,IID_PPV_ARGS(&windows)));
        VARIANT loc{},root{};
        loc.vt = VT_I4;
        loc.lVal = CSIDL_DESKTOP;
        long hwnd = 0;
        ComPtr<IDispatch> dispatch;
        check(windows->FindWindowSW(&loc,&root,SWC_DESKTOP,&hwnd,SWFO_NEEDDISPATCH,&dispatch));
        if (!dispatch) throw E_NOINTERFACE;
        ComPtr<IServiceProvider> service;
        check(dispatch.As(&service));
        ComPtr<IShellBrowser> browser;
        check(service->QueryService(SID_STopLevelBrowser,IID_PPV_ARGS(&browser)));
        ComPtr<IShellView> shell;
        check(browser->QueryActiveShellView(&shell));
        check(shell->GetWindow(&view));
        list = FindWindowExW(view,nullptr,L"SysListView32",nullptr);
        if (!list || (!allowHidden && !IsWindowVisible(list)) || !GetClientRect(list,&bounds)) throw E_HANDLE;
        folder.Reset();
        check(shell.As(&folder));
        FOLDERVIEWMODE mode;
        folder->GetViewModeAndIconSize(&mode,&size);
        size = std::clamp(size,16,256);
        if (FAILED(folder->GetSpacing(&spacing)) || spacing.x<=0)
            check(folder->GetDefaultSpacing(&spacing));
        ComPtr<IShellFolder> parent;
        check(folder->GetFolder(IID_PPV_ARGS(&parent)));
        PIDLIST_ABSOLUTE raw = nullptr;
        check(SHGetIDListFromObject(parent.Get(),&raw));
        Owned<ITEMIDLIST> base(raw);
        int count = 0;
        check(folder->ItemCount(SVGIO_ALLVIEW,&count));
        for (int i=0; i<count; ++i) {
            PITEMID_CHILD child = nullptr;
            if (FAILED(folder->Item(i,&child)) || !child) continue;
            Owned<ITEMIDLIST> item(child);
            POINT p{};
            if (FAILED(folder->GetItemPosition(child,&p))) continue;
            Owned<ITEMIDLIST> full(ILCombine(base.get(),child));
            if (!full) continue;
            PWSTR label = nullptr;
            if (FAILED(SHGetNameFromIDList(full.get(),SIGDN_DESKTOPABSOLUTEPARSING,&label))) continue;
            Owned<wchar_t> name(label);
            entries.push_back({std::move(full),name.get(),p});
        }
        if ((int)entries.size()!=count) throw HRESULT_FROM_WIN32(ERROR_RETRY);
    }
    void report() const {
        printf("Desktop %ldx%ld, dpi %u, icon %d, grid %ldx%ld, %zu items\n",
            bounds.right,bounds.bottom,GetDpiForWindow(list),size,spacing.x,spacing.y,entries.size());
        for (size_t i=0;i<std::min<size_t>(entries.size(),6);i++)
            printf("(%ld,%ld) ",entries[i].pos.x,entries[i].pos.y);
        puts("");
    }
};


