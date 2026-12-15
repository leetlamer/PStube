#pragma once
#include <algorithm>
#include <cstdio>
#include <string>
#include <tuple>
#include <vector>

namespace pstube_native {
enum class VideoDelivery { Auto, File, Playlist, Segments, Dash, Server, Listed };
struct VideoFormat {
    VideoDelivery delivery=VideoDelivery::Auto;
    unsigned width=0,height=0,milliFps=0,bitrate=0,id=0;
    std::string codec;
    unsigned edge() const {return std::min(width,height);}
    bool automatic() const {return delivery==VideoDelivery::Auto;}
    bool operator==(const VideoFormat& other) const {
        return std::tie(delivery,width,height,milliFps,bitrate,id,codec)==
               std::tie(other.delivery,other.width,other.height,other.milliFps,other.bitrate,other.id,other.codec);
    }
    std::string label() const {
        if(automatic())return "Automatic";
        std::string result=std::to_string(edge())+(edge()==2160?"p (4K)  ":"p  ")+codec;
        char value[48];
        if(milliFps){
            if(milliFps%1000)snprintf(value,sizeof(value),"  %.2f fps",milliFps/1000.0);
            else snprintf(value,sizeof(value),"  %u fps",milliFps/1000);
            result+=value;
        }
        if(bitrate){snprintf(value,sizeof(value),"  %.2f Mbps",bitrate/1000000.0);result+=value;}
        return result;
    }
    std::string sourceDescription() const {
        std::string text=transport();
        if(id)text+=" · Format "+std::to_string(id);
        return text;
    }
    const char* transport() const {
        switch(delivery){
            case VideoDelivery::File:return "On demand";
            case VideoDelivery::Playlist:return "HLS";
            case VideoDelivery::Segments:return "Numbered segments";
            case VideoDelivery::Dash:return "DASH";
            case VideoDelivery::Server:return "Adaptive server stream";
            case VideoDelivery::Listed:return "Listed by YouTube · No playback source";
            default:return "Player chooses the source";
        }
    }
};
struct VideoFormatMenu {
    std::vector<VideoFormat> rows;
    VideoFormat choice,playing,verification;
    std::string notice;
    std::vector<VideoFormat> refusedSegments;
    bool segmentRefused(const VideoFormat& row) const {
        return std::find(refusedSegments.begin(),refusedSegments.end(),row)!=refusedSegments.end();
    }
    void markSegmentRefused(const VideoFormat& row) {
        if(!segmentRefused(row) && refusedSegments.size()<96)refusedSegments.push_back(row);
    }
    unsigned ceiling=2160;
    unsigned verificationStatus=0;
    void setVerification(const VideoFormat& row,unsigned status){
        verification=row;
        verificationStatus=status;
    }
    bool verificationRow(unsigned index) const {
        return index>0 && index<=rows.size() && !verification.automatic() && rows[index-1]==verification;
    }
    const char* verificationLabel() const {
        switch(verificationStatus){
            case 2:return "Verification pending";
            case 3:return "Verification required";
            default:return "Stream unavailable";
        }
    }
    bool selectRequiresRestart(const VideoFormat& row) {
        if(row==choice)return false;
        choice=row;
        notice.clear();
        return row.automatic() || !(row==playing);
    }
    bool playingFallback() const {
        return choice.automatic() && !verification.automatic() && !playing.automatic()
            && !(playing==verification) && playing.edge()<=verification.edge();
    }
    void add(const VideoFormat& row){
        if(row.automatic() || !row.edge() || std::find(rows.begin(),rows.end(),row)!=rows.end())return;
        auto rank=[](const VideoFormat& r){return std::make_tuple(r.edge(),r.milliFps,r.codec,r.bitrate);};
        auto at=std::find_if(rows.begin(),rows.end(),[&](const auto& r){return rank(row)>rank(r);});
        if(rows.size()==96 && at==rows.end())return;
        rows.insert(at,row);
        if(rows.size()>96)rows.pop_back();
    }
    void addListing(const VideoFormat& listed){
        auto matches=[&](const VideoFormat& row){
            return row.width==listed.width && row.height==listed.height && row.codec==listed.codec &&
                (!listed.milliFps || (row.milliFps+500)/1000==(listed.milliFps+500)/1000);
        };
        if(std::none_of(rows.begin(),rows.end(),matches))add(listed);
    }
    void fallback(const char* why){choice={};notice=why;}
};
inline VideoFormatMenu NativeFormats;
}
