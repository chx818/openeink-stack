#pragma once
#include <string>
#include "screen_layout.h"

namespace fields {
// Visit text segments only. Numeric legacy weather rows, shapes and tag
// widgets remain entirely local.
template<class Visit>
inline bool visit(JsonObject layout,Visit fn) {
    const bool classic=layout["rows"].is<JsonArray>();
    const unsigned width=layout["width"]|0u;
    unsigned line=0;
    auto rows=layout[classic?"rows":"elements"].as<JsonArray>();
    for(JsonVariant item:rows){
        ++line;
        const unsigned size=classic?(width==212 && line<=3?12:16):item["size"].as<unsigned>();
        unsigned part=0;
        auto parts=classic?item.as<JsonArray>():item["parts"].as<JsonArray>();
        for(JsonObject seg:parts){
            ++part;
            const char *key=seg["field"]|"";
            if(!*key)continue;
            if(!m3lines::validField(key) || !fn(seg,key,line,part,size))return false;
        }
    }
    return true;
}

inline bool fits(JsonObject layout){
    // Three bytes cover each supported character, including quotes after escaping.
    size_t bytes=measureJson(layout);
    if(layout["elements"].is<JsonArray>()){
        JsonArray elems=layout["elements"].as<JsonArray>();
        for(JsonObject item:elems){
            if(!strcmp(item["shape"]|"","bar") && (item["field"]|"")[0])bytes+=2;
        }
    }
    unsigned count=0;
    return visit(layout,[&](JsonObject seg,const char *key,unsigned,unsigned,unsigned){
        if(++count>64 || !seg["text"].is<const char*>() || !seg["max_chars"].is<unsigned>())return false;
        if(!m3lines::localField(key) && !seg["font"].isNull())return false;
        const auto chars=seg["max_chars"].as<unsigned>();
        if(!chars || chars>80 || !seg["limit"].as<unsigned>())return false;
        bytes+=3*chars;
        bytes-=measureJson(seg["text"])-2;
        return true;
    }) && bytes<=m3lines::MaxLayout;
}

template<class Digest>
inline bool describe(JsonObject layout,JsonArray slots,Digest hash) {
    return visit(layout,[&](JsonObject seg,const char *key,unsigned line,unsigned part,unsigned size){
        if(m3lines::localField(key))return true;
        if(!seg["font"].isNull())return false;
        auto slot=slots.add<JsonObject>();
        slot["line"]=line;slot["part"]=part;slot["size"]=size;
        slot["limit"]=seg["limit"].as<unsigned>();
        slot["max_chars"]=seg["max_chars"].as<unsigned>();
        slot["field"]=std::string(key);
        auto text=seg["text"].as<JsonString>();
        char digest[17]{};
        hash(reinterpret_cast<const uint8_t *>(text.c_str()),text.size(),digest);
        slot["hash"]=std::string(digest);
        return !slot.isNull();
    });
}

inline bool hasLocalDynamic(const char *json) {
    return json && (strstr(json,"\"field\"") || strstr(json,"\"cal\""));
}

// Repaint on scratch JSON only. An oversized weather value keeps that segment's
// last good value without delaying unrelated changes. Never truncate warnings.
template<class Ready,class Weather>
inline bool fill(JsonObject layout,JsonObjectConst values,Ready weatherReady,Weather weather,
                 bool &changed,bool &weatherFailed) {
    if(layout["elements"].is<JsonArray>()){
        JsonArray elems=layout["elements"].as<JsonArray>();
        for(JsonObject item:elems){
            const char *shape=item["shape"]|"";
            if(!strcmp(shape,"cal") && weatherReady("date.ymd")){
                const std::string today=weather("date.ymd");
                const char *cur=item["date"]|"";
                if(today.size()==10 && today!=cur){
                    if(!item["date"].set(today))return false;
                    changed=true;
                }
            }else if(!strcmp(shape,"bar")){
                const char *key=item["field"]|"";
                if(*key && m3lines::sysField(key) && weatherReady(key)){
                    const std::string val=weather(key);
                    int pct=atoi(val.c_str());
                    if(pct<0)pct=0;
                    if(pct>100)pct=100;
                    if(!item["pct"].is<unsigned>() || item["pct"].as<unsigned>()!=unsigned(pct)){
                        item["pct"]=unsigned(pct);
                        changed=true;
                    }
                }
            }
        }
    }
    return visit(layout,[&](JsonObject seg,const char *key,unsigned,unsigned,unsigned size){
        const bool local=m3lines::localField(key);
        if(local?!weatherReady(key):!values[key].is<const char*>())return true;
        auto old=seg["text"].as<JsonString>();
        std::string text=local?weather(key):std::string(values[key].as<const char*>());
        if(text==old.c_str())return true;
        if(local && m3lines::iconField(key)){
            if(text.size()!=1 || !strchr(weather_icons::keys,text[0]) || size>seg["limit"].as<unsigned>()){
                weatherFailed=true;
                return true;
            }
        }else if(local){
            const auto px=size%16?12u:16u;
            const int fontStyle=display_fonts::styleId(seg["font"].as<const char*>());
            auto *p=reinterpret_cast<const uint8_t*>(text.data());
            const auto end=p+text.size();
            unsigned width=0,count=0,prevGap=0;
            bool prevDisp=false;
            while(p<end){
                uint32_t cp=0;
                if(!m3lines::decodeUtf8(p,end,cp) || ++count>seg["max_chars"].as<unsigned>()){
                    weatherFailed=true;
                    return true;
                }
                display_fonts::Glyph dg{};
                if(fontStyle>=0 && display_fonts::lookup(fontStyle,size,cp,dg)){
                    width+=(prevDisp?prevGap:0)+dg.w;
                    prevDisp=true;
                    prevGap=dg.gap;
                }else{
                    prevDisp=false;
                    prevGap=0;
                    auto *glyph=m3lines::glyph(cp,px);
                    if(!glyph){weatherFailed=true;return true;}
                    width+=glyph[2]*(size/px);
                }
                if(width>seg["limit"].as<unsigned>()){
                    weatherFailed=true;
                    return true;
                }
            }
        }
        changed=true;
        return seg["text"].set(text);
    });
}
} // namespace fields
