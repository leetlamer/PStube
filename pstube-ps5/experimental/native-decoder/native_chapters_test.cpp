#include "feature_stream.h"
#include "native_transport_view.h"
#include "native_transport_layout.h"
#include "native_settings_view.h"
#include <fstream>
#include <set>
#include <iterator>
#include <cassert>
#include <cstdio>
int main(int argc,char** argv){assert(argc==3 || argc==4);using namespace pstube_native;
 if(argc==4){std::ifstream input(argv[3],std::ios::binary);assert(input);FeatureStream parser;char chunk[997];while(input){input.read(chunk,sizeof(chunk));auto count=size_t(input.gcount());assert(parser.append(chunk,count)==count);}assert(parser.finish() && parser.features.chapters.size()>2);printf("PASS: upstream chapter fixture extracted %zu chapters (max retained %zu bytes)\n",parser.features.chapters.size(),parser.maxRetained);}
 const std::string document=R"({"markers":[{"chapterRenderer":{"title":{"simpleText":"Intro"},"timeRangeStartMillis":0}},{"chapterRenderer":{"title":{"simpleText":"Second"},"timeRangeStartMillis":60000}},{"macroMarkersListItemRenderer":{"title":{"simpleText":"Third"},"onTap":{"watchEndpoint":{"startTimeSeconds":120}}}}]})";
 for(size_t chunk:{1u,7u,1024u}){FeatureStream parser;for(size_t i=0;i<document.size();i+=chunk)assert(parser.append(document.data()+i,std::min(chunk,document.size()-i))==std::min(chunk,document.size()-i));assert(parser.finish() && parser.features.chapters.size()==3 && parser.features.chapters[2].startUs==120000000);NativeFeatures=parser.features;}
 {const std::string v3=R"({"macroMarkersListRenderer":{"contents":[{"title":{"simpleText":"Part one"},"startMillis":"0"},{"title":{"simpleText":"Part two"},"startMillis":"45000"}]}})";FeatureStream parser;assert(parser.append(v3.data(),v3.size())==v3.size() && parser.finish() && parser.features.chapters.size()==2 && parser.features.chapters[1].startUs==45000000);}
 assert(smarttube::descriptionChapters("0:00 Intro\n1:00 Second\n2:00 Third").size()==3);assert(smarttube::descriptionChapters("0:00 Intro\n1:99 Bad\n2:00 End").empty());assert(smarttube::descriptionChapters("0:20 Intro\n1:00 Second\n2:00 Third").empty());assert(smarttube::videoChapterAt(NativeFeatures.chapters,90000000)=="Second");
 std::set<int> reachable;int focus=0;for(int i=0;i<7;++i){reachable.insert(focus);focus=nativeTransportMove(focus,1,0);}focus=nativeTransportMove(0,0,1);for(int i=0;i<6;++i){reachable.insert(focus);focus=nativeTransportMove(focus,1,0);}assert(reachable.size()==13 && reachable.count(11) && reachable.count(12));
 smarttube::Canvas canvas;std::ifstream file(argv[1],std::ios::binary);std::vector<unsigned char> font((std::istreambuf_iterator<char>(file)),{});assert(canvas.loadFontMemory(font.data(),font.size()) && canvas.loadIcons()==27);std::vector<uint32_t> pixels(1920*1080);canvas.surface({pixels.data(),1920,1080,1920});drawNativeTimeline(canvas,90000000,180000000);assert(pixels[872*1920+660]==0xff080f18 && pixels[872*1920+655]==0xff329dff);assert(pixels[872*1920+1260]==0xff080f18);drawNativeSettingsCards(canvas,4);assert(pixels[750*1920+380]==0xff226bb5);
 FILE* out=fopen(argv[2],"wb");assert(out);fprintf(out,"P6\n1920 1080\n255\n");for(auto color:pixels){unsigned char rgb[]={static_cast<unsigned char>(color>>16),static_cast<unsigned char>(color>>8),static_cast<unsigned char>(color)};assert(fwrite(rgb,1,3,out)==3);}assert(!fclose(out));puts("PASS: chunked chapter metadata, timestamp validation, chapter gaps, 13 reachable controls and category cards");
}
