#pragma once
#include "../../src/probe_graphics.h"
#include <stdio.h>
namespace pstube_native {
struct PlayerOverlay {
    bool enabled=false,paused=false;uint64_t visibleUntil=0;int64_t sourceUs=0,startUs=0;unsigned height=0,fps=0,seconds=120;
    bool visible(uint64_t now) const{return enabled && visibleUntil && (paused || now<visibleUntil);}
    void show(uint64_t now,bool hold){paused=hold;visibleUntil=now+5000000;}
    static void text(uint32_t* pixels,int x,int y,const char* str,int scale,unsigned width,unsigned height){
        static const uint8_t digits[10][7]={{14,17,19,21,25,17,14},{4,12,4,4,4,4,14},{14,17,1,2,4,8,31},{30,1,1,14,1,1,30},{2,6,10,18,31,2,2},{31,16,16,30,1,1,30},{14,16,16,30,17,17,14},{31,1,2,4,8,8,8},{14,17,17,14,17,17,14},{14,17,17,15,1,1,14}};
        for(;*str;++str,x+=6*scale){char c=*str;if(c>='0' && c<='9'){for(int row=0;row<7;++row)for(int col=0;col<5;++col)if(digits[c-'0'][row]&(16>>col))probe::rect(pixels,x+col*scale,y+row*scale,scale,scale,0xfff7f4ef,width,height);}else if(c==':'){probe::rect(pixels,x+2*scale,y+2*scale,scale,scale,0xfff7f4ef,width,height);probe::rect(pixels,x+2*scale,y+5*scale,scale,scale,0xfff7f4ef,width,height);}else {char letter[]={c,0};probe::text(pixels,x,y,letter,scale,width,height);}}
    }
    static void clippedText(uint32_t* pixels,int x,int y,const char* value,int scale,unsigned maxWidth,unsigned width,unsigned height){if(!value || scale<1)return;char bounded[160];size_t limit=std::min<size_t>(sizeof(bounded)-1,maxWidth/(6u*unsigned(scale))),n=0;while(n<limit && value[n]){bounded[n]=value[n];++n;}bounded[n]=0;text(pixels,x,y,bounded,scale,width,height);}
    void draw(uint32_t* pixels,unsigned width,unsigned height,uint64_t now) const {
        if(!pixels || width<640 || height<360 || !visible(now))return;
        int y=static_cast<int>(height)-230;
        probe::rect(pixels,40,y,static_cast<int>(width)-80,200,0xff201811,width,height);
        probe::rect(pixels,40,y,6,200,0xffff9f22,width,height);
        text(pixels,72,y+20,"PSTUBE NATIVE PLAYER",4,width,height);
        char metrics[128];unsigned t=sourceUs>0?static_cast<unsigned>(sourceUs/1000000):0;
        snprintf(metrics,sizeof(metrics),"%s   %02u:%02u   %uP %u FPS   VP9 NATIVE",paused?"PAUSED":"PLAYING",t/60,t%60,this->height,fps);
        text(pixels,72,y+60,metrics,3,width,height);
        int bar=static_cast<int>(width)-144;uint64_t elapsed=sourceUs>startUs?static_cast<uint64_t>(sourceUs-startUs):0;uint64_t total=uint64_t(seconds)*1000000;if(elapsed>total)elapsed=total;
        probe::rect(pixels,72,y+99,bar,6,0xff494039,width,height);
        if(total)probe::rect(pixels,72,y+99,static_cast<int>(elapsed*bar/total),6,0xffff9f22,width,height);
        text(pixels,72,y+120,"CROSS PAUSE   LEFT RIGHT SEEK   TRIANGLE QUALITY",3,width,height);
        text(pixels,72,y+157,"SQUARE SHOW   CIRCLE STOP   TEST WINDOW",3,width,height);
    }
};
}
