#pragma once
#include "graphics/GLImage.h"
#include <memory>
namespace em {
// Rasterize in board pixels at 3x only once. Keep a clear area around the plant.
// Distance is evaluated in logical cells so the contours coincide with physics.
struct FieldArt {
    std::unique_ptr<GLImage> magnetic,electricField,electricFieldV,chevron,chevronDown,chevronUp;
    template<typename Shader>
    static auto texture(GLInterface* gl,int w,int h,Shader shade){
        constexpr int ss=3;
        std::vector<uint32_t> data(w*h*ss*ss);
        for(int y=0;y<h*ss;y++)for(int x=0;x<w*ss;x++)
            data[y*w*ss+x]=shade((x+.5)/ss-w*.5,(y+.5)/ss-h*.5);
        auto result=std::make_unique<GLImage>(gl);
        result->SetBits(data.data(),w*ss,h*ss,true);
        return result;
    }
    static uint32_t rgba(uint32_t rgb,double alpha){
        return rgb|(uint32_t(std::clamp(alpha,0.,255.))<<24);
    }
    static double stroke(double distance,double width){
        return std::clamp((width+.36-std::abs(distance))*1.5,0.,1.);
    }
    void init(GLInterface* gl){
        if(magnetic)return;
        magnetic=texture(gl,172,212,[](double x,double y){
            const double r=std::hypot(x/80,y/100),d=(1-r)*80;
            if(d< -4)return 0u;
            if(std::abs(d)<.85)return rgba(0xf6eeff,240);
            if(d<0)return rgba(0x55229b,155*exp(d*.54));
            if(d<2)return rgba(0x8750ec,228);
            if(d>6 && d<7)return rgba(0xe2bcff,138);
            if(r>.55&&r<.82){
                double angle=std::round(std::atan2(y/100,x/80)*6/3.14159265)*3.14159265/6;
                double a=std::abs(x-54*cos(angle)),b=std::abs(y-67.5*sin(angle));
                double mark=std::hypot(a-std::min(3.1,(a+b)*.5),b-std::min(3.1,(a+b)*.5));
                if(mark<1.1)return rgba(0xfff7ff,246);
                if(mark<2.2)return rgba(0x492182,211);
            }
            return rgba(0x7631df,9+70*r*r+92*exp(-.16*d));
        });
        electricField=texture(gl,172,212,[](double x,double y){
            double a=80-std::abs(x),b=100-std::abs(y);
            double d=std::min(a,b);
            if(d< -3)return 0u;
            if(d<0)return rgba(0x884707,150*exp(.6*d));
            if(d<1.35 || (d<3.6&&std::max(a,b)<13))return rgba(0xfff6b0,247);
            if(d<2.6)return rgba(0xf6a413,220);
            double lane=std::min(std::abs(std::abs(y)-75),std::abs(std::abs(y)-43));
            if(a>10&&lane<.8)return rgba(0xfff1a0,156*stroke(lane,.72));
            return rgba(0xffbd18,8+94*exp(-.09*d)+19*std::abs(y)*.01);
        });
        electricFieldV=texture(gl,172,212,[](double x,double y){
            double a=80-std::abs(x),b=100-std::abs(y);
            double d=std::min(a,b);
            if(d< -3)return 0u;
            if(d<0)return rgba(0x884707,150*exp(.6*d));
            if(d<1.35 || (d<3.6&&std::max(a,b)<13))return rgba(0xfff6b0,247);
            if(d<2.6)return rgba(0xf6a413,220);
            double lane=std::min(std::abs(std::abs(x)-62),std::abs(std::abs(x)-36));
            if(b>10&&lane<.8)return rgba(0xfff1a0,156*stroke(lane,.72));
            return rgba(0xffbd18,8+94*exp(-.09*d)+19*std::abs(x)/80.);
        });
        chevron=texture(gl,18,18,[](double x,double y){
            double v=std::abs(y),t=std::clamp((3-x+v)*.5,0.,5.);
            double d=std::hypot(x-3+t,v-t);
            if(d<1.3)return rgba(0xffffc0,255);
            return rgba(0xae5900,207*stroke(d,2.4));
        });
        chevronDown=texture(gl,18,18,[](double x,double y){
            double u=std::abs(x),t=std::clamp((3-y+u)*.5,0.,5.);
            double d=std::hypot(y-3+t,u-t);
            if(d<1.3)return rgba(0xffffc0,255);
            return rgba(0xae5900,207*stroke(d,2.4));
        });
        chevronUp=texture(gl,18,18,[](double x,double y){
            double u=std::abs(x),t=std::clamp((3+y+u)*.5,0.,5.);
            double d=std::hypot(-y-3+t,u-t);
            if(d<1.3)return rgba(0xffffc0,255);
            return rgba(0xae5900,207*stroke(d,2.4));
        });
    }
    void paint(Graphics& g,Device type,int x,int y,uint64_t tick,int direction=eRight,float alpha=1.f){
        if(type!=magnet&&type!=electric)return;
        if(alpha<=0.01f)return;
        // The last row's lower tangent is at y=604. Inset only the visible
        // contour at the viewport edge. Never shift the physics origin.
        const int left=x==80?2:0,right=x==720?2:0,bottom=y==504?7:0;
        const bool vertical=(direction==eDown||direction==eUp);
        GLImage* fieldImg=type==magnet?magnetic.get():(vertical?electricFieldV.get():electricField.get());
        const bool faded=(alpha<0.995f);
        if(faded){g.SetColorizeImages(true);g.SetColor(Color(255,255,255,int(255*alpha)));}
        g.DrawImage(fieldImg,x-86+left,y-106,172-left-right,212-bottom);
        if(type!=electric){
            if(faded){g.SetColor(Color::White);g.SetColorizeImages(false);}
            return;
        }
        g.SetColorizeImages(true);
        if(!vertical){
            const bool flip=(direction==eLeft);
            for(int v:{-75,-43,43,75})for(int j=0;j<3;j++){
                double u=flip?-std::fmod(tick*.32+j*44,132.)+66:std::fmod(tick*.32+j*44,132.)-66;
                g.SetColor(Color(255,255,255,int(255*alpha*std::min(1.,(66-std::abs(u))/9))));
                g.DrawImageMirror(
                    chevron.get(),
                    Rect(x+int(lround(u))-9,y+v-9,18,18),
                    Rect(0,0,chevron->mWidth,chevron->mHeight),
                    flip
                );
            }
        }else{
            const bool up=(direction==eUp);
            GLImage* arrow=up?chevronUp.get():chevronDown.get();
            for(int h:{-62,-36,36,62})for(int j=0;j<3;j++){
                double v=up?-std::fmod(tick*.40+j*56,168.)+84:std::fmod(tick*.40+j*56,168.)-84;
                g.SetColor(Color(255,255,255,int(255*alpha*std::min(1.,(84-std::abs(v))/10))));
                g.DrawImage(
                    arrow,
                    Rect(x+h-9,y+int(lround(v))-9,18,18),
                    Rect(0,0,arrow->mWidth,arrow->mHeight)
                );
            }
        }
        g.SetColor(Color::White);g.SetColorizeImages(false);
    }
};
}
