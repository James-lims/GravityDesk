#include "mode.hpp"
#include "panel.hpp"
#include <deque>

using namespace gd;
constexpr wchar_t layerClass[]=L"GravityDesk.Layer.1";
constexpr wchar_t controlName[]=L"GravityDesk.Control.1";
constexpr wchar_t key[]=L"Software\\Classes\\DesktopBackground\\Shell\\GravityDesk";
constexpr UINT closeMode=WM_APP+18, notify=WM_APP+19;

void fail(const wchar_t* reason,HRESULT hr) {
    wchar_t text[512];
    swprintf_s(text,L"%ls\n\n错误代码 0x%08lX",reason,hr);
    MessageBoxW(nullptr,text,L"GravityDesk",MB_ICONWARNING);
}
void updateCaption(bool active){
    HKEY k{};
    if(RegOpenKeyExW(HKEY_CURRENT_USER,key,0,KEY_SET_VALUE,&k)!=ERROR_SUCCESS)return;
    auto title=active?L"退出重力模式":L"开启重力模式";
    for(auto name:{L"",L"MUIVerb"})
        RegSetValueExW(k,name,0,REG_SZ,(const BYTE*)title,DWORD((wcslen(title)+1)*2));
    RegCloseKey(k);
    SHChangeNotify(SHCNE_ASSOCCHANGED,SHCNF_IDLIST,nullptr,nullptr);
}
void startShortcut(bool add){
    PWSTR raw=nullptr;
    check(SHGetKnownFolderPath(FOLDERID_Programs,KF_FLAG_CREATE,nullptr,&raw));
    Owned<wchar_t> root(raw);
    auto path=std::filesystem::path(raw)/L"GravityDesk.lnk";
    auto target=recordPath().parent_path()/L"GravityDesk.exe";
    ComPtr<IShellLinkW> link;ComPtr<IPersistFile> file;
    check(CoCreateInstance(CLSID_ShellLink,nullptr,CLSCTX_INPROC_SERVER,IID_PPV_ARGS(&link)));
    check(link.As(&file));
    if(GetFileAttributesW(path.c_str())!=INVALID_FILE_ATTRIBUTES){
        wchar_t current[MAX_PATH]{};
        if(FAILED(file->Load(path.c_str(),STGM_READ)) ||
           FAILED(link->GetPath(current,MAX_PATH,nullptr,SLGP_RAWPATH)) ||
           _wcsicmp(current,target.c_str()))return;
        if(!add)check(HRESULT_FROM_WIN32(DeleteFileW(path.c_str())?0:GetLastError()));
    }else if(add){
        check(link->SetPath(target.c_str()));
        check(link->SetDescription(L"打开 GravityDesk 主界面"));
        check(file->Save(path.c_str(),TRUE));
    }
}
void menuRegistration(bool add) {
    if(!add) {
        LSTATUS code=RegDeleteTreeW(HKEY_CURRENT_USER,key);
        if(code!=ERROR_FILE_NOT_FOUND && code!=ERROR_PATH_NOT_FOUND)check(HRESULT_FROM_WIN32(code));
    } else {
        wchar_t filename[MAX_PATH]{};
        if(!GetModuleFileNameW(nullptr,filename,MAX_PATH)) throw E_FAIL;
        auto installed=recordPath().parent_path()/L"GravityDesk.exe";
        if(_wcsicmp(installed.c_str(),filename)!=0 &&
           !CopyFileW(filename,installed.c_str(),FALSE)) throw HRESULT_FROM_WIN32(GetLastError());
        std::wstring exe=L"\""+installed.wstring()+L"\"";
        auto set=[](std::wstring path,LPCWSTR name,std::wstring value){
            auto code=RegSetKeyValueW(HKEY_CURRENT_USER,path.c_str(),name,REG_SZ,value.c_str(),DWORD((value.size()+1)*sizeof(wchar_t)));
            check(HRESULT_FROM_WIN32(code));
        };
        set(std::wstring(key)+L"\\command",nullptr,exe+L" --toggle");
        set(key,L"Icon",exe+L",0");
        set(key,L"Position",L"Top");
        updateCaption(false);
    }
    startShortcut(add);
    SHChangeNotify(SHCNE_ASSOCCHANGED,SHCNF_IDLIST|SHCNF_FLUSH,nullptr,nullptr);
}

struct App {
    Panel panel;
    std::unique_ptr<Mode> mode;
    HWND ctrl{};
    NOTIFYICONDATAW tray{sizeof(tray)};
    bool busy=false,drawing=false,hotkey=false,done=false;
    std::deque<int> actions;
    void refresh(){
        panel.update(bool(mode),mode?int(mode->d.entries.size()):0,hotkey);
        wcscpy_s(tray.szTip,mode?L"GravityDesk · 重力已开启 | 点击打开主界面":L"GravityDesk · 点击打开主界面");
        Shell_NotifyIconW(NIM_MODIFY,&tray);
        updateCaption(bool(mode));
    }
    void stop(){
        KillTimer(ctrl,1);
        if(hotkey)UnregisterHotKey(ctrl,1);
        hotkey=false;
        mode.reset();
        refresh();
    }
    void toggle(){
        if(mode){stop();return;}
        auto fresh=std::make_unique<Mode>();
        fresh->configure(panel.settings);fresh->begin();
        if(!fresh->active)return;
        if(!SetTimer(ctrl,1,15,nullptr))throw E_FAIL;
        hotkey=RegisterHotKey(ctrl,1,MOD_CONTROL|MOD_ALT|MOD_NOREPEAT,'G')!=0;
        mode=std::move(fresh);refresh();
    }
    void popup(){
        POINT p{};GetCursorPos(&p);
        HMENU menu=CreatePopupMenu();
        AppendMenuW(menu,MF_STRING,showPanel,L"打开主界面");
        SetMenuDefaultItem(menu,showPanel,FALSE);
        AppendMenuW(menu,MF_SEPARATOR,0,nullptr);
        AppendMenuW(menu,MF_STRING,toggleGravity,mode?L"退出重力模式":L"开启重力模式");
        if(mode)AppendMenuW(menu,MF_STRING,replay,L"重新下落");
        AppendMenuW(menu,MF_SEPARATOR,0,nullptr);
        AppendMenuW(menu,MF_STRING,quitApp,L"退出程序");
        SetForegroundWindow(ctrl);
        int cmd=TrackPopupMenuEx(menu,TPM_RIGHTBUTTON|TPM_RETURNCMD|TPM_NONOTIFY,p.x,p.y,ctrl,nullptr);
        DestroyMenu(menu);PostMessageW(ctrl,WM_NULL,0,0);
        if(cmd)actions.push_back(cmd);
    }
    // Only destroy a mode at the outer dispatch boundary, never in a nested
    // Explorer menu, OLE drag, WM_PAINT or desktop input callback.
    void process(){
        if(mode && mode->closing)stop();
        while(!actions.empty() && !done){
            int cmd=actions.front();actions.pop_front();
            try{
                if(cmd==quitApp)done=true;
                else if(cmd==showPanel)panel.open(ctrl);
                else if(cmd==toggleGravity)toggle();
                else if(cmd==applySettings && mode)mode->configure(panel.settings);
                else if(cmd==replay && mode && mode->held<0 && !mode->leftActive() && !mode->layer->boxing){
                    mode->sync(GetTickCount64());if(!mode->closing)mode->restart();
                }
            }catch(HRESULT hr){
                fail(cmd==showPanel?L"无法打开主界面。":L"无法操作重力模式。请确认桌面图标可见。",hr);
            }
        }
    }
    static LRESULT CALLBACK proc(HWND h,UINT msg,WPARAM wp,LPARAM lp){
        if(msg==WM_NCCREATE)
            SetWindowLongPtrW(h,GWLP_USERDATA,(LONG_PTR)reinterpret_cast<CREATESTRUCTW*>(lp)->lpCreateParams);
        auto app=reinterpret_cast<App*>(GetWindowLongPtrW(h,GWLP_USERDATA));
        if(!app)return DefWindowProcW(h,msg,wp,lp);
        if(msg==closeMode || msg==WM_CLOSE || msg==WM_ENDSESSION){
            app->done=true;PostMessageW(h,WM_NULL,0,0);return 0;
        }
        if(msg==actionMessage || msg==WM_HOTKEY){
            if(msg==actionMessage)app->actions.push_back(int(wp));
            else if(app->mode)app->actions.push_back(toggleGravity);
            PostMessageW(h,WM_NULL,0,0);return 0;
        }
        if(msg==notify){
            if(lp==WM_LBUTTONUP)app->actions.push_back(showPanel);
            if(lp==WM_RBUTTONUP)app->popup();
            return 0;
        }
        if(msg!=WM_TIMER || !app->mode)return DefWindowProcW(h,msg,wp,lp);
        auto& m=*app->mode;
        if(app->busy){
            if(m.incoming && m.incoming->outgoing && !app->drawing){
                app->drawing=true;
                try{m.simulate();}catch(...){m.closing=true;}
                app->drawing=false;
            }
            return 0;
        }
        app->busy=true;
        try{m.tick();m.retries=0;}
        catch(HRESULT){m.refreshAt=0;if(++m.retries>=6)m.closing=true;}
        catch(...){m.closing=true;}
        app->busy=false;app->panel.update(true,int(m.d.entries.size()),app->hotkey);
        return 0;
    }
    void run(int initial){
        WNDCLASSW wc{};
        wc.lpfnWndProc=proc;
        wc.hInstance=GetModuleHandleW(nullptr);wc.lpszClassName=layerClass;
        if(!RegisterClassW(&wc))throw HRESULT_FROM_WIN32(GetLastError());
        ctrl=CreateWindowExW(0,layerClass,controlName,0,0,0,0,0,HWND_MESSAGE,nullptr,wc.hInstance,this);
        if(!ctrl)throw HRESULT_FROM_WIN32(GetLastError());
        tray.hWnd=ctrl;tray.uID=1;tray.uCallbackMessage=notify;tray.uFlags=NIF_ICON|NIF_TIP|NIF_MESSAGE;
        tray.hIcon=LoadIconW(wc.hInstance,MAKEINTRESOURCEW(1));
        wcscpy_s(tray.szTip,L"GravityDesk · 点击打开主界面");
        Shell_NotifyIconW(NIM_ADD,&tray);
        MSG msg{};actions.push_back(initial);
        while(!done){
            process();if(done)break;
            if(mode && mode->animating()){
                while(PeekMessageW(&msg,nullptr,0,0,PM_REMOVE)){
                    if(msg.message==WM_QUIT){done=true;break;}
                    if(msg.hwnd==ctrl && msg.message==WM_TIMER)continue;
                    TranslateMessage(&msg);DispatchMessageW(&msg);
                    if(done || !actions.empty() || mode->closing)break;
                }
                if(done || !actions.empty() || mode->closing)continue;
                if(mode->animating()){
                    if(FAILED(DwmFlush()))Sleep(8);
                    SendMessageW(ctrl,WM_TIMER,1,0);
                }
            }else{
                if(GetMessageW(&msg,nullptr,0,0)<=0)break;
                TranslateMessage(&msg);DispatchMessageW(&msg);
            }
        }
    }
    ~App(){
        if(ctrl){
            if(mode)stop();
            Shell_NotifyIconW(NIM_DELETE,&tray);DestroyWindow(ctrl);
        }
    }
};
int WINAPI wWinMain(HINSTANCE,HINSTANCE,PWSTR args,int){
    if(!wcsncmp(args,L"--guard ",8)){
        unsigned long pid=0;
        unsigned long long listVal=0,rootVal=0;
        if(swscanf_s(args+8,L"%lu %llx %llx",&pid,&listVal,&rootVal)==3 && pid){
            if(HANDLE h=OpenProcess(SYNCHRONIZE,FALSE,pid)){
                WaitForSingleObject(h,INFINITE);
                CloseHandle(h);
            }
            HWND list=reinterpret_cast<HWND>(static_cast<std::uintptr_t>(listVal));
            HWND root=reinterpret_cast<HWND>(static_cast<std::uintptr_t>(rootVal));
            if(list && IsWindow(list) && !IsWindowVisible(list)){
                ShowWindow(list,SW_SHOW);
                if(root && IsWindow(root))
                    RedrawWindow(root,nullptr,nullptr,RDW_INVALIDATE|RDW_ERASE|RDW_UPDATENOW|RDW_ALLCHILDREN);
            }
        }
        return 0;
    }
    SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
    if(FAILED(OleInitialize(nullptr)))return 1;
    int result=0;
    bool install=!wcscmp(args,L"--install"),remove=!wcscmp(args,L"--remove");
    bool restoreOld=!wcscmp(args,L"--restore"),stop=remove||restoreOld||!wcscmp(args,L"--stop");
    int command=!wcscmp(args,L"--toggle")?toggleGravity:showPanel;
    try{
        HWND existing=FindWindowExW(HWND_MESSAGE,nullptr,layerClass,controlName);
        if(existing && stop){
            DWORD pid=0;GetWindowThreadProcessId(existing,&pid);
            auto process=OpenProcess(SYNCHRONIZE,FALSE,pid);
            PostMessageW(existing,closeMode,0,0);
            if(process){
                auto status=WaitForSingleObject(process,6000);CloseHandle(process);
                if(status==WAIT_TIMEOUT)throw HRESULT_FROM_WIN32(ERROR_TIMEOUT);
            }
        }
        if(remove || restoreOld){
            Snapshot pending;
            if(pending.load()){restore(pending);std::filesystem::remove(recordPath());}
        }
        if(install || remove)menuRegistration(install);
        else if(!stop){
            if(existing){
                DWORD pid=0;GetWindowThreadProcessId(existing,&pid);AllowSetForegroundWindow(pid);
                PostMessageW(existing,actionMessage,command,0);
            }else{
                HANDLE instance=CreateMutexW(nullptr,FALSE,L"Local\\GravityDesk.Mode.1");
                if(!instance)throw HRESULT_FROM_WIN32(GetLastError());
                if(GetLastError()!=ERROR_ALREADY_EXISTS){App app;app.run(command);}
                CloseHandle(instance);
            }
        }
    }catch(HRESULT hr){
        fail(install||remove?L"无法完成安装或移除，请先退出程序。":L"无法完成操作，请检查桌面状态。",hr);result=1;
    }catch(...){fail(L"请检查桌面状态和本地布局备份。",E_FAIL);result=1;}
    OleUninitialize();return result;
}
