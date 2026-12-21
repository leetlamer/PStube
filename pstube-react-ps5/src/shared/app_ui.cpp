#include "font_compat.h"
#include "bounded_file.h"
#include "photo_sampling.h"
#include "../card_progress.h"
#include "app_ui.h"
#include "../generated/smarttube_icons.h"
#include "login_qr.h"
#include <algorithm>
#include <cmath>
#include <stdio.h>
#include <string.h>
#include <time.h>
#ifdef PSTUBE_TEST_GLYPH_ALLOCATION_FAILURE
extern void* pstubeUiGlyphMalloc(size_t);
#define STBTT_free(bytes,user) ((void)(user),free(bytes))
#define STBTT_malloc(bytes,user) ((void)(user),pstubeUiGlyphMalloc(bytes))
#endif
#define STB_TRUETYPE_IMPLEMENTATION
#include <stb/stb_truetype.h>
#define STBI_ONLY_JPEG
#define STBI_ONLY_PNG
#define STBI_NO_STDIO
#define STBI_MAX_DIMENSIONS 2048
#define STB_IMAGE_IMPLEMENTATION
#include <stb/stb_image.h>
#ifdef PSTUBE_PS5_MENU_CLOCK
extern "C" int sceKernelConvertUtcToLocaltime(time_t utc,time_t* local,void* zone,void* daylight);
#endif
namespace smarttube {
namespace {
constexpr uint32_t background=0xff000000,muted=0xff9db4cc,white=0xffeef6ff,red=0xff329dff;
struct Glyph {int width=0,height=0,left=0,top=0,advance=0;std::vector<uint8_t> alpha;};
uint32_t blend(uint32_t under,uint32_t color,unsigned alpha) {
    const auto channel=[&](unsigned shift) {return ((((under>>shift)&255)*(255-alpha)+((color>>shift)&255)*alpha+127)/255)<<shift;};
    return 0xff000000|channel(16)|channel(8)|channel(0);
}
unsigned codepoint(const std::string& text,size_t& p) {
    const unsigned ch=(uint8_t)text[p++];if(ch<128) return ch;
    unsigned count=0,value=0;
    if((ch&0xe0)==0xc0) {count=1;value=ch&31;}else if((ch&0xf0)==0xe0) {count=2;value=ch&15;}else if((ch&0xf8)==0xf0) {count=3;value=ch&7;}else return '?';
    if(text.size()-p<count) {p=text.size();return '?';}
    for(unsigned i=0;i<count;++i) {const unsigned next=(uint8_t)text[p++];if((next&0xc0)!=0x80) return '?';value=(value<<6)|(next&63);}
    if((count==1 && value<128) || (count==2 && value<2048) || (count==3 && value<65536) || value>0x10ffff || (value>=0xd800 && value<=0xdfff)) return '?';return value;
}
std::string timeText(uint64_t ms) {char b[32];snprintf(b,sizeof(b),"%u:%02u",(unsigned)(ms/60000),(unsigned)(ms/1000%60));return b;}
}
struct Canvas::Impl {
    stbtt_fontinfo font{},symbols{};bool symbolsLoaded=false;std::vector<uint8_t> bytes;std::map<uint64_t,Glyph> glyphs;bool loaded=false;
    struct TextRun {std::vector<unsigned> codepoints;std::vector<int> positions;int total=0;};std::map<std::pair<std::string,int>,TextRun> marqueeRuns;
    Image qrLayer;std::string qrUrl;std::map<std::string,Image> icons;
    Image playerTop,playerBottom;std::vector<std::string> playerKey;
    Image debugLayer;std::vector<std::string> debugLines;bool debugValid=false;
    Glyph& glyph(unsigned cp,int size) {
        auto* face=&font;
        if(!stbtt_FindGlyphIndex(face,int(cp))){
            if(symbolsLoaded && stbtt_FindGlyphIndex(&symbols,int(cp)))face=&symbols;
            else cp=compatibleGlyph(cp);
        }
        const uint64_t key=((uint64_t)size<<32)|cp;
        auto found=glyphs.find(key);if(found!=glyphs.end()) return found->second;
        if(glyphs.size()>=2048) glyphs.clear();
        Glyph value;const float scale=stbtt_ScaleForPixelHeight(face,(float)size);int advance=0,bearing=0;
        stbtt_GetCodepointHMetrics(face,(int)cp,&advance,&bearing);value.advance=std::max(1,(int)(advance*scale+0.5f));
        auto* bitmap=stbtt_GetCodepointBitmap(face,scale,scale,(int)cp,&value.width,&value.height,&value.left,&value.top);
        if(bitmap && value.width>0 && value.height>0) value.alpha.assign(bitmap,bitmap+(size_t)value.width*value.height);
        if(value.alpha.size()!=size_t(value.width)*value.height){value.width=value.height=0;value.alpha.clear();}
        stbtt_FreeBitmap(bitmap,nullptr);return glyphs.emplace(key,std::move(value)).first->second;
    }
};
Canvas::Canvas():impl_(new Impl) {}
Canvas::~Canvas() {delete impl_;}
bool Canvas::loadSymbolFont(const unsigned char* bytes){
    impl_->symbolsLoaded=bytes && stbtt_InitFont(&impl_->symbols,bytes,0);
    return impl_->symbolsLoaded;
}
void Canvas::releaseTextCaches(){impl_->glyphs.clear();impl_->marqueeRuns.clear();}
bool Canvas::loadFont(const char* path) {
    impl_->debugValid=false;impl_->playerKey.clear();impl_->glyphs.clear();impl_->marqueeRuns.clear();
    FILE* f=fopen(path,"rb");if(!f) return false;impl_->bytes.clear();
    const bool valid=readBoundedFile(f,impl_->bytes,1024*1024);fclose(f);
    impl_->loaded=valid && !impl_->bytes.empty() && stbtt_InitFont(&impl_->font,impl_->bytes.data(),0);return impl_->loaded;
}
bool Canvas::loadFontMemory(const unsigned char* bytes,size_t count){
    if(!bytes || !count || count>1024*1024)return false;
    impl_->glyphs.clear();impl_->marqueeRuns.clear();impl_->bytes.assign(bytes,bytes+count);
    impl_->loaded=stbtt_InitFont(&impl_->font,impl_->bytes.data(),0)!=0;return impl_->loaded;
}
void Canvas::rect(int x,int y,int w,int h,uint32_t color) {
    x+=originX_;y+=originY_;
    const int right=std::min(std::min(surface_.width,clip_.x+clip_.w),x+w),bottom=std::min(std::min(surface_.height,clip_.y+clip_.h),y+h);
    if(right<=std::max(std::max(0,clip_.x),x) || bottom<=std::max(std::max(0,clip_.y),y)) return;
    for(int row=std::max(std::max(0,clip_.y),y);row<bottom;++row) std::fill(surface_.pixels+(size_t)row*surface_.pitch+std::max(std::max(0,clip_.x),x),surface_.pixels+(size_t)row*surface_.pitch+right,color);
}
void Canvas::roundedRect(Rect v,int radius,uint32_t color) {
    const int r=std::max(0,std::min(radius,std::min(v.w,v.h)/2));
    rect(v.x,v.y+r,v.w,v.h-2*r,color);
    for(int y=0;y<r;++y){
        const int d=r-1-y;
        const int inset=d?int(std::ceil(r-std::sqrt(double(r)*r-double(d)*d))):0;
        rect(v.x+inset,v.y+y,v.w-2*inset,1,color);
        rect(v.x+inset,v.y+v.h-1-y,v.w-2*inset,1,color);
    }
}
void Canvas::roundImageTop(const Image& value,Rect v,int radius,uint32_t outside) {
    image(value,v,true);int r=std::max(0,std::min(radius,std::min(v.w,v.h)/2));
    for(int y=0;y<r;++y) {int d=r-1-y;int inset=(int)std::ceil(r-std::sqrt((double)r*r-(double)d*d));rect(v.x,v.y+y,inset,1,outside);rect(v.x+v.w-inset,v.y+y,inset,1,outside);}
}
void Canvas::roundedImage(const Image& value,Rect view,int radius,uint32_t outside) {
    image(value,view);const int r=std::max(0,std::min(radius,std::min(view.w,view.h)/2));
    for(int y=0;y<view.h;++y){int dy=y<r?r-1-y:y>=view.h-r?y-(view.h-r):0;int inset=dy?(int)std::ceil(r-std::sqrt(double(r*r-dy*dy))):0;
        rect(view.x,view.y+y,inset,1,outside);rect(view.x+view.w-inset,view.y+y,inset,1,outside);}
}
void Canvas::centeredBoldText(const std::string& value,Rect box,int size,uint32_t color) {
    if(!impl_->loaded || size<8 || size>80)return;
    int width=0,top=size,bottom=0;
    for(size_t p=0;p<value.size();) {auto& glyph=impl_->glyph(codepoint(value,p),size);width+=glyph.advance;top=std::min(top,size+glyph.top);bottom=std::max(bottom,size+glyph.top+glyph.height);}
    int x=box.x+(box.w-width-1)/2,y=box.y+(box.h-(bottom-top))/2-top;
    text(value,x,y,size,color,width+2);text(value,x+1,y,size,color,width+2);
}
void Canvas::drawExitPrompt(bool yesSelected){
    // Dim the current browse frame in place, with no second full-screen buffer.
    origin(0);
    clip({0,0,surface_.width,surface_.height});
    for(int y=0;y<surface_.height;++y){
        auto* row=surface_.pixels+size_t(y)*surface_.pitch;
        for(int x=0;x<surface_.width;++x)row[x]=0xff000000|((row[x]&0xfcfcfc)>>2);
    }
    const int x=(surface_.width-696)/2,y=(surface_.height-264)/2;
    roundedRect({x-2,y-2,700,268},28,0xff384c62);
    roundedRect({x,y,696,264},26,0xff131f2d);
    centeredBoldText("Do you want to exit PStube?",{x+18,y+37,660,62},44,0xfff6f8fc);
    auto button=[&](int left,const char* label,bool selected){
        const Rect box{left,y+137,276,78};
        roundedRect(box,18,selected?0xff77ccff:0xff26394d);
        centeredBoldText(label,box,35,selected?0xff0b1018:0xfff6f8fc);
    };
    button(x+60,"Yes",yesSelected);
    button(x+360,"No",!yesSelected);
}
int Canvas::glyphAdvance(unsigned character,int size){return impl_->loaded && size>=8 && size<=80?impl_->glyph(character,size).advance:0;}
void Canvas::warmText(const std::string& value,int size){if(!impl_->loaded || size<8 || size>80)return;for(size_t p=0;p<value.size();)impl_->glyph(codepoint(value,p),size);}
void Canvas::text(const std::string& value,int x,int y,int size,uint32_t color,int width,int lines) {
    if(!impl_->loaded || size<8 || size>80 || lines<1) return;
    x+=originX_;y+=originY_;const int start=x,right=x+width;int line=0;
    for(size_t p=0;p<value.size();) {
        const auto cp=codepoint(value,p);if(cp==0xfe0e || cp==0xfe0f)continue;auto& glyph=impl_->glyph(cp,size);
        if(cp=='\n' || x+glyph.advance>right) {if(++line>=lines) break;x=start;y+=size+7;if(cp=='\n') continue;}
        const int top=y+size+glyph.top;
        for(int row=0;row<glyph.height;++row) for(int col=0;col<glyph.width;++col) {
            const int xx=x+glyph.left+col,yy=top+row;
            if(xx<start || xx>=right || xx<std::max(0,clip_.x) || xx>=std::min(surface_.width,clip_.x+clip_.w) || yy<std::max(0,clip_.y) || yy>=std::min(surface_.height,clip_.y+clip_.h)) continue;
            const auto a=glyph.alpha[(size_t)row*glyph.width+col];if(!a) continue;
            auto& pixel=surface_.pixels[(size_t)yy*surface_.pitch+xx];pixel=blend(pixel,color,a);
        }
        x+=glyph.advance;
    }
}
namespace {
// Text widths use the same glyph advances as Canvas::text. Retain paragraph
// breaks and use character boundaries only for words wider than the panel.
std::vector<std::string> panelLines(Canvas& canvas,const std::string& value,int size,int width,
                                    unsigned maximum=0){
    std::vector<std::string> lines;
    std::string line;
    int used=0;
    const int space=canvas.glyphAdvance(' ',size);
    auto flush=[&](){
        while(!line.empty() && line.back()==' ')line.pop_back();
        lines.push_back(std::move(line));
        line.clear();
        used=0;
    };
    for(size_t at=0;at<value.size();){
        if(value[at]=='\n'){
            ++at;
            if(!line.empty() || (!lines.empty() && !lines.back().empty()))flush();
            continue;
        }
        if(static_cast<unsigned char>(value[at])<=32){++at;continue;}
        const size_t start=at;
        int word=0;
        while(at<value.size() && static_cast<unsigned char>(value[at])>32){
            unsigned cp=codepoint(value,at);
            if(cp!=0xfe0e && cp!=0xfe0f)word+=canvas.glyphAdvance(cp,size);
        }
        if(used && used+space+word>width)flush();
        if(used){line+=' ';used+=space;}
        if(word<=width){
            line.append(value,start,at-start);
            used+=word;
        }else{
            for(size_t pos=start;pos<at;){
                const auto first=pos;
                unsigned cp=codepoint(value,pos);
                int advance=(cp==0xfe0e || cp==0xfe0f)?0:canvas.glyphAdvance(cp,size);
                if(used && used+advance>width)flush();
                line.append(value,first,pos-first);
                used+=advance;
            }
        }
    }
    if(!line.empty())flush();
    while(!lines.empty() && lines.back().empty())lines.pop_back();
    if(maximum && lines.size()>maximum){
        lines.resize(maximum);
        auto& last=lines.back();
        int remaining=width-canvas.glyphAdvance(0x2026,size);
        size_t end=0;
        while(end<last.size()){
            auto next=end;
            remaining-=canvas.glyphAdvance(codepoint(last,next),size);
            if(remaining<0)break;
            end=next;
        }
        last.resize(end);
        while(!last.empty() && last.back()==' ')last.pop_back();
        last+="…";
    }
    return lines;
}
std::string panelCount(std::string value,const char* unit){
    if(value.empty() || value.find_first_not_of("0123456789")!=std::string::npos)return value;
    for(size_t i=value.size();i>3;i-=3)value.insert(i-3,",");
    return value+unit;
}
}

std::string playbackChapterTitle(Canvas& canvas,std::string title,int size,int width){
    // Chapter names share the information panel's word wrapping and ellipsis.
    // Flatten embedded line breaks to keep this label on one line.
    for(char& ch:title)if(static_cast<unsigned char>(ch)<32)ch=' ';
    auto lines=panelLines(canvas,title,size,width,1);
    return lines.empty()?std::string{}:std::move(lines.front());
}

void drawVideoInformation(Canvas& canvas,const Video& video,const std::string& description,
                          const Image* avatar,unsigned& scroll){
    constexpr int left=1278,width=604;
    constexpr uint32_t panel=0xff101821,primary=0xfff2f6fa,secondary=0xffadc1d5;
    constexpr uint32_t accent=0xff78beff,divider=0xff2b3b4d;
    canvas.rect(1240,0,680,1080,panel);
    canvas.rect(1240,0,1,1080,divider);
    canvas.icon("action_info",{left,37,32,32},accent);
    canvas.text("Video information",left+44,33,26,accent,width-44);
    int y=94;
    const auto title=panelLines(canvas,video.title.empty()?"Untitled video":video.title,36,width,3);
    for(const auto& row:title){
        canvas.text(row,left,y,36,primary,width);
        y+=45;
    }
    y+=14;
    const auto views=panelCount(video.views," views");
    auto details=views;
    if(!video.published.empty())details+=(details.empty()?"":"   ·   ")+video.published;
    if(!details.empty()){
        for(const auto& row:panelLines(canvas,details,23,width,2)){
            canvas.text(row,left,y,23,secondary,width);
            y+=32;
        }
        y+=8;
    }
    if(!video.channel.empty() || !video.subscribers.empty()){
        y+=19;
        if(avatar && avatar->data())canvas.roundedImage(*avatar,{left,y,68,68},34,panel);
        else{
            canvas.roundedRect({left,y,68,68},34,0xff22384e);
            canvas.icon("action_channel",{left+15,y+15,38,38},accent);
        }
        auto subs=panelCount(video.subscribers," subscribers");
        const auto name=panelLines(canvas,video.channel,27,width-88,1);
        if(!name.empty())canvas.text(name.front(),left+88,y+(subs.empty()?14:0),27,primary,width-88);
        if(!subs.empty())canvas.text(subs,left+88,y+(name.empty()?16:36),22,secondary,width-88);
        y+=85;
    }
    if(!video.likes.empty() || !video.dislikes.empty()){
        y+=9;
        int x=left;
        auto rating=[&](const char* icon,const std::string& value){
            if(value.empty())return;
            canvas.icon(icon,{x,y+2,30,30},secondary);
            canvas.text(panelCount(value,""),x+42,y,24,primary,245);
            x+=width/2;
        };
        rating("lb_ic_thumb_up",video.likes);
        rating("lb_ic_thumb_down",video.dislikes);
        y+=46;
    }
    canvas.rect(left,y+16,width,1,divider);
    canvas.text("Description",left,y+42,28,primary,width);
    y+=98;
    constexpr int step=36;
    const auto capacity=unsigned((984-y)/step);
    const auto lines=panelLines(canvas,description,25,width-20);
    const unsigned total=static_cast<unsigned>(lines.size());
    const unsigned limit=total>capacity?total-capacity:0;
    scroll=std::min(scroll,limit);
    if(!total)canvas.text("No description available",left,y,25,secondary,width);
    for(unsigned i=0;i<capacity && i+scroll<total;++i)
        canvas.text(lines[i+scroll],left,y+int(i)*step,25,0xffd2deeb,width-20);
    if(limit){
        const int track=step*int(capacity)-6;
        const int thumb=std::max(34,track*int(capacity)/int(total));
        canvas.roundedRect({1883,y+5,5,track},2,divider);
        canvas.roundedRect({1883,y+5+int(scroll)*(track-thumb)/int(limit),5,thumb},2,accent);
    }
    canvas.rect(left,994,width,1,divider);
    if(limit)canvas.text("Up / Down to scroll",left,1017,22,secondary,378);
    canvas.text("Circle to close",left+(limit?442:0),1017,22,secondary,162);
}

unsigned Canvas::loadIcons() {
    impl_->icons.clear();
    for(const auto& asset:embeddedIcons) {int w=0,h=0,n=0;if(!stbi_info_from_memory(asset.data,(int)asset.size,&w,&h,&n) || w<1 || h<1 || w>512 || h>512) continue;auto* data=stbi_load_from_memory(asset.data,(int)asset.size,&w,&h,&n,4);if(!data) continue;
        if(w>0 && h>0 && w<=512 && h<=512) {Image image;image.width=image.height=64;image.pixels.resize(4096);for(int y=0;y<64;++y) for(int x=0;x<64;++x) {auto* pixel=data+((size_t)(y*h/64)*w+x*w/64)*4;image.pixels[y*64+x]=((uint32_t)pixel[3]<<24)|((uint32_t)pixel[0]<<16)|((uint32_t)pixel[1]<<8)|pixel[2];}impl_->icons.emplace(asset.name,std::move(image));}stbi_image_free(data);
    }return (unsigned)impl_->icons.size();
}
bool Canvas::icon(const std::string& name,Rect view,uint32_t tint) {
    auto found=impl_->icons.find(name);if(found==impl_->icons.end() || view.w<=0 || view.h<=0) return false;auto& image=found->second;view.x+=originX_;view.y+=originY_;
    for(int y=std::max(std::max(0,clip_.y),view.y);y<std::min(std::min(surface_.height,clip_.y+clip_.h),view.y+view.h);++y) for(int x=std::max(std::max(0,clip_.x),view.x);x<std::min(std::min(surface_.width,clip_.x+clip_.w),view.x+view.w);++x) {auto pixel=image.pixels[(size_t)((y-view.y)*image.height/view.h)*image.width+(x-view.x)*image.width/view.w];unsigned alpha=pixel>>24;if(alpha) {auto& dst=surface_.pixels[(size_t)y*surface_.pitch+x];dst=blend(dst,tint,alpha);}}return true;
}
void Canvas::marquee(const std::string& value,int x,int y,int size,uint32_t color,int width,double seconds) {
    if(!impl_->loaded || size<8 || size>80 || width<=0) return;
    auto key=std::make_pair(value,size);auto found=impl_->marqueeRuns.find(key);
    if(found==impl_->marqueeRuns.end()) {if(impl_->marqueeRuns.size()>=8) impl_->marqueeRuns.clear();Impl::TextRun run;for(size_t p=0;p<value.size();) {auto cp=codepoint(value,p);if(cp=='\n' || cp=='\r') cp=' ';run.positions.push_back(run.total);run.codepoints.push_back(cp);run.total+=impl_->glyph(cp,size).advance;}found=impl_->marqueeRuns.emplace(std::move(key),std::move(run)).first;}
    auto& run=found->second;int total=run.total;
    if(total<=width) {std::string one=value;std::replace(one.begin(),one.end(),'\n',' ');std::replace(one.begin(),one.end(),'\r',' ');text(one,x,y,size,color,width);return;}
    x+=originX_;y+=originY_;double delay=1.2,travel=(total+width+90)/52.0;double phase=fmod(std::max(0.0,seconds),delay+travel);int shift=phase<=delay?0:(int)((phase-delay)*52);
    auto begin=std::upper_bound(run.positions.begin(),run.positions.end(),shift);size_t first=begin==run.positions.begin()?0:(size_t)(begin-run.positions.begin()-1);
    for(size_t i=first;i<run.codepoints.size();++i) {int cursor=x+run.positions[i]-shift;auto& glyph=impl_->glyph(run.codepoints[i],size);if(cursor>=x+width) break;int top=y+size+glyph.top;
        if(cursor+glyph.advance>=x) for(int yy=0;yy<glyph.height;++yy) for(int xx=0;xx<glyph.width;++xx) {int px=cursor+glyph.left+xx,py=top+yy;if(px<x || px>=x+width || px<std::max(0,clip_.x) || px>=std::min(surface_.width,clip_.x+clip_.w) || py<std::max(0,clip_.y) || py>=std::min(surface_.height,clip_.y+clip_.h)) continue;auto a=glyph.alpha[(size_t)yy*glyph.width+xx];if(a) {auto& dst=surface_.pixels[(size_t)py*surface_.pitch+px];dst=blend(dst,color,a);}}
    }
}

void Canvas::image(const Image& value,Rect view,bool smooth) {
    if(value.width<1 || value.height<1 || value.pixelCount()!=(size_t)value.width*value.height) {rect(view.x,view.y,view.w,view.h,0xff000000);return;}
    auto fit=fitVideo(value.width,value.height,view);
    if(fit.x!=view.x || fit.y!=view.y || fit.w!=view.w || fit.h!=view.h) rect(view.x,view.y,view.w,view.h,0xff000000);
    fit.x+=originX_;fit.y+=originY_;
    const int left=std::max(std::max(0,clip_.x),fit.x),right=std::min(std::min(surface_.width,clip_.x+clip_.w),fit.x+fit.w);
    const int top=std::max(std::max(0,clip_.y),fit.y),bottom=std::min(std::min(surface_.height,clip_.y+clip_.h),fit.y+fit.h);
    if(left>=right || top>=bottom || right-left>1920) return;
    // Full-width unscaled playback surfaces are contiguous. Copy once instead
    // of issuing a copy and row-address calculation for every scanline.
    if(fit.w==value.width && fit.h==value.height && left==fit.x && right-left==value.width && surface_.pitch==value.width) {
        memcpy(surface_.pixels+(size_t)top*surface_.pitch+left,
               value.data()+(size_t)(top-fit.y)*value.width,
               (size_t)(bottom-top)*value.width*sizeof(uint32_t));
        return;
    }
    if(smooth && (fit.w!=value.width || fit.h!=value.height)){
        PhotoTap columns[1920];
        for(int x=left;x<right;++x)columns[x-left]=photoTap(x-fit.x,fit.w,value.width);
        for(int y=top;y<bottom;++y){
            const auto row=photoTap(y-fit.y,fit.h,value.height);
            auto* upper=value.data()+size_t(row.first)*value.width;
            auto* lower=value.data()+size_t(row.second)*value.width;
            auto* target=surface_.pixels+size_t(y)*surface_.pitch+left;
            for(int x=0;x<right-left;++x){
                const auto col=columns[x];
                const auto a=mixPhotoPixels(upper[col.first],upper[col.second],col.fraction);
                const auto b=mixPhotoPixels(lower[col.first],lower[col.second],col.fraction);
                target[x]=mixPhotoPixels(a,b,row.fraction);
            }
        }
        return;
    }
    int sourceX[1920];for(int x=left;x<right;++x) sourceX[x-left]=(x-fit.x)*value.width/fit.w;
    for(int y=top;y<bottom;++y) {
        const auto* source=value.data()+(size_t)((y-fit.y)*value.height/fit.h)*value.width;
        auto* target=surface_.pixels+(size_t)y*surface_.pitch+left;
        if(fit.w==value.width) memcpy(target,source+left-fit.x,(size_t)(right-left)*sizeof(uint32_t));
        else for(int x=0;x<right-left;++x) target[x]=source[sourceX[x]];
    }
}
void Canvas::playIcon(int x,int y,int size,uint32_t color) {for(int col=0;col<size;++col) rect(x+col,y+col/2,1,size-col,color);}
std::shared_ptr<Image> decodeThumbnail(const std::string& bytes,int targetWidth,int targetHeight) {
    if(targetWidth<1 || targetWidth>640 || targetHeight<1 || targetHeight>640 || (size_t)targetWidth*targetHeight>640u*360u) return {};
    if(bytes.empty() || bytes.size()>512*1024) return {};
    int width=0,height=0,channels=0;
    if(!stbi_info_from_memory((const stbi_uc*)bytes.data(),(int)bytes.size(),&width,&height,&channels) || width<1 || height<1 || width>1280 || height>1920) return {};
    auto* decoded=stbi_load_from_memory((const stbi_uc*)bytes.data(),(int)bytes.size(),&width,&height,&channels,3);if(!decoded) return {};
    auto out=std::make_shared<Image>();out->width=targetWidth;out->height=targetHeight;out->pixels.resize(targetWidth*targetHeight,0xff000000);
    const auto fit=fitVideo(width,height,{0,0,targetWidth,targetHeight});
    for(int y=0;y<fit.h;++y) for(int x=0;x<fit.w;++x) {
        const size_t p=((size_t)(y*height/fit.h)*width+x*width/fit.w)*3;
        out->pixels[(size_t)(fit.y+y)*targetWidth+fit.x+x]=0xff000000u|((uint32_t)decoded[p]<<16)|((uint32_t)decoded[p+1]<<8)|decoded[p+2];
    }
    stbi_image_free(decoded);return out;
}
void drawLoadingSpinner(Canvas& c,int width,int height,double seconds) {
    c.origin(0);c.clip({0,0,width,height});c.rect(0,0,width,height,0xff000000);double scale=width/1920.0;
    for(int i=0;i<12;++i) {double angle=seconds*5+i*6.283185307/12;unsigned brightness=70+i*15;uint32_t color=0xff000000u|(brightness<<16)|(brightness<<8)|brightness;int radius=(int)(8*scale);c.roundedRect({width/2+(int)(sin(angle)*52*scale)-radius,height/2+(int)(cos(angle)*52*scale)-radius,2*radius,2*radius},radius,color);}
}
std::shared_ptr<Image> decodeThumbnailRegion(const std::string& bytes,Rect crop) {
    if(bytes.empty() || bytes.size()>2*1024*1024 || crop.w<1 || crop.h<1 || crop.x<0 || crop.y<0) return {};
    int w=0,h=0,n=0;if(!stbi_info_from_memory((const stbi_uc*)bytes.data(),(int)bytes.size(),&w,&h,&n) || w<1 || h<1 || w>2048 || h>2048 || crop.w>w || crop.h>h || crop.x>w-crop.w || crop.y>h-crop.h) return {};
    auto* pixels=stbi_load_from_memory((const stbi_uc*)bytes.data(),(int)bytes.size(),&w,&h,&n,3);if(!pixels) return {};
    auto out=std::make_shared<Image>();out->width=320;out->height=180;out->pixels.resize(320*180);
    for(int y=0;y<180;++y) for(int x=0;x<320;++x) {auto* p=pixels+((size_t)(crop.y+y*crop.h/180)*w+crop.x+x*crop.w/320)*3;out->pixels[y*320+x]=0xff000000u|((uint32_t)p[0]<<16)|((uint32_t)p[1]<<8)|p[2];}stbi_image_free(pixels);return out;
}
void drawPlaybackCheck(Canvas& canvas,const Video& video,const std::string& reason,const std::string& signedInIssue,bool linked,ViewerCheck check,bool authenticated,bool hasNext,int countdown,bool recognizedLogin,const std::string& browserStatus,int retryWait){
    canvas.rect(0,0,1920,1080,0xff0b1017);
    canvas.text(video.title,120,140,38,0xffb9c9d9,1650);
    const char* heading="YouTube requires a playback check";
    switch(check){
        case ViewerCheck::Age: heading="YouTube asks you to confirm your age";break;
        case ViewerCheck::Human: heading="YouTube asks you to confirm you’re not a bot";break;
        case ViewerCheck::SignIn: heading="YouTube asks you to sign in";break;
        case ViewerCheck::Content: heading="YouTube asks you to confirm this content";break;
        case ViewerCheck::AccountPlayback: heading="YouTube could not start signed-in playback";break;
        case ViewerCheck::None: break;
    }
    const bool showBoth=linked && !authenticated && !signedInIssue.empty();
    if(showBoth){
        canvas.text("YouTube could not start signed-in playback",120,280,50,0xffffffff,1180,2);
        canvas.text("Signed-in player response",120,408,25,0xffbacada,1130);
        canvas.text(signedInIssue,120,453,34,0xffeef6ff,1130,2);
        canvas.text("Guest player response",120,595,25,0xffbacada,1130);
        canvas.text(reason,120,635,29,0xffeef6ff,1130,2);
    }else{
        canvas.text(heading,120,280,50,0xffffffff,1180,2);
        canvas.text(authenticated?"Signed-in playback request":"Guest playback request",120,408,25,0xffbacada,1130);
        canvas.text(reason,120,453,34,0xffeef6ff,1130,3);
    }
    if(linked)canvas.text(recognizedLogin?"YouTube recognized your login for this request.":"Your account is still linked in PStube.",120,754,26,0xffbacada,1130);
    if(countdown>0)canvas.text("Playing the next video in "+std::to_string(countdown)+"s",120,822,30,0xffffffff,1200);
    else if(!browserStatus.empty())canvas.text(browserStatus,120,822,27,0xffeef6ff,1250);
    std::string actions=retryWithAccount(linked,check)?"Cross  Retry with my account":"Cross  Try again";
    if(retryWait>0)actions="Retry available in "+std::to_string(retryWait)+"s";
    if(hasNext)actions+="     Right  Next video";
    canvas.text(actions+"     Circle  Back",120,910,27,0xffc2d0e0,1200);
}
void Canvas::accountQr(const std::string& url,int x,int y,int scale) {
    if(impl_->qrUrl!=url) {
        impl_->qrUrl=url;impl_->qrLayer={};const LoginQr qr(url);
        if(qr.valid) {auto& layer=impl_->qrLayer;layer.width=layer.height=LoginQr::size+8;layer.pixels.assign(layer.width*layer.height,0xffffffff);
            for(int yy=0;yy<LoginQr::size;++yy) for(int xx=0;xx<LoginQr::size;++xx) if(qr.modules[yy*LoginQr::size+xx]) layer.pixels[(yy+4)*layer.width+xx+4]=0xff000000;}
    }
    if(impl_->qrLayer.width) image(impl_->qrLayer,{x,y,impl_->qrLayer.width*scale,impl_->qrLayer.height*scale});
}
void drawSponsorPage(Canvas& c){
    c.origin(0);
    c.clip({0,0,1920,1080});
    c.rect(0,0,1920,1080,0xff0b1018);
    c.centeredBoldText("♥",{800,40,320,61},66,0xffff91be);
    c.centeredBoldText("Sponsor PStube",{160,111,1600,77},64,0xfff6f8fc);
    c.centeredBoldText("Scan with your phone to support leetlamer on GitHub.",
                       {160,195,1600,46},31,0xffa9bacb);
    constexpr int scale=11,side=(LoginQr::size+8)*scale,left=(1920-side)/2,top=288;
    c.roundedRect({left-8,top-8,side+16,side+16},24,0xffffffff);
    c.accountQr(SponsorUrl,left,top,scale);
    c.centeredBoldText(SponsorUrl,{160,820,1600,50},33,0xffa2d9ff);
    const Rect back{814,945,292,76};
    c.roundedRect(back,18,0xff77ccff);
    c.centeredBoldText("←  Back",back,34,0xff0b1018);
}
const char* menuLabel(int index) {
    static const char* labels[]={"Home","Search","Subscriptions","Channels","Your history","Playlists","Liked videos","Music","Gaming","Live videos","News","Shorts","Favorites","Local history","Settings","Quit PStube","Sponsor"};return index>=0 && index<MenuCount?labels[index]:"Home";
}
void drawMenuClock(Canvas& c,Rect box) {
    static time_t cachedMinute=-1;
    static std::string clockLabel,dateLabel;
    const time_t now=time(nullptr);
    if(now<0)return;
    if(now/60!=cachedMinute){
        tm civil{};
        bool utc=false;
#ifdef PSTUBE_PS5_MENU_CLOCK
        time_t local=now;
        utc=sceKernelConvertUtcToLocaltime(now,&local,nullptr,nullptr)!=0;
        if(utc)local=now;
        if(!gmtime_r(&local,&civil))return;
#else
        if(!localtime_r(&now,&civil))return;
#endif
        static const char* months[]={"Jan","Feb","Mar","Apr","May","Jun","Jul","Aug","Sep","Oct","Nov","Dec"};
        if(civil.tm_mon<0 || civil.tm_mon>11)return;
        char text[64];
        snprintf(text,sizeof(text),"%02d:%02d%s",civil.tm_hour,civil.tm_min,utc?" UTC":"");
        clockLabel=text;
        snprintf(text,sizeof(text),"%d %s %d",civil.tm_mday,months[civil.tm_mon],civil.tm_year+1900);
        dateLabel=text;cachedMinute=now/60;
    }
    c.roundedRect(box,18,0xff172231);
    c.centeredBoldText(clockLabel,{box.x,box.y+5,box.w,53},44,white);
    c.centeredBoldText(dateLabel,{box.x,box.y+58,box.w,28},20,muted);
}
void drawBrowse(Canvas& c,const BrowseView& v) {
    c.origin(0);c.clip({0,0,1920,1080});c.rect(0,0,1920,1080,background);
    double expanded=v.sidebarExpansion<0?(v.sidebar?1:0):std::max(0.0,std::min(1.0,v.sidebarExpansion));
    int shift=(int)std::lround(-288*(1-expanded));c.origin((int)std::lround(-300*(1-expanded)));
    c.rect(0,0,300,1080,0xff101010);c.rect(28,24,246,120,v.sidebar && v.menu==-1?red:0xff202020);
    if(v.linked && v.accountImage) {const int size=std::max(32,std::min(88,v.accountImageSize));if(v.accountImageRound){c.roundedRect({38,37,size+4,size+4},(size+4)/2,0xff26699a);c.roundedImage(*v.accountImage,{40,39,size,size},size/2,v.sidebar && v.menu==-1?red:0xff202020);}else c.image(*v.accountImage,{40,39,size,size});}else {if(v.accountImageRound){const int size=std::max(32,std::min(88,v.accountImageSize));c.roundedRect({38,37,size+4,size+4},(size+4)/2,0xff26699a);c.roundedRect({40,39,size,size},size/2,0xff265779);c.text("G",40+size/4,39+size/6,size/2,white,size);}else {c.rect(40,39,88,88,0xff265779);c.text("G",62,57,43,white,60);}}
    c.text(v.linked?(v.accountName.empty()?"Account":v.accountName):(v.guestOnly?"Guest":"login"),140,45,22,white,126,2);
    if(v.linked) c.text("Accounts",140,102,17,muted,125);c.text("PStube",48,151,32,white,220);
    const char* menuIcons[]={"icon_home","action_search","icon_subscriptions","icon_channels","icon_history","icon_playlist","lb_ic_thumb_up","icon_music","icon_gaming","icon_live","icon_news","icon_shorts","icon_playlist","icon_history","icon_settings","action_screen_off"};
    for(int slot=0;slot<(v.menuItems.empty()?MenuCount:(int)v.menuItems.size());++slot) {int i=v.menuItems.empty()?slot:v.menuItems[slot];if(i<0 || i>=MenuCount)continue;
        if(i==Sponsor){
            const bool selected=v.sidebar && v.menu==Sponsor;
            c.roundedRect({30,946,246,44},14,selected?0xff203f5c:0xff172231);
            c.text("♥",47,952,29,0xffff91be,34);
            c.text(menuLabel(i),84,955,23,selected?white:muted,174);
            continue;
        }
        int y=209+slot*46;if(v.menu==i) {c.rect(30,y-5,246,43,v.sidebar?0xffeeeeee:0xff343434);c.rect(30,y-5,5,43,red);}c.icon(menuIcons[i],{47,y+8,26,26},v.menu==i && v.sidebar?0xff161616:white);c.text(menuLabel(i),84,y+4,24,v.menu==i && v.sidebar?0xff161616:(v.menu==i?white:muted),187);}
    c.centeredBoldText(v.buildLabel,{30,996,246,22},20,muted);
    c.text("OPTIONS  Exit",48,1031,19,muted,225);
    c.origin(0);
    if(expanded>0)drawMenuClock(c,{1586,int(std::lround(118*expanded))-98,292,92});
    if(v.contentHidden){c.origin(0);return;}
    c.origin(shift);c.text(v.heading,354,65,42,white,1400);c.text(v.subtitle,356,123,23,muted,1480);
    if(v.linked && expanded==0) c.text((v.accountName.empty()?"YouTube account":v.accountName)+" logged in",1320-shift,64,24,white,490,2);
    const int clipLeft=320+shift;c.clip({clipLeft,165,1900-clipLeft,821});
    auto centeredOffset=[](double row,int stride,int cardY,int cardHeight) {
        return row-std::min(1.0,row)*((165+986-cardHeight)*0.5-cardY)/stride;
    };
    const int landscapeHeight=(360+int(std::lround(72*(1-expanded))))*9/16+119;
    auto card=[&](size_t index,int x,int y,bool portrait,int portraitWidth=300) {
        if(index>=v.videos.size()) return;const auto& item=v.videos[index];bool focused=index==v.selected && !v.sidebar && (v.channelRail.empty() || !v.channelFocus);
        int w=portrait?portraitWidth:360+(int)std::lround(72*(1-expanded)),ih=portrait?(w*16+8)/9:w*9/16,h=ih+119;uint32_t border=focused?red:background;
        c.roundedRect({x-4,y-4,w+8,h+8},22,border);c.roundedRect({x,y,w,h},18,0xff171717);
        auto image=v.thumbnails.find(item.id);if(image!=v.thumbnails.end() && image->second) c.roundImageTop(*image->second,{x,y,w,ih},18,border);
        else {c.roundedRect({x,y,w,ih},18,0xff202020);c.playIcon(x+w/2-18,y+ih/2-18,36,muted);}
        if(auto percent=cardProgressPercent(item,v.library)){c.rect(x+4,y+ih-7,w-8,5,0xff5a5a5a);c.rect(x+4,y+ih-7,(w-8)*int(percent)/100,5,0xffff3030);}
        if(focused) c.marquee(item.title,x+14,y+ih+6,25,white,w-28,v.selectedSeconds);else c.text(item.title,x+14,y+ih+6,25,white,w-28);
        c.text(item.channel+(item.subscribers.empty()?"":" · "+item.subscribers),x+14,y+ih+38,21,muted,w-28);
        c.text(item.views+(item.published.empty()?"":(item.views.empty()?"":" · ")+item.published),x+14,y+ih+65,19,muted,w-28);
        c.icon("lb_ic_thumb_up",{x+14,y+ih+96,19,19},muted);c.text(item.likes.empty()?"—":item.likes,x+36,y+ih+92,19,muted,w/3);
        c.icon("lb_ic_thumb_down",{x+w/2,y+ih+96,19,19},muted);c.text(item.dislikes.empty()?"—":item.dislikes,x+w/2+22,y+ih+92,19,muted,w/3);
        if(item.badge=="LIVE" || item.badge=="Live" || item.badge=="LIVE NOW"){c.roundedRect({x+w-100,y+ih-40,88,30},6,0xffcc1624);c.centeredBoldText("LIVE",{x+w-100,y+ih-40,88,30},21,white);}else if(!item.badge.empty()) {c.roundedRect({x+w-88,y+ih-29,80,23},5,0xff171717);c.text(item.badge,x+w-82,y+ih-28,16,white,74);}
    };
    if(v.channelList && !v.channelRail.empty()) {
        int first=std::max(0,int(std::floor(v.channelOffset))-1),last=std::min(int(v.channelRail.size()),first+10);
        for(int i=first;i<last;++i){const auto& item=v.channelRail[i];int y=190+int(std::lround((i-v.channelOffset)*90));bool focus=size_t(i)==v.channelCursor && !v.sidebar;
            c.roundedRect({350,y,320,80},12,focus?(v.channelFocus?red:0xff24445c):0xff171717);auto image=v.thumbnails.find(item.id);
            if(image!=v.thumbnails.end() && image->second)c.roundedImage(*image->second,{360,y+9,62,62},31,focus?(v.channelFocus?red:0xff24445c):0xff171717);
            c.text(item.title,434,y+14,23,white,225,2);
        }
        c.clip({clipLeft+380,165,1520-clipLeft,821});int columns=3,spacing=376+int(std::lround(72*(1-expanded)));
        double offset=v.verticalOffset<0?double(v.selected/3):v.verticalOffset;offset=centeredOffset(offset,400,190,landscapeHeight);int rowFirst=std::max(0,int(std::floor(offset))-1),rowLast=std::min(int((v.videos.size()+2)/3),rowFirst+4);
        for(int row=rowFirst;row<rowLast;++row)for(int col=0;col<columns;++col)card(size_t(row)*3+col,714+col*spacing,190+int(std::lround((row-offset)*400)),false);
    } else if(v.channelList) {
        double offset=v.verticalOffset<0?(double)resultFirst(v.selected,true):v.verticalOffset;
        int first=std::max(0,(int)std::floor(offset)-1),end=std::min((int)v.videos.size(),(int)std::floor(offset)+8);
        for(int i=first;i<end;++i) {int y=190+(int)std::lround((i-offset)*114);bool focused=(size_t)i==v.selected && !v.sidebar;c.roundedRect({350,y,1490,108},12,focused?red:0xff171717);auto image=v.thumbnails.find(v.videos[i].id);if(image!=v.thumbnails.end() && image->second) c.image(*image->second,{370,y+10,160,88});c.text(v.videos[i].title,566,y+14,28,white,1020,2);c.text("Open channel videos",568,y+66,20,muted,950);}
    } else if(!v.shelves.empty()) {
        size_t active=selectedShelf(v.shelves,v.selected);double offset=v.verticalOffset<0?(double)active:v.verticalOffset;offset=centeredOffset(offset,410,204,landscapeHeight);
        int first=std::max(0,(int)std::floor(offset)-1),end=std::min((int)v.shelves.size(),(int)std::floor(offset)+4);
        for(int r=first;r<end;++r) {const auto& shelf=v.shelves[r];int y=170+(int)std::lround((r-offset)*410);c.text(shelf.title,354,y,26,white,1330);size_t cursor=(size_t)r==active?v.selected-shelf.first:shelf.cursor;
            double horizontal=(size_t)r<v.shelfOffsets.size()?v.shelfOffsets[r]:carouselTarget(cursor,shelf.count);
            const int portraitWidth=(landscapeHeight-119)*9/16;
            const int pitch=shelf.portrait?portraitWidth+16:376+int(std::lround(72*(1-expanded)));
            int begin=std::max(0,int(std::floor(horizontal))-1);
            int last=std::min(int(shelf.count),int(std::floor(horizontal))+(shelf.portrait?13:6));
            for(int col=begin;col<last;++col)card(shelf.first+size_t(col),366+int(std::lround((col-horizontal)*pitch)),y+34,shelf.portrait,portraitWidth);
            c.text(std::to_string(cursor+1)+" / "+std::to_string(shelf.count),1725-shift,y,17,muted,130);
        }
    } else {
        int cols=v.shorts?5:ResultColumns,spacing=v.shorts?318:376+(int)std::lround(72*(1-expanded)),rowHeight=v.shorts?800:400;
        double offset=centeredOffset(v.verticalOffset<0?double(v.selected/cols):v.verticalOffset,rowHeight,190,v.shorts?653:landscapeHeight);
        int first=std::max(0,(int)std::floor(offset)-1),end=std::min((int)((v.videos.size()+cols-1)/cols),(int)std::floor(offset)+(v.shorts?3:4));
        for(int row=first;row<end;++row) for(int col=0;col<cols;++col) card((size_t)row*cols+col,354+col*spacing,190+(int)std::lround((row-offset)*rowHeight),v.shorts);
    }
    c.clip({0,0,1920,1080});
    if(v.videos.empty()) {c.text(v.busy?"Loading videos...":"No videos here yet",v.channelRail.empty()?440:790,330,36,white,1100);c.text("Press TRIANGLE to search or LEFT for the menu.",v.channelRail.empty()?440:790,400,25,muted,1100,2);}
    if(!v.videos.empty()) c.text(std::to_string(v.selected+1)+" / "+std::to_string(v.videos.size()),1700-shift,133,22,muted,150);
    c.rect(340,1004,1520-shift,1,0xff333333);
    const bool hasVideo=!v.sidebar && !v.channelList && v.selected<v.videos.size();
    const int infoWidth=1480-shift,titleWidth=infoWidth*44/100;
    const auto& detail=!v.toast.empty()?v.toast:hasVideo?v.videos[v.selected].title:v.status;
    const auto& summary=hasVideo && !v.description.empty()?v.description:v.controlHint;
    c.marquee(detail,356,1025,23,white,titleWidth-24,v.selectedSeconds);
    c.marquee(summary,356+titleWidth,1027,20,muted,infoWidth-titleWidth,v.selectedSeconds);
    c.origin(0);
}
void drawSearchQuery(Canvas& c,const Keyboard& k,Rect box,int size,uint32_t color) {
    if(k.value.empty() && !k.editing){c.text("Search videos and channels",box.x,box.y,size,color,box.w);return;}
    const std::string text=k.value+(k.editing?"|":"");
    int width=0;
    for(size_t at=0;at<text.size();)width+=c.glyphAdvance(codepoint(text,at),size);
    size_t first=0;
    while(first<text.size() && width>box.w)width-=c.glyphAdvance(codepoint(text,first),size);
    c.text(text.substr(first),box.x,box.y,size,color,box.w);
}
void drawSearchKeys(Canvas& c,const Keyboard& k,int top) {
    for(int row=0;row<5;++row) for(int col=0;col<(row==4?5:10);++col) {
        const Rect key{326+64*k.keyStart(row,col),top+row*76,64*k.keyWidth(row,col)-12,64};
        const bool focus=k.editing && k.row==row && k.column==col;
        const bool mode=row==4 && ((!col && k.upper && !k.symbols) || (col==1 && k.symbols));
        c.roundedRect(key,13,focus?0xff77ccff:mode?0xff274c69:row==4?0xff233448:0xff1b2837);
        c.centeredBoldText(k.label(row,col),key,row==4 || (row==3 && col==9)?23:29,focus?0xff0b1018:0xfff6f8fc);
    }
}
void drawKeyboard(Canvas& c,const Keyboard& k) {
    c.origin(0);c.clip({0,0,1920,1080});c.rect(0,0,1920,1080,0xff0b1018);
    const Rect field{326,72,1268,88};
    c.roundedRect(field,26,k.historyIndex<0?0xff77ccff:0xff283747);
    c.roundedRect({329,75,1262,82},23,0xff172231);
    c.icon("action_search",{355,100,32,32},0xff77ccff);
    drawSearchQuery(c,k,{410,94,1144,52},33,white);
    c.text("Recent searches",326,209,29,white);
    if(k.recent.empty())c.text("Your recent searches will appear here.",352,286,24,muted);
    const int sheetTop=1080-int(std::lround(544*k.sheetProgress));
    const int visibleRows=std::min(int(k.historyRows),(sheetTop-272)/76);
    for(int i=k.firstRecent();i<std::min(int(k.recent.size()),k.firstRecent()+visibleRows);++i){
        int y=272+(i-k.firstRecent())*76;
        if(k.historyIndex==i)c.roundedRect({326,y,1268,68},14,0xff203f5c);
        c.icon("icon_history",{354,y+20,28,28},muted);
        c.text(k.recent[i],408,y+16,26,white,1150);
    }
    const bool sheet=k.sheetProgress>0;
    if(sheet){
        c.rect(0,sheetTop,1920,544,0xff111b28);c.rect(0,sheetTop,1920,2,0xff283747);
        drawSearchKeys(c,k,sheetTop+40);
        c.text("Square  Shift     L1  Delete     R1  Search     Circle  Hide keyboard",326,sheetTop+445,23,muted,1268);
    }else c.text("Cross  Select     Circle  Back",326,1006,23,muted);
}
void drawAccountOptions(Canvas& c,int selected,const std::string& name,const std::string& status,int startup,unsigned saved,bool linked,bool confirming) {
    c.rect(310,170,1610,830,0xff102941);c.text("Accounts",390,205,40,white,1390);
    c.text("Active: "+(linked?(name.empty()?std::string("Linked account"):name):std::string("Guest"))+"  ·  "+std::to_string(saved)+" saved",390,274,27,white,1400);
    c.text("Startup: "+(startup<0?std::string("Last selected account"):startup==0?std::string("Guest"):"Saved account "+std::to_string(startup)),390,320,24,muted,1400);
    if(confirming){
        c.text("Sign out of this PS5?",390,407,38,white,1380);
        c.text("This removes the current saved login and its local search history.",390,497,27,white,1400,2);
        c.text("CROSS  Sign out     CIRCLE  Cancel",390,678,28,white,1380);
        return;
    }
    const char* rows[]={linked?"Sign in with another account":"Sign in with a code","Rotate to next saved account","Use Guest (keep saved accounts)","Set current account as startup default","Restore last selected account at startup","Sign out of this PS5"};
    for(int i=0;i<(linked?6:5);++i) {const int y=382+i*65;c.rect(382,y,1410,57,i==selected?red:0xff19334e);c.text(rows[i],407,y+12,26,white,1360);}
    c.text(status,390,818,23,muted,1380,2);c.text("UP / DOWN  Choose     CROSS  Select     CIRCLE  Back",390,918,24,muted,1400);
}
void drawAccount(Canvas& c,const std::string& status,const std::string& code,const std::string& url) {
    c.rect(310,170,1610,830,0xff102941);c.text("Google / YouTube login",390,210,40,white,1400);
    c.text(status,390,285,27,white,1350,2);
    if(!code.empty()) {
        c.text("1. Scan with your phone",390,395,31,white,780);
        c.text("2. Enter this code and approve sign-in",390,455,28,muted,780,2);
        c.text(code,390,555,56,white,800);c.text(url,390,654,23,muted,800,2);
        c.accountQr(url,1330,392,9);
    } else c.text("Link this console securely with your Google account.",390,400,30,muted,1350,2);
    c.text("CROSS  New sign-in code     CIRCLE  Back to accounts",390,880,25,muted,1350,2);
}
void drawSettings(Canvas& c,const Library& library,int selected) {
    c.rect(310,170,1610,780,background);const auto& p=library.preferences;
    const std::string rows[]={"Default quality limit: "+qualityLabel(p.height),p.seconds?"Playback limit: "+std::to_string(p.seconds)+" seconds":"Playback: Full video","At video end: "+std::string(endModeLabel(p.endMode)),"Clear local playback history","YouTube account","Frame rate: up to "+std::to_string(p.maxFps)+" fps","Audio: "+std::string(p.audioLanguage=="en"?"English":"Original"),"Video decoder: "+std::string(p.softwareCodecs?(p.preferAv1?"AV1 first (experimental)":"VP9 first (experimental)"):"Native AVC"),"CPU scaler: "+std::to_string(p.scalerThreads)+" threads"};
    for(int i=0;i<9;++i) {c.rect(370,202+i*59,1430,53,selected==i?white:0xff292929);c.text(rows[i],400,212+i*59,27,selected==i?0xff151515:white,1370);}
    c.text("LEFT / RIGHT or CROSS changes the selected setting.",390,749,25,muted,1360);
    c.text("30 fps is recommended. 60 fps is experimental. Display output is 1080p.",390,802,24,muted,1330,2);
    c.text("Supported quality target: up to 1080p. 1440p / 2160p are unsupported per-video experiments.",390,872,23,muted,1330,2);
}
void drawPlayer(Canvas& c,const Video& video,const Image& frame,bool controls,bool paused,bool ended,uint64_t position,unsigned duration,int height,int control,bool debug,bool settingsSidebar,bool live,EndMode endMode) {
    if(settingsSidebar) {
        c.rect(0,0,1920,1080,0xff101010);c.image(frame,{0,154,1160,681});
        c.text(video.title,40,32,30,white,1060,2);
        c.text((live?"LIVE":timeText(position)+" / "+timeText(duration))+"    "+std::to_string(height)+"p",40,882,26,white,1060);
        c.text(paused?"Paused":"Video continues while settings are open",40,932,23,muted,1060);
        return;
    }
    c.image(frame,{0,0,1920,1080});
    if(!controls && !ended) return;
    auto& cache=*c.impl_;
    const std::vector<std::string> key={video.title,std::to_string(position/1000),std::to_string(duration),std::to_string(height),std::to_string(control),std::to_string(paused),std::to_string(ended),std::to_string(debug),std::to_string(live),std::to_string(static_cast<int>(endMode))};
    if(cache.playerKey!=key) {
        const auto target=c.surface_;
        auto& upper=cache.playerTop;upper.width=1920;upper.height=122;upper.pixels.resize(1920*122);
        auto& lower=cache.playerBottom;lower.width=1920;lower.height=245;lower.pixels.resize(1920*245);
        c.surface({upper.pixels.data(),1920,122,1920});
    c.rect(0,0,1920,122,0xff0c2036);c.text(video.title,65,28,35,white,1780,2);
        c.surface({lower.pixels.data(),1920,245,1920});
        const auto rect=[&](int x,int y,int w,int h,uint32_t color){c.rect(x,y-835,w,h,color);};
        const auto text=[&](const std::string& value,int x,int y,int size,uint32_t color,int width=1800,int lines=1){c.text(value,x,y-835,size,color,width,lines);};
        const auto playIcon=[&](int x,int y,int size,uint32_t color){c.playIcon(x,y-835,size,color);};
    rect(0,835,1920,245,0xff0c2036);
    const char* buttons[]={ended?"Replay":paused?"Play":"Pause","Previous","Next","-10 seconds","+10 seconds","Settings",debug?"Stats: On":"Stats: Off",endModeLabel(endMode)};
    for(int i=0;i<8;++i) {
        const int x=66+i*225;const auto ink=control==i?0xff081321:white;
        rect(x,846,215,66,control==i?red:0xff19334e);
        if(i==0 && !paused && !ended) {rect(x+18,863,7,30,ink);rect(x+32,863,7,30,ink);}
        else if(i==0) playIcon(x+18,862,32,ink);
        else if(i==1) {rect(x+16,863,5,30,ink);for(int n=0;n<31;++n) {const int half=15-abs(n-15);rect(x+39-half,863+n,half+1,1,ink);}}
        else if(i==2) {playIcon(x+16,862,32,ink);rect(x+48,863,5,30,ink);}
        else if(i==3 || i==4) {text(i==3?"-10":"+10",x+11,865,24,ink,55);}
        else if(i==5) {for(int n=0;n<3;++n) {rect(x+15,862+n*12,32,3,ink);rect(x+21+n*6,858+n*12,5,11,ink);}}
        else if(i==6) {text("i",x+25,861,29,ink,30);}
        else if(endMode==EndMode::Stop) rect(x+19,866,24,24,ink);
        else if(endMode==EndMode::Loop) {rect(x+18,866,26,3,ink);playIcon(x+39,860,16,ink);rect(x+22,888,26,3,ink);for(int n=0;n<15;++n) {const int half=7-abs(n-7);rect(x+23-half,882+n,half+1,1,ink);}}
        else {playIcon(x+16,866,25,ink);rect(x+44,866,4,25,ink);}
        text(buttons[i],x+60,865,20,ink,148);
    }
    text(std::to_string(height)+(live?"p · LIVE HLS":"p · buffered stream"),1330,944,22,muted,520);
    rect(66,921,1788,6,0xff5a5a5a);const int progress=duration?std::min(1788,(int)(std::min((uint64_t)duration,position)*1788/duration)):0;rect(66,921,progress,6,red);
    text(live?"LIVE · "+timeText(position):timeText(position)+" / "+timeText(duration),65,944,25,white,1600);
    text("UP  Controls     CROSS  Pause / select     LEFT / RIGHT  Seek / choose     L1 / R1  Previous / next     TRIANGLE  Settings     CIRCLE  Back",65,1014,23,muted,1790);
        c.surface(target);cache.playerKey=key;
    }
    c.image(cache.playerTop,{0,0,1920,122});c.image(cache.playerBottom,{0,835,1920,245});
    // Keep the progress fill smooth without rerasterizing text each frame.
    c.rect(66,921,1788,6,0xff5a5a5a);const int progress=duration?std::min(1788,(int)(std::min((uint64_t)duration,position)*1788/duration)):0;c.rect(66,921,progress,6,red);

}
void drawPlaybackDebug(Canvas& c,const std::vector<std::string>& lines) {
    const std::vector<std::string> visible(lines.begin(),lines.begin()+std::min(lines.size(),size_t(4)));
    auto& cache=*c.impl_;
    if(!cache.debugValid || cache.debugLines!=visible) {
        auto& layer=cache.debugLayer;
        layer.width=1920;layer.height=lines.size()>3?157:122;
        layer.pixels.assign((size_t)layer.width*layer.height,0xff0c2036);
        const auto target=c.surface_;
        c.surface({layer.pixels.data(),layer.width,layer.height,layer.width});
        for(size_t i=0;i<visible.size();++i) c.text(visible[i],32,10+(int)i*35,24,white,1856);
        c.surface(target);
        cache.debugLines=visible;cache.debugValid=true;
    }
    // The complete banner has an opaque background. Reusing it avoids glyph
    // read-modify-write operations on uncached/write-combined scanout memory.
    c.image(cache.debugLayer,{0,0,1920,cache.debugLayer.height});
}

void drawPlaybackSettings(Canvas& c,const Preferences& p,int selected,int actualHeight,const std::string& available,bool debug,uint64_t) {
    c.rect(1160,140,760,940,0xff102941);
    c.text("Playback settings",1200,168,34,white,675);
    c.text("Playing "+std::to_string(actualHeight)+"p",1200,218,23,muted,675);
    c.text("Available: "+(available.empty()?"checking formats...":available),1200,258,21,muted,670,2);
    const std::string rows[]={"Video quality: up to "+qualityLabel(p.height),"Playback rate: up to "+std::to_string(p.maxFps)+" fps",
        "Decoder: "+std::string(!p.softwareCodecs?"Native AVC":p.preferAv1?"AV1 first":"VP9 first"),
        "Audio language: "+std::string(p.audioLanguage=="en"?"English":"Original"),
        "UHD recovery: "+std::string(p.autoRecovery?"On":"Off"),"Playback stats: "+std::string(debug?"On":"Off"),"Decoder threads (software): "+std::to_string(p.decoderThreads),"Scaler: "+std::string(p.scalerThreads==2?"2 threads (parallel)":"1 thread (baseline)"),"Apply changes","Close"};
    for(int i=0;i<10;++i) {const int y=318+i*55;c.rect(1186,y,708,48,i==selected?white:0xff363636);c.text(rows[i],1206,y+8,23,i==selected?0xff111111:white,665);}
    c.text("1080p supported target; higher resolutions unsupported.",1200,932,18,muted,670);
    c.text("LEFT / RIGHT  Change     CROSS  Select",1200,972,21,muted,670);
    c.text("CIRCLE  Close     Changes apply to this video",1200,1010,21,muted,670);
}
void drawQuality(Canvas& c,int selected,int actualHeight) {
    c.rect(1260,175,600,695,0xff222222);c.text("Quality for this video",1300,200,32,white,520);
    c.text("Playing "+std::to_string(actualHeight)+"p",1300,247,22,muted,520);
    for(int i=0;i<QualityCount;++i) {
        c.rect(1290,287+i*65,540,57,i==selected?white:0xff363636);
        c.text("Up to "+qualityLabel(qualityHeight(i)),1310,299+i*65,25,i==selected?0xff111111:white,500);
    }
    c.text("CROSS  Apply     CIRCLE  Cancel",1300,827,21,muted,530);
}
void drawLoading(Canvas& c,const Video& video,const std::string& status) {
    c.rect(0,0,1920,1080,background);c.rect(68,70,50,34,red);c.playIcon(85,78,17,white);
    c.text("Preparing playback",150,63,35,white,1650);c.text(video.title,130,360,42,white,1650,2);
    c.text(status,130,530,28,muted,1650,3);c.text("CIRCLE  Cancel     OPTIONS  Exit",130,938,25,muted,1650);
}
}

