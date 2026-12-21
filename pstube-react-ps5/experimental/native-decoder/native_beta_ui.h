#pragma once
#include "../../src/shared/app_storage.h"
#include "navigation_repeat.h"
#include "native_menu_input.h"
#include "../../src/shared/app_ui.h"
#include "native_ui_font.h"
#include <memory>
#include <mutex>
#include "card_ratings_queue.h"
#include <set>
#include "thumbnail_mailbox.h"
#include "native_channel_directory.h"
#include "native_icon_cache.h"
#include "native_jpeg.h"
#include "native_account.h"
#include "native_playback_dialogs.h"
#include "native_feature_ui.h"
#include "native_async_actions.h"
#include "native_metadata_cache.h"
#include "native_watch_history.h"
#include "native_network_ui.h"
#include "native_settings_view.h"
#include "native_storage_ui.h"
#include "../../native/react_surface.h"
namespace pstube_native {
class NativeThumbnailJob {
    pthread_t worker{},metadataWorker{};bool started=false,metadataStarted=false;std::atomic<bool> imageDone{false},metadataDone{false};ThumbnailMailbox mailbox;
    smarttube::Preferences preferences;std::string authorization;
    std::vector<smarttube::Video> videos,brandingVideos;std::map<std::string,std::shared_ptr<smarttube::Image>> images;Log log;DecoderApi& api;
    std::shared_ptr<DirectVideoRangeCache> transfers[2];
    struct Bytes{std::shared_ptr<DirectVideoRangeCache> owner;size_t count=0;char* data(){return static_cast<char*>(owner->memory.address);}size_t size()const{return 512*1024;}};
    std::shared_ptr<DirectVideoRangeCache> acquire(){while(!cancel.load()){for(auto& slot:transfers)if(slot.use_count()==1)return slot;sceKernelUsleep(1000);}return {};}
    static bool thumbnailUrl(const std::string& url){for(const char* prefix:{"https://i.ytimg.com/","https://yt3.ggpht.com/","https://yt3.googleusercontent.com/","https://lh3.googleusercontent.com/"})if(url.compare(0,strlen(prefix),prefix)==0 && url.find_first_of("\r\n\\")==std::string::npos)return true;return false;}
    static size_t write(char* p,size_t a,size_t b,void* context){auto& out=*static_cast<Bytes*>(context);if(a && b>SIZE_MAX/a)return 0;size_t n=a*b;if(n>out.size()-out.count)return 0;memcpy(out.data()+out.count,p,n);out.count+=n;return n;}
    static int progress(void* p,curl_off_t,curl_off_t,curl_off_t,curl_off_t){return static_cast<NativeThumbnailJob*>(p)->cancel.load()?1:0;}
    std::set<std::string> portraitIds;
    std::mutex decodeMutex;
    bool publish(ThumbnailPacket&& packet,bool* decoded=nullptr){
        if(decoded)*decoded=false;
        if(packet.count && packet.count<=packet.size()){
            // Both the original and community image producers use the same bounded decoder.
            std::lock_guard<std::mutex> lock(decodeMutex);
            if(cancel.load())return false;
            const bool tall=portrait || portraitIds.count(packet.id);
            const unsigned width=packet.square?96:tall?324:576;
            const unsigned height=packet.square?96:tall?576:324;
            const size_t pixels=size_t(width)*height;
            auto storage=std::make_shared<DirectVideoRangeCache>(api,log);
            log("native_ui_thumbnail_decode_begin id=%s bytes=%zu owner=worker",packet.id.c_str(),packet.count);
            if(storage->open((pixels*4+0x3fff)&~size_t(0x3fff)))
                packet.image=decodeNativeJpeg(packet.data(),packet.count,log,static_cast<uint32_t*>(storage->memory.address),pixels,storage,{},width,height);
            log("native_ui_thumbnail_decode_end id=%s ok=%d owner=worker",packet.id.c_str(),packet.image!=nullptr);
            if(decoded){
                *decoded=bool(packet.image);
                if(!*decoded)return !cancel.load();
            }
            packet.owner.reset();packet.external=nullptr;packet.count=0;packet.capacity=0;
            std::vector<char>().swap(packet.bytes);
        }
        return !cancel.load() && mailbox.publish(std::move(packet));
    }
    bool loadThumbnail(const smarttube::Video& video,bool local,CURL* c,bool& ready){
        ready=false;
        const bool ordinary=video.browseId.empty() && validTestVideoId(video.id.c_str());
        char url[2048];
        if(thumbnailUrl(video.thumbnail) && video.thumbnail.size()<sizeof(url) &&
           (!ordinary || video.thumbnail.find(".jpg")!=std::string::npos))
            snprintf(url,sizeof(url),"%s",video.thumbnail.c_str());
        else if(ordinary)snprintf(url,sizeof(url),"https://i.ytimg.com/vi/%s/hqdefault.jpg",video.id.c_str());
        else {ready=true;return true;}
        Bytes bytes;
        bytes.owner=acquire();
        if(!bytes.owner)return false;
        if(local){
            bytes.count=nativeReadIcon(url,bytes.data(),bytes.size());
            if(!bytes.count)return true;
            log("native_icon_cache hit=1 bytes=%zu",bytes.count);
        }else{
            bool configured=true;
            configured=(curl_easy_setopt(c,CURLOPT_URL,url)==CURLE_OK) && configured;
            configured=(curl_easy_setopt(c,CURLOPT_PROTOCOLS_STR,"https")==CURLE_OK) && configured;
            configured=(curl_easy_setopt(c,CURLOPT_FOLLOWLOCATION,0L)==CURLE_OK) && configured;
            configured=(curl_easy_setopt(c,CURLOPT_PROXY,"")==CURLE_OK) && configured;
            configured=(curl_easy_setopt(c,CURLOPT_NOSIGNAL,1L)==CURLE_OK) && configured;
            configured=(curl_easy_setopt(c,CURLOPT_CONNECTTIMEOUT,3L)==CURLE_OK) && configured;
            configured=(curl_easy_setopt(c,CURLOPT_TIMEOUT,8L)==CURLE_OK) && configured;
            configured=(curl_easy_setopt(c,CURLOPT_FAILONERROR,1L)==CURLE_OK) && configured;
            configured=(curl_easy_setopt(c,CURLOPT_CAINFO,"/app0/fixtures/pstube-ca.pem")==CURLE_OK) && configured;
            configured=(nativeAccountTrust(c)==CURLE_OK) && configured;
            configured=(curl_easy_setopt(c,CURLOPT_SSL_VERIFYPEER,1L)==CURLE_OK) && configured;
            configured=(curl_easy_setopt(c,CURLOPT_SSL_VERIFYHOST,2L)==CURLE_OK) && configured;
            configured=(curl_easy_setopt(c,CURLOPT_WRITEFUNCTION,write)==CURLE_OK) && configured;
            configured=(curl_easy_setopt(c,CURLOPT_WRITEDATA,&bytes)==CURLE_OK) && configured;
            configured=(curl_easy_setopt(c,CURLOPT_NOPROGRESS,0L)==CURLE_OK) && configured;
            configured=(curl_easy_setopt(c,CURLOPT_XFERINFOFUNCTION,progress)==CURLE_OK) && configured;
            configured=(curl_easy_setopt(c,CURLOPT_XFERINFODATA,this)==CURLE_OK) && configured;
            configured=configured && nativeNetwork(c)==CURLE_OK;CURLcode rc=configured?curl_easy_perform(c):CURLE_FAILED_INIT;
            if(ordinary && configured && rc!=CURLE_OK && !cancel.load()){bytes.count=0;snprintf(url,sizeof(url),"https://i.ytimg.com/vi/%s/hqdefault.jpg",video.id.c_str());if(curl_easy_setopt(c,CURLOPT_URL,url)==CURLE_OK)rc=curl_easy_perform(c);}
            if(cancel.load())return false;
            log("native_ui_thumbnail_download id=%s rc=%d bytes=%zu",video.id.c_str(),int(rc),bytes.count);
            if(rc!=CURLE_OK || !bytes.count)return true;
        }
        ThumbnailPacket packet;
        packet.id=video.id;
        packet.square=!video.browseId.empty() && video.badge=="Channel";
        packet.count=bytes.count;
        packet.external=bytes.data();
        packet.capacity=bytes.size();
        packet.owner=bytes.owner;
        if(!publish(std::move(packet),&ready))return false;
        // The local owner keeps the transfer slot alive through publication.
        if(!local && ready && !cancel.load())nativeWriteIcon(url,bytes.data(),bytes.count);
        return !cancel.load();
    }
    static void* entry(void* p){
        auto& self=*static_cast<NativeThumbnailJob*>(p);
        std::unique_ptr<CURL,decltype(&curl_easy_cleanup)> curl(nullptr,curl_easy_cleanup);
        // Prioritize local hits within the next visible group. Keep the
        // existing focus order for downloads and a single reusable connection.
        constexpr size_t batch=8;
        for(size_t begin=0;begin<self.videos.size();begin+=batch){
            const size_t count=std::min(batch,self.videos.size()-begin);
            bool ready[batch]{};
            for(size_t i=0;i<count;++i)
                if(self.cancel || !self.loadThumbnail(self.videos[begin+i],true,nullptr,ready[i]))return nullptr;
            for(size_t i=0;i<count;++i){
                if(ready[i])continue;
                if(self.cancel)return nullptr;
                if(!curl){
                    curl.reset(curl_easy_init());
                    if(!curl)return nullptr;
                    console_curl_setup(curl.get());
                }
                if(!self.loadThumbnail(self.videos[begin+i],false,curl.get(),ready[i]))return nullptr;
            }
        }
        return nullptr;
    }
    pthread_t ratingsWorker{};
    bool ratingsStarted=false;
    std::atomic<bool> ratingsDone{false};
    std::mutex diskMutex;
    CardRatingsQueue ratings;
    void enqueueRating(const smarttube::Video& video,bool hasDetails){
        if(preferences.communityMetrics && (video.dislikes.empty() || video.likes.empty() || video.views.empty()))
            ratings.push({video,hasDetails});
    }
    void writeDetails(const smarttube::Video& video){
        std::lock_guard<std::mutex> lock(diskMutex);
        nativeWriteMetadata(video);
    }
    void runRatings(){
        for(;;){
            CardRatingsQueue::Task task;
            if(!ratings.take(task) || cancel.load())break;
            if(!nativeCommunityMetrics(task.video,log,&cancel) || cancel.load())continue;
            if(task.hasDetails)writeDetails(task.video);
            ThumbnailPacket packet;packet.id=task.video.id;packet.hasMetadata=true;
            packet.metadata=std::move(task.video);
            if(!publish(std::move(packet)))break;
        }
    }
    bool publishDetails(const smarttube::Video& video){
        ThumbnailPacket packet;packet.id=video.id;packet.hasMetadata=true;packet.metadata=video;
        return publish(std::move(packet));
    }
    void rememberDetails(const smarttube::Video& video){
        if(NativeCardMetadata.size()>=256)NativeCardMetadata.erase(NativeCardMetadata.begin());
        NativeCardMetadata[video.id]=video;
    }
    static void* metadataEntry(void* p){auto& self=*static_cast<NativeThumbnailJob*>(p);
        std::vector<smarttube::Video> missing;
        unsigned hits=0,fetched=0;
        for(const auto& video:self.brandingVideos){
            if(self.cancel.load())break;
            if(!validTestVideoId(video.id.c_str()))continue;
            auto cached=NativeCardMetadata.find(video.id);
            smarttube::Video details;
            if(cached!=NativeCardMetadata.end())details=cached->second;
            else if(nativeReadMetadata(video.id,details))self.rememberDetails(details);
            else {missing.push_back(video);continue;}
            smarttube::Video merged=video;
            nativeApplyCardMetadata(details,merged);
            if(!self.publishDetails(merged))break;
            ++hits;self.enqueueRating(merged,true);
        }
        for(auto video:missing){
            if(self.cancel.load())break;
            auto request=smarttube::featureRequest("next","\"videoId\":"+smarttube::quoteJson(video.id),self.authorization);
            request.userAgent=smarttube::tvUserAgent(0);
            FeatureStream parser;std::string body;
            bool ok=ytFetch(request,body,self.log,&self.cancel,FeatureStream::WireLimit,FeatureStream::write,&parser,4) && parser.finish();
            if(self.cancel.load())break;
            if(ok){
                parser.features.apply(video);
                self.rememberDetails(video);
                if(!self.publishDetails(video))break;
                self.writeDetails(video);++fetched;
            }
            self.enqueueRating(video,ok);
        }
        self.log("native_card_details cached=%u fetched=%u cancelled=%d",hits,fetched,int(self.cancel.load()));
        self.ratings.close();
        if(self.preferences.communityMetrics && !self.ratingsStarted)self.runRatings();
        // Original cards are delivered first. Branding runs in a second pass so
        // unavailable community replacements never hold back the original grid.
        if(self.preferences.dearrow){for(const auto& video:self.brandingVideos){if(self.cancel.load())break;if(!validTestVideoId(video.id.c_str()))continue;smarttube::Request request;request.httpGet=true;request.userAgent="PStube PS5";request.url="https://sponsor.ajay.app/api/branding?videoID="+video.id;std::string body;smarttube::Json json;std::string error;
            bool ok=ytFetch(request,body,self.log,&self.cancel,262144,nullptr,nullptr,4);if(!ok || !smarttube::parseJson(body,json,error))continue;auto branding=probe::dearrowBranding(json);ThumbnailPacket packet;packet.id=video.id;packet.alternative=true;if(self.preferences.dearrowTitles)packet.title=branding.title;
            if(self.preferences.dearrowThumbnails && branding.timestamp>=0){request.url="https://dearrow-thumb.ajay.app/api/v1/getThumbnail?videoID="+video.id+"&time="+std::to_string(branding.timestamp);request.accept="image/jpeg";body.clear();if(ytFetch(request,body,self.log,&self.cancel,512*1024,nullptr,nullptr,4)){packet.count=body.size();packet.bytes.assign(body.begin(),body.end());}}
            self.log("native_dearrow_result id=%s title=%d image_bytes=%zu",video.id.c_str(),!packet.title.empty(),packet.count);if((!packet.title.empty() || packet.count) && !self.publish(std::move(packet)))break;
        } }
        return nullptr;
    }
public:
    bool cachePublished=false,portrait=false;std::atomic<bool> cancel{false};
    NativeThumbnailJob(const std::vector<smarttube::Video>& list,Log logger,DecoderApi& decoderApi,const std::map<std::string,std::shared_ptr<smarttube::Image>>& cached,const smarttube::Preferences& options,bool vertical=false,const std::string& auth="",bool imagesOnly=false,std::set<std::string> shortsIds={}):preferences(options),authorization(auth),videos(list),images(cached),log(logger),api(decoderApi),portraitIds(std::move(shortsIds)){portrait=vertical;if(videos.size()>128)videos.resize(128);for(const auto& video:videos)if(!imagesOnly && video.browseId.empty())brandingVideos.push_back(video);if(images.size()>72){for(auto at=images.begin();at!=images.end() && images.size()>48;){bool visible=false;for(const auto& item:videos)if(item.id==at->first)visible=true;if(!visible)at=images.erase(at);else ++at;}}videos.erase(std::remove_if(videos.begin(),videos.end(),[&](const smarttube::Video& video){auto it=images.find(video.id);if(it==images.end())return false;
            const auto& img=it->second;
            const bool square=!video.browseId.empty() && video.badge=="Channel";
            const bool tall=portrait || portraitIds.count(video.id);
            if(img && img->width==(square?96:tall?324:576) && img->height==(square?96:tall?576:324))return true;
            images.erase(it);return false;}),videos.end());}
    bool start(){for(auto& slot:transfers){slot=std::make_shared<DirectVideoRangeCache>(api,log);if(!slot->open(524288)){log("native_thumbnail_transfer_pool_failed=1");return false;}}log("native_thumbnail_transfer_pool mapped_slots=2 slot_bytes=524288 heap_payload=0");pthread_attr_t attr;int rc=pthread_attr_init(&attr);if(rc)return false;rc=pthread_attr_setstacksize(&attr,1024*1024);if(!rc)rc=pthread_create(&worker,&attr,+[](void* context)->void*{auto* self=static_cast<NativeThumbnailJob*>(context);entry(self);self->imageDone=true;return nullptr;},this);pthread_attr_destroy(&attr);started=!rc;if(started && !brandingVideos.empty()){const auto* prepared=nativeWorkerAttributes.get();if(preferences.communityMetrics && prepared){
            int rc=pthread_create(&ratingsWorker,prepared,+[](void* context)->void*{
                auto* job=static_cast<NativeThumbnailJob*>(context);
                job->runRatings();job->ratingsDone=true;return nullptr;
            },this);
            ratingsStarted=rc==0;
            log("native_ratings_worker_start rc=%d",rc);
        }
        int meta=prepared?pthread_create(&metadataWorker,prepared,+[](void* context)->void*{auto* self=static_cast<NativeThumbnailJob*>(context);metadataEntry(self);self->metadataDone=true;return nullptr;},this):ENOMEM;metadataStarted=!meta;if(meta)ratings.close();log("native_metadata_worker_start rc=%d parallel_images=1",meta);}return started;}
    void collect(std::map<std::string,std::shared_ptr<smarttube::Image>>& out,std::vector<smarttube::Video>& items){
        ThumbnailPacket packet;
        if(mailbox.take(packet)){if(packet.hasMetadata)for(auto& item:items)if(item.id==packet.id)nativeApplyCardMetadata(packet.metadata,item);if(!packet.title.empty()){NativeBrandingTitles[packet.id]=packet.title;for(auto& item:items)if(item.id==packet.id)item.title=packet.title;}
        if(packet.image){
            images[packet.id]=std::move(packet.image);
            if(cachePublished)out[packet.id]=images[packet.id];
        }
        }
        if(!cachePublished){out=images;cachePublished=true;}
    }
    bool idle()const{return (!started || imageDone.load()) && (!metadataStarted || metadataDone.load()) && (!ratingsStarted || ratingsDone.load());}
    void requestStop(){cancel=true;mailbox.close();ratings.close();}
    void finish(){requestStop();if(started){pthread_join(worker,nullptr);started=false;}if(metadataStarted){pthread_join(metadataWorker,nullptr);metadataStarted=false;}if(ratingsStarted){pthread_join(ratingsWorker,nullptr);ratingsStarted=false;}}
    ~NativeThumbnailJob(){finish();}
};
enum class PosterAction { Back, Retry, Error };
inline PosterAction nativeEventPoster(DecoderApi& api,NativePresenter& presenter,NativeControls& controls,
        smarttube::Canvas& canvas,smarttube::BrowseView& view,const smarttube::Video& video,
        smarttube::BroadcastState state,const smarttube::Preferences& prefs,Log log){
    std::vector<smarttube::Video> item{video};
    std::map<std::string,std::shared_ptr<smarttube::Image>> images;
    auto cached=view.thumbnails.find(video.id);
    if(cached!=view.thumbnails.end())images.emplace(*cached);
    std::unique_ptr<NativeThumbnailJob> fetch;
    if(images.empty()){
        fetch.reset(new NativeThumbnailJob(item,log,api,images,prefs,false,"",true));
        if(!fetch->start())fetch.reset();
    }
    bool drawn=false,hasArtwork=false;
    uint32_t previous=0;
    if(!controls.readMenu(previous))return PosterAction::Error;
    for(;;){
        if(fetch)fetch->collect(images,item);
        auto found=images.find(video.id);
        bool ready=found!=images.end() && found->second;
        if(!drawn || ready!=hasArtwork){
            if(!presenter.beginBetaUi(canvas))return PosterAction::Error;
            canvas.rect(0,0,1920,1080,0xff10151c);
            if(ready){canvas.image(*found->second,{0,0,1920,1080});view.thumbnails[video.id]=found->second;}
            canvas.rect(0,826,1920,254,0xff0b1017);
            canvas.text(video.title,64,850,38,0xffffffff,1780);
            canvas.text(state==smarttube::BroadcastState::Upcoming?"Upcoming live stream":"This live stream has ended",64,916,31,0xffffffff,1780);
            canvas.text("Cross  Check again     Circle  Back",64,990,23,0xffc2d0e0,1780);
            if(!presenter.finishBetaUi())return PosterAction::Error;
            drawn=true;hasArtwork=ready;
        }
        uint32_t buttons=0;if(!controls.readMenu(buttons))return PosterAction::Error;
        auto pressed=buttons&~previous;previous=buttons;
        if(pressed&(PS5_PAD_BUTTON_CIRCLE|PS5_PAD_BUTTON_OPTIONS))return PosterAction::Back;
        if(pressed&PS5_PAD_BUTTON_CROSS)return PosterAction::Retry;
        sceKernelUsleep(16667);
    }
}
inline bool runNativeBetaUi(DecoderApi& api,NativePresenter& presenter,NativeControls& controls,Log log,uint64_t (*clockUs)()){
    #ifdef PSTUBE_PREPARED_TRUST
    log("live_full_trust_prepared ok=%d",nativePrimeFullTrust());
    log("account_trust_prepared ok=%d anchors=10 verification_enabled=1",nativePrimeAccountTrust());
#endif
    smarttube::Canvas canvas;if(!canvas.loadFontMemory(NativeUiFont,sizeof(NativeUiFont)))return false;canvas.loadSymbolFont(NativeSymbolFont);canvas.loadIcons();
    pstube_react::initialize(log);
    uint64_t lastInputPoll=0,maxPollGapUs=0;
    unsigned pollCount=0,latePolls=0;
    uint64_t renderTotalUs=0,renderPeakUs=0;unsigned renderSamples=0;
    struct ReactLifetime { ~ReactLifetime(){pstube_react::shutdown();} } reactLifetime;
    struct Binding{NativePresenter& presenter;NativeControls& controls;~Binding(){NativeQueuePlaybackAction=nullptr;NativePollPlaybackActions=nullptr;NativeAsyncContext=nullptr;NativeFeatureHandler=nullptr;NativeFeatureContext=nullptr;NativeReadMenu=nullptr;NativeReadMenuContext=nullptr;NativeChannelImage.reset();NativeCaptions.clear();controls.setDialogs(nullptr,nullptr,nullptr);presenter.bindBetaUi(nullptr);NativePreviewImages.clear();NativePreparedStoryboard={};}} binding{presenter,controls};presenter.bindBetaUi(&canvas);
    NativePlaybackDialogs dialogs(api,presenter,controls,log,clockUs);controls.setDialogs(NativePlaybackDialogs::seekAction,NativePlaybackDialogs::optionsAction,&dialogs);controls.setTransport(NativePlaybackDialogs::transportAction,NativePlaybackDialogs::pollChannelArtwork);controls.setAutomatic(NativePlaybackDialogs::automaticAction);
    NativeWatchHistory history(log);NativeAsyncActions actions(log,clockUs);NativeAsyncContext=&actions;NativeQueuePlaybackAction=NativeAsyncActions::enqueue;NativePollPlaybackActions=NativeAsyncActions::collect;
    smarttube::CarouselMotion sidebarMotion,verticalMotion;std::vector<smarttube::CarouselMotion> shelfMotion;smarttube::CarouselMotion channelMotion;smarttube::Library library;const char* libraryPath=PSTUBE_SETTINGS "/pstube-react-native-library.json";library.load(libraryPath);
    probe::NetworkPreferences networkPreferences;if(!nativeNetworkStartup(networkPreferences,canvas,presenter,controls,log))return false;
    probe::BetaAccount account([&](const smarttube::Request& request,size_t limit){return nativeAccountFetch(request,limit,log);},false);
    NativeFeatureUi featureUi(account,canvas,presenter,controls,log,clockUs);NativeFeatureHandler=NativeFeatureUi::action;NativeFeatureContext=&featureUi;NativeReadMenu=+[](void* p,uint32_t& buttons){return static_cast<NativeControls*>(p)->readMenu(buttons);};NativeReadMenuContext=&controls;
    smarttube::BrowseView view;view.accountImageSize=88;view.accountImageRound=true;view.guestOnly=false;view.buildLabel="v.2.3.0";view.menuItems={smarttube::Home,smarttube::Search,smarttube::Subscriptions,smarttube::Channels,smarttube::Playlists,smarttube::AccountHistory,smarttube::Liked,smarttube::Music,smarttube::Gaming,smarttube::Live,smarttube::News,smarttube::Shorts,smarttube::Favorites,smarttube::LocalHistory,smarttube::Settings,smarttube::Quit,smarttube::Sponsor};view.controlHint="D-pad Browse · CROSS Play · SQUARE Favorite · TRIANGLE Search · LEFT Menu · OPTIONS Exit";view.sidebar=false;view.library=&library;
    std::unique_ptr<NativeChannelDirectory> directory;std::unique_ptr<NativeCatalogJob> catalog;std::unique_ptr<NativeThumbnailJob> thumbnails;smarttube::Keyboard keyboard;bool typing=false,settings=false;int settingsGroup=-1;unsigned settingsCard=0;unsigned setting=0,quality=library.preferences.height==1080?1080:library.preferences.height==1440?1440:2160;uint32_t previous=0;NavigationRepeat navigationRepeat;size_t thumbnailWindow=SIZE_MAX,thumbnailShelf=SIZE_MAX;unsigned uiFrames=0;uint64_t selectedAt=clockUs(),lastDraw=0;bool allOk=true;
    bool subscriptionPage=false;smarttube::Request pageRequest;std::string feedToken;std::set<std::string> usedTokens;bool appending=false;size_t appendRow=SIZE_MAX;
    uint64_t channelDue=0;size_t avatarWindow=SIZE_MAX,avatarEnd=0;bool channelImagesDirty=false;
    int activeMenu=smarttube::Home;std::string loadedChannel,pendingChannel;
    std::string lastSearch;
    smarttube::CarouselMotion keyboardMotion;
    auto openSearch=[&](){
        keyboard.open(account.slots.searchHistoryPath(),activeMenu==smarttube::Search?lastSearch:std::string{});
        keyboardMotion={};
        keyboardMotion.step(0,double(clockUs())/1000000);
        typing=true;
    };
    auto stopJobs=[&](bool clearImages=true){if(catalog){catalog->finish();catalog.reset();}if(thumbnails){thumbnails->finish();thumbnails.reset();}if(clearImages)view.thumbnails.clear();};
    auto startThumbnails=[&](){
        if(thumbnails && !thumbnails->idle()){
            thumbnails->requestStop();
            thumbnailWindow=SIZE_MAX;
            return;
        }
        if(thumbnails)thumbnails->collect(view.thumbnails,view.videos);log("native_ui_thumbnail_restart images=%zu items=%zu",view.thumbnails.size(),view.videos.size());thumbnailWindow=view.selected/8;thumbnailShelf=smarttube::selectedShelf(view.shelves,view.selected);std::vector<smarttube::Video> cards;std::set<std::string> portraitIds;
        auto add=[&](size_t index){
            if(index>=view.videos.size() || cards.size()>=32)return;
            const auto& video=view.videos[index];
            if(!view.shelves.empty() && view.shelves[smarttube::selectedShelf(view.shelves,index)].portrait)portraitIds.insert(video.id);
            if(std::none_of(cards.begin(),cards.end(),[&](const auto& item){return item.id==video.id;}))cards.push_back(video);
        };
        add(view.selected);
        if(!view.shelves.empty()){
            size_t active=smarttube::selectedShelf(view.shelves,view.selected);
            auto visibleShelf=[&](size_t row){
                if(row>=view.shelves.size())return;
                const auto& shelf=view.shelves[row];
                size_t cursor=row==active && view.selected>=shelf.first?view.selected-shelf.first:shelf.cursor;
                size_t first=static_cast<size_t>(smarttube::carouselTarget(cursor,shelf.count,shelf.portrait?5:3));
                for(size_t j=first;j<shelf.count && j<first+(shelf.portrait?8:6);++j)add(shelf.first+j);
            };
            visibleShelf(active);if(active)visibleShelf(active-1);visibleShelf(active+1);
        }else{
            size_t cols=view.channelList?(view.channelRail.empty()?1:3):view.shorts?5:4;
            size_t first=(view.selected/cols)*cols;
            for(size_t i=first;i<view.videos.size() && i<first+cols*3;++i)add(i);
        }
        size_t begin=view.selected>4?view.selected-4:0;
        for(size_t i=begin;i<view.videos.size() && cards.size()<32;++i)add(i);
        if(view.channelList && !view.channelRail.empty()){
            avatarWindow=view.channelCursor/8;
            size_t first=avatarWindow?avatarWindow*8-8:0;
            avatarEnd=std::min(view.channelRail.size(),avatarWindow*8+16);
            // Interleave the visible avatars and videos so both panes make progress.
            std::vector<smarttube::Video> ordered;
            auto cursor=view.channelCursor;
            ordered.push_back(view.channelRail[cursor]);
            for(size_t i=0;i<std::max(cards.size(),avatarEnd-first);++i){
                if(i<cards.size())ordered.push_back(std::move(cards[i]));
                if(first+i<avatarEnd && first+i!=cursor)ordered.push_back(view.channelRail[first+i]);
            }
            cards=std::move(ordered);
        }thumbnails.reset(new NativeThumbnailJob(cards,log,api,view.thumbnails,library.preferences,view.shorts,account.oauth.accessToken.empty()?"":"Bearer "+account.oauth.accessToken,false,std::move(portraitIds)));if(!thumbnails->start())log("native_ui_thumbnail_worker_failed=1");};
    auto refreshImages=[&](){
        if(!view.channelList){startThumbnails();return;}
        channelImagesDirty=true;
        if(thumbnails)thumbnails->requestStop();
    };
    auto section=[&](int menu,const std::string& query){directory.reset();stopJobs();channelDue=0;avatarWindow=SIZE_MAX;avatarEnd=0;channelImagesDirty=false;feedToken.clear();usedTokens.clear();appending=false;appendRow=SIZE_MAX;NativeBrandingTitles.clear();activeMenu=menu;view.menu=menu;view.heading=smarttube::menuLabel(menu);view.selected=0;view.channelRail.clear();loadedChannel.clear();pendingChannel.clear();view.channelCursor=0;view.channelFocus=true;view.videos.clear();view.shelves.clear();view.shelfOffsets.clear();shelfMotion.clear();view.status.clear();view.channelList=menu==smarttube::Channels;view.shorts=menu==smarttube::Shorts;settings=menu==smarttube::Settings;
        if(menu==smarttube::Favorites || menu==smarttube::LocalHistory){view.videos=menu==smarttube::Favorites?library.favorites:library.history;view.busy=false;startThumbnails();return;}
        if(settings){settingsGroup=-1;setting=0;view.busy=false;return;}
        if(menu==smarttube::Subscriptions || menu==smarttube::AccountHistory || menu==smarttube::Liked || menu==smarttube::Channels || menu==smarttube::Playlists){
            if(!account.refresh()){view.busy=false;view.status="Sign in through Settings / Accounts or press UP above Home.";return;}
            const char* id=menu==smarttube::Subscriptions || menu==smarttube::Channels?"FEsubscriptions":menu==smarttube::AccountHistory?"FEhistory":menu==smarttube::Playlists?"FEplaylist_aggregation":"VLLL";
            if(menu==smarttube::Channels){
                directory.reset(new NativeChannelDirectory(log,account.browse(id)));
                view.busy=directory->start();
                if(!view.busy){directory.reset();view.status="Unable to load subscribed channels";}
                return;
            }
            catalog.reset(new NativeCatalogJob(log,account.browse(id),false,menu==smarttube::Playlists?2:0));catalog->subscriptions=menu==smarttube::Subscriptions;view.busy=catalog->start();if(!view.busy)view.status="Unable to start account catalog";return;
        }
        if(menu==smarttube::Home && account.oauth.linked()){catalog.reset(new NativeCatalogJob(log,account.browse("default"),true));view.busy=catalog->start();if(!view.busy)view.status="Unable to start personalized Home feed";return;}
        if(menu==smarttube::Gaming || menu==smarttube::Music || menu==smarttube::News || menu==smarttube::Live){const char* id=menu==smarttube::Gaming?"FEtopics_gaming":menu==smarttube::Music?"FEtopics_music":menu==smarttube::Live?"FEtopics_live":"FEtopics_news";catalog.reset(new NativeCatalogJob(log,account.browse(id,"","",account.oauth.linked()),true));view.busy=catalog->start();if(!view.busy)view.status="Unable to start category feed";return;}
        const char* text=menu==smarttube::Gaming?"4K 60fps gaming gameplay":menu==smarttube::Music?"4K music video":menu==smarttube::News?"latest news":menu==smarttube::Shorts?"#shorts": "4K 60fps nature documentary";
        catalog.reset(new NativeCatalogJob(log,query.empty()?std::string(text):query));view.busy=catalog->start();if(!view.busy)view.status="Unable to start catalog request";
    };
    auto openChannel=[&](){
        if(view.channelCursor>=view.channelRail.size())return;
        const auto& channel=view.channelRail[view.channelCursor];
        channelDue=0;
        if(channel.id==loadedChannel || (catalog && channel.id==pendingChannel && !catalog->cancel.load()))return;
        if(catalog){catalog->cancel=true;channelDue=clockUs();return;}
        loadedChannel.clear();pendingChannel=channel.id;
        view.videos.clear();view.shelves.clear();view.shelfOffsets.clear();shelfMotion.clear();
        feedToken.clear();usedTokens.clear();appending=false;appendRow=SIZE_MAX;view.selected=0;
        view.status="Loading "+channel.title;
        const auto params=channel.browseId.compare(0,2,"UC")==0?"EgZ2aWRlb3PyBgQKAjoA":channel.browseParams;
        catalog.reset(new NativeCatalogJob(log,account.browse(channel.browseId,"",params),false,0,channel.browseId));
        view.busy=catalog->start();
        if(!view.busy){catalog.reset();pendingChannel.clear();view.status="Unable to load channel. Press Right to retry.";}
    };
    if(account.oauth.linked()){
        if(!presenter.beginBetaUi(canvas))return false;canvas.rect(0,0,1920,1080,0xff000000);canvas.text("Restoring account...",440,440,36,0xffeef6ff);if(!presenter.finishBetaUi())return false;
        account.loadProfile();view.accountImage=nativeAccountAvatar(account,api,log);
    }
    section(smarttube::Home,"");if(!controls.readMenu(previous))return false;
    bool accountRequested=false;
    ExitPrompt exitPrompt;
    bool sponsorPage=false;
    for(;;){
        if(directory){
            bool finished=directory->done.load();
            bool first=view.channelRail.empty();
            size_t existing=view.channelRail.size();
            directory->collect(view.channelRail);
            for(size_t i=existing;i<view.channelRail.size();++i){
                const auto& channel=view.channelRail[i];
                if(channel.browseId.rfind("UC",0)!=0 || !smarttube::channelPhotoUrl(channel.thumbnail))continue;
                if(NativeDirectoryPhotos.size()>=1024)NativeDirectoryPhotos.erase(NativeDirectoryPhotos.begin());
                NativeDirectoryPhotos[channel.browseId]=channel.thumbnail;
            }
            if(first && !view.channelRail.empty()){channelDue=clockUs();view.busy=false;}
            if(finished){
                if(!directory->success)view.status="Channel list incomplete. Select Channels to retry.";
                if(view.channelRail.empty())view.busy=false;
                directory.reset();
            }
        }
        if(catalog && catalog->done.load()){
            bool stale=view.channelList && !view.channelRail.empty() &&
                (catalog->cancel.load() || view.channelRail[view.channelCursor].id!=(appending?loadedChannel:pendingChannel));
            if(stale){
                catalog.reset();pendingChannel.clear();view.busy=false;appending=false;
            }else {if(view.channelList && !appending && catalog->success){loadedChannel=pendingChannel;}pendingChannel.clear();view.busy=false;pageRequest=catalog->executed;subscriptionPage=catalog->subscriptions;
                if(appending){
                    const size_t count=smarttube::appendStreamPage(view.videos,view.shelves,catalog->videos,catalog->shelves,appendRow,catalog->continuation);
                    if(appendRow==SIZE_MAX)feedToken=catalog->continuation;
                    log("native_catalog_append added=%zu total=%zu",count,view.videos.size());appending=false;}
                else{feedToken=catalog->continuation;usedTokens.clear();view.videos=std::move(catalog->videos);view.shelves=std::move(catalog->shelves);}shelfMotion.resize(view.shelves.size());view.shelfOffsets.resize(view.shelves.size());log("native_category_rows rows=%zu videos=%zu",view.shelves.size(),view.videos.size());view.status=catalog->success?"":"Could not load videos. Select the section again to retry.";catalog->finish();catalog.reset();refreshImages();}}
        if(channelDue && !view.sidebar && !typing && clockUs()>=channelDue)openChannel();
        if(!catalog && !view.busy && !view.sidebar && (!view.channelList || !view.channelFocus) && !settings && !view.videos.empty() && view.videos.size()<1000){std::string token;size_t row=SIZE_MAX;if(!view.shelves.empty()){size_t r=smarttube::selectedShelf(view.shelves,view.selected);const auto& shelf=view.shelves[r];if(view.selected+4>=shelf.first+shelf.count && !shelf.continuation.empty()){token=shelf.continuation;row=r;}else if(r+2>=view.shelves.size())token=feedToken;}else if(view.selected+8>=view.videos.size())token=feedToken;if(!token.empty() && !usedTokens.count(token)){usedTokens.insert(token);auto request=pageRequest;auto at=request.body.rfind('}');if(at!=std::string::npos){auto key=request.body.find(",\"continuation\":");if(key==std::string::npos && request.url.find("/browse")!=std::string::npos)key=request.body.find(",\"browseId\":");if(key!=std::string::npos)request.body.erase(key,at-key);at=request.body.rfind('}');request.body.insert(at,",\"continuation\":"+smarttube::quoteJson(token));catalog.reset(new NativeCatalogJob(log,request,row==SIZE_MAX && !view.shelves.empty()));catalog->subscriptions=subscriptionPage;appending=true;appendRow=row;view.busy=catalog->start();}}}
        actions.poll();if(thumbnails)thumbnails->collect(view.thumbnails,view.videos);if(view.channelList && !view.channelRail.empty()){
            size_t window=view.channelCursor/8;
            size_t end=std::min(view.channelRail.size(),window*8+16);
            bool railReady=avatarWindow==SIZE_MAX || end==window*8+16 || !directory;
            bool needsWindow=avatarWindow!=window || avatarEnd!=end || thumbnailWindow!=view.selected/8;
            if(!channelDue && railReady && needsWindow && !channelImagesDirty)refreshImages();
            if(channelImagesDirty && (!thumbnails || thumbnails->idle())){
                channelImagesDirty=false;startThumbnails();
            }
        }else if(!catalog && view.selected<view.videos.size() && (thumbnailWindow!=view.selected/8 || thumbnailShelf!=smarttube::selectedShelf(view.shelves,view.selected))){startThumbnails();}
        const uint64_t pollTime=clockUs();
        if(lastInputPoll){
            const uint64_t gap=pollTime-lastInputPoll;
            maxPollGapUs=std::max(maxPollGapUs,gap);
            if(gap>20000)++latePolls;
            if(++pollCount==300){
                log("react_browse_input samples=%u over_20ms=%u peak_us=%llu",pollCount,latePolls,(unsigned long long)maxPollGapUs);
                pollCount=latePolls=0;maxPollGapUs=0;
            }
        }
        lastInputPoll=pollTime;
        uint32_t buttons=0;if(!controls.readMenu(buttons)){allOk=false;break;}
        uint32_t pressed=buttons&~previous;
        previous=buttons;
        const bool canExit=!sponsorPage && !typing && (view.sidebar || !settings || settingsGroup<0) &&
                           !controls.remoteStopPressed();
        const auto exitAction=exitPrompt.update(pressed,pollTime,canExit);
        if(!sponsorPage && exitAction==ExitPrompt::Result::Pass && (typing || view.sidebar || !settings)){
            uint32_t repeat=PS5_PAD_BUTTON_UP|PS5_PAD_BUTTON_DOWN;
            if(typing && keyboard.editing)repeat|=PS5_PAD_BUTTON_LEFT|PS5_PAD_BUTTON_RIGHT;
            pressed|=navigationRepeat.update(buttons&repeat,clockUs());
        }else navigationRepeat.reset();
        if(!sponsorPage && exitAction==ExitPrompt::Result::Pass && !view.status.empty() && (pressed&(PS5_PAD_BUTTON_UP|PS5_PAD_BUTTON_DOWN|PS5_PAD_BUTTON_LEFT|PS5_PAD_BUTTON_RIGHT|PS5_PAD_BUTTON_L1|PS5_PAD_BUTTON_R1))){
            view.status.clear();
        }
        if(sponsorPage){
            if(closeSponsorPage(pressed)){
                sponsorPage=false;
            }else{
                // The static page only needs one frame. Keep polling input and background jobs.
                sceKernelUsleep(5000);
                continue;
            }
        }else if(exitAction!=ExitPrompt::Result::Pass){
            if(exitAction==ExitPrompt::Result::Opened)log("native_exit_prompt opened=1");
            if(exitAction==ExitPrompt::Result::Cancelled)log("native_exit_prompt cancelled=1");
            if(exitAction==ExitPrompt::Result::Confirmed){
                log("native_ui_quit source=double_back cleanup=normal");
                break;
            }
        }else if(pressed&PS5_PAD_BUTTON_OPTIONS)break;
        else if(typing){
            if(pressed&PS5_PAD_BUTTON_CIRCLE){
                if(keyboard.back())typing=false;
            }else{
                keyboard.move(bool(pressed&PS5_PAD_BUTTON_RIGHT)-bool(pressed&PS5_PAD_BUTTON_LEFT),
                              bool(pressed&PS5_PAD_BUTTON_DOWN)-bool(pressed&PS5_PAD_BUTTON_UP));
                if(keyboard.editing && (pressed&PS5_PAD_BUTTON_L1))keyboard.erase();
                if(keyboard.editing && (pressed&PS5_PAD_BUTTON_SQUARE)){keyboard.symbols=false;keyboard.upper=!keyboard.upper;}
                bool submit=false;
                if(pressed&PS5_PAD_BUTTON_CROSS)submit=keyboard.select();
                else if(pressed&PS5_PAD_BUTTON_R1)submit=keyboard.submit();
                if(submit){
                    const bool saved=keyboard.remember(account.slots.searchHistoryPath());
                    lastSearch=keyboard.value;
                    typing=false;view.sidebar=false;
                    section(smarttube::Search,lastSearch);
                    view.heading="Search: "+lastSearch;
                    if(!saved)view.status="Could not save recent searches";
                }
            }
        }else if(pressed&PS5_PAD_BUTTON_TRIANGLE){
            openSearch();
        }
        else if(view.sidebar){int at=0;for(size_t i=0;i<view.menuItems.size();++i)if(view.menuItems[i]==view.menu)at=static_cast<int>(i);
            if(pressed&PS5_PAD_BUTTON_UP){if(view.menu<0 && !view.menuItems.empty())view.menu=view.menuItems.back();else if(at==0)view.menu=-1;else {--at;view.menu=view.menuItems[at];}}if(pressed&PS5_PAD_BUTTON_DOWN){at=view.menu<0?0:(at+1)%view.menuItems.size();view.menu=view.menuItems[at];}
            if(pressed&PS5_PAD_BUTTON_CROSS){
                if(view.menu==smarttube::Quit){log("native_ui_quit source=sidebar cleanup=normal");break;}
                if(view.menu==smarttube::Sponsor)sponsorPage=true;
                else if(view.menu<0)accountRequested=true;
                else if(view.menu==smarttube::Search)openSearch();
                else section(view.menu,"");
                if(!typing && !sponsorPage)view.sidebar=false;
            }
            if(!sponsorPage && (pressed&(PS5_PAD_BUTTON_RIGHT|PS5_PAD_BUTTON_CIRCLE))){view.menu=activeMenu;view.sidebar=false;log("native_ui_navigation return_to_content=1 reload=0 active=%d images=%zu",activeMenu,view.thumbnails.size());}
         }else if(settings){
            if(settingsGroup<0){if(pressed&(PS5_PAD_BUTTON_LEFT|PS5_PAD_BUTTON_RIGHT))settingsCard=moveSettingsCard(settingsCard,0);
                if(pressed&PS5_PAD_BUTTON_UP)settingsCard=moveSettingsCard(settingsCard,-1);
                if(pressed&PS5_PAD_BUTTON_DOWN)settingsCard=moveSettingsCard(settingsCard,1);if(pressed&PS5_PAD_BUTTON_CIRCLE)view.sidebar=true;
                if(pressed&PS5_PAD_BUTTON_CROSS){if(settingsCard<3){settingsGroup=int(settingsCard);setting=0;}else if(settingsCard==3)accountRequested=true;else if(settingsCard==4){actions.finish();stopJobs(false);if(!nativeNetworkScreen(networkPreferences,canvas,presenter,controls,log)){allOk=false;break;}controls.readMenu(previous);}
                    else if(settingsCard==5){
                        actions.finish();stopJobs(false);
                        if(!nativeStorageScreen(canvas,presenter,controls,log) || !controls.readMenu(previous)){allOk=false;break;}
                    }
                    pressed&=~PS5_PAD_BUTTON_CROSS;}
            }else{auto rows=nativeSettingsRows(settingsGroup);if(pressed&(PS5_PAD_BUTTON_LEFT|PS5_PAD_BUTTON_CIRCLE)){settingsGroup=-1;pressed&=~PS5_PAD_BUTTON_CROSS;}if(pressed&PS5_PAD_BUTTON_UP)setting=(setting+rows.size()-1)%rows.size();if(pressed&PS5_PAD_BUTTON_DOWN)setting=(setting+1)%rows.size();unsigned selectedSetting=rows[setting];
            if(pressed&PS5_PAD_BUTTON_CROSS){auto& prefs=library.preferences;
                if(selectedSetting==0){quality=quality==1080?1440:quality==1440?2160:1080;prefs.height=quality;}
                else if(selectedSetting==1)prefs.sponsorMute=!prefs.sponsorMute;
                else if(selectedSetting==2)prefs.sponsorCategories=prefs.sponsorCategories==1?13:prefs.sponsorCategories==13?31:1;
                else if(selectedSetting==3)prefs.sponsorMinimum=(prefs.sponsorMinimum+1)%6;
                else if(selectedSetting==4)prefs.sponsorNotices=!prefs.sponsorNotices;
                else if(selectedSetting==5)prefs.dearrow=!prefs.dearrow;
                else if(selectedSetting==6)prefs.dearrowTitles=!prefs.dearrowTitles;
                else if(selectedSetting==7)prefs.dearrowThumbnails=!prefs.dearrowThumbnails;
                else if(selectedSetting==8)section(smarttube::Home,"");
                else if(selectedSetting==12)prefs.bufferLevel=(prefs.bufferLevel+1)%4;
                else if(selectedSetting==9)prefs.fpsCorrection=!prefs.fpsCorrection;else if(selectedSetting==10){stopJobs(false);thumbnailWindow=SIZE_MAX;prefs.communityMetrics=!prefs.communityMetrics;NativeCardMetadata.clear();clearCommunityCounts();}else settingsGroup=-1;
                if(!library.save(libraryPath))log("native_ui_settings_save_failed=1");
            }}
        }else if(activeMenu==smarttube::Search && (pressed&PS5_PAD_BUTTON_UP) && view.selected<smarttube::ResultColumns){
            openSearch();
        }else{
            if(pressed&(PS5_PAD_BUTTON_L1|PS5_PAD_BUTTON_R1)){const int categories[]={smarttube::Home,smarttube::Music,smarttube::Gaming,smarttube::Live,smarttube::News,smarttube::Shorts};unsigned at=0;for(unsigned i=0;i<6;++i)if(activeMenu==categories[i])at=i;section(categories[(at+((pressed&PS5_PAD_BUTTON_R1)?1:5))%6],"");}
            if(pressed&PS5_PAD_BUTTON_CIRCLE)view.sidebar=true;
            if(view.channelList && !view.channelRail.empty()){
                if(view.channelFocus){auto priorCursor=view.channelCursor;if(pressed&PS5_PAD_BUTTON_LEFT)view.sidebar=true;if((pressed&PS5_PAD_BUTTON_UP) && view.channelCursor)--view.channelCursor;if((pressed&PS5_PAD_BUTTON_DOWN) && view.channelCursor+1<view.channelRail.size())++view.channelCursor;
                    if(view.channelCursor!=priorCursor){
                        channelDue=clockUs()+220000;
                        if(catalog && (appending?loadedChannel:pendingChannel)!=view.channelRail[view.channelCursor].id)catalog->cancel=true;
                    }
                    if(pressed&(PS5_PAD_BUTTON_CROSS|PS5_PAD_BUTTON_RIGHT)){openChannel();view.channelFocus=false;pressed&=~PS5_PAD_BUTTON_CROSS;}}
                else{if(pressed&PS5_PAD_BUTTON_LEFT){if(view.selected%3==0)view.channelFocus=true;else --view.selected;}if((pressed&PS5_PAD_BUTTON_RIGHT) && view.selected+1<view.videos.size())++view.selected;if((pressed&PS5_PAD_BUTTON_UP) && view.selected>=3)view.selected-=3;if((pressed&PS5_PAD_BUTTON_DOWN) && !view.videos.empty())view.selected=std::min(view.selected+3,view.videos.size()-1);}
            }else if(view.channelList){if(pressed&PS5_PAD_BUTTON_LEFT)view.sidebar=true;if((pressed&PS5_PAD_BUTTON_UP) && view.selected)--view.selected;if((pressed&PS5_PAD_BUTTON_DOWN) && view.selected+1<view.videos.size())++view.selected;}else if(!view.shelves.empty()){
                size_t row=smarttube::selectedShelf(view.shelves,view.selected);const auto& shelf=view.shelves[row];
                if(pressed&PS5_PAD_BUTTON_LEFT){if(view.selected==shelf.first)view.sidebar=true;else view.selected=smarttube::moveShelf(view.shelves,view.selected,-1,0);}
                if(pressed&PS5_PAD_BUTTON_RIGHT)view.selected=smarttube::moveShelf(view.shelves,view.selected,1,0);
                if(pressed&PS5_PAD_BUTTON_UP)view.selected=smarttube::moveShelf(view.shelves,view.selected,0,-1);
                if(pressed&PS5_PAD_BUTTON_DOWN)view.selected=smarttube::moveShelf(view.shelves,view.selected,0,1);
            }else{
            if(pressed&PS5_PAD_BUTTON_LEFT){if(view.selected%(view.shorts?5:smarttube::ResultColumns)==0)view.sidebar=true;else --view.selected;}
            if(pressed&PS5_PAD_BUTTON_RIGHT && view.selected+1<view.videos.size())++view.selected;
            if(pressed&PS5_PAD_BUTTON_UP && view.selected>=size_t(view.shorts?5:smarttube::ResultColumns))view.selected-=(view.shorts?5:smarttube::ResultColumns);
            if(pressed&PS5_PAD_BUTTON_DOWN && !view.videos.empty())view.selected=std::min(view.selected+(view.shorts?5:smarttube::ResultColumns),view.videos.size()-1);
            }
            if(pressed&PS5_PAD_BUTTON_SQUARE && view.selected<view.videos.size()){library.toggleFavorite(view.videos[view.selected]);if(!library.save(libraryPath))view.status="Could not save favorites";else view.status="Favorite updated";if(activeMenu==smarttube::Favorites){view.videos=library.favorites;view.selected=view.videos.empty()?0:std::min(view.selected,view.videos.size()-1);}}
            if((pressed&PS5_PAD_BUTTON_CROSS) && (!view.channelList || (!view.channelFocus && view.channelCursor<view.channelRail.size() && loadedChannel==view.channelRail[view.channelCursor].id)) && view.selected<view.videos.size()){
                navigationRepeat.reset();history.finish();actions.finish();auto video=view.videos[view.selected];if(!video.browseId.empty()){stopJobs();view.videos.clear();view.shelves.clear();view.shelfOffsets.clear();shelfMotion.clear();view.channelList=false;view.selected=0;view.heading=video.title;catalog.reset(new NativeCatalogJob(log,account.browse(video.browseId,"",video.badge=="Channel"?(video.browseId.compare(0,2,"UC")==0?"EgZ2aWRlb3PyBgQKAjoA":video.browseParams):video.browseParams),false,0,video.badge=="Channel"?video.browseId:std::string()));view.busy=catalog->start();continue;}presenter.setBetaVideo(video);lastInputPoll=0;stopJobs(false);
                NativeBufferLevel=library.preferences.bufferLevel;NativeHdrEnabled=library.preferences.hdrEnabled;NativeEndMode=unsigned(library.preferences.endMode);NativeCommunityMetrics=library.preferences.communityMetrics;NativeFpsCorrection=library.preferences.fpsCorrection;NativeSponsorEnabled=library.preferences.sponsorMute;NativeSponsorCategories=library.preferences.sponsorCategories;NativeSponsorMinimum=library.preferences.sponsorMinimum;NativeSponsorNotices=library.preferences.sponsorNotices;NativeServiceVideoId.clear();
                int64_t resume=static_cast<int64_t>(library.resume(video.id))*1000;log("native_ui_play id=%s height=%u resume_us=%lld",video.id.c_str(),quality,(long long)resume);

                NextVideoPreparation preparation(log);
                bool ok=true,saved=false,checkServer=false;for(;;){
                    dialogs.navigation.selectListPosition(view.videos,view.selected);
                    presenter.setBetaVideo(video);
                    auto state=!checkServer && video.badge=="UPCOMING"?smarttube::BroadcastState::Upcoming:smarttube::BroadcastState::Unknown;
                    checkServer=false;
                    if(state==smarttube::BroadcastState::Unknown){
                    if(!presenter.beginBetaUi(canvas) || !presenter.beginLoading()){allOk=false;ok=false;break;}
                    struct LoadingScope {
                        NativePresenter& presenter;
                        ~LoadingScope(){presenter.endLoading();}
                    } loadingScope{presenter};
                    if(!account.authorizePlayback(NativeAccessToken)){
                        resetTvPlaybackSession();
                        NativePlaybackError="Could not refresh the selected account. Try again from Accounts.";
                        log("native_playback_account refresh_failed=1");
                        ok=false;
                        break;
                    }
                    controls.setVideoNavigation(NativePlaybackDialogs::videoAction);
                    const bool liveSelection=activeMenu==smarttube::Live || video.badge=="LIVE" || video.badge=="Live" || video.badge=="LIVE NOW" || video.badge=="UPCOMING";
                    size_t next=dialogs.navigation.nextAfterPlayback(view.selected,true,0);
                    std::string candidate;
                    if(!liveSelection && next<view.videos.size()){
                        const auto& item=view.videos[next];
                        if(item.id!=video.id && item.badge!="UPCOMING" && item.badge!="LIVE" &&
                           item.badge!="Live" && item.badge!="LIVE NOW")candidate=item.id;
                    }
                    preparation.plan(candidate);
                    if(!liveSelection && validTestVideoId(video.id.c_str()) &&
                       (NativeFeaturesVideoId!=video.id || !NativeNextFetched))
                        preparation.beginSelected(video.id,NativeAccessToken);
                    ok=probeRealYouTube(api,presenter,log,clockUs,false,quality,resume,&resume,video.id.c_str(),liveSelection,video.playbackPlaylistId,&preparation);
                    if(!presenter.endLoading())ok=false;
                    preparation.finish(ok && NativePlaybackCompleted && NativeEndMode==0 &&
                                       dialogs.navigation.destination==SIZE_MAX && NativeOpenChannel.empty());
                    dialogs.finishChannelArtwork();controls.setVideoNavigation(nullptr);
                    if(!ok)state=NativeBroadcast;
                    }
                    if(state!=smarttube::BroadcastState::Unknown){
                        auto choice=nativeEventPoster(api,presenter,controls,canvas,view,video,state,library.preferences,log);
                        if(choice==PosterAction::Retry){checkServer=true;continue;}
                        ok=choice==PosterAction::Back;if(!ok)allOk=false;
                        break;
                    }
                    if(ok)library.watched(video);
                    history.start(NativeHistoryPlaybackUrl,NativeHistoryWatchUrl,NativeAccessToken,NativeHistoryPositionUs,NativeHistoryPlayedUs,video.id,NativeHistoryDurationUs,NativeHistoryStartUs,activeTvVisitor(),NativePlaybackCompleted);log("native_ui_play_result id=%s ok=%d resume_us=%lld completed=%d",video.id.c_str(),ok,(long long)resume,NativePlaybackCompleted);
                    if(resume>=0)library.remember(video.id,static_cast<unsigned>(resume/1000));library.preferences.hdrEnabled=NativeHdrEnabled;library.preferences.endMode=static_cast<smarttube::EndMode>(NativeEndMode);
                    saved=library.save(libraryPath);if(!saved)log("native_ui_library_save_failed=1");
                    if(!ok || !NativeOpenChannel.empty())break;
                    bool manual=dialogs.navigation.destination!=SIZE_MAX;
                    size_t target=dialogs.navigation.nextAfterPlayback(view.selected,NativePlaybackCompleted,NativeEndMode);
                    if(target>=view.videos.size())break;
                    actions.finish();view.selected=target;video=view.videos[target];resume=0;
                    log("native_end_transition manual=%d mode=%u next_id=%s",manual,NativeEndMode,video.id.c_str());
                }if(!allOk)break;if(!ok)NativeVideoDescription.clear();
                if(!NativeOpenChannel.empty()){auto channelId=NativeOpenChannel;auto request=account.browse(channelId,"","EgZ2aWRlb3PyBgQKAjoA");NativeOpenChannel.clear();directory.reset();channelDue=0;channelImagesDirty=false;view.channelRail.clear();view.channelList=false;view.shelves.clear();view.videos.clear();view.heading=NativeFeatures.channelName;view.selected=0;catalog.reset(new NativeCatalogJob(log,request,false,0,channelId));view.busy=catalog->start();continue;}
                if(NativeLastVideoInfo.id==video.id)for(auto& item:view.videos)if(item.id==video.id){if(!NativeLastVideoInfo.title.empty())item.title=NativeLastVideoInfo.title;if(!NativeLastVideoInfo.channel.empty())item.channel=NativeLastVideoInfo.channel;if(!NativeLastVideoInfo.views.empty())item.views=NativeLastVideoInfo.views;if(!NativeLastVideoInfo.published.empty())item.published=NativeLastVideoInfo.published;NativeFeatures.apply(item);}
                actions.finish();if(!saved && !library.save(libraryPath))log("native_ui_library_save_failed=1");view.status=ok?"":NativePlaybackError.empty()?"Playback failed. Try again or choose a lower resolution.":NativePlaybackError;
                startThumbnails();if(!controls.readMenu(previous)){allOk=false;break;}
            }
        }
        if(accountRequested){history.finish();actions.finish();stopJobs();if(!nativeAccountScreen(account,canvas,presenter,controls,log)){allOk=false;break;}accountRequested=false;lastSearch.clear();NativeAccessToken.clear();resetTvPlaybackSession();NativeFeaturesVideoId.clear();view.accountImage=nativeAccountAvatar(account,api,log);view.linked=account.oauth.linked();view.accountName=account.profile.name;section(smarttube::Home,"");view.sidebar=true;if(!controls.readMenu(previous)){allOk=false;break;}}
        view.linked=account.oauth.linked();view.accountName=account.profile.name;view.description=view.selected<view.videos.size() && view.videos[view.selected].id==NativeLastVideoInfo.id?NativeVideoDescription:"";
        if(pressed)selectedAt=clockUs();uint64_t now=clockUs();if(now-lastDraw>=16667 || pressed){view.selectedSeconds=double(now-selectedAt)/1000000;view.sidebarExpansion=sidebarMotion.step(view.sidebar?1:0,double(now)/1000000);size_t activeRow=smarttube::selectedShelf(view.shelves,view.selected);view.verticalOffset=verticalMotion.step(!view.shelves.empty()?double(activeRow):view.channelList && !view.channelRail.empty()?double(view.selected/3):view.channelList?double(smarttube::resultFirst(view.selected,true)):view.shorts?double(view.selected/5):double(view.selected/smarttube::ResultColumns),double(now)/1000000);for(size_t row=0;row<view.shelves.size();++row){auto& shelf=view.shelves[row];size_t cursor=row==activeRow?view.selected-shelf.first:shelf.cursor;view.shelfOffsets[row]=shelfMotion[row].step(smarttube::carouselTarget(cursor,shelf.count,shelf.portrait?5:3),double(now)/1000000);}view.controlHint=view.channelList && !view.channelRail.empty()?"UP / DOWN Browse channels · RIGHT Videos · CROSS Play · LEFT Back":"D-pad Browse · CROSS Play · SQUARE Favorite · TRIANGLE Search · LEFT Menu · OPTIONS Exit";view.channelOffset=channelMotion.step(double(view.channelCursor>=7?view.channelCursor-6:0),double(now)/1000000);view.subtitle=std::to_string(quality)+"p maximum · Native VP9 · L1/R1 Category · SQUARE Favorite";
            if(!presenter.beginBetaUi(canvas)){allOk=false;break;}if(uiFrames<40)log("native_ui_frame_begin frame=%u images=%zu",uiFrames,view.thumbnails.size());view.contentHidden=settings;
            std::vector<std::string> settingRows;
            if(settings && !view.sidebar && settingsGroup>=0){
                const auto& prefs=library.preferences;auto on=[](bool value){return std::string(value?"On":"Off");};
                const std::string rows[]={(quality==2160?std::string("Highest available (up to 4K)"):"Maximum resolution: "+std::to_string(quality)+"p"),"SponsorBlock automatic skip: "+on(prefs.sponsorMute),"Skip categories: "+std::string(prefs.sponsorCategories==1?"Sponsors":prefs.sponsorCategories==13?"Sponsors, intros, outros":"All supported"),"Minimum segment: "+std::to_string(prefs.sponsorMinimum)+" seconds","Skip notices: "+on(prefs.sponsorNotices),"DeArrow: "+on(prefs.dearrow),"DeArrow titles: "+on(prefs.dearrowTitles),"DeArrow thumbnails: "+on(prefs.dearrowThumbnails),"Refresh Home videos","FPS fallback correction (24/30/60): "+on(prefs.fpsCorrection),"Community ratings (Return YouTube Dislike): "+on(prefs.communityMetrics),"Back","Video buffer: "+std::string(nativeBufferProfile(prefs.bufferLevel).name)+" (up to "+std::to_string(nativeBufferProfile(prefs.bufferLevel).seconds)+" seconds for regular videos)"};
                for(unsigned index:nativeSettingsRows(settingsGroup))settingRows.push_back(rows[index]);
            }
            int selectedSetting=settingsGroup<0?int(settingsCard):int(setting);
            if(typing)keyboard.sheetProgress=keyboardMotion.step(keyboard.editing?1:0,double(now)/1000000);
            if(sponsorPage)smarttube::drawSponsorPage(canvas);
            else if(!pstube_react::browse(canvas,view,settingsGroup,selectedSetting,settingRows,typing?&keyboard:nullptr)){
                if(typing)smarttube::drawKeyboard(canvas,keyboard);
                else smarttube::drawBrowse(canvas,view);
                if(!typing && settings && !view.sidebar){
                    if(settingsGroup<0)drawNativeSettingsCards(canvas,settingsCard);
                    else for(size_t i=0;i<settingRows.size();++i){
                        int y=260+int(i)*96;
                        canvas.roundedRect({360,y,1400,78},16,i==setting?0xff226bb5:0xff171717);
                        canvas.text(settingRows[i],385,y+20,26,0xffeef6ff,1320);
                    }
                }
            }
            if(exitPrompt.open())canvas.drawExitPrompt(exitPrompt.yesSelected());
            const uint64_t drawUs=clockUs()-now;
            renderTotalUs+=drawUs;renderPeakUs=std::max(renderPeakUs,drawUs);
            if(++renderSamples==300){
                log("react_ui_draw frames=%u mean_us=%llu max_us=%llu",renderSamples,
                    (unsigned long long)(renderTotalUs/renderSamples),(unsigned long long)renderPeakUs);
                renderTotalUs=renderPeakUs=renderSamples=0;
            }
            if(!presenter.finishBetaUi()){allOk=false;break;}
            lastDraw=now;if(uiFrames<40)log("native_ui_frame_end frame=%u",uiFrames);++uiFrames;}
        const auto elapsed=clockUs()-lastDraw;
        sceKernelUsleep(elapsed>=16667?500:std::min<uint64_t>(5000,16667-elapsed));
    }
    stopJobs();log("native_ui_exit ok=%d",allOk);return allOk;
}
}
