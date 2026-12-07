#pragma once
#include "feature_stream.h"
#include "native_worker_attributes.h"
#include "caption_stream.h"
namespace pstube_native {
// Only immutable request snapshots cross to the worker. Results are applied by
// the playback thread after acquire/join; UI, decoder and account stay untouched.
class NativeAsyncActions {
    Log log;uint64_t (*clockUs)();pthread_t thread{};bool started=false;std::atomic<bool> cancel{false},done{false};
    struct Result{unsigned action=0;smarttube::Video counts;std::string id,token,status;smarttube::PlayerFeatures features;std::vector<smarttube::CaptionCue> captions;std::vector<NativeComment> comments;std::string continuation,visitor;unsigned commentIndex=0;int captionIndex=-1;bool accepted=false;};Result result;
    static void* entry(void* p){static_cast<NativeAsyncActions*>(p)->work();return nullptr;}
    void work(){auto& r=result;bool ok=false;
        if(r.action==11){
            r.counts.id=r.id;
            r.accepted=nativeCommunityMetrics(r.counts,log,&cancel);
        }else if(r.action==14 || r.action==16){NativeCommentPage page;std::string continuation=r.action==16?r.continuation:r.features.commentsToken;
            auto fetch=[&](const std::string& fields){auto request=smarttube::featureRequest("next",fields,r.token.empty()?"":"Bearer "+r.token);request.userAgent=smarttube::tvUserAgent(0);request.visitorData=r.visitor;FeatureStream parser;parser.setObjectSink(NativeCommentPage::collect,&page);std::string unused;bool fetched=ytFetch(request,unused,log,&cancel,FeatureStream::WireLimit,FeatureStream::write,&parser,6) && parser.finish();if(continuation.empty())continuation=parser.features.commentsToken;return fetched;};
            if(continuation.empty())ok=fetch("\"videoId\":"+smarttube::quoteJson(r.id));else ok=true;
            if(ok && page.comments.empty() && !continuation.empty() && !cancel.load()){page.continuation.clear();ok=fetch("\"continuation\":"+smarttube::quoteJson(continuation));}
            r.comments=std::move(page.comments);r.continuation=page.continuation;r.accepted=ok;r.status=!ok?"Could not load comments. Select Comments to retry.":r.comments.empty()?"Comments disabled or unavailable":"Browse comments";log("native_comments_load ok=%d count=%zu more=%d",ok,r.comments.size(),!r.continuation.empty());
        }else if(r.action==15){if(r.token.empty())r.status="Login to like comments";else if(r.commentIndex<r.comments.size()){auto& comment=r.comments[r.commentIndex];auto action=comment.liked?comment.unlikeAction:comment.likeAction;if(action.empty())r.status="This comment has no available like action";else{auto request=smarttube::featureRequest("comment/perform_comment_action","\"actions\":["+smarttube::quoteJson(action)+"]","Bearer "+r.token);request.userAgent=smarttube::tvUserAgent(0);request.visitorData=r.visitor;std::string body,error;smarttube::Json json;r.accepted=ytFetch(request,body,log,&cancel,262144,nullptr,nullptr,6) && smarttube::parseJson(body,json,error) && !json.get("error") && json.get("responseContext");if(r.accepted)comment.liked=!comment.liked;log("native_comment_action accepted=%d liked=%d index=%u",r.accepted,comment.liked,r.commentIndex);r.status=r.accepted?(comment.liked?"Comment liked":"Comment like removed"):"Comment action not confirmed. Please retry.";}}}
        else if(r.action==8){
            if(r.captionIndex>=0){r.captions.clear();r.captionIndex=-1;r.status="Captions off";r.accepted=true;done=true;return;}
            if(r.features.tracks.empty())for(unsigned attempt=0;attempt<2 && r.features.tracks.empty() && !cancel.load();++attempt){auto request=smarttube::playerRequest(r.id,attempt?"WEB":"TVHTML5",attempt?"2.20260917.01.00":"7.20260901.15.00");request.clientNumber=attempt?"1":"7";request.userAgent=attempt?"Mozilla/5.0":smarttube::tvUserAgent(0);if(!attempt && !r.token.empty())request.authorization="Bearer "+r.token;FeatureStream parser;std::string unused;if(ytFetch(request,unused,log,&cancel,FeatureStream::WireLimit,FeatureStream::write,&parser,5) && parser.finish())r.features.tracks=std::move(parser.features.tracks);}
            if(r.features.tracks.empty())r.status="No caption tracks available";
            else{size_t selected=0;for(size_t i=0;i<r.features.tracks.size();++i)if(r.features.tracks[i].language=="en"){selected=i;break;}auto track=r.features.tracks[selected];smarttube::Request request;request.httpGet=true;request.url=track.url;request.userAgent=smarttube::tvUserAgent(0);auto at=request.url.find("&fmt=");if(at!=std::string::npos){auto end=request.url.find('&',at+1);request.url.erase(at,end==std::string::npos?end:end-at);}request.url+="&fmt=json3";CaptionStream parser;std::string unused;
                ok=ytFetch(request,unused,log,&cancel,2*1024*1024,CaptionStream::write,&parser,8) && parser.finish() && !parser.cues.empty();if(ok){r.captions=std::move(parser.cues);r.captionIndex=int(selected);r.status="CC: "+track.label;}else r.status="Captions unavailable from this source";r.accepted=ok;}
        }else if(r.token.empty()){r.status="Login to use this action";}
        else{std::string endpoint,fields;if(r.action==5 || r.action==6){int target=r.action==5?1:-1;bool remove=r.features.reaction==target;endpoint=r.action==5?(remove?"like/removelike":"like/like"):(remove?"like/removelike":"like/dislike");fields="\"target\":{\"videoId\":"+smarttube::quoteJson(r.id)+"}";r.features.reaction=remove?0:target;r.status=remove?"Rating removed":target==1?"Liked":"Disliked";}
            else if(r.action==10){if(r.features.channelId.empty()){r.status="Channel details unavailable";done=true;return;}endpoint=r.features.subscribed?"subscription/unsubscribe":"subscription/subscribe";fields="\"channelIds\":["+smarttube::quoteJson(r.features.channelId)+"],\"params\":\"\"";r.features.subscribed=!r.features.subscribed;r.status=r.features.subscribed?"Subscribed":"Subscription removed";}
            if(!endpoint.empty()){auto request=smarttube::featureRequest(endpoint,fields,"Bearer "+r.token);request.userAgent=smarttube::tvUserAgent(0);request.visitorData=r.visitor;std::string body,error;smarttube::Json json;ok=ytFetch(request,body,log,&cancel,2*1024*1024,nullptr,nullptr,8) && smarttube::parseJson(body,json,error) && !json.get("error") && json.get("responseContext");r.accepted=ok;if(!ok)r.status="Action not confirmed. Please retry.";log("native_async_account_action endpoint=%s accepted=%d",endpoint.c_str(),ok);}
        }
        done=true;
    }
public:
    NativeAsyncActions(Log trace,uint64_t (*timer)()):log(trace),clockUs(timer){}
    bool queue(unsigned action){poll();if(started){if(action==11)return false;NativeFeatureStatus="Updating...";NativeToastUntil=clockUs()+3000000;return false;}if(action!=5 && action!=6 && action!=8 && action!=10 && action!=11 && action!=14 && action!=15 && action!=16)return false;
        log("native_async_action_queue action=%u authenticated=%d channel_available=%d",action,!NativeAccessToken.empty(),!NativeFeatures.channelId.empty());cancel=false;done=false;result={};result.action=action;result.id=NativeFeaturesVideoId;result.token=NativeAccessToken;result.features=NativeFeatures;result.captionIndex=NativeCaptionIndex;result.visitor=NativeTvVisitor;result.commentIndex=NativeCommentSelected;if(action==15)result.comments=NativeComments;if(action==16)result.continuation=NativeCommentsContinuation;
        const auto* attr=nativeWorkerAttributes.get();int rc=attr?pthread_create(&thread,attr,entry,this):ENOMEM;started=!rc;if(action==11)return started;NativeFeatureStatus=started?"Updating...":"Could not start action";if(action==14 || action==16)++NativeCommentRevision;if(action==14 || action==16)NativeCommentsStatus=started?"Loading comments...":"Could not load comments";NativeToastUntil=clockUs()+3000000;NativeFeatureUiDirty=true;return started;}
    void poll(){if(!started || !done.load())return;pthread_join(thread,nullptr);started=false;auto& r=result;if(!cancel.load() && r.id==NativeFeaturesVideoId){
            if(r.action==11){
                if(NativeFeatures.likes.empty())NativeFeatures.likes=r.counts.likes;
                if(NativeFeatures.dislikes.empty())NativeFeatures.dislikes=r.counts.dislikes;
                if(NativeFeatures.views.empty())NativeFeatures.views=r.counts.views;
                NativeFeatureUiDirty=true;result={};return;
            }
            if(r.action==14 || r.action==16){++NativeCommentRevision;if(r.accepted){if(r.action==14){NativeComments=std::move(r.comments);NativeCommentSelected=0;}else for(auto& item:r.comments){bool duplicate=false;for(const auto& old:NativeComments)if(!item.id.empty() && old.id==item.id)duplicate=true;if(!duplicate && NativeComments.size()<128)NativeComments.push_back(std::move(item));}NativeCommentsContinuation=NativeComments.size()<128?r.continuation:std::string();NativeCommentsVideoId=r.id;}NativeCommentsStatus=r.status;}
            else if(r.action==15){if(r.accepted && r.commentIndex<NativeComments.size() && r.commentIndex<r.comments.size() && NativeComments[r.commentIndex].id==r.comments[r.commentIndex].id)NativeComments[r.commentIndex].liked=r.comments[r.commentIndex].liked;NativeCommentsStatus=r.status;}
            else if(r.accepted){if(r.action==8){NativeFeatures.tracks=std::move(r.features.tracks);NativeCaptionIndex=r.captionIndex;NativeCaptions=std::move(r.captions);}else if(r.action==10)NativeFeatures.subscribed=r.features.subscribed;else NativeFeatures.reaction=r.features.reaction;}NativeFeatureStatus=r.status;NativeFeatureUiDirty=true;NativeToastUntil=clockUs()+3500000;log("native_async_action_result action=%u accepted=%d restart=0 captions=%zu",r.action,r.accepted,NativeCaptions.size());}result={};}
    static bool enqueue(void* p,unsigned action){return static_cast<NativeAsyncActions*>(p)->queue(action);}
    static void collect(void* p){static_cast<NativeAsyncActions*>(p)->poll();}
    void finish(){cancel=true;if(started){pthread_join(thread,nullptr);started=false;}result={};}
    ~NativeAsyncActions(){finish();}
};
}
