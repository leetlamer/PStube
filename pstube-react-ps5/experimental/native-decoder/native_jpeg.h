#pragma once
#include "../../src/shared/app_ui.h"
#include <cstring>
#include "../../src/shared/photo_sampling.h"
extern "C" {
#include <libavcodec/avcodec.h>
#include <libavutil/pixfmt.h>
}
namespace pstube_native {
inline std::shared_ptr<smarttube::Image> decodeNativeJpeg(const char* bytes,size_t count,void (*log)(const char*,...)=nullptr,uint32_t* output=nullptr,size_t outputPixels=0,std::shared_ptr<void> owner={},smarttube::Rect region={},unsigned outputWidth=480,unsigned outputHeight=270,bool exactGeometry=false,unsigned cropPercent=100,bool wholeImage=false){
    if(!outputWidth || !outputHeight || outputWidth>1280 || outputHeight>1920 || size_t(outputWidth)*outputHeight>1280*1920)return {};
    if(cropPercent<80 || cropPercent>100)return {};
    const size_t outputCount=size_t(outputWidth)*outputHeight;
    if(!bytes || count<4 || count>512*1024 || uint8_t(bytes[0])!=0xff || uint8_t(bytes[1])!=0xd8)return {};
    struct Resources{AVCodecContext* codec=nullptr;AVPacket* packet=nullptr;AVFrame* frame=nullptr;~Resources(){av_frame_free(&frame);av_packet_free(&packet);avcodec_free_context(&codec);}} resources;
    const AVCodec* decoder=avcodec_find_decoder(AV_CODEC_ID_MJPEG);if(!decoder)return {};
    resources.codec=avcodec_alloc_context3(decoder);resources.packet=av_packet_alloc();resources.frame=av_frame_alloc();if(!resources.codec || !resources.packet || !resources.frame)return {};
    resources.codec->thread_count=1;resources.codec->max_pixels=1280*1920;resources.codec->err_recognition=AV_EF_CAREFUL|AV_EF_EXPLODE;
    int rc=avcodec_open2(resources.codec,decoder,nullptr);if(log)log("native_jpeg_open rc=%d bytes=%zu",rc,count);if(rc<0 || av_new_packet(resources.packet,static_cast<int>(count))<0)return {};
    memcpy(resources.packet->data,bytes,count);rc=avcodec_send_packet(resources.codec,resources.packet);if(log)log("native_jpeg_send rc=%d",rc);if(rc>=0)rc=avcodec_receive_frame(resources.codec,resources.frame);if(rc<0 && log){char error[128]{};av_strerror(rc,error,sizeof(error));log("native_jpeg_error rc=%d message=%s",rc,error);}
    auto& f=*resources.frame;if(log)log("native_jpeg_frame rc=%d width=%d height=%d format=%d",rc,f.width,f.height,f.format);
    if(rc<0 || f.width<1 || f.width>1280 || f.height<1 || f.height>1920 || (f.flags&AV_FRAME_FLAG_CORRUPT) || !f.data[0] || f.linesize[0]<f.width)return {};
    if(exactGeometry && (f.width!=int(outputWidth) || f.height!=int(outputHeight)))return {};
    int sx=0,sy=0;bool gray=false;
    switch(f.format){case AV_PIX_FMT_YUVJ420P:sx=1;sy=1;break;case AV_PIX_FMT_YUVJ422P:sx=1;break;case AV_PIX_FMT_YUVJ444P:break;case AV_PIX_FMT_GRAY8:gray=true;break;default:return {};}
    if(!gray && (!f.data[1] || !f.data[2] || f.linesize[1]<(f.width+(1<<sx)-1)/(1<<sx) || f.linesize[2]<(f.width+(1<<sx)-1)/(1<<sx)))return {};
    auto covered=[&](const uint8_t* data,size_t bytes){uintptr_t at=reinterpret_cast<uintptr_t>(data);for(unsigned i=0;i<AV_NUM_DATA_POINTERS;++i)if(f.buf[i]){uintptr_t base=reinterpret_cast<uintptr_t>(f.buf[i]->data);size_t size=f.buf[i]->size;if(at>=base && at-base<=size && bytes<=size-(at-base))return true;}return false;};
    if(!covered(f.data[0],size_t(f.height-1)*f.linesize[0]+f.width))return {};
    if(!gray){int cw=(f.width+(1<<sx)-1)>>sx,ch=(f.height+(1<<sy)-1)>>sy;if(!covered(f.data[1],size_t(ch-1)*f.linesize[1]+cw) || !covered(f.data[2],size_t(ch-1)*f.linesize[2]+cw))return {};}
    if(log)log("native_jpeg_planes_valid=1 pitch_y=%d pitch_u=%d pitch_v=%d",f.linesize[0],f.linesize[1],f.linesize[2]);
    if(output && (outputPixels<outputCount || !owner))return {};
    if(log)log("native_jpeg_rgb_begin external=%d pixels=%zu",output!=nullptr,outputCount);
    auto image=std::make_shared<smarttube::Image>();image->width=outputWidth;image->height=outputHeight;
    if(output){image->externalPixels=output;image->externalCount=outputCount;image->storageOwner=std::move(owner);std::fill_n(output,outputCount,0xff000000);}else{image->pixels.assign(outputCount,0xff000000);output=image->pixels.data();}
    if(log)log("native_jpeg_rgb_storage_ready=1");
    // Crop to fill the card instead of letterboxing an already padded thumbnail.
    int cropWidth=f.width,cropHeight=f.height;
    if(int64_t(f.width)*outputHeight>int64_t(f.height)*outputWidth)cropWidth=f.height*int(outputWidth)/int(outputHeight);
    else cropHeight=f.width*int(outputHeight)/int(outputWidth);
    cropWidth=std::max(1,cropWidth);cropHeight=std::max(1,cropHeight);
    cropWidth=std::max(1,cropWidth*int(cropPercent)/100);cropHeight=std::max(1,cropHeight*int(cropPercent)/100);int cropX=(f.width-cropWidth)/2,cropY=(f.height-cropHeight)/2;
    if(wholeImage){cropX=cropY=0;cropWidth=f.width;cropHeight=f.height;}
    if(region.w || region.h){if(region.x<0 || region.y<0 || region.w<=0 || region.h<=0 || region.w>f.width || region.h>f.height || region.x>f.width-region.w || region.y>f.height-region.h)return {};cropX=region.x;cropY=region.y;cropWidth=region.w;cropHeight=region.h;}
    const smarttube::Rect fit{0,0,int(outputWidth),int(outputHeight)};
    auto clamp=[](int v){return static_cast<uint32_t>(v<0?0:v>255?255:v);};
    smarttube::PhotoTap columns[1280];
    for(int x=0;x<fit.w;++x)columns[x]=smarttube::photoTap(x,fit.w,cropWidth);
    for(int y=0;y<fit.h;++y){
        const auto row=smarttube::photoTap(y,fit.h,cropHeight);
        const int top=cropY+row.first,bottom=cropY+row.second;
        const auto* upper=f.data[0]+size_t(top)*f.linesize[0];
        const auto* lower=f.data[0]+size_t(bottom)*f.linesize[0];
        for(int x=0;x<fit.w;++x){
            const auto col=columns[x];
            const int left=cropX+col.first,right=cropX+col.second;
            unsigned topLuma=upper[left]*(256-col.fraction)+upper[right]*col.fraction;
            unsigned bottomLuma=lower[left]*(256-col.fraction)+lower[right]*col.fraction;
            int luma=int((topLuma*(256-row.fraction)+bottomLuma*row.fraction+32768)>>16),u=0,v=0;
            if(!gray){
                const int cx=(col.fraction<128?left:right)>>sx,cy=(row.fraction<128?top:bottom)>>sy;
                u=int(f.data[1][size_t(cy)*f.linesize[1]+cx])-128;
                v=int(f.data[2][size_t(cy)*f.linesize[2]+cx])-128;
            }
            uint32_t r=clamp(luma+(91881*v)/65536),g=clamp(luma-(22554*u+46802*v)/65536),b=clamp(luma+(116130*u)/65536);
            output[size_t(y)*outputWidth+x]=0xff000000u|(r<<16)|(g<<8)|b;
        }
    }
    if(log)log("native_jpeg_rgb_done=1");return image;
}
}
