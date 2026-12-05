#include "native_service_state.h"
#include <atomic>
#include <curl/curl.h>
#include <pthread.h>
#include <time.h>
#include <unistd.h>
#include <cassert>
#include <cstdio>
namespace pstube_native {
using Log=void(*)(const char*,...);std::string NativeAccessToken,NativeTvVisitor;static std::atomic<unsigned> calls{0};static std::atomic<bool> reject{false};
uint64_t timer(){timespec t{};clock_gettime(CLOCK_MONOTONIC,&t);return uint64_t(t.tv_sec)*1000000+t.tv_nsec/1000;}void quiet(const char*,...){}
bool ytFetch(const smarttube::Request& request,std::string& body,Log,std::atomic<bool>* cancel=nullptr,size_t limit=1024*1024,curl_write_callback writer=nullptr,void* context=nullptr,long=25){++calls;for(unsigned i=0;i<20;++i){if(cancel && cancel->load())return false;usleep(1000);}if(reject.load())return false;std::string result;
 if(request.httpGet){assert(request.authorization.empty());result=R"({"events":[{"tStartMs":1000,"dDurationMs":2000,"segs":[{"utf8":"Caption with } and [ braces"}]}]})";}
 else if(request.url.find("/player")!=std::string::npos){result=R"({"captions":{"playerCaptionsTracklistRenderer":{"captionTracks":[{"baseUrl":"https://www.youtube.com/api/timedtext?v=abcdefghijk","languageCode":"en","name":{"simpleText":"English"}}]}}})";}
 else if(request.url.find("/next")!=std::string::npos){result=R"({"commentRenderer":{"commentId":"comment-one","authorText":{"simpleText":"Viewer"},"contentText":{"simpleText":"A readable comment"},"voteCount":{"simpleText":"3"},"isLiked":false,"actionButtons":{"commentActionButtonsRenderer":{"likeButton":{"toggleButtonRenderer":{"defaultServiceEndpoint":{"performCommentActionEndpoint":{"actions":["comment-like"]}},"toggledServiceEndpoint":{"performCommentActionEndpoint":{"actions":["comment-unlike"]}}}}}}}})";}
 else{assert(request.url.find("removedislike")==std::string::npos);assert(request.authorization=="Bearer host-token");result=R"({"responseContext":{}})";}
 if(result.size()>limit)return false;for(char& byte:result){if(cancel && cancel->load())return false;if(writer){if(writer(&byte,1,1,context)!=1)return false;}else body+=byte;}return true;}
}
#include "native_async_actions.h"
int main(){using namespace pstube_native;assert(nativeWorkerAttributes.prepare());
 const std::string json=R"({"wireMagic":"pb3","events":[{"tStartMs":500,"dDurationMs":1000,"segs":[{"utf8":"hello \"world\""}]},{"tStartMs":2000,"dDurationMs":500,"segs":[{"utf8":"next"}]}]})";
 for(size_t chunk:{1u,7u,1024u}){CaptionStream parser;for(size_t at=0;at<json.size();at+=chunk)assert(parser.append(json.data()+at,std::min(chunk,json.size()-at))==std::min(chunk,json.size()-at));assert(parser.finish() && parser.cues.size()==2 && smarttube::captionAt(parser.cues,600)=="hello \"world\"");}
 CaptionStream bad;std::string huge="{\"events\":[{\"text\":\""+std::string(17000,'x');assert(bad.append(huge.data(),huge.size())==0 && bad.failed);
 NativeAccessToken="host-token";NativeFeaturesVideoId="abcdefghijk";NativeFeatures.channelId="UCcreator";NativeAsyncActions actions(quiet,timer);unsigned ticks=0;uint64_t maxPoll=0;
 auto wait=[&](const auto& completed){uint64_t until=timer()+2000000;while(!completed() && timer()<until){auto begin=timer();actions.poll();maxPoll=std::max(maxPoll,timer()-begin);++ticks;usleep(1000);}assert(completed());};
 assert(actions.queue(5));assert(NativeFeatures.reaction==0);wait([]{return NativeFeatures.reaction==1;});assert(NativeFeatureStatus=="Liked");
 assert(actions.queue(6));wait([]{return NativeFeatures.reaction==-1;});assert(NativeFeatureStatus=="Disliked");
 assert(actions.queue(6));wait([]{return NativeFeatures.reaction==0;});assert(actions.queue(6));wait([]{return NativeFeatures.reaction==-1;});
 assert(actions.queue(10));wait([]{return NativeFeatures.subscribed;});
 assert(actions.queue(14));wait([]{return NativeComments.size()==1;});assert(NativeComments[0].id=="comment-one" && NativeComments[0].likeAction=="comment-like");
 assert(actions.queue(15));wait([]{return NativeComments[0].liked;});assert(NativeFeatures.reaction==-1);assert(actions.queue(15));wait([]{return !NativeComments[0].liked;});
 assert(actions.queue(8));wait([]{return NativeCaptionIndex==0;});assert(NativeCaptions.size()==1 && smarttube::captionAt(NativeCaptions,1500)=="Caption with } and [ braces");
 assert(actions.queue(8));wait([]{return NativeCaptionIndex==-1;});assert(NativeCaptions.empty());
 reject=true;assert(actions.queue(5));wait([]{return NativeFeatureStatus=="Action not confirmed. Please retry.";});assert(NativeFeatures.reaction==-1);reject=false;
 assert(actions.queue(5));NativeFeaturesVideoId="12345678901";usleep(30000);actions.poll();assert(NativeFeatures.reaction==-1);
 uint64_t staleDeadline=timer()+2000000;while(!actions.queue(10)){assert(timer()<staleDeadline);usleep(1000);}assert(NativeFeatures.reaction==-1);uint64_t begin=timer();actions.finish();assert(timer()-begin<100000 && ticks>50 && maxPoll<20000);
 printf("PASS: nonblocking ratings/subscribe/CC (%u playback ticks), streamed captions, failed action rollback, stale result rejection and cancellation\n",ticks);
}
