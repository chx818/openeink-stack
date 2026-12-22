#pragma once
#include <ArduinoJson.h>
#include <cstdint>
#include <cstring>
#include "m3_line_font.h"
#include "panel_assets.h"
#include "weather_icons.h"
#include "display_fonts.h"

namespace m3lines {
constexpr size_t Width=200, Height=18, Stride=25, RowSize=Stride*Height;
constexpr size_t Offset=360, Bytes=RowSize*2, CardSize=1264, MaxLayout=12288;
constexpr size_t GlyphSize=35;
static_assert(Offset+Bytes+4==CardSize && sizeof(Font)%GlyphSize==0);

// Identical records to the standalone HTML tool: codepoint, advance, 16 MSB-first rows.
inline const uint8_t *glyph(uint32_t cp, unsigned px=16) {
    const auto *table=px==12?screen::Font12:Font;
    const unsigned step=3+px*2;
    size_t lo=0,hi=(px==12?sizeof(screen::Font12):sizeof(Font))/step;
    while(lo<hi) {
        size_t mid=lo+(hi-lo)/2;
        const auto *g=table+mid*step;
        uint32_t code=g[0]*256u+g[1];
        if (code==cp) return g;
        if (code<cp) lo=mid+1;
        else hi=mid;
    }
    return nullptr;
}
inline bool decodeUtf8(const uint8_t *&p,const uint8_t *end,uint32_t &cp) {
    uint32_t c=*p++;
    if (c<128) { cp=c; return true; }
    if (c<0xc2 || c>=0xf0) return false;
    int extra=c<0xe0?1:2;
    c&=extra==1?31:15;
    if (end-p<extra) return false;
    for (int i=0;i<extra;++i) {
        if ((*p&0xc0)!=0x80) return false;
        c=(c<<6)|(*p++&63);
    }
    if ((extra==2 && c<2048) || (c>=0xd800 && c<=0xdfff)) return false;
    cp=c;
    return true;
}
inline const uint8_t *decode(const uint8_t *&p,const uint8_t *end,unsigned px=16) {
    uint32_t c=0;
    return decodeUtf8(p,end,c) ? glyph(c,px) : nullptr;
}
inline constexpr const char *weatherKeys[]={
    "weather.condition","weather.temp","weather.range","weather.low","weather.high",
    "weather.direction","weather.scale","weather.wind","weather.alert","weather.alert_or_wind",
    "weather.chance","weather.nowcast",
    "weather.h0.time","weather.h0.rain",
    "weather.h1.time","weather.h1.rain",
    "weather.h2.time","weather.h2.rain",
    "weather.h3.time","weather.h3.rain",
    "weather.h4.time","weather.h4.rain",
    "weather.h5.time","weather.h5.rain",
    "weather.feels","weather.humidity","weather.uv","weather.aqi","weather.sunrise","weather.sunset",
    "weather.icon","weather.d0.icon","weather.d1.icon","weather.d2.icon","weather.d3.icon","weather.d4.icon",
    "weather.d0.date","weather.d0.condition","weather.d0.range","weather.d0.rain",
    "weather.d1.date","weather.d1.condition","weather.d1.range","weather.d1.rain",
    "weather.d2.date","weather.d2.condition","weather.d2.range","weather.d2.rain",
    "weather.d3.date","weather.d3.condition","weather.d3.range","weather.d3.rain",
    "weather.d4.date","weather.d4.condition","weather.d4.range","weather.d4.rain"
};
inline constexpr const char *sysKeys[]={
    "date.ymd","date.md","date.ym","date.year","date.day","date.weekday","date.week","date.weeknum",
    "lunar.short","lunar.ganzhi","lunar.day",
    "term.next","term.next_in",
    "moon.label","moon.pct",
    "progress.day","progress.week","progress.month","progress.year",
    "countdown.newyear","countdown.spring"
};
inline bool sysField(const char *id) {
    if(!id)return false;
    for(auto name:sysKeys)
        if(!strcmp(id,name))return true;
    return false;
}
inline bool namedLocal(const char *id){
    return id && !strncmp(id,"local.",6) && id[6] && id[6]!='-' && id[6]!='_' &&
        strlen(id)<=64 && strspn(id+6,"abcdefghijklmnopqrstuvwxyz0123456789_-")==strlen(id+6);
}
inline bool localField(const char *id) {
    if(namedLocal(id) || sysField(id))return true;
    for(auto name:weatherKeys)
        if(!strcmp(id,name))return true;
    return false;
}
inline bool iconField(const char *key) {
    return key && !namedLocal(key) && strstr(key,".icon")!=nullptr && localField(key);
}
inline bool validField(const char *id) {
    if(!id || !*id || strlen(id)>64)return false;
    return localField(id) || (id[0]!='-' && id[0]!='_' &&
        strspn(id,"abcdefghijklmnopqrstuvwxyz0123456789_-")==strlen(id));
}
// A budget limits the worst case width, independently of actual advances.
template<class Pixel>
inline bool paint(JsonVariantConst spec,unsigned width,unsigned size,unsigned maxParts,Pixel pixel) {
    if (!spec.is<JsonArrayConst>() || spec.size()>maxParts) return false;
    const unsigned px=size%16?12:16, scale=size/px;
    if (!scale || scale>4 || px*scale!=size) return false;
    unsigned x=0, reserved=0, automatic=0, autoWidth=0;
    for (JsonObjectConst s : spec.as<JsonArrayConst>()) {
        for (JsonPairConst kv : s) {
            const char *k=kv.key().c_str();
            if(strcmp(k,"text") && strcmp(k,"gap") && strcmp(k,"limit") && strcmp(k,"field") &&
               strcmp(k,"max_chars") && strcmp(k,"auto") && strcmp(k,"bold") && strcmp(k,"font"))
                return false;
            if(kv.value().isNull())return false;
        }
        const char *field=s["field"].as<const char*>();
        if(!s["field"].isNull() && !field)return false;
        if(field && (!validField(field) || s["field"].as<JsonString>().size()!=strlen(field) ||
            !s["max_chars"].is<unsigned>() || !s["max_chars"].as<unsigned>() ||
            s["max_chars"].as<unsigned>()>80 || !s["limit"].as<unsigned>()))return false;
        if(!field && (!s["max_chars"].isNull() || !s["auto"].isNull()))return false;
        if(!s["auto"].isNull() && s["auto"]!=true)return false;
        unsigned bold=0;
        if(!s["bold"].isNull()){
            if(!s["bold"].is<unsigned>())return false;
            bold=s["bold"].as<unsigned>();
            if(bold!=1 && bold!=2)return false;
        }
        int fontStyle=-1;
        if(!s["font"].isNull()){
            const char *fn=s["font"].as<const char*>();
            if(!fn || s["font"].as<JsonString>().size()!=strlen(fn))return false;
            fontStyle=display_fonts::styleId(fn);
            if(fontStyle<0)return false;
        }
        if (!s["text"].is<const char *>() || !s["gap"].is<unsigned>() || !s["limit"].is<unsigned>())
            return false;
        unsigned gap=s["gap"],limit=s["limit"];
        if (gap>width || limit>width) return false;
        if (field && s["auto"]==true) {
            if (s["max_chars"].as<unsigned>()!=limit*2/size) return false;
            ++automatic;
            autoWidth+=limit;
        }
        auto text=s["text"].as<JsonString>();
        if ((!text.size() && !field) || text.size()>256) return false;
        if (!text.size()) {
            if(iconField(field))return false;
            reserved+=gap+limit;
            if(reserved>width)return false;
            continue;
        }
        unsigned count=0;
        auto *p=reinterpret_cast<const uint8_t *>(text.c_str());
        const auto *end=p+text.size();
        x+=gap;
        unsigned start=x;
        if (iconField(field)) {
            if (fontStyle>=0 || bold>1 || text.size()!=1 || !strchr(weather_icons::keys,*p) || x+size>width)return false;
            const auto *mask=weather_icons::mask(*p,bold==1);
            for(unsigned dy=0;dy<size;dy++)for(unsigned dx=0;dx<size;dx++){
                if(mask[(2*dy+1)*16/size] & (0x80000000u>>((2*dx+1)*16/size)))pixel(x+dx,dy);
            }
            x+=size;
        } else {
            bool prevDisp=false;
            unsigned prevGap=0;
            while (p<end) {
                if(field && ++count>s["max_chars"].as<unsigned>())return false;
                uint32_t cp=0;
                if(!decodeUtf8(p,end,cp))return false;
                display_fonts::Glyph dg{};
                if(fontStyle>=0 && display_fonts::lookup(fontStyle,size,cp,dg)){
                    const unsigned pad=prevDisp?prevGap:0;
                    if(x+pad+dg.w>width)return false;
                    x+=pad;
                    for(unsigned y=0;y<dg.h;++y){
                        const uint8_t *rowPtr=dg.rows+y*dg.rowBytes;
                        for(unsigned k=0;k<dg.w;++k)
                            if(rowPtr[k>>3]&(128u>>(k&7)))pixel(x+k,y);
                    }
                    x+=dg.w;
                    prevDisp=true;
                    prevGap=dg.gap;
                    continue;
                }
                prevDisp=false;
                prevGap=0;
                auto *g=glyph(cp,px);
                if (!g || x+g[2]*scale>width) return false;
                const unsigned sw=g[2]*scale, sh=px*scale;
                auto origBit=[&](unsigned tx,unsigned ty)->bool{
                    const unsigned ry=ty/scale, rx=tx/scale;
                    return ((g[3+2*ry]*256u+g[4+2*ry])&(0x8000u>>rx))!=0;
                };
                auto midBit=[&](unsigned tx,unsigned ty)->bool{
                    return origBit(tx,ty) ||
                        (bold>=1 && tx>0 && origBit(tx-1,ty) && (tx+1>=sw || !origBit(tx+1,ty)));
                };
                for(unsigned ty=0;ty<sh;++ty) for(unsigned tx=0;tx<sw;++tx) {
                    const bool on=midBit(tx,ty) ||
                        (bold==2 && ty>0 && midBit(tx,ty-1) && (ty+1>=sh || !midBit(tx,ty+1)));
                    if(on) pixel(x+tx,ty);
                }
                x+=sw;
            }
        }
        if (limit && x-start>limit) return false;
        reserved+=gap+(limit?limit:x-start);
        if (reserved>width) return false;
    }
    if(automatic) {
        if(reserved!=width)return false;
        unsigned i=0;
        for(JsonObjectConst s:spec.as<JsonArrayConst>())if(s["auto"]==true){
            if(s["limit"].as<unsigned>()!=autoWidth/automatic+(i++<autoWidth%automatic))return false;
        }
    }
    return true;
}
// null preserves the original bitmap. An empty array is an explicit blank row.
// Each segment uses its actual width, with an optional independent pixel budget.
inline bool row(JsonVariantConst spec,uint8_t *dst) {
    if (spec.isNull()) return true;
    memset(dst,0,RowSize);
    return paint(spec,Width,16,4,[&](unsigned x,unsigned y){
        dst[(1+y)*Stride+x/8]|=128u>>(x%8);
    });
}
inline bool compose(JsonObjectConst layout,const uint8_t *base,uint8_t *card) {
    if (!base || !card || layout.size()!=1 || !layout["rows"].is<JsonArrayConst>() ||
        layout["rows"].size()!=2) return false;
    uint8_t pixels[Bytes];
    memcpy(pixels,base+Offset,Bytes);
    for (int i=0;i<2;++i)
        if (!row(layout["rows"][i],pixels+i*RowSize)) return false;
    if (base!=card) memcpy(card,base,CardSize);
    memcpy(card+Offset,pixels,Bytes);
    return true;
}
} // namespace m3lines
