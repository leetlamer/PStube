#pragma once
#include <algorithm>
namespace pstube_native {
inline unsigned nativeTransportMove(unsigned focus,int dx,int dy){
    static const unsigned rows[2][7]={{0,1,2,3,4,11,12},{5,6,7,8,9,10,13}};unsigned row=((focus>=5 && focus<=10) || focus==13)?1:0,column=0,count=7;
    for(unsigned i=0;i<count;++i)if(rows[row][i]==focus)column=i;
    if(dx)column=(column+count+(dx>0?1:-1))%count;
    if(dy){row=dy>0?1:0;column=std::min(column,6u);}return rows[row][column];
}
}
