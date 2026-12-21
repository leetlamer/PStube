#include "../native/react_surface.h"
#include "../experimental/native-decoder/native_video_navigation.h"
#include "../experimental/native-decoder/native_jpeg.h"
#include "../experimental/native-decoder/native_transport_view.h"
#include "../src/shared/login_qr.h"
#include <cassert>
#include <chrono>
#include <cstdarg>
#include <cstdio>
#include <fstream>
#include <iterator>
#include <unistd.h>
using namespace smarttube;
static void logLine(const char* fmt,...){va_list args;va_start(args,fmt);vprintf(fmt,args);va_end(args);puts("");}
static void testSearch(){
    char path[]="/tmp/pstube-rc2-search-XXXXXX";
    int fd=mkstemp(path);assert(fd>=0);close(fd);
    Keyboard k;k.open(path,"");assert(!k.editing && k.recent.empty() && !k.submit());
    assert(!k.select() && k.editing);
    auto press=[&](int r,int c){k.row=r;k.column=c;return k.select();};
    press(4,0);press(1,0);press(4,2);press(4,1);press(1,1);press(0,1);
    assert(k.value=="Q @2" && k.symbols);
    assert(Keyboard::keyStart(4,2)*2+Keyboard::keyWidth(4,2)==20);
    k.row=3;k.column=5;k.move(0,1);assert(k.column==2);
    k.move(0,-1);assert(k.column==5);
    press(4,3);assert(k.value=="Q @");press(3,9);assert(k.value.empty());
    std::string all;
    for(bool symbols:{false,true}){
        k.symbols=symbols;k.upper=false;
        for(int row=0;row<4;++row)for(int col=0;col<10;++col)
            if(k.label(row,col).size()==1)all+=k.label(row,col);
    }
    for(int c=33;c<=126;++c)if(!(c>='A' && c<='Z'))assert(all.find(char(c))!=std::string::npos);
    k.value="   ";assert(!press(4,4));
    k.value=std::string(96,'a');press(1,0);assert(k.value.size()==96);
    k.value="4K 🎵";k.erase();assert(k.value=="4K ");
    for(int i=0;i<36;++i){k.value="Channel "+std::to_string(i);assert(k.remember(path));}
    k.value="  channel 30  ";assert(k.remember(path));k.open(path,"");
    assert(!k.editing && k.value.empty() && k.recent.size()==32 && k.recent.front()=="channel 30");
    for(int i=0;i<40;++i)k.move(0,1);
    assert(k.historyIndex==31 && k.firstRecent()==23 && k.select() && k.value=="Channel 4");
    k.open(path,"Channel 4");assert(!k.select() && k.editing && !k.back() && k.back());
    unlink(path);
    puts("PASS: keyboard modes, key navigation, symbols, center space, search history persistence and recall");
}
int main(int argc,char** argv){
    assert(argc>=3);
    testSearch();
    {
        char dir[]="/tmp/pstube-prefs-XXXXXX";
        assert(mkdtemp(dir));
        std::string path=std::string(dir)+"/preferences.json";
        Library state;
        assert(!state.load(path.c_str()) && state.preferences.sponsorMute && state.preferences.dearrow);
        std::ofstream(path)<<"{}";
        assert(state.load(path.c_str()) && state.preferences.sponsorMute && state.preferences.dearrow);
        std::ofstream(path)<<R"({"ps5SponsorMute":0,"ps5DeArrowTitles":0})";
        assert(state.load(path.c_str()) && !state.preferences.sponsorMute && state.preferences.dearrow);
        assert(!state.preferences.dearrowTitles && state.preferences.dearrowThumbnails);
        std::ofstream(path)<<R"({"ps5SponsorSkip":1,"ps5SponsorMute":0,"ps5DeArrow":0})";
        assert(state.load(path.c_str()) && state.preferences.sponsorMute && !state.preferences.dearrow);
        state.preferences.sponsorMute=false;
        assert(state.save(path.c_str()));
        Library reopened;
        assert(reopened.load(path.c_str()) && !reopened.preferences.sponsorMute && !reopened.preferences.dearrow);
        unlink(path.c_str());rmdir(dir);
        puts("PASS: fresh preferences, legacy keys and saved SponsorBlock/DeArrow choices");
    }
    {
        auto card=[](const char* id){Video video;video.id=id;return video;};
        std::vector<Video> items{card("A"),card("B")},page{card("B"),card("C"),card("C"),card("D"),card("E")};
        std::vector<Shelf> shelves{{"First",0,2}},rows{{"Second",0,3},{"Third",3,2}};
        assert(appendStreamPage(items,shelves,page,rows,SIZE_MAX,"")==3);
        assert(shelves.size()==3 && shelves[1].first==2 && shelves[1].count==1);
        assert(shelves[2].first==3 && shelves[2].count==2);
        page={card("B"),card("F")};
        assert(appendStreamPage(items,shelves,page,{},1,"continue")==1);
        assert(items[3].id=="F" && shelves[2].first+shelves[2].count==items.size());
    }
    {
        Canvas photo;
        uint32_t output[16]{};
        photo.surface({output,4,4,4});
        Image source;source.width=2;source.height=2;
        source.pixels={0xff000000,0xffffffff,0xff000000,0xffffffff};
        photo.roundImageTop(source,{0,0,4,4},0,0xff000000);
        assert(output[0]==0xff000000 && output[1]==0xff404040 &&
               output[2]==0xffbfbfbf && output[3]==0xffffffff);
    }
    std::ifstream symbolFile("pstube-ps5/assets/DejaVuSans.ttf",std::ios::binary);
    const std::vector<unsigned char> symbols((std::istreambuf_iterator<char>(symbolFile)),{});
    Canvas c;assert(c.loadFont("pstube-ps5/assets/NotoSans-Regular.ttf"));assert(c.loadIcons());
    assert(!symbols.empty() && c.loadSymbolFont(symbols.data()));
    std::vector<uint32_t> pixels(1920*1080);c.surface({pixels.data(),1920,1080,1920});BrowseView v;
    v.menuItems={Home,Search,Music,Gaming,Live,News,Shorts,Favorites,LocalHistory,Settings,Quit,Sponsor};
    v.buildLabel="v.2.3.0";
    v.heading="Home";v.controlHint="D-pad  Browse     Cross  Play     Triangle  Search";
    std::vector<std::shared_ptr<Image>> art;
    for(int i=2;i<argc;i++){std::ifstream input(argv[i],std::ios::binary);std::string bytes((std::istreambuf_iterator<char>(input)),{});auto img=decodeThumbnail(bytes);assert(img&&img->width);art.push_back(img);}
    const char* names[]={"Night drive in Tokyo","Live at the studio","First look at the new season","A day on the coast","The opening stage","On the road","Weekend playlist","After the final whistle"};
    for(int i=0;i<80;++i){Video video;video.id="sample-"+std::to_string(i);video.title=names[i%8];video.channel=i%2?"Studio Sessions":"Field Notes";video.views=i%2?"38K views":"120K views";video.badge=i==5?"LIVE":"12:41";video.watchedPercent=i?0:44;v.videos.push_back(video);v.thumbnails[video.id]=art[i%art.size()];}
    for(int i=0;i<4;++i)v.shelves.push_back({i==0?"Recommended":i==1?"Music for you":"More to watch",size_t(i*20),20,0,{}});
    v.shelfOffsets.resize(4);v.description="Discover more from the channels you watch.";
    assert(pstube_react::initialize(logLine));assert(pstube_react::browse(c,v,-1,0,{}));assert(pixels[0]==0xff101824);
    auto write=[&](std::string suffix){std::ofstream out(std::string(argv[1])+suffix,std::ios::binary);out<<"P6\n1920 1080\n255\n";for(auto p:pixels){char bytes[]={char(p>>16),char(p>>8),char(p)};out.write(bytes,3);}assert(out.good());};
    write("-home.ppm");
    {
        auto menu=v;
        menu.menuItems={Home,Search,Subscriptions,Channels,Playlists,AccountHistory,Liked,Music,
                        Gaming,Live,News,Shorts,Favorites,LocalHistory,Settings,Quit,Sponsor};
        menu.sidebar=true;menu.sidebarExpansion=1;menu.menu=Sponsor;
        assert(std::string(menuLabel(Sponsor))=="Sponsor");
        assert(pstube_react::browse(c,menu,-1,0,{}));
        auto versionVisible=[&](int width){
            int first=width,last=0;
            for(int y=1042;y<1062;++y)for(int x=0;x<width;++x){
                if(((pixels[y*1920+x]>>8)&255)>100){first=std::min(first,x);last=std::max(last,x);}
            }
            assert(first>5 && last-first>35 && last<width-5 && std::abs(first+last-width)<6);
        };
        assert(pixels[1014*1920+22]==0xff203f5c);
        versionVisible(305);
        write("-sponsor-menu.ppm");
        menu.sidebar=false;menu.sidebarExpansion=0;
        assert(pstube_react::browse(c,menu,-1,0,{}));
        versionVisible(100);
        write("-sponsor-collapsed.ppm");
        menu.sidebar=true;menu.sidebarExpansion=1;
        drawBrowse(c,menu);
        assert(pixels[970*1920+40]==0xff203f5c);
        drawSponsorPage(c);
        const LoginQr qr("https://github.com/sponsors/leetlamer");
        assert(qr.valid);
        for(int y=0;y<495;++y)for(int x=0;x<495;++x){
            const int i=x/11-4,j=y/11-4;
            const bool dark=i>=0 && i<LoginQr::size && j>=0 && j<LoginQr::size &&
                            qr.modules[j*LoginQr::size+i];
            assert(pixels[(288+y)*1920+712+x]==(dark?0xff000000:0xffffffff));
        }
        assert(pixels[980*1920+850]==0xff77ccff);
        write("-sponsor.ppm");
        assert(pstube_react::browse(c,menu,-1,0,{}));
        assert(pixels[1014*1920+22]==0xff203f5c);
        menu.menu=Home;
        for(bool yes:{false,true}){
            assert(pstube_react::browse(c,menu,-1,0,{}));
            c.drawExitPrompt(yes);
            assert(pixels[0]==0xff040609);
            assert(pixels[575*1920+700]==(yes?0xff77ccff:0xff26394d));
            assert(pixels[575*1920+1000]==(yes?0xff26394d:0xff77ccff));
            write(yes?"-exit-yes.ppm":"-exit.ppm");
        }
        puts("PASS: Sponsor menu, QR pixels and quiet zone, Back, dimmed exit prompt and both focus states");
    }
    v.selected=20;v.verticalOffset=1;
    assert(pstube_react::browse(c,v,-1,0,{}));write("-centered.ppm");
    std::vector<std::shared_ptr<Image>> portraits;
    for(int i=2;i<argc;i++){
        std::ifstream f(argv[i],std::ios::binary);
        std::string bytes((std::istreambuf_iterator<char>(f)),{});
        auto image=pstube_native::decodeNativeJpeg(bytes.data(),bytes.size(),nullptr,nullptr,0,{}, {},270,480);
        assert(image && image->width==270 && image->height==480);
        portraits.push_back(std::move(image));
    }
    for(size_t i=20;i<40;i++)v.thumbnails[v.videos[i].id]=portraits[i%portraits.size()];
    v.shelves[1].portrait=true;v.shelves[1].title="Shorts";
    assert(pstube_react::browse(c,v,-1,0,{}));write("-home-shorts.ppm");
    for(size_t i=20;i<40;i++)v.thumbnails[v.videos[i].id]=art[i%art.size()];
    v.shelves[1].portrait=false;v.shelves[1].title="Music for you";
    v.selected=0;v.verticalOffset=0;
    assert(pstube_native::posterSecondsRemaining(0)==5);
    assert(pstube_native::posterSecondsRemaining(4999999)==1);
    assert(pstube_native::posterSecondsRemaining(5000000)==0);
    assert(pstube_native::posterSecondsRemaining(UINT64_MAX)==0);
    Video checked;checked.id="SBQGWYx51UA";checked.title="Live broadcast";
    drawPlaybackCheck(c,checked,"Sign in to confirm you’re not a bot","The page needs to be reloaded.",true,ViewerCheck::Human,false,false,0,true,"Watch page sent to the PS5 browser.");
    assert(pixels[310*1920+1380]==0xff0b1017 && pixels[(310+4*8)*1920+1380+4*8]==0xff0b1017);
    write("-playback-check.ppm");
    drawPlaybackCheck(c,checked,"Sign in to confirm your age","The page needs to be reloaded.",true,ViewerCheck::Age,false,true,5);
    assert(pixels[310*1920+1380]==0xff0b1017 && pixels[(310+4*8)*1920+1380+4*8]==0xff0b1017);
    write("-age-check.ppm");
    v.contentHidden=true;v.heading="Settings";v.menu=Settings;assert(pstube_react::browse(c,v,-1,0,{}));write("-settings.ppm");
    v.contentHidden=false;v.heading="Home";v.menu=Home;v.sidebar=true;v.sidebarExpansion=1;assert(pstube_react::browse(c,v,-1,0,{}));write("-rail.ppm");
    v.shelves.clear();v.shelfOffsets.clear();v.shorts=true;v.heading="Shorts";v.sidebar=false;v.sidebarExpansion=0;assert(pstube_react::browse(c,v,-1,0,{}));assert(pstube_react::browse(c,v,-1,0,{}));
    v.shorts=false;v.channelList=true;v.channelRail=v.videos;v.channelOffset=30;v.channelCursor=36;assert(pstube_react::browse(c,v,-1,0,{}));
    v.channelList=false;v.shelves.resize(40,{"Shelf",0,8,0,{}});v.shelfOffsets.resize(40);v.verticalOffset=2.9999;assert(pstube_react::browse(c,v,-1,0,{}));
    Keyboard keyboard;keyboard.value="Live music";keyboard.recent={"Live jazz","4K travel","Music sessions","Gaming live"};
    keyboard.historyIndex=1;assert(pstube_react::browse(c,v,-1,0,{},&keyboard));write("-search-history.ppm");
    keyboard.historyIndex=-1;keyboard.upper=true;keyboard.editing=true;keyboard.sheetProgress=1;keyboard.row=4;keyboard.column=2;
    assert(pstube_react::browse(c,v,-1,0,{},&keyboard));write("-search.ppm");
    assert(pixels[908*1920+760]==0xff77ccff);
    keyboard.symbols=true;keyboard.value="Jazz & soul";assert(pstube_react::browse(c,v,-1,0,{},&keyboard));write("-search-symbols.ppm");
    for(unsigned tick=0;tick<720;++tick){v.verticalOffset=(tick%180)/8.0;v.sidebarExpansion=double(tick%12)/12;assert(pstube_react::browse(c,v,-1,0,{}));}
    pstube_react::shutdown();assert(pstube_react::initialize(logLine));assert(pstube_react::browse(c,v,-1,0,{}));pstube_react::shutdown();puts("PASS: two real QuickJS sessions with PStube canvas, thumbnails, scrolling and settings");
    Video information;
    information.title="A day on the coast with the crew of the Southern Star";
    information.channel="Field Notes";
    information.views="1248507";
    information.published="18 Dec 2026";
    information.likes="23K";
    information.dislikes="104";
    information.subscribers="284K subscribers";
    unsigned scroll=0;
    std::string description="We set out from the harbour before sunrise to follow a small fishing crew along the south coast. By midday, the wind had changed and so had our plans.\n\n";
    description+="Chapters\n00:00   Leaving the harbour\n04:28   First light on the water\n12:06   A change of course\n18:32   Back at the dock\n\n";
    description+="Thanks to everyone who welcomed us aboard the Southern Star.\n\nFilmed on the coast of New South Wales, Australia.\n\nSound and camera notes\n";
    description+="We recorded the sounds of the water and the engine on separate microphones to capture the rhythm of life on deck.\n";
    c.surface({pixels.data(),1920,1080,1920});
    c.rect(0,0,1920,1080,0xff080f18);
    drawVideoInformation(c,information,description,nullptr,scroll);
    assert(!scroll && pixels[1239]==0xff080f18 && pixels[1240]!=pixels[1239]);
    write("-information.ppm");
    const auto first=pixels;
    scroll=9999;
    drawVideoInformation(c,information,description,nullptr,scroll);
    assert(scroll && scroll<9999 && pixels!=first);
    write("-information-end.ppm");
    auto end=pixels;
    ++scroll;
    drawVideoInformation(c,information,description,nullptr,scroll);
    assert(pixels==end);
    information.title="Café by the sea • "+std::string(360,'x');
    drawVideoInformation(c,information,std::string(4096,'W'),art.front().get(),scroll);
    write("-information-long.ppm");
    scroll=9999;
    drawVideoInformation(c,information,std::string(4096,'W'),nullptr,scroll);
    assert(scroll>100 && scroll<9999);
    drawVideoInformation(c,{}, "",nullptr,scroll);
    assert(!scroll);
    write("-information-empty.ppm");
    puts("PASS: video information panel, long text, missing metadata, scrolling and clipping");

    {
        using namespace pstube_native;
        assert(playbackChapterTitle(c,"  Café\tby  the\r\nsea  ",25,600)=="Café by the sea");
        std::string wide;
        for(int i=0;i<128;++i)wide+="É";
        const auto clipped=playbackChapterTitle(c,wide,25,320);
        assert(clipped.size()>3 && clipped.substr(clipped.size()-3)=="…");
        assert(wide.compare(0,clipped.size()-3,clipped,0,clipped.size()-3)==0);
        assert((clipped.size()-3)%2==0);
        assert(int((clipped.size()-3)/2)*c.glyphAdvance(0xc9,25)+c.glyphAdvance(0x2026,25)<=320);
        constexpr int64_t second=1000000;
        NativeFeatures.chapters={{2*second,"Leaving the harbour"},
            {268*second,"First light on the water — Sydney Harbour"},
            {726*second,std::string(256,'W')},{1112*second,"Back at the café"}};
        c.surface({pixels.data(),1920,1080,1920});
        c.rect(0,0,1920,1080,0xff080f18);
        drawNativeTimeline(c,324*second,1200*second,true);
        drawNativeTransport(c,false);
        auto bitmap=pixels;
        nativeUiRows(bitmap.data(),1920,0,1080);
        const auto original=bitmap;
        c.releaseTextCaches();
        NativeChapterRow row;
        row.prepare(c,NativeFeatures.chapters);
        auto check=[&](int64_t position,bool changed){
            assert(row.update(c,bitmap.data(),pixels.data(),position)==changed);
            row.draw(c,position);
            for(size_t i=0;i<bitmap.size();++i){
                assert(bitmap[i]==nativeUiPixel(pixels[i]));
                int x=int(i%1920),y=int(i/1920);
                if(y<888 || y>=914 || x<60 || x>=1860)assert(bitmap[i]==original[i]);
            }
        };
        check(0,false);
        check(2*second,true);
        assert(bitmap!=original);
        check(268*second-1,false);
        check(268*second,true);
        check(324*second,false);
        write("-chapters.ppm");
        const auto current=bitmap;
        check(726*second,true);
        write("-chapters-long.ppm");
        check(1112*second,true);
        check(324*second,true);
        assert(bitmap==current);
        check(second,true);
        assert(bitmap==original);
        NativeFeatures.chapters.clear();
        row.prepare(c,NativeFeatures.chapters);
        check(100*second,false);
        assert(bitmap==original);
        puts("PASS: chapter typography, UTF-8 ellipsis, boundaries, seek cancellation, cache colour and control spacing");
    }
}
