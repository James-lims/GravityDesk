#include "testfile.hpp"
int main(){
    setbuf(stdout,nullptr);
    SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
    OleInitialize(nullptr);
    int status=1;
    try {
        GUID id{};check(CoCreateGuid(&id));
        wchar_t suffix[50]{},dest[MAX_PATH]{},temp[MAX_PATH]{};
        StringFromGUID2(id,suffix,50);
        check(SHGetFolderPathW(nullptr,CSIDL_DESKTOPDIRECTORY,nullptr,0,dest));
        if(!GetTempPathW(MAX_PATH,temp))throw E_FAIL;
        auto name=L"GravityDesk-Test-"+std::wstring(suffix)+L".txt";
        TestFile source{temp+name},copy{std::wstring(dest)+L"\\"+name};
        if(GetFileAttributesW(copy.path.c_str())!=INVALID_FILE_ATTRIBUTES)throw E_FAIL;
        HANDLE file=CreateFileW(source.path.c_str(),GENERIC_WRITE,0,nullptr,CREATE_NEW,FILE_ATTRIBUTE_NORMAL,nullptr);
        if(file==INVALID_HANDLE_VALUE)throw E_FAIL;
        CloseHandle(file);source.owned=true;
        ComPtr<IShellItem> item;
        check(SHCreateItemFromParsingName(source.path.c_str(),nullptr,IID_PPV_ARGS(&item)));
        ComPtr<IDataObject> data;
        check(item->BindToHandler(nullptr,BHID_DataObject,IID_PPV_ARGS(&data)));
        ComPtr<Incoming> drop;drop.Attach(new Incoming);
        DWORD effect=DROPEFFECT_COPY;
        POINTL point{900,240};
        drop->outgoing=true;
        check(drop->DragEnter(data.Get(),MK_LBUTTON|MK_CONTROL,point,&effect));
        if(effect!=DROPEFFECT_NONE || drop->target)throw E_FAIL;
        drop->outgoing=false;effect=DROPEFFECT_COPY;
        check(drop->DragEnter(data.Get(),MK_LBUTTON|MK_CONTROL,point,&effect));
        if(effect!=DROPEFFECT_COPY){drop->DragLeave();throw E_FAIL;}
        check(drop->DragOver(MK_LBUTTON|MK_CONTROL,point,&effect));
        check(drop->Drop(data.Get(),MK_CONTROL,point,&effect));
        copy.owned=true;
        if(GetFileAttributesW(copy.path.c_str())==INVALID_FILE_ATTRIBUTES || !drop->changed)throw E_FAIL;
        puts("PASS: Explorer OLE copy via incoming handler");
        Sleep(700);
        ComPtr<IShellItem> desktopItem;
        ComPtr<IDataObject> sameFolder;
        check(SHCreateItemFromParsingName(copy.path.c_str(),nullptr,IID_PPV_ARGS(&desktopItem)));
        check(desktopItem->BindToHandler(nullptr,BHID_DataObject,IID_PPV_ARGS(&sameFolder)));
        effect=DROPEFFECT_COPY;
        check(drop->DragEnter(sameFolder.Get(),MK_LBUTTON|MK_CONTROL,point,&effect));
        if(effect!=DROPEFFECT_NONE || drop->target)throw E_FAIL;
        puts("PASS: blocked local re-entry and same-folder copy");
        status=0;
    }catch(HRESULT hr){printf("Drop test error %08lx\n",hr);}
    OleUninitialize();return status;
}


