#pragma once
#include "desktop.hpp"
#include <array>
namespace gd {
// Percentage of the original v0.5 constants. Only persist validated values.
struct Settings {
    std::array<int,4> value{100,100,100,100};
    bool windowCollision=false;
    static constexpr int low[4]={40,0,40,80};
    static constexpr int high[4]={180,125,160,200};
    static constexpr wchar_t path[]=L"Software\\GravityDesk";
    bool operator==(const Settings&)const=default;
    static Settings profile(int i){
        if(i==0)return {{55,110,90,100}};
        if(i==2)return {{155,65,115,100}};
        return {};
    }
    int selected()const{
        for(int i=0;i<3;++i){
            auto p=profile(i);
            if(std::equal(value.begin(),value.begin()+3,p.value.begin()))return i;
        }
        return -1;
    }
    void setProfile(int i){
        int dwell=value[3];value=profile(i).value;value[3]=dwell;
    }
    void validate(){
        for(int i=0;i<4;++i)value[i]=std::clamp(value[i],low[i],high[i]);
    }
    static Settings load(){
        Settings s;
        DWORD len=sizeof(s.value);
        if(RegGetValueW(HKEY_CURRENT_USER,path,L"PhysicsV1",RRF_RT_REG_BINARY,nullptr,
            s.value.data(),&len)!=ERROR_SUCCESS || len!=sizeof(s.value))s.value=Settings{}.value;
        DWORD enabled=0;len=sizeof(enabled);
        s.windowCollision=RegGetValueW(HKEY_CURRENT_USER,path,L"WindowCollision",RRF_RT_REG_DWORD,
            nullptr,&enabled,&len)==ERROR_SUCCESS && enabled==1;
        s.validate();return s;
    }
    bool save()const{
        DWORD enabled=windowCollision?1:0;
        return RegSetKeyValueW(HKEY_CURRENT_USER,path,L"PhysicsV1",REG_BINARY,value.data(),sizeof(value))==ERROR_SUCCESS &&
            RegSetKeyValueW(HKEY_CURRENT_USER,path,L"WindowCollision",REG_DWORD,&enabled,sizeof(enabled))==ERROR_SUCCESS;
    }
};
}
