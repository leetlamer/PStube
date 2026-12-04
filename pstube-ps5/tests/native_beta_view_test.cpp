#include "shared/app_ui.h"
#include <cassert>
#include <cstdio>
#include <fstream>
#include <iterator>
int main(int argc,char** argv){
    assert(argc==3);std::ifstream font(argv[1],std::ios::binary);std::vector<unsigned char> bytes((std::istreambuf_iterator<char>(font)),{});
    smarttube::Canvas c;assert(!c.loadFontMemory(nullptr,0) && c.loadFontMemory(bytes.data(),bytes.size()) && c.loadIcons()==27);
    std::vector<uint32_t> pixels(1920*1080);c.surface({pixels.data(),1920,1080,1920});smarttube::BrowseView view;
    view.guestOnly=true;view.buildLabel="Native UI prototype 149";view.menuItems={0,1,2,3,5,4,6,7,8,9,10,11,12,13,14};view.controlHint="CROSS Play · SQUARE Favorite · TRIANGLE Search";view.sidebar=true;view.heading="Gaming";view.menu=8;
    auto thumb=std::make_shared<smarttube::Image>();thumb->width=480;thumb->height=270;thumb->pixels.assign(480*270,0xff306090);
    for(int i=0;i<16;++i){smarttube::Video v;v.id="video"+std::to_string(i);v.title="Native 4K gameplay preview "+std::to_string(i+1);v.channel="Example channel";v.views="12K views";view.videos.push_back(v);view.thumbnails[v.id]=thumb;}
    smarttube::drawBrowse(c,view);assert(pixels[280*1920+500]==0xff306090 && pixels[150*1920+320]==0xff000000);
    auto expected=pixels;auto backing=std::make_shared<std::vector<uint32_t>>(thumb->pixels);thumb->externalPixels=backing->data();thumb->externalCount=backing->size();thumb->storageOwner=backing;thumb->pixels.clear();backing.reset();smarttube::drawBrowse(c,view);assert(pixels==expected);
    FILE* out=fopen(argv[2],"wb");assert(out);fprintf(out,"P6\n1920 1080\n255\n");for(auto p:pixels){unsigned char rgb[]={static_cast<unsigned char>(p>>16),static_cast<unsigned char>(p>>8),static_cast<unsigned char>(p)};assert(fwrite(rgb,1,3,out)==3);}assert(!fclose(out));
    view.sidebar=false;view.sidebarExpansion=0;view.selected=9;view.verticalOffset=1;smarttube::drawBrowse(c,view);assert(pixels[280*1920+300]==0xff306090);
    view.sidebar=true;view.sidebarExpansion=1;view.linked=true;view.accountImageSize=64;view.accountImage=std::make_shared<smarttube::Image>();view.accountImage->width=view.accountImage->height=32;view.accountImage->pixels.assign(32*32,0xffaabb11);smarttube::drawBrowse(c,view);assert(pixels[70*1920+103]==0xffaabb11 && pixels[70*1920+104]!=0xffaabb11);
    view.accountImageSize=48;view.accountImageRound=true;smarttube::drawBrowse(c,view);assert(pixels[63*1920+64]==0xffaabb11 && pixels[39*1920+40]!=0xffaabb11 && pixels[63*1920+88]!=0xffaabb11);
    view.linked=false;view.accountImage.reset();smarttube::drawBrowse(c,view);assert(pixels[39*1920+40]==0xff202020 && pixels[63*1920+100]!=0xff265779);
    smarttube::Keyboard keyboard;keyboard.value="4K gaming";smarttube::drawKeyboard(c,keyboard);keyboard.row=4;keyboard.column=3;assert(keyboard.select());
    view.accountImage.reset();view.channelList=true;view.channelRail={smarttube::Video{"UCone","Creator One","Channel",""},smarttube::Video{"UCtwo","Creator Two","Channel",""}};view.channelCursor=0;view.channelFocus=true;view.sidebar=false;view.sidebarExpansion=0;view.verticalOffset=0;smarttube::drawBrowse(c,view);assert(pixels[280*1920+500]==0xff306090 && pixels[200*1920+80]!=0xff306090);
    view.channelRail.clear();view.channelList=false;view.shorts=true;thumb->width=270;thumb->height=480;view.verticalOffset=0;view.selected=0;smarttube::drawBrowse(c,view);assert(pixels[600*1920+200]==0xff306090 && pixels[730*1920+200]!=0xff306090);
    view.shorts=false;view.contentHidden=false;view.shelves.clear();view.videos[0].badge="LIVE";view.selected=0;view.verticalOffset=0;view.sidebarExpansion=0;smarttube::drawBrowse(c,view);assert(pixels[410*1920+405]==0xffcc1624);view.videos[0].badge="10:00";view.videos[0].watchedPercent=25;smarttube::drawBrowse(c,view);assert(pixels[428*1920+100]==0xffff3030 && pixels[428*1920+250]==0xff5a5a5a);view.contentHidden=true;smarttube::drawBrowse(c,view);for(int y=170;y<1050;y+=17)for(int x=320;x<1900;x+=23)assert(pixels[y*1920+x]==0xff000000);
    puts("PASS: embedded font, native subset/guest sidebar, rounded thumbnail cards, expanded content grid and keyboard submit");
}
