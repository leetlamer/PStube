#pragma once
#include <algorithm>
namespace pstube_native {
constexpr unsigned NativeTimelineFocus=16;
inline bool nativeTransportSecondary(unsigned focus){return (focus>=5 && focus<=10) || focus==13 || focus==15;}
inline unsigned nativeTransportColumn(unsigned focus){return nativeTransportSecondary(focus)?(focus>=13?(focus==13?6:7):focus-5):focus==14?7:focus>=11?focus-6:focus;}
inline unsigned nativeTransportMove(unsigned focus,int dx,int dy){static const unsigned rows[2][8]={{0,1,2,3,4,11,12,14},{5,6,7,8,9,10,13,15}};unsigned row=nativeTransportSecondary(focus)?1:0,column=nativeTransportColumn(focus),count=8;if(dx)column=(column+count+(dx>0?1:-1))%count;if(dy){row=dy>0?1:0;column=std::min(column,7u);}return rows[row][column];}
inline unsigned nativeTransportVertical(unsigned focus,int direction,bool seekable,unsigned& returnButton){
    if(focus==NativeTimelineFocus)return direction>0?returnButton:NativeTimelineFocus;
    if(direction<0 && seekable && !nativeTransportSecondary(focus)){
        returnButton=focus;
        return NativeTimelineFocus;
    }
    return nativeTransportMove(focus,0,direction);
}
}
