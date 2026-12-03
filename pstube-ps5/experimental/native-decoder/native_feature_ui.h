#pragma once
namespace pstube_native {
// Network account actions run only after the active decoder/audio session closes.
class NativeFeatureUi {
    probe::BetaAccount& account;smarttube::Canvas& canvas;NativePresenter& presenter;NativeControls& controls;Log log;uint64_t (*clockUs)();
    bool paint(const std::string& title,const std::vector<std::string>& rows,size_t selected,const std::string& status){
        if(!presenter.beginBetaUi(canvas))return false;canvas.rect(0,0,1920,1080,0xff000000);canvas.text(title,170,90,40,0xffeef6ff,1600);size_t first=selected/9*9;
        for(size_t i=first;i<rows.size() && i<first+9;++i){int y=210+int(i-first)*76;canvas.roundedRect({170,y,1580,64},12,i==selected?0xff216fb3:0xff171717);canvas.text(rows[i],195,y+14,28,0xffeef6ff,1520);}
        canvas.text(status,170,930,25,0xff9db4cc,1580,2);canvas.text("UP / DOWN Choose    CROSS Select    CIRCLE Back",170,1020,23,0xff9db4cc,1580);return presenter.finishBetaUi();
    }
    int choose(const std::string& title,const std::vector<std::string>& rows,size_t initial=0){
        if(rows.empty())return -1;size_t selected=std::min(initial,rows.size()-1);uint32_t previous=0;if(!controls.readMenu(previous))return -1;uint64_t until=clockUs()+120000000;
        for(;;){if(!paint(title,rows,selected,"Playback resumes after closing this panel."))return -1;uint32_t buttons=0;if(!controls.readMenu(buttons))return -1;uint32_t pressed=buttons&~previous;previous=buttons;
            if(pressed&(PS5_PAD_BUTTON_CIRCLE|PS5_PAD_BUTTON_OPTIONS) || clockUs()>until)return -1;if(pressed)until=clockUs()+120000000;
            if(pressed&PS5_PAD_BUTTON_UP)selected=(selected+rows.size()-1)%rows.size();if(pressed&PS5_PAD_BUTTON_DOWN)selected=(selected+1)%rows.size();if(pressed&PS5_PAD_BUTTON_CROSS)return int(selected);sceKernelUsleep(15000);}
    }
    bool request(const std::string& endpoint,const std::string& fields,smarttube::Json& json){
        if(!account.refresh()){NativeFeatureStatus="Login to use this action";return false;}
        auto command=smarttube::featureRequest(endpoint,fields,"Bearer "+account.oauth.accessToken);command.userAgent=smarttube::tvUserAgent(0);std::string body,error;
        bool ok=ytFetch(command,body,log,nullptr,2*1024*1024,nullptr,nullptr,10) && smarttube::parseJson(body,json,error) && !json.get("error") && json.get("responseContext");NativeAccessToken=account.oauth.accessToken;
        log("native_account_video_action endpoint=%s accepted=%d",endpoint.c_str(),ok);if(!ok)NativeFeatureStatus="YouTube did not confirm this action. Please retry.";return ok;
    }
public:
    NativeFeatureUi(probe::BetaAccount& a,smarttube::Canvas& c,NativePresenter& p,NativeControls& input,Log trace,uint64_t (*timer)()):account(a),canvas(c),presenter(p),controls(input),log(trace),clockUs(timer){}
    static int action(void* context,unsigned selected){return static_cast<NativeFeatureUi*>(context)->run(selected);}
    int run(unsigned selected){
        NativeFeatureStatus.clear();if(!paint("Video options",{},0,"Loading..."))return -1;const auto id=smarttube::quoteJson(presenter.playerVideoId());smarttube::Json reply;
        if(selected==5 || selected==6){int target=selected==5?1:-1;bool remove=NativeFeatures.reaction==target;const char* endpoint=selected==5?(remove?"like/removelike":"like/like"):(remove?"like/removedislike":"like/dislike");
            if(request(endpoint,"\"target\":{\"videoId\":"+id+"}",reply)){NativeFeatures.reaction=remove?0:target;NativeFeatureStatus=remove?"Rating removed":target==1?"Liked":"Disliked";}}
        else if(selected==7){if(NativeFeatures.channelId.empty())NativeFeatureStatus="Channel details unavailable";else{NativeOpenChannel=NativeFeatures.channelId;return 1;}}
        else if(selected==8){
            if(NativeFeatures.tracks.empty()){for(unsigned attempt=0;attempt<2 && NativeFeatures.tracks.empty();++attempt){auto req=smarttube::playerRequest(presenter.playerVideoId(),attempt?"WEB":"TVHTML5",attempt?"2.20260917.01.00":"7.20260901.15.00");req.clientNumber=attempt?"1":"7";req.userAgent=attempt?"Mozilla/5.0":smarttube::tvUserAgent(0);if(!attempt && !NativeAccessToken.empty())req.authorization="Bearer "+NativeAccessToken;std::string body,error;smarttube::Json json;if(ytFetch(req,body,log,nullptr,1024*1024,nullptr,nullptr,5) && smarttube::parseJson(body,json,error))NativeFeatures.player(json);}}
            std::vector<std::string> labels{"Off"};for(const auto& track:NativeFeatures.tracks)labels.push_back(track.label.empty()?track.language:track.label);
            if(labels.size()==1)NativeFeatureStatus="No caption tracks were returned for this video";
            else{int picked=choose("Closed captions",labels,size_t(NativeCaptionIndex+1));if(picked>=0){NativeCaptions.clear();NativeCaptionIndex=-1;if(picked){auto track=NativeFeatures.tracks[size_t(picked-1)];smarttube::Request req;req.httpGet=true;req.url=track.url;req.userAgent=smarttube::tvUserAgent(0);auto at=req.url.find("&fmt=");if(at!=std::string::npos){auto end=req.url.find('&',at+1);req.url.erase(at,end==std::string::npos?end:end-at);}req.url+="&fmt=json3";std::string body,error;smarttube::Json json;if(ytFetch(req,body,log,nullptr,2*1024*1024,nullptr,nullptr,8) && smarttube::parseJson(body,json,error))NativeCaptions=smarttube::captionCues(json);if(!NativeCaptions.empty())NativeCaptionIndex=picked-1;NativeFeatureStatus=NativeCaptions.empty()?"Caption download unavailable":track.label;}else NativeFeatureStatus="Captions off";}}
        }
        else if(selected==9){if(request("playlist/get_add_to_playlist","\"videoIds\":["+id+"]",reply)){auto lists=smarttube::editablePlaylists(reply);std::vector<std::string> labels;for(const auto& list:lists)labels.push_back((list.contains?"Saved · ":"")+list.title);
                if(labels.empty())NativeFeatureStatus="No editable playlists returned for this account";else{int chosen=choose("Add to playlist",labels);if(chosen>=0){const auto list=lists[size_t(chosen)];if(list.contains)NativeFeatureStatus="Already in "+list.title;else if(request("browse/edit_playlist","\"playlistId\":"+smarttube::quoteJson(list.id)+",\"actions\":[{\"addedVideoId\":"+id+",\"action\":\"ACTION_ADD_VIDEO\"}]",reply))NativeFeatureStatus="Added to "+list.title;}}}}
        else if(selected==10){if(NativeFeatures.channelId.empty())NativeFeatureStatus="Channel details unavailable";else if(request(NativeFeatures.subscribed?"subscription/unsubscribe":"subscription/subscribe","\"channelIds\":["+smarttube::quoteJson(NativeFeatures.channelId)+"],\"params\":\"\"",reply)){NativeFeatures.subscribed=!NativeFeatures.subscribed;NativeFeatureStatus=NativeFeatures.subscribed?"Subscribed":"Subscription removed";}}
        log("native_feature_result control=%u captions=%zu channel=%d",selected,NativeCaptions.size(),!NativeFeatures.channelId.empty());NativeFeatures.apply(NativeLastVideoInfo);return 0;
    }
};
}
