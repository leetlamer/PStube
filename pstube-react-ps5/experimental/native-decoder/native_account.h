#pragma once
#include <time.h>
#include "native_avatar_frame.h"
namespace probe {struct Document {std::string body,error;};}
#include "../../src/beta_account.h"
namespace pstube_native {
inline probe::Document nativeAccountFetch(const smarttube::Request& request,size_t limit,Log log) {
    probe::Document reply;
    // Authorization never follows a redirect or leaves its requested service.
    bool ok=ytFetch(request,reply.body,log,nullptr,limit);
    if(!ok)reply.error="Network request failed. Retry sign-in.";
    return reply;
}
inline std::shared_ptr<smarttube::Image> nativeAccountAvatar(probe::BetaAccount& account,DecoderApi& api,Log log) {
    if(!smarttube::profilePhotoUrl(account.profile.photo))return {};
    smarttube::Request request;request.httpGet=true;request.url=account.profile.photo;
    auto reply=nativeAccountFetch(request,512*1024,log);if(!reply.error.empty())return {};
    auto storage=std::make_shared<DirectVideoRangeCache>(api,log);if(!storage->open(524288))return {};
    auto* pixels=static_cast<uint32_t*>(storage->memory.address);auto image=decodeNativeJpeg(reply.body.data(),reply.body.size(),log,pixels,480*270,storage,{},270,270,false,86);if(!image)return {};
    return image;
}
inline bool nativeAccountScreen(probe::BetaAccount& account,smarttube::Canvas& canvas,NativePresenter& presenter,NativeControls& controls,Log log) {
    unsigned selected=0;bool confirming=false;uint32_t previous=0;if(!controls.readMenu(previous))return false;
    for(;;){
        if(!presenter.beginBetaUi(canvas))return false;canvas.rect(0,0,1920,1080,0xff000000);
        if(account.pairing)smarttube::drawAccount(canvas,account.oauth.status,account.oauth.userCode,account.oauth.verificationUrl);
        else smarttube::drawAccountOptions(canvas,selected,account.profile.name,account.oauth.status,account.slots.preferred,account.slots.slots.size(),account.oauth.linked(),confirming);
        if(!presenter.finishBetaUi())return false;
        uint32_t buttons=0;if(!controls.readMenu(buttons))return false;uint32_t pressed=buttons&~previous;previous=buttons;
        if(pressed&PS5_PAD_BUTTON_OPTIONS){account.cancelPairing();return true;}
        if(pressed&PS5_PAD_BUTTON_CIRCLE){
            if(confirming)confirming=false;
            else if(account.pairing)account.cancelPairing();
            else return true;
            continue;
        }
        if(confirming){
            if(pressed&PS5_PAD_BUTTON_CROSS){
                bool ok=account.signOut();confirming=false;
                if(ok){selected=0;NativeAccessToken.clear();resetTvPlaybackSession();}
                log("native_account_signout local_ok=%d remaining=%zu",ok,account.slots.slots.size());
            }
        }else if(account.pairing){
            if(pressed&PS5_PAD_BUTTON_CROSS){account.cancelPairing();account.begin();}
            if(account.poll()){selected=0;log("native_account_pairing completed=1 linked=%d",account.oauth.linked());}
        }else{
            const unsigned count=account.oauth.linked()?6:5;
            if(pressed&PS5_PAD_BUTTON_UP)selected=(selected+count-1)%count;
            if(pressed&PS5_PAD_BUTTON_DOWN)selected=(selected+1)%count;
            if(pressed&PS5_PAD_BUTTON_CROSS){
                if(selected==5){confirming=true;continue;}
                // Show progress before finite network operations; no token/body logging.
                if(!presenter.beginBetaUi(canvas))return false;canvas.rect(0,0,1920,1080,0xff000000);canvas.text("Updating account...",440,440,36,0xffeef6ff);if(!presenter.finishBetaUi())return false;
                bool ok=true;
                if(selected==0)ok=account.begin();
                else if(selected==1){ok=account.slots.cycle(account.oauth);if(ok)account.loadProfile();}
                else if(selected==2){ok=account.slots.guest(account.oauth);account.profile={};}
                else if(selected==3)ok=account.slots.setDefault();
                else if(selected==4)ok=account.slots.useLastSelected();
                if(!ok && account.oauth.status.empty())account.oauth.status="Account update failed";
                log("native_account_action index=%u ok=%d linked=%d",selected,ok,account.oauth.linked());
            }
        }
        sceKernelUsleep(50000);
    }
}
}
