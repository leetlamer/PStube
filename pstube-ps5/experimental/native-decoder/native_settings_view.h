#pragma once
#include "../../src/shared/app_ui.h"
namespace pstube_native {
inline void drawNativeSettingsCards(smarttube::Canvas& canvas,unsigned selected){
    const char* names[]={"Playback","SponsorBlock","DeArrow","Accounts","Network","Diagnostics"};const char* icons[]={"icon_settings","lb_ic_skip_next","settings_dearrow","icon_channels","action_search","action_video_stats"};const char* notes[]={"Video quality, buffer size and frame timing","Skip sponsors and choose categories","Community titles and thumbnails","Sign in and manage saved accounts","DNS over HTTPS and proxy settings","Native playback test tools"};canvas.rect(310,170,1570,860,0xff000000);canvas.text("Settings",360,190,40,0xffeef6ff);
    for(unsigned i=0;i<6;++i){int x=360+int(i%2)*710,y=290+int(i/2)*225;canvas.roundedRect({x,y,680,190},24,i==selected?0xff226bb5:0xff171717);canvas.icon(icons[i],{x+30,y+30,48,48});canvas.text(names[i],x+105,y+36,32,0xffeef6ff,540);canvas.text(notes[i],x+30,y+110,24,0xffb8cadd,615,2);}canvas.text("D-pad Select · CROSS Open · CIRCLE Menu",360,1000,23,0xff9db4cc);
}
inline std::vector<unsigned> nativeSettingsRows(int group){return group==0?std::vector<unsigned>{0,14,11,12,8,13}:group==1?std::vector<unsigned>{1,2,3,4,13}:std::vector<unsigned>{5,6,7,13};}
}
