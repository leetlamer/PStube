#pragma once
#include "app_state.h"
#include "renderer.h"
#include "../catalog_shelves.h"
#include "../carousel.h"
#include <map>
#include <memory>
namespace smarttube {
struct Image {int width=0,height=0;std::vector<uint32_t> pixels;const uint32_t* externalPixels=nullptr;size_t externalCount=0;std::shared_ptr<void> storageOwner;
    const uint32_t* data() const {return externalPixels?externalPixels:pixels.data();}
    size_t pixelCount() const {return externalPixels?externalCount:pixels.size();}
};
void drawLoadingSpinner(class Canvas& canvas,int width,int height,double seconds);
std::shared_ptr<Image> decodeThumbnailRegion(const std::string& bytes,Rect crop);
std::shared_ptr<Image> decodeThumbnail(const std::string& bytes,int targetWidth=640,int targetHeight=360);
class Canvas {
public:
    Canvas();~Canvas();
    bool loadFont(const char* path);
    bool loadFontMemory(const unsigned char* bytes,size_t count);
    bool loadSymbolFont(const unsigned char* bytes);
    void surface(cube::Surface value) {surface_=value;clip_={0,0,value.width,value.height};}
    void origin(int x,int y=0) {originX_=x;originY_=y;}
    void clip(Rect value) {clip_=value;}
    void roundedRect(Rect view,int radius,uint32_t color);
    void roundImageTop(const Image& value,Rect view,int radius,uint32_t outside);
    void roundedImage(const Image& value,Rect view,int radius,uint32_t outside);
    void rect(int x,int y,int width,int height,uint32_t color);
    void centeredBoldText(const std::string& value,Rect box,int size,uint32_t color);
    void drawExitPrompt(bool yesSelected);
    void releaseTextCaches();
    int glyphAdvance(unsigned character,int size);
    void warmText(const std::string& value,int size);
    void text(const std::string& value,int x,int y,int size,uint32_t color,int width=1800,int lines=1);
    void image(const Image& value,Rect view,bool smooth=false);
    unsigned loadIcons();
    bool icon(const std::string& name,Rect view,uint32_t tint=0xffeef6ff);
    void marquee(const std::string& value,int x,int y,int size,uint32_t color,int width,double seconds);
    void accountQr(const std::string& url,int x,int y,int scale);
    void playIcon(int x,int y,int size,uint32_t color);
private:
    friend void drawPlayer(Canvas&,const Video&,const Image&,bool,bool,bool,uint64_t,unsigned,int,int,bool,bool,bool,EndMode);
    friend void drawPlaybackDebug(Canvas&,const std::vector<std::string>&);
    struct Impl;Impl* impl_;
    int originX_=0,originY_=0;cube::Surface surface_{};Rect clip_{0,0,8192,8192};
};
std::string playbackChapterTitle(Canvas&,std::string title,int size,int width);
void drawVideoInformation(Canvas&,const Video&,const std::string& description,const Image* avatar,unsigned& scroll);
enum Menu {Home=0,Search,Subscriptions,Channels,AccountHistory,Playlists,Liked,Music,Gaming,Live,News,Shorts,Favorites,LocalHistory,Settings,Quit,Sponsor};
void drawPlaybackCheck(Canvas&,const Video&,const std::string& reason,const std::string& signedInIssue,bool linked,ViewerCheck check,bool authenticated,bool hasNext=false,int countdown=0,bool recognizedLogin=false,const std::string& browserStatus={},int retryWait=0);
constexpr int MenuCount=Sponsor+1;
inline constexpr char SponsorUrl[]="https://github.com/sponsors/leetlamer";
void drawSponsorPage(Canvas& canvas);
const char* menuLabel(int index);
struct BrowseView {
    bool contentHidden=false;
    int menu=0;bool sidebar=false;
    std::vector<int> menuItems;std::string buildLabel,controlHint;bool guestOnly=false;
    std::string heading="Home",subtitle,status,toast;
    std::vector<Video> videos;
    std::vector<Video> channelRail;size_t channelCursor=0;bool channelFocus=true;double channelOffset=0;
    std::map<std::string,std::shared_ptr<Image>> thumbnails;
    const Library* library=nullptr;
    size_t selected=0;
    bool busy=false,linked=false,channelList=false;
    std::vector<Shelf> shelves;std::vector<double> shelfOffsets;
    std::string accountName,description;double selectedSeconds=0,sidebarExpansion=-1,verticalOffset=-1;bool shorts=false;
    std::shared_ptr<Image> accountImage;int accountImageSize=88;bool accountImageRound=false;
};
void drawMenuClock(Canvas& canvas,Rect box);
void drawBrowse(Canvas& canvas,const BrowseView& view);
void drawKeyboard(Canvas& canvas,const Keyboard& keyboard);
void drawSearchKeys(Canvas& canvas,const Keyboard& keyboard,int top);
void drawSearchQuery(Canvas& canvas,const Keyboard& keyboard,Rect box,int size,uint32_t color);
void drawAccountOptions(Canvas& canvas,int selected,const std::string& name,const std::string& status,int startup,unsigned saved,bool linked,bool confirming);
void drawAccount(Canvas& canvas,const std::string& status,const std::string& code,const std::string& url);
void drawSettings(Canvas& canvas,const Library& library,int selected);
void drawPlayer(Canvas& canvas,const Video& video,const Image& frame,bool controls,bool paused,bool ended,
                uint64_t position,unsigned duration,int height,int control=-1,bool debug=false,bool settingsSidebar=false,bool live=false,EndMode endMode=EndMode::AutoNext);
void drawPlaybackDebug(Canvas& canvas,const std::vector<std::string>& lines);
void drawPlaybackSettings(Canvas& canvas,const Preferences& pending,int selected,int actualHeight,const std::string& available,bool debug,uint64_t testPosition=UINT64_MAX);
void drawQuality(Canvas& canvas,int selected,int actualHeight);
void drawLoading(Canvas& canvas,const Video& video,const std::string& status);
}

