#include "seek_bounds.h"
#include <cassert>
#include <cstdio>
int main(){using namespace pstube_native;
assert(seekStep(14917000)==5000000 && seekStep(60000000)==30000000 && seekStep(0)==30000000);
assert(boundedSeek(34750000,15000000)==14500000);
assert(boundedSeek(30850000,15000000)==14500000);
assert(boundedSeek(70000000,85000000)==70000000);
assert(boundedSeek(-1,15000000)==0);
assert(boundedSeek(35000000,0)==35000000);
assert(boundedSeek(35000000,5000000)==4500000);
assert(boundedPlaybackFrames(120,10000000,15000000,60)==298);
assert(boundedPlaybackFrames(120,14500000,15000000,60)==28);
assert(boundedPlaybackFrames(120,0,0,60)==7200);
assert(boundedPlaybackFrames(120,14900000,15000000,60)==4);
assert(boundedPlaybackFrames(120,0,15000000,0)==0);
puts("PASS: short Gaming clip seeks bounded; synchronized tail windows; unknown duration unchanged");}
