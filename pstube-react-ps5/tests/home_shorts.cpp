#include "../experimental/native-decoder/catalog_stream.h"
#include "../experimental/native-decoder/native_settings_view.h"
#include <cassert>

int main(){
    const std::string feed=R"({"rows":[{"shelfRenderer":{"contents":[{"tileRenderer":{"videoId":"abcdefghijk","style":"TILE_STYLE_YTLR_SHORTS","thumbnail":{"image":{"sources":[{"url":"https://i.ytimg.com/wide.jpg","width":480,"height":270},{"url":"https://i.ytimg.com/tall.jpg","width":270,"height":480}]}},"title":{"simpleText":"A"}}}],"title":{"simpleText":"Localized shelf"}}},{"reelShelfRenderer":{"title":{"simpleText":"Clips"},"contents":[{"reelItemRenderer":{"videoId":"bcdefghijkl","title":{"simpleText":"B"}}}]}},{"shelfRenderer":{"title":{"simpleText":"Sports"},"contents":[{"videoRenderer":{"videoId":"cdefghijklm","title":{"simpleText":"Highlights"}}}]}}]})";
    pstube_native::CatalogStream parser(nullptr,40,true);
    for(char c:feed)assert(parser.append(&c,1)==1);
    assert(parser.finish() && parser.shelves.size()==3);
    assert(parser.shelves[0].portrait && parser.shelves[1].portrait && !parser.shelves[2].portrait);
    assert(parser.videos.front().thumbnail=="https://i.ytimg.com/tall.jpg");
    std::vector<smarttube::Video> videos;std::vector<smarttube::Shelf> rows;
    smarttube::appendStreamPage(videos,rows,parser.videos,parser.shelves,SIZE_MAX,"");
    assert(rows.size()==3 && rows[0].portrait && rows[1].portrait && !rows[2].portrait);
    smarttube::Shelf named{"Shorts",0,1,0};smarttube::classifyShelf(named,videos);assert(named.portrait);
    for(unsigned i=0;i<6;i++)for(int direction:{-1,0,1})assert(pstube_native::moveSettingsCard(i,direction)<6);
    assert(pstube_native::moveSettingsCard(2,1)==4 && pstube_native::moveSettingsCard(4,0)==5);
    assert(pstube_native::moveSettingsCard(3,1)==5 && pstube_native::moveSettingsCard(4,1)==0);
    assert(pstube_native::moveSettingsCard(5,0)==4 && pstube_native::moveSettingsCard(5,1)==1);
}
