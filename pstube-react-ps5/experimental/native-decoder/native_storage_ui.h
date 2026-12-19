#pragma once
#include "cache_maintenance.h"
#include "native_worker_attributes.h"
#include <atomic>
namespace pstube_native {
struct StorageCleanup {
    CacheKind kind=CacheKind::Images;
    std::atomic<bool> cancel{false},done{false};
    std::atomic<unsigned> percent{0};
    CleanupResult result;
    static void* run(void* context){
        auto& job=*static_cast<StorageCleanup*>(context);
        job.result=clearCacheSlots(job.kind,[&](unsigned i,unsigned total){
            job.percent.store(i*100/total);
            return !job.cancel.load();
        });
        job.done.store(true);
        return nullptr;
    }
};
inline bool nativeStorageScreen(smarttube::Canvas& canvas,NativePresenter& presenter,NativeControls& controls,Log log){
    unsigned row=0;
    bool confirm=false;
    uint32_t last=0;
    if(!controls.readMenu(last))return false;
    std::string note;
    const char* labels[]={"Clear cache","Clear metadata","Back"};
    const char* details[]={"Remove saved thumbnails, channel pictures and seek previews.",
        "Remove saved video details and community ratings.","Return to Settings."};
    for(;;){
        if(!presenter.beginBetaUi(canvas))return false;
        canvas.rect(0,0,1920,1080,0xff000000);
        canvas.text("Storage",320,156,46,0xffeef6ff,1280);
        canvas.text("Your accounts, preferences, favourites and history will be kept.",320,236,26,0xffb8cadd,1280);
        for(unsigned i=0;i<3;++i){
            const int y=340+int(i)*106;
            canvas.roundedRect({310,y,1300,84},16,i==row?0xff226bb5:0xff171717);
            canvas.text(labels[i],340,y+21,30,0xffeef6ff,1220);
        }
        canvas.text(details[row],320,692,28,0xffb8cadd,1280);
        if(confirm)canvas.text("Press TRIANGLE to confirm or CIRCLE to cancel.",320,795,28,0xffffcd78,1280);
        else{
            canvas.text(note,320,795,26,0xffeef6ff,1280,2);
            canvas.text("UP / DOWN   Select          CROSS   Choose          CIRCLE   Back",320,930,24,0xffb8cadd,1280);
        }
        if(!presenter.finishBetaUi())return false;
        uint32_t current=0;
        if(!controls.readMenu(current))return false;
        uint32_t pressed=current&~last;last=current;
        if(pressed&(PS5_PAD_BUTTON_CIRCLE|PS5_PAD_BUTTON_OPTIONS)){
            if(!confirm)return true;
            confirm=false;
        }else if(!confirm){
            if(pressed&PS5_PAD_BUTTON_UP)row=(row+2)%3;
            if(pressed&PS5_PAD_BUTTON_DOWN)row=(row+1)%3;
            if(pressed&PS5_PAD_BUTTON_CROSS){
                if(row==2)return true;
                confirm=true;note.clear();
            }
        }else if(pressed&PS5_PAD_BUTTON_TRIANGLE){
            confirm=false;
            StorageCleanup job;
            job.kind=row==0?CacheKind::Images:CacheKind::Metadata;
            pthread_t thread{};
            auto attr=nativeWorkerAttributes.get();
            if(!attr || pthread_create(&thread,attr,StorageCleanup::run,&job)){
                note="Could not start cleanup. No files were removed.";
                continue;
            }
            if(row==0){
                NativeChannelImage.reset();NativeDirectoryPhotos.clear();
                NativePreviewImages.clear();NativePreviewSheetUrl.clear();
                std::string{}.swap(NativePreviewSheetBody);
            }else{
                NativeCardMetadata.clear();NativeBrandingTitles.clear();clearCommunityCounts();
            }
            bool ok=true;
            while(!job.done.load()){
                if(!presenter.beginBetaUi(canvas)){ok=false;break;}
                canvas.rect(0,0,1920,1080,0xff000000);
                canvas.text(labels[row],320,390,40,0xffeef6ff,1280);
                canvas.rect(320,495,1200,12,0xff333333);
                canvas.rect(320,495,int(job.percent.load())*12,12,0xff226bb5);
                canvas.text(job.cancel?"Stopping...":"CIRCLE   Stop cleanup",320,570,26,0xffb8cadd,1280);
                if(!presenter.finishBetaUi() || !controls.readMenu(current)){ok=false;break;}
                if((current&~last)&(PS5_PAD_BUTTON_CIRCLE|PS5_PAD_BUTTON_OPTIONS))job.cancel=true;
                last=current;
                sceKernelUsleep(16000);
            }
            if(!ok)job.cancel=true;
            pthread_join(thread,nullptr);
            if(!ok)return false;
            const auto& result=job.result;
            log("storage_clear kind=%u files=%u bytes=%llu failed=%u cancelled=%d missing=%u stage=%s errno=%d",row,result.removed,
                (unsigned long long)result.bytes,result.failed,result.cancelled,result.missing,result.stage,result.firstError);
            note=result.cancelled?"Cleanup stopped. ":result.failed?"Cleanup incomplete. ":row?"Metadata cleared. ":"Cache cleared. ";
            note+=std::to_string(result.removed)+" files removed.";
            if(result.failed)note+=" "+std::to_string(result.failed)+" failed (error "+std::to_string(result.firstError)+").";
        }
        sceKernelUsleep(12000);
    }
}
}
