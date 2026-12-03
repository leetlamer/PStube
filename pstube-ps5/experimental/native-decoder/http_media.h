#pragma once
#include "http_stream.h"
#include "fixture_http_server.h"
#ifndef PSTUBE_HTTP_HOST
extern "C" int sceNetInit();
#endif
namespace pstube_native {
inline bool playHttp(DecoderApi& api,NativePresenter& presenter,Log log,uint64_t (*clockUs)(),const char* fixture="/app0/fixtures/av-1080.webm") {
#ifndef PSTUBE_HTTP_HOST
    auto volatile init=&sceNetInit;if(!init){log("http_net_import_missing=1");return false;}
    int netRc=init();log("http_net_init rc=0x%08x",(unsigned)netRc);
#endif
    log("http_stage=enter_curl_global_init");CURLcode curlInit=curl_global_init(CURL_GLOBAL_DEFAULT);log("http_stage=curl_global_init rc=%d",static_cast<int>(curlInit));if(curlInit!=CURLE_OK)return false;
    bool ok=false;
    {
        FixtureHttpServer server(log,fixture);ok=server.start();char url[256];snprintf(url,sizeof(url),"http://127.0.0.1:%u/fixture.webm",server.port());
        if(ok){HttpStream cancelTest(log,clockUs);ok=cancelTest.start(url);uint8_t bytes[65536];if(ok)ok=cancelTest.read(bytes,sizeof(bytes))>0;
            uint64_t before=clockUs();cancelTest.finish(true);uint64_t elapsed=clockUs()-before;log("http_cancel_test ok=%d cancel_us=%llu",ok && elapsed<5000000,(unsigned long long)elapsed);ok=ok && elapsed<5000000;}
        if(ok){HttpStream stream(log,clockUs);ok=stream.start(url);uint8_t* bytes=static_cast<uint8_t*>(av_malloc(65536));
            AVIOContext* io=bytes?avio_alloc_context(bytes,65536,0,&stream,HttpStream::avRead,nullptr,HttpStream::avSeek):nullptr;
            if(io)io->seekable=0;
            if(ok && io)ok=playBuffered(api,presenter,log,clockUs,fixture,io);else ok=false;
            if(io){av_freep(&io->buffer);avio_context_free(&io);}else av_free(bytes);
            bool transferOk=stream.finish(!ok);ok=ok && transferOk;
        }
        server.finish();
    }
    curl_global_cleanup();log("http_media_result ok=%d transport=loopback_http network_remote=0",ok);return ok;
}
}
