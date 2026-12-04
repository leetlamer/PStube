#include "../experimental/native-decoder/navigation_repeat.h"
#include <cassert>
#include <cstdio>
int main(){pstube_native::NavigationRepeat r;assert(r.update(0x10,100)==0x10);assert(!r.update(0x10,450099));assert(r.update(0x10,450100)==0x10);assert(!r.update(0x10,570099));assert(r.update(0x10,570100)==0x10);assert(r.update(0x10,1500100)==0x10);assert(!r.update(0x10,1560099));assert(r.update(0x10,1560100)==0x10);assert(!r.update(0,1560200));assert(r.update(0x40,1560300)==0x40);assert(!r.update(0x50,1560400));assert(r.update(0x10,1560500)==0x10);r.reset();assert(r.update(0x10,1560600)==0x10);puts("PASS: initial press, hold delay, acceleration, release, opposing directions and modal reset");}
