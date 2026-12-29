#pragma once
#include <objidl.h>
#include <gdiplus.h>
#include <cmath>
#include <string>

namespace gd::art {
using namespace Gdiplus;
constexpr unsigned ink=0x17243c,muted=0x63728a,accent=0x365fee,line=0xe4e9f2;
inline Color rgb(unsigned c,int a=255){return Color(a,(c>>16)&255,(c>>8)&255,c&255);}
inline void roundPath(GraphicsPath& p,Gdiplus::RectF r,float radius){
    float d=2*radius;
    p.AddArc(r.X,r.Y,d,d,180.f,90.f);
    p.AddArc(r.GetRight()-d,r.Y,d,d,270.f,90.f);
    p.AddArc(r.GetRight()-d,r.GetBottom()-d,d,d,0.f,90.f);
    p.AddArc(r.X,r.GetBottom()-d,d,d,90.f,90.f);
    p.CloseFigure();
}
struct Paint {
    Graphics& g;
    void box(float x,float y,float w,float h,float r,unsigned fill,unsigned edge=0,float width=1,int alpha=255){
        GraphicsPath path;roundPath(path,{x,y,w,h},r);
        SolidBrush b(rgb(fill,alpha));g.FillPath(&b,&path);
        if(edge){Pen p(rgb(edge),width);g.DrawPath(&p,&path);}
    }
    void grad(float x,float y,float w,float h,float r,unsigned from,unsigned to,float angle=55){
        GraphicsPath path;Gdiplus::RectF rect{x,y,w,h};roundPath(path,rect,r);
        LinearGradientBrush b(rect,rgb(from),rgb(to),angle);g.FillPath(&b,&path);
    }
    void dot(float x,float y,float r,unsigned c,int a=255){
        SolidBrush b(rgb(c,a));g.FillEllipse(&b,x-r,y-r,r*2,r*2);
    }
    void stroke(float x,float y,float u,float v,unsigned c,float w=1.7f,int a=255){
        Pen p(rgb(c,a),w);p.SetLineCap(LineCapRound,LineCapRound,DashCapRound);
        g.DrawLine(&p,x,y,u,v);
    }
    void ring(float x,float y,float r,unsigned c,float w=1.6f){
        Pen p(rgb(c),w);g.DrawEllipse(&p,x-r,y-r,r*2,r*2);
    }
    void label(const std::wstring& s,float x,float y,float w,float h,float size,unsigned c=ink,
               bool bold=false,int align=0,const wchar_t* face=L"Microsoft YaHei UI"){
        Font font(face,size,bold?FontStyleBold:FontStyleRegular,UnitPixel);
        StringFormat f;f.SetFormatFlags(StringFormatFlagsNoWrap);
        f.SetAlignment(StringAlignment(align));f.SetLineAlignment(StringAlignmentCenter);
        f.SetTrimming(StringTrimmingEllipsisCharacter);
        SolidBrush b(rgb(c));g.DrawString(s.c_str(),-1,&font,Gdiplus::RectF(x,y,w,h),&f,&b);
    }
    void symbol(wchar_t code,float x,float y,float size,unsigned c){
        label(std::wstring(1,code),x-19,y-18,38,36,size,c,false,1,L"Segoe MDL2 Assets");
    }
    void shadow(float x,float y,float w,float h,float r){
        for(int i=8;i>0;--i)box(x-i*.65f,y+6-i*.32f,w+1.3f*i,h+i*.9f,r+i*.65f,0x284db4,0,1,5);
    }
    void tick(float x,float y,unsigned c){
        stroke(x-4,y,x-1,y+3,c,1.9f);stroke(x-1,y+3,x+4,y-3,c,1.9f);
    }
    void star(float x,float y,float r,unsigned c){
        Gdiplus::PointF points[8]={{x,y-r},{x+r*.22f,y-r*.24f},{x+r,y},{x+r*.22f,y+r*.24f},
            {x,y+r},{x-r*.22f,y+r*.24f},{x-r,y},{x-r*.22f,y-r*.24f}};
        SolidBrush b(rgb(c));g.FillPolygon(&b,points,8);
    }
    void scene(float x,float y){
        auto state=g.Save();g.TranslateTransform(x,y);
        for(int i=0;i<7;i++)for(int j=0;j<5;j++)dot(177+13*i,91+13*j,1.15f,0x8d9fee,100);
        for(int i=0;i<5;i++)for(int j=0;j<4;j++)dot(10+12*i,16+12*j,1.1f,0xa8bffa,125);
        Pen orbit(rgb(0xffffff,200),1.65f);
        g.DrawBezier(&orbit,-19,131,41,27,133,220,279,22);
        g.DrawBezier(&orbit,-6,137,45,49,148,234,280,44);
        star(66,47,9,0x8c9fff);star(231,33,8,0xffffff);star(21,119,7,0xffffff);
        dot(196,130,4,0xffb744);dot(92,140,3,0x718cf6);
        stroke(105,18,109,35,0xffffff,3);stroke(94,26,97,37,0xffffff,2);
        auto t=g.Save();g.TranslateTransform(128,87);g.RotateTransform(-13);
        shadow(-44,-28,88,65,10);
        box(-44,-35,38,24,8,0x3866ef);
        grad(-44,-28,88,62,9,0x4267eb,0x233eb6);
        box(-39,-21,79,52,6,0xf7fbff);
        box(-39,-16,79,48,5,0xcedeFF);
        Matrix shear;shear.Shear(-.08f,0);g.MultiplyTransform(&shear);
        grad(-42,-10,90,48,9,0x76c4ff,0x3762f5,80);
        stroke(-34,-9,38,-9,0xbbe5ff,1.4f);
        g.Restore(t);
        t=g.Save();g.TranslateTransform(202,72);g.RotateTransform(15);
        shadow(-28,-31,56,62,10);
        box(-28,-31,56,62,9,0xffffff);
        grad(-22,-25,44,36,5,0x77e5db,0x20b8bf,85);
        dot(9,-15,4.7f,0xffedb8);
        Gdiplus::PointF hills[]={{-22,4},{-10,-10},{1,2},{8,-4},{22,6},{22,11},{-22,11}};
        SolidBrush hill(rgb(0x118b9c));g.FillPolygon(&hill,hills,7);
        stroke(-17,20,6,20,0xb3c5e4,3.5f);
        g.Restore(t);
        t=g.Save();g.TranslateTransform(53,94);g.RotateTransform(12);
        shadow(-22,-22,44,44,11);
        grad(-22,-22,44,44,11,0xffd46b,0xff9935,76);
        stroke(7,-9,7,7,0xffffff,3);stroke(-5,-6,7,-9,0xffffff,4);
        stroke(-5,-6,-5,8,0xffffff,3);
        dot(-8,9,4,0xffffff);dot(4,6,4,0xffffff);
        g.Restore(t);g.Restore(state);
    }
    void preset(int i,float x,float y){
        const unsigned color[]={0x159d98,0x536cf5,0xdd781e};
        const unsigned tint[]={0xdff8f4,0xe7ecff,0xfff0dc};
        unsigned c=color[i];dot(x,y,20,tint[i]);
        if(i==0){
            Pen p(rgb(c),1.8f);
            g.DrawBezier(&p,x-6,y+5,x-11,y-6,x+6,y-8,x+10,y-10);
            g.DrawBezier(&p,x+10,y-10,x+8,y+2,x+5,y+9,x-6,y+5);
            stroke(x-9,y+9,x+3,y-3,c);
        }else if(i==1){
            auto s=g.Save();g.TranslateTransform(x,y);g.RotateTransform(-25);
            ring(0,0,8,c,1.7f);Pen p(rgb(c),1.6f);g.DrawEllipse(&p,-13.f,-3.6f,26.f,7.2f);
            dot(10,-7,1.75f,c);g.Restore(s);
        }else{
            ring(x,y-6,3.6f,c);
            Gdiplus::PointF v[]={{x-6,y-3},{x+6,y-3},{x+9,y+8},{x-9,y+8}};
            Pen p(rgb(c),1.8f);p.SetLineJoin(LineJoinRound);g.DrawPolygon(&p,v,4);
            stroke(x-3,y+3,x+3,y+3,c);
        }
    }
};
}

