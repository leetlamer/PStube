#pragma once
#include "../../src/player_features.h"
#include <atomic>
#include <pthread.h>
#include "catalog_stream.h"
#include "feature_stream.h"
#include "../../src/card_progress.h"
namespace pstube_native {
class NativeCatalogJob {
    pthread_t worker{};bool started=false;Log log;unsigned category;std::string query,channelHome;smarttube::Request custom;bool useCustom=false,shelfMode=false;unsigned catalogKind=0;
    bool loadUploads(const smarttube::Request& origin){
        if(channelHome.size()!=24 || channelHome.compare(0,2,"UC")!=0 || cancel.load())return false;
        // The uploads playlist carries publication order across continuation pages.
        auto request=smarttube::featureRequest("browse","\"browseId\":"+smarttube::quoteJson("VLUU"+channelHome.substr(2)),origin.authorization);
        request.userAgent=origin.userAgent;
        CatalogStream page(log,1000);
        std::string unused;
        bool ok=ytFetch(request,unused,log,&cancel,CatalogStream::WireLimit,CatalogStream::write,&page,8)
            && page.finish() && !page.videos.empty() && !cancel.load();
        log("native_channel_uploads loaded=%d count=%zu continuation=%d",ok,page.videos.size(),!page.continuation.empty());
        if(ok){
            videos=std::move(page.videos);
            continuation=std::move(page.continuation);
            executed=std::move(request);
        }
        return ok;
    }
    static void* entry(void* context){auto& self=*static_cast<NativeCatalogJob*>(context);self.log("native_catalog_stage stage=worker_entry stack_bytes=1048576");
        const char* queries[]={"4K 60fps nature documentary","4K music video","4K 60fps gaming gameplay"};
        auto request=smarttube::searchRequest((self.query.empty()?queries[self.category]:self.query),"TVHTML5","7.20260901.15.00");request.clientNumber="7";if(self.query=="#shorts"){request=smarttube::searchRequest("#shorts","WEB","2.20260917.01.00");request.clientNumber="1";}
        request.userAgent=smarttube::anonymousPlayerRequest("aqz-KE-bpKQ",0,"").userAgent;if(self.useCustom)request=self.custom;
        self.log("native_catalog_stage stage=request_built request_bytes=%zu",request.body.size());
        std::string unused;
        bool ok=self.loadUploads(request);
        if(!ok && !self.cancel.load()){
            CatalogStream parser(self.log,1000,self.shelfMode,self.catalogKind);
            bool fetched=ytFetch(request,unused,self.log,&self.cancel,CatalogStream::WireLimit,CatalogStream::write,&parser);
            bool complete=fetched && parser.finish() && !self.cancel.load();
            self.log("native_catalog_stream_result fetched=%d complete=%d bytes=%zu retained_max=%zu objects=%u oversized_objects=%u parse_failures=%u response_oversized=%d",fetched,complete,parser.received,parser.maxRetained,parser.objects,parser.oversizedObjects,parser.parseFailures,parser.exceeded);
            self.executed=request;self.continuation=parser.continuation;self.shelves=std::move(parser.shelves);self.videos=std::move(parser.videos);ok=complete;
        }
        if(self.videos.empty() && self.useCustom && self.custom.body.find("FEtopics_live")!=std::string::npos && !self.cancel.load()){
            auto live=smarttube::searchRequest("live","TVHTML5","7.20260901.15.00");live.clientNumber="7";auto at=live.body.rfind('}');if(at!=std::string::npos)live.body.insert(at,",\"params\":\"EgJAAQ%3D%3D\"");CatalogStream fallback(self.log,96,true);unused.clear();ok=ytFetch(live,unused,self.log,&self.cancel,CatalogStream::WireLimit,CatalogStream::write,&fallback) && fallback.finish();self.videos=std::move(fallback.videos);self.shelves=std::move(fallback.shelves);self.log("native_live_catalog_fallback ok=%d count=%zu",ok,self.videos.size());}
        if(self.videos.empty() && self.channelHome.compare(0,2,"UC")!=0)self.channelHome.clear();
        if(!self.channelHome.empty() && self.channelHome.compare(0,2,"UC")!=0 && !self.videos.empty() && !self.cancel.load()){
            auto identity=smarttube::featureRequest("next","\"videoId\":"+smarttube::quoteJson(self.videos.front().id),request.authorization);identity.userAgent=request.userAgent;FeatureStream metadata;unused.clear();
            bool identified=ytFetch(identity,unused,self.log,&self.cancel,FeatureStream::WireLimit,FeatureStream::write,&metadata,6) && metadata.finish() && metadata.features.channelId.compare(0,2,"UC")==0;
            self.log("native_channel_identity subscription_feed=1 resolved=%d",identified);self.channelHome=identified?metadata.features.channelId:std::string();
            if(identified && self.loadUploads(request))ok=true;
        }
        if(!self.channelHome.empty() && !self.cancel.load()){
            auto home=smarttube::featureRequest("browse","\"browseId\":"+smarttube::quoteJson(self.channelHome),request.authorization);home.userAgent=request.userAgent;
            CatalogStream live(self.log,200);unused.clear();bool loaded=ytFetch(home,unused,self.log,&self.cancel,CatalogStream::WireLimit,CatalogStream::write,&live,8) && live.finish();
            if(loaded){smarttube::prependCurrentLive(self.videos,live.videos);if(!self.videos.empty() && self.videos[0].badge=="LIVE")ok=true;}
            self.log("native_channel_live_home fetched=%d candidates=%zu first_live=%d",loaded,live.videos.size(),!self.videos.empty() && self.videos[0].badge=="LIVE");
            if((self.videos.empty() || self.videos[0].badge!="LIVE") && !self.cancel.load()){
                // MediaServiceCore browse/v2 BrowseApiHelper.CHANNEL_LIVE.
                auto streams=smarttube::featureRequest("browse","\"browseId\":"+smarttube::quoteJson(self.channelHome)+",\"params\":\"EgdzdHJlYW1z8gYECgJ6AA%3D%3D\"",request.authorization);streams.authorization.clear();streams.clientNumber="1";streams.clientVersion="2.20260917.01.00";streams.userAgent="Mozilla/5.0";streams.body=R"({"context":{"client":{"clientName":"WEB","clientVersion":"2.20260917.01.00","hl":"en","gl":"US"}},"browseId":)"+smarttube::quoteJson(self.channelHome)+R"(,"params":"EgdzdHJlYW1z8gYECgJ6AA%3D%3D"})";
                CatalogStream current(self.log,200);unused.clear();bool fetched=ytFetch(streams,unused,self.log,&self.cancel,CatalogStream::WireLimit,CatalogStream::write,&current,8) && current.finish();
                if(fetched){smarttube::prependCurrentLive(self.videos,current.videos);if(!self.videos.empty() && self.videos[0].badge=="LIVE")ok=true;}
                self.log("native_channel_live_tab fetched=%d candidates=%zu first_live=%d",fetched,current.videos.size(),!self.videos.empty() && self.videos[0].badge=="LIVE");
            }

        }
        self.success=ok && !self.videos.empty();self.log("native_catalog_result ok=%d count=%u cancelled=%d",self.success,static_cast<unsigned>(self.videos.size()),self.cancel.load());self.done.store(true);return nullptr;
    }
public:
    std::atomic<bool> cancel{false},done{false};smarttube::Request executed;std::string continuation;
    smarttube::Request nextRequest(const std::string& token)const{auto next=executed;auto at=next.body.rfind('}');if(at!=std::string::npos)next.body.insert(at,",\"continuation\":"+smarttube::quoteJson(token));return next;}
    bool success=false;std::vector<smarttube::Video> videos;std::vector<smarttube::Shelf> shelves;
    explicit NativeCatalogJob(Log logger,unsigned selectedCategory=0):log(logger),category(selectedCategory%3){}
    NativeCatalogJob(Log logger,const std::string& text):log(logger),category(0),query(text.substr(0,128)){}
    NativeCatalogJob(Log logger,const smarttube::Request& request,bool rows=false,unsigned kind=0,const std::string& channel=""):log(logger),category(0),channelHome(channel),custom(request),useCustom(true),shelfMode(rows),catalogKind(kind){}
    ~NativeCatalogJob(){finish();}
    bool start(){pthread_attr_t attr;int rc=pthread_attr_init(&attr);if(!rc){rc=pthread_attr_setstacksize(&attr,1024*1024);if(!rc)rc=pthread_create(&worker,&attr,entry,this);pthread_attr_destroy(&attr);}started=rc==0;log("native_catalog_start rc=%d",rc);return started;}
    bool finish(){cancel.store(true);if(!started)return true;int rc=pthread_join(worker,nullptr);started=false;return rc==0;}
};
#ifndef PSTUBE_CATALOG_JOB_HOST
inline bool pickNativeVideo(NativePresenter& presenter,NativeControls& controls,char (&videoId)[12],bool& changed,Log log,uint64_t (*clockUs)()){
    changed=false;unsigned category=0;
    for(;;){NativeCatalogJob job(log,category);std::vector<smarttube::Video> empty;
        if(!presenter.catalogMenu(empty,0,true,false,category) || !job.start())return false;
        log("native_catalog_category index=%u",category);
        uint32_t previous=0;if(!controls.readMenu(previous))return false;unsigned selected=0;bool rendered=false,switchCategory=false;uint64_t until=clockUs()+120000000;
        while(clockUs()<until){bool ready=job.done.load();if(ready && !rendered){if(!presenter.catalogMenu(job.videos,selected,false,!job.success,category))return false;rendered=true;}
            uint32_t buttons=0;if(!controls.readMenu(buttons))return false;uint32_t pressed=buttons&~previous;previous=buttons;if(pressed)until=clockUs()+120000000;
            if(pressed&(PS5_PAD_BUTTON_CIRCLE|PS5_PAD_BUTTON_OPTIONS))return job.finish();
            if(pressed&(PS5_PAD_BUTTON_L1|PS5_PAD_BUTTON_R1)){category=(category+((pressed&PS5_PAD_BUTTON_R1)?1:2))%3;switchCategory=true;break;}
            if(ready && job.success){bool redraw=false;if(pressed&PS5_PAD_BUTTON_DOWN){selected=(selected+1)%job.videos.size();redraw=true;}if(pressed&PS5_PAD_BUTTON_UP){selected=(selected+job.videos.size()-1)%job.videos.size();redraw=true;}
                if(pressed&PS5_PAD_BUTTON_CROSS){memcpy(videoId,job.videos[selected].id.c_str(),12);changed=true;log("native_catalog_selected id=%s category=%u",videoId,category);return job.finish();}
                if(redraw && !presenter.catalogMenu(job.videos,selected,false,false,category))return false;}
            if(sceKernelUsleep(5000))return false;
        }
        if(!job.finish())return false;if(switchCategory)continue;log("native_catalog_idle_exit=1");return true;
    }
}
#endif
}
