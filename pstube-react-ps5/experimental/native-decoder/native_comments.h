#pragma once
#include "../../src/player_features.h"
namespace pstube_native {
struct NativeComment {std::string id,author,text,likes,likeAction,unlikeAction;bool liked=false;};
inline std::vector<NativeComment> NativeComments;
inline std::string NativeCommentsVideoId,NativeCommentsStatus,NativeCommentsContinuation;
inline unsigned NativeCommentRevision=0;
inline unsigned NativeCommentSelected=0;
inline std::string commentBody(const smarttube::Json* content){
    auto* runs=content?content->get("runs"):nullptr;
    if(!runs)return smarttube::nodeText(content);
    std::string text;
    for(const auto& run:runs->children){
        text+=run.string("text");
        if(auto* emoji=run.get("emoji")){
            auto id=emoji->string("emojiId");
            if(!id.empty() && static_cast<unsigned char>(id.front())>=128)text+=id;
            else if(auto* labels=emoji->get("shortcuts");labels && !labels->children.empty())text+=labels->children.front().text;
        }
        if(text.size()>=1800)break;
    }
    return text;
}
inline std::string commentActionToken(const smarttube::Json* node,unsigned depth=0){if(!node || depth>18)return {};if(auto* endpoint=node->get("performCommentActionEndpoint")){auto action=endpoint->string("action");if(!action.empty() && action.size()<=8192)return action;}if(auto* endpoint=node->get("performCommentActionEndpoint"))if(auto* actions=endpoint->get("actions"))if(!actions->children.empty() && actions->children[0].text.size()<=8192)return actions->children[0].text;for(const auto& child:node->children){auto found=commentActionToken(&child,depth+1);if(!found.empty())return found;}return {};}
struct NativeCommentPage {std::vector<NativeComment> comments;std::string continuation;
    static void collect(const char* kind,const smarttube::Json& json,void* context){auto& self=*static_cast<NativeCommentPage*>(context);if(!strcmp(kind,"continuationItemRenderer")){self.continuation=smarttube::firstString(json,"token").substr(0,8192);return;}if(strcmp(kind,"commentRenderer") && strcmp(kind,"commentEntityPayload"))return;if(self.comments.size()>=32)return;NativeComment out;
        if(!strcmp(kind,"commentRenderer")){out.id=json.string("commentId");out.author=smarttube::nodeText(json.get("authorText"));out.text=commentBody(json.get("contentText"));out.likes=smarttube::nodeText(json.get("voteCount"));if(auto* liked=json.get("isLiked"))out.liked=liked->text=="true";if(auto* buttons=smarttube::jsonPath(json,{"actionButtons","commentActionButtonsRenderer","likeButton","toggleButtonRenderer"})){if(auto* toggled=buttons->get("isToggled"))out.liked=toggled->text=="true";out.likeAction=commentActionToken(buttons->get("defaultServiceEndpoint"));out.unlikeAction=commentActionToken(buttons->get("toggledServiceEndpoint"));}}
        else{out.id=json.string("key");out.author=smarttube::nodeText(smarttube::jsonPath(json,{"author","displayName"}));out.text=smarttube::nodeText(smarttube::jsonPath(json,{"properties","content"}));}
        out.id=out.id.substr(0,256);out.author=out.author.substr(0,120);out.text=out.text.substr(0,1800);out.likes=out.likes.substr(0,32);if(out.text.empty())return;for(const auto& old:self.comments)if(!out.id.empty() && old.id==out.id)return;self.comments.push_back(std::move(out));}
};
}
