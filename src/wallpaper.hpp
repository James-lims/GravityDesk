#pragma once
#include "desktop.hpp"
#include <wincodec.h>
#include <thread>
#include <mutex>
#include <condition_variable>
#include <chrono>

namespace gd {
// Read and decode away from the simulation thread. Only plain pixel buffers
// cross threads. The D2D target and all of its bitmaps stay on the UI thread.
struct Wallpaper {
    struct Monitor {
        RECT rect{};
        std::wstring path;
        FILETIME write{};
        UINT width=0,height=0;
        std::vector<BYTE> pixels;
        bool sameSource(const Monitor& other)const{
            return EqualRect(&rect,&other.rect) && path==other.path &&
                CompareFileTime(&write,&other.write)==0;
        }
        void decode(IWICImagingFactory* wic,const wchar_t* file){
            ComPtr<IWICBitmapDecoder> decoder;
            check(wic->CreateDecoderFromFilename(file,nullptr,GENERIC_READ,WICDecodeMetadataCacheOnLoad,&decoder));
            ComPtr<IWICBitmapFrameDecode> frame;
            check(decoder->GetFrame(0,&frame));
            ComPtr<IWICFormatConverter> converter;
            check(wic->CreateFormatConverter(&converter));
            check(converter->Initialize(frame.Get(),GUID_WICPixelFormat32bppPBGRA,
                WICBitmapDitherTypeNone,nullptr,0,WICBitmapPaletteTypeCustom));
            check(converter->GetSize(&width,&height));
            if(!height || !width || UINT64(width)*height>UINT_MAX/4)throw E_INVALIDARG;
            pixels.resize(width*height*4);
            check(converter->CopyPixels(nullptr,width*4,UINT(pixels.size()),pixels.data()));
        }
    };
    COLORREF rgb{};
    DESKTOP_WALLPAPER_POSITION mode=DWPOS_FILL;
    std::vector<Monitor> monitors;
    bool sameSource(const Wallpaper& other)const{
        return rgb==other.rgb && mode==other.mode && monitors.size()==other.monitors.size() &&
            std::equal(monitors.begin(),monitors.end(),other.monitors.begin(),
                [](auto& a,auto& b){return a.sameSource(b);});
    }
    static Wallpaper read(){
        Wallpaper result;
        ComPtr<IDesktopWallpaper> wall;
        check(CoCreateInstance(CLSID_DesktopWallpaper,nullptr,CLSCTX_ALL,IID_PPV_ARGS(&wall)));
        check(wall->GetBackgroundColor(&result.rgb));
        check(wall->GetPosition(&result.mode));
        UINT count=0;check(wall->GetMonitorDevicePathCount(&count));
        for(UINT i=0;i<count;++i){
            PWSTR raw=nullptr;
            check(wall->GetMonitorDevicePathAt(i,&raw));
            Owned<wchar_t> id(raw);
            Monitor m;
            if(wall->GetMonitorRECT(id.get(),&m.rect)!=S_OK)continue;
            PWSTR path=nullptr;
            check(wall->GetWallpaper(id.get(),&path));
            Owned<wchar_t> file(path);
            if(path && *path){
                m.path=path;
                WIN32_FILE_ATTRIBUTE_DATA data{};
                if(GetFileAttributesExW(path,GetFileExInfoStandard,&data))m.write=data.ftLastWriteTime;
            }
            result.monitors.push_back(std::move(m));
            if(result.mode==DWPOS_SPAN)break;
        }
        if(result.monitors.empty())throw E_FAIL;
        return result;
    }
    void decode(IWICImagingFactory* wic){
        for(auto& m:monitors)if(!m.path.empty()){
            try{m.decode(wic,m.path.c_str());}
            catch(HRESULT){
                wchar_t fallback[MAX_PATH]{};
                if(!SystemParametersInfoW(SPI_GETDESKWALLPAPER,MAX_PATH,fallback,0) || !*fallback)throw;
                m.decode(wic,fallback);
            }
        }
    }
};

struct WallpaperWatch {
    std::mutex mutex;
    std::condition_variable changed;
    bool stopping=false;
    std::unique_ptr<Wallpaper> pending;
    std::thread worker;
    void start(Wallpaper previous){
        worker=std::thread([this,prev=std::move(previous)]()mutable{
            if(FAILED(CoInitializeEx(nullptr,COINIT_MULTITHREADED)))return;
            for(;;){
                std::unique_lock lock(mutex);
                if(changed.wait_for(lock,std::chrono::milliseconds(700),[this]{return stopping;}))break;
                lock.unlock();
                try{
                    auto next=std::make_unique<Wallpaper>(Wallpaper::read());
                    if(next->sameSource(prev))continue;
                    Wallpaper key=*next;
                    ComPtr<IWICImagingFactory> wic;
                    check(CoCreateInstance(CLSID_WICImagingFactory,nullptr,CLSCTX_INPROC_SERVER,IID_PPV_ARGS(&wic)));
                    next->decode(wic.Get());
                    lock.lock();
                    pending=std::move(next);prev=std::move(key);
                }catch(...){ /* Keep last complete frame, retry a partial file next poll. */ }
            }
            CoUninitialize();
        });
    }
    std::unique_ptr<Wallpaper> take(){
        std::lock_guard lock(mutex);
        return std::move(pending);
    }
    ~WallpaperWatch(){
        {std::lock_guard lock(mutex);stopping=true;}
        changed.notify_one();
        if(worker.joinable())worker.join();
    }
};
}
