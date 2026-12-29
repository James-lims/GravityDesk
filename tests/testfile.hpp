#pragma once
#include "../src/mode.hpp"
#include <cstdio>

using namespace gd;
struct TestFile {
    std::wstring path;
    bool owned=false;
    ~TestFile(){
        WIN32_FILE_ATTRIBUTE_DATA info{};
        if(!owned || !GetFileAttributesExW(path.c_str(),GetFileExInfoStandard,&info))return;
        if(info.nFileSizeHigh || info.nFileSizeLow || (info.dwFileAttributes&FILE_ATTRIBUTE_DIRECTORY))return;
        Owned<ITEMIDLIST> id(ILCreateFromPathW(path.c_str()));
        if(!DeleteFileW(path.c_str()))return;
        if(id)SHChangeNotify(SHCNE_DELETE,SHCNF_IDLIST|SHCNF_FLUSH,id.get(),nullptr);
        // The desktop view may have a different PIDL for an item in its merged namespace.
        try {
            Desktop d;d.read();
            for(auto& e:d.entries)if(!_wcsicmp(e.key.c_str(),path.c_str()))
                SHChangeNotify(SHCNE_DELETE,SHCNF_IDLIST|SHCNF_FLUSH,e.id.get(),nullptr);
        }catch(...){}
    }
};

