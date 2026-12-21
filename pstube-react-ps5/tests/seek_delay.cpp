#include "../experimental/native-decoder/seek_cursor.h"
#include <cassert>
using namespace pstube_native;

int main(){
    assert(!previewDue(59999,0,false) && previewDue(60000,0,false));
    assert(!previewDue(149999,0,true) && previewDue(150000,0,true));
    assert(!previewDue(0,1,false));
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
    cursor.move(true,true);
    assert(cursor.position==70000000);
    cursor.move(true,true);
    assert(cursor.position==89500000);
    cursor.move(false,true);
    assert(cursor.position==59500000);
    cursor.move(false,true);
    assert(cursor.position==29500000);

    auto board=probe::SeekStoryboard::parse("https://i.ytimg.com/sb/test/$M.jpg|160#90#10#2#2#1000#M#abc");
    assert(board.valid() && adjacentPreview(board,board.at(0),false,10000000).empty());
    assert(adjacentPreview(board,board.at(3.9),true,10000000)==board.at(4).url);
    assert(adjacentPreview(board,board.at(8),false,10000000)==board.at(4).url);
    assert(adjacentPreview(board,board.at(9),true,10000000).empty());
    assert(adjacentPreview(board,board.at(4),true,8000000).empty());
    board.count=0;
    assert(adjacentPreview(board,board.at(4),true,0).empty());
    PreviewCache cache;
    auto decode=[](){return std::make_shared<smarttube::Image>();};
    for(auto key:{"a","b","c","d"})assert(cache.load(key,decode));
    assert(cache.use("a") && !cache.use("missing") && cache.size()==4);
    assert(cache.load("e",[&](){assert(cache.size()==3);return decode();}));
    assert(cache.contains("a") && !cache.contains("b") && cache.size()==4);
    unsigned calls=0;
    assert(cache.load("a",[&](){++calls;return decode();}) && !calls);
    assert(!cache.load("bad",[](){return std::shared_ptr<smarttube::Image>{};}));
    assert(!cache.contains("bad") && cache.contains("a"));
    cache.clear();
    assert(!cache.size());
    puts("PASS: directional preview bounds, four-sheet LRU reuse, eviction before allocation and failed decode");
}
