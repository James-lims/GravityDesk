#pragma once
#include "desktop.hpp"
#include <objidl.h>
#include <gdiplus.h>
#include <cmath>

namespace gd {
enum class Drop { none, recycle, application, folder };
inline Drop kind(const Entry& e) {
    if(StrStrIW(e.key.c_str(),L"{645FF040-5081-101B-9F08-00AA002F954E}"))return Drop::recycle;
    auto ext=PathFindExtensionW(e.key.c_str());
    if(!_wcsicmp(ext,L".exe"))return Drop::application;
    if(!_wcsicmp(ext,L".lnk")){
        ComPtr<IShellLinkW> link;
        ComPtr<IPersistFile> file;
        wchar_t path[MAX_PATH]{};
        if(SUCCEEDED(CoCreateInstance(CLSID_ShellLink,nullptr,CLSCTX_INPROC_SERVER,IID_PPV_ARGS(&link))) &&
           SUCCEEDED(link.As(&file)) && SUCCEEDED(file->Load(e.key.c_str(),STGM_READ)) &&
           SUCCEEDED(link->GetPath(path,MAX_PATH,nullptr,SLGP_RAWPATH)) &&
           !_wcsicmp(PathFindExtensionW(path),L".exe"))return Drop::application;
    }
    ComPtr<IShellItem> item;
    SFGAOF attrs=0;
    if(SUCCEEDED(SHCreateItemFromIDList(e.id.get(),IID_PPV_ARGS(&item))) &&
       SUCCEEDED(item->GetAttributes(SFGAO_FOLDER,&attrs)) && (attrs&SFGAO_FOLDER))return Drop::folder;
    return Drop::none;
}
struct Icon {
    HICON value{};
    ~Icon(){clear();}
    void clear(){if(value) DestroyIcon(value);value=nullptr;}
    void get(const Entry& e) {
        clear();
        SHFILEINFOW info{};
        if(SHGetFileInfoW(reinterpret_cast<LPCWSTR>(e.id.get()),0,&info,sizeof(info),SHGFI_ICON|SHGFI_PIDL))
            value=info.hIcon;
    }
};
// Drop feedback uses a separate click-through sprite, independent of the physics canvas.
struct Effect {
    HWND sprite{};
    ULONG_PTR token{};
    Icon image;
    POINT center{};
    int size{};
    Drop type=Drop::none;
    ULONGLONG started{};
    Effect(){
        Gdiplus::GdiplusStartupInput input;
        Gdiplus::GdiplusStartup(&token,&input,nullptr);
    }
    ~Effect(){finish();if(token) Gdiplus::GdiplusShutdown(token);}
    void finish(){
        if(sprite) DestroyWindow(sprite);
        sprite=nullptr;type=Drop::none;
        image.clear();
    }
    void play(POINT screenPoint,int iconSize,Drop what,Icon& source) {
        finish();
        if(!token || !source.value) return;
        image.value=source.value; source.value=nullptr;
        size=std::clamp(iconSize,24,128);
        center=screenPoint;type=what;started=GetTickCount64();
        sprite=CreateWindowExW(WS_EX_TOOLWINDOW|WS_EX_NOACTIVATE|WS_EX_LAYERED|WS_EX_TRANSPARENT,
            L"STATIC",L"",WS_POPUP,0,0,1,1,nullptr,nullptr,GetModuleHandleW(nullptr),nullptr);
        if(!sprite)return;
        frame();
        SetWindowPos(sprite,HWND_TOPMOST,0,0,0,0,SWP_NOSIZE|SWP_NOMOVE|SWP_NOACTIVATE|SWP_SHOWWINDOW);
    }
    void frame(){
        if(!sprite)return;
        using namespace Gdiplus;
        bool recycle=type==Drop::recycle;
        float t=float(GetTickCount64()-started)/(recycle?520.f:360.f);
        if(t>=1){finish();return;}
        float ease=t*t*(3-2*t);
        int side=size*4;
        POINT dest{center.x-side/2,center.y-side*3/4},origin{};
        SIZE area{side,side};
        BITMAPINFO bi{};
        bi.bmiHeader={sizeof(BITMAPINFOHEADER),side,-side,1,32,BI_RGB};
        void* pixels=nullptr;
        HDC dc=CreateCompatibleDC(nullptr);
        HBITMAP dib=CreateDIBSection(dc,&bi,DIB_RGB_COLORS,&pixels,nullptr,0);
        if(!dib){DeleteDC(dc);finish();return;}
        auto old=SelectObject(dc,dib);
        {
            Bitmap canvas(side,side,side*4,PixelFormat32bppPARGB,(BYTE*)pixels);
            Graphics g(&canvas);
            g.Clear(Color(0,0,0,0));
            g.SetSmoothingMode(SmoothingModeAntiAlias);
            g.SetInterpolationMode(InterpolationModeHighQualityBicubic);
            float y=side*.75f-size*(1.4f*(1-ease)+.35f*std::sin(3.14159f*t));
            float x=side*.5f+size*.18f*std::sin(3.14159f*t);
            g.TranslateTransform(x,y);
            g.RotateTransform(recycle?ease*330.f:-8.f*(1-ease));
            float s=size*(recycle?1-.64f*std::min(t*2,1.f):1-ease);
            if(recycle && t>.66f)s*=1-(t-.66f)/.34f;
            if(!recycle || t<.37f) {
                Bitmap icon(image.value);
                float h=s*(recycle?1-.33f*std::sin(t*24):1);
                g.DrawImage(&icon,RectF(-s*.5f,-h*.5f,s,h));
            }
            if(recycle && t>.17f){
                const BYTE alpha=BYTE(255*std::min(1.f,(t-.17f)*5));
                PointF rim[12];
                for(int i=0;i<12;i++){
                    float a=i*3.1415926f/6,r=s*(i%2?.49f:.61f);
                    rim[i]=PointF(r*std::cos(a),r*std::sin(a));
                }
                PointF fold(s*.07f,-s*.09f);
                for(int i=0;i<12;i++){
                    PointF facet[]{fold,rim[i],rim[(i+1)%12]};
                    int light=175+(i*31)%80;
                    SolidBrush face(Color(alpha,light,light,std::min(255,light+10)));
                    g.FillPolygon(&face,facet,3);
                }
                Pen edge(Color(alpha,115,135,158),1);
                g.DrawPolygon(&edge,rim,12);
            }
        }
        BLENDFUNCTION blend{AC_SRC_OVER,0,BYTE(255*std::min(1.f,(1-t)*6)),AC_SRC_ALPHA};
        BOOL drawn=UpdateLayeredWindow(sprite,nullptr,&dest,&area,dc,&origin,0,&blend,ULW_ALPHA);
        SelectObject(dc,old);DeleteObject(dib);DeleteDC(dc);
        if(!drawn)finish();
    }
};
}
