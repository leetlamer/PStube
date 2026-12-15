#include "../experimental/native-decoder/seek_cursor.h"
#include <cassert>
using namespace pstube_native;

int main(){
    SeekDelay timer(0,false);
    assert(timer.update(0,false)==3);
    assert(timer.update(999999,false)==3);
    assert(timer.update(1200000,false)==2);
    assert(timer.update(2000000,false)==1);
    assert(timer.update(2999999,false)==1);
    assert(timer.update(3000000,false)==0);

    SeekDelay hold(0,true);
    assert(hold.update(6000000,true)==3);
    assert(hold.update(10000000,false)==3);
    assert(hold.update(12999999,false)==1);
    assert(hold.update(13000000,true)==3);
    assert(hold.update(13100000,false)==3);
    assert(hold.update(14600000,true)==3);
    assert(hold.update(14700000,false)==3);
    assert(hold.update(17699999,false)==1);
    assert(hold.update(17700000,false)==0);
    assert(hold.update(100,false)==3);

    SeekCursor cursor(0,90000000);
    cursor.move(false,false);
    assert(cursor.position==0);
    cursor.move(true,false);
    assert(cursor.position==10000000);
    cursor.move(true,true);
    assert(cursor.position==40000000);
    cursor.move(true,true,true);
    assert(cursor.position==89500000);
    cursor.move(false,true,true);
    assert(cursor.position==29500000);
}
