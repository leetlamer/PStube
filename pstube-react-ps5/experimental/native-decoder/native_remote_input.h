#pragma once
namespace pstube_native {
// Port and CEC field verified against the local PS5 SDL remote backend.
// Remote failure is optional and never invalidates a working DualSense.
class NativeRemoteInput {
    static constexpr unsigned StopCode=25;
    int handle=-1;unsigned previousCode=0;
public:
    unsigned mediaCode=0;bool connected=false;
    bool stopPressed()const{return mediaCode==StopCode;}
    void open(Log log){
#ifdef PS5_PAD_PORT_TYPE_REMOTE_CONTROL
        handle=scePadGetHandle(PS5_USER_ID_SYSTEM,PS5_PAD_PORT_TYPE_REMOTE_CONTROL,0);
        if(handle<=0)handle=scePadOpen(PS5_USER_ID_SYSTEM,PS5_PAD_PORT_TYPE_REMOTE_CONTROL,0,nullptr);
        log("remote_input_open handle=0x%08x optional=1 port=16",unsigned(handle));
#else
        (void)log;
#endif
    }
    uint32_t read(Log log){mediaCode=0;connected=false;
#ifdef PS5_PAD_PORT_TYPE_REMOTE_CONTROL
        if(handle<=0)return 0;PS5_PadData state{};int rc=scePadReadState(handle,&state);
        if(rc<0 || !state.connected){previousCode=0;return 0;}connected=true;
        unsigned code=state.unknown[3];if(code!=previousCode && code){mediaCode=code;log("remote_input_key code=%u buttons=0x%08x",code,state.buttons);}previousCode=code;
        uint32_t buttons=state.buttons;
        if(buttons&PS5_PAD_BUTTON_OPTIONS){buttons&=~PS5_PAD_BUTTON_OPTIONS;buttons|=PS5_PAD_BUTTON_SQUARE;}
        if(code==13)buttons|=PS5_PAD_BUTTON_CROSS;
        if(code==15)buttons|=PS5_PAD_BUTTON_CIRCLE;
        if(code==18 || code==27 || code==33)buttons|=PS5_PAD_BUTTON_SQUARE;
        if(code==23)buttons|=PS5_PAD_BUTTON_L2;
        if(code==24)buttons|=PS5_PAD_BUTTON_R2;
        if(code==StopCode)buttons|=PS5_PAD_BUTTON_CIRCLE;
        return buttons;
#else
        (void)log;return 0;
#endif
    }
    bool available()const{return handle>0;}
    void close(){if(handle>0)scePadClose(handle);handle=-1;previousCode=0;connected=false;mediaCode=0;}
};
}
