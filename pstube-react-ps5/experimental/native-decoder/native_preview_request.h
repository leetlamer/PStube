#pragma once
#include "storyboard_document.h"
namespace pstube_native {
// The request is driven only by the UI thread. No SSL/file access or response
// ownership handoff on a new worker while native video/audio resources are live.
class NativePreviewRequest {
    CURL* easy=nullptr;CURLM* multi=nullptr;curl_slist* headers=nullptr;bool completed=false;
    smarttube::Request request;Log log;StoryboardDocument document;
    static size_t write(char* bytes,size_t size,size_t count,void* opaque){auto& self=*static_cast<NativePreviewRequest*>(opaque);if(self.metadata)return StoryboardDocument::write(bytes,size,count,&self.document);if(size && count>SIZE_MAX/size)return 0;size_t n=size*count;if(self.body.size()>524288 || n>524288-self.body.size())return 0;self.body.append(bytes,n);return n;}
    // Only keep connections from completed image fetches within this dialog.
    // Easy handles, headers and response ownership always end with each request.
    void release(bool keepPool=false){
        if(multi && easy && curl_multi_remove_handle(multi,easy)!=CURLM_OK)keepPool=false;
        if(easy)curl_easy_cleanup(easy);
        curl_slist_free_all(headers);
        easy=nullptr;
        headers=nullptr;
        if(multi && !keepPool){curl_multi_cleanup(multi);multi=nullptr;}
    }
public:
    std::string body;bool ok=false,metadata=false;std::string url;
    explicit NativePreviewRequest(Log trace):log(trace){}
    NativePreviewRequest(const NativePreviewRequest&)=delete;
    NativePreviewRequest& operator=(const NativePreviewRequest&)=delete;
    bool busy()const{return easy && !completed;}
    bool ready()const{return completed;}
    bool start(const smarttube::Request& value,bool info){if(easy || info)finish();request=value;url=value.url;metadata=info;body.clear();ok=false;completed=false;document=StoryboardDocument{};
        easy=curl_easy_init();if(!multi)multi=curl_multi_init();if(!easy || !multi){release();return false;}console_curl_setup(easy);
        bool configured=true;auto option=[&](CURLoption key,auto value){configured=(curl_easy_setopt(easy,key,value)==CURLE_OK) && configured;};
        option(CURLOPT_URL,request.url.c_str());option(CURLOPT_USERAGENT,request.userAgent.c_str());option(CURLOPT_CAINFO,"/app0/fixtures/pstube-ca.pem");configured=nativeAccountFullTrust(easy)==CURLE_OK && configured;
        option(CURLOPT_SSL_VERIFYPEER,1L);option(CURLOPT_SSL_VERIFYHOST,2L);option(CURLOPT_PROTOCOLS_STR,"https");option(CURLOPT_FOLLOWLOCATION,0L);option(CURLOPT_PROXY,"");option(CURLOPT_NOSIGNAL,1L);option(CURLOPT_CONNECTTIMEOUT,3L);option(CURLOPT_TIMEOUT,4L);
        option(CURLOPT_WRITEFUNCTION,write);option(CURLOPT_WRITEDATA,this);option(CURLOPT_FAILONERROR,1L);
        auto append=[&](const std::string& text){auto* next=curl_slist_append(headers,text.c_str());if(!next)configured=false;else headers=next;};
        append("Accept: "+request.accept);append("Content-Type: "+request.contentType);if(!request.authorization.empty())append("Authorization: "+request.authorization);if(!request.clientNumber.empty())append("X-YouTube-Client-Name: "+request.clientNumber);if(!request.clientVersion.empty())append("X-YouTube-Client-Version: "+request.clientVersion);option(CURLOPT_HTTPHEADER,headers);
        if(!request.httpGet){option(CURLOPT_POSTFIELDS,request.body.c_str());option(CURLOPT_POSTFIELDSIZE_LARGE,static_cast<curl_off_t>(request.body.size()));}
        configured=configured && nativeNetwork(easy)==CURLE_OK;
        if(!configured || curl_multi_add_handle(multi,easy)!=CURLM_OK){release();return false;}log("native_seek_request begin=1 metadata=%d ui_thread=1",metadata);return true;}
    void pump(){if(!busy())return;int running=0;CURLMcode rc=curl_multi_perform(multi,&running);int remaining=0;CURLMsg* message=nullptr;CURLcode result=CURLE_FAILED_INIT;bool finished=rc!=CURLM_OK;
        while((message=curl_multi_info_read(multi,&remaining)))if(message->msg==CURLMSG_DONE){result=message->data.result;finished=true;}
        if(!finished)return;long status=0,verify=-1;curl_easy_getinfo(easy,CURLINFO_RESPONSE_CODE,&status);curl_easy_getinfo(easy,CURLINFO_SSL_VERIFYRESULT,&verify);ok=result==CURLE_OK && status==200 && verify==0;
        if(metadata){ok=ok && document.found && !document.exceeded;if(ok)body="{\"storyboards\":{\"playerStoryboardSpecRenderer\":"+document.object+"}}";}
        log("native_seek_request end=1 metadata=%d curl_rc=%d http=%ld tls_verify=%ld bytes=%zu ok=%d",metadata,int(result),status,verify,body.size(),ok);release(ok && !metadata);completed=true;}
    void joinReady(){completed=false;}
    void finish(){release();completed=false;}
    ~NativePreviewRequest(){finish();}
};
}
