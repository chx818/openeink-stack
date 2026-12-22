#pragma once
#include "astro_calendar.h"
#include "m3_lines.h"
#include "m3_local.h"

namespace screen {
// Physical canvas, independently of the product name or chip.
struct Canvas {
    unsigned width,height,bytes,sideWidth,sideHeight,sideFont,lowerWidth,lowerHeight;
    const uint8_t *initial,*style;
    unsigned offset(unsigned i) const {
        const unsigned side=sideWidth/8*sideHeight;
        return i<3 ? i*side : 3*side+(i-3)*lowerWidth/8*lowerHeight;
    }
    unsigned stride(unsigned i) const {return (i<3?sideWidth:lowerWidth)/8;}
    unsigned heightAt(unsigned i) const {return i<3?sideHeight:lowerHeight;}
};
inline constexpr uint8_t Style250[32]={0,0,0,128,9,22,164,20,9,77,9,73,232,2,8,2,244,2,0,33,78,111,67,11,20,5,28,47,5};
inline constexpr Canvas low{212,104,1264,64,15,12,200,18,m3local::Initial,m3local::ClassicStyle};
inline constexpr Canvas high{250,122,1728,80,17,16,232,21,Initial250,Style250};
inline const Canvas *classic(unsigned w,unsigned h) {
    return w==low.width && h==low.height?&low:w==high.width && h==high.height?&high:nullptr;
}
// Weather is one optional input. Copy from an independent raster so repeated,
// reordered and disabled subscriptions never overwrite each other.
inline void weather(const Canvas &c,const int8_t *sources,const uint8_t *src,uint8_t *card) {
    for(unsigned i=0;i<5;++i) {
        int source=sources[i];
        if(source<0 || source>=3) continue;
        uint8_t *dst=card+c.offset(i);
        memset(dst,0,c.stride(i)*c.heightAt(i));
        const auto top=(c.heightAt(i)-c.sideHeight)/2;
        for(unsigned y=0;y<c.sideHeight;++y)
            memcpy(dst+(y+top)*c.stride(i),src+c.offset(source)+y*c.sideWidth/8,c.sideWidth/8);
    }
}
// Called on scratch storage only. null restores the original raster and [] clears.
inline bool clock(const Canvas &c,JsonObjectConst layout,const uint8_t *base,uint8_t *card,int8_t *sources) {
    if (layout.size()!=2 || !layout["width"].is<unsigned>() || layout["width"]!=c.width ||
        !layout["rows"].is<JsonArrayConst>() || layout["rows"].size()!=5) return false;
    memcpy(card,base,c.bytes);
    for(unsigned i=0;i<5;++i) {
        const auto row=layout["rows"][i];
        sources[i]=-1;
        if (row.isNull()) continue;
        if (row.is<unsigned>()) {
            if (row.as<unsigned>()>=3) return false;
            sources[i]=row.as<unsigned>();
            continue;
        }
        const auto stride=c.stride(i),height=c.heightAt(i),font=i<3?c.sideFont:16u;
        auto *dst=card+c.offset(i);
        memset(dst,0,stride*height);
        if(!m3lines::paint(row,stride*8,font,16,[&](unsigned x,unsigned y){
            dst[(y+(height-font)/2)*stride+x/8]|=128u>>(x%8);
        })) return false;
    }
    return true;
}
// Only native widgets consume tag time. Weather timestamps and remote text
// are snapshots, even if the displayed string looks like a clock.
enum class TimeUse : uint8_t { None, Calendar, Clock };
inline TimeUse timeUse(JsonObjectConst layout) {
    TimeUse role=TimeUse::None;
    for (auto item:layout["elements"].as<JsonArrayConst>()) {
        unsigned op=item["widget"][0] | 0u;
        if ((op>=1 && op<=3) || op==11) return TimeUse::Clock;
        if ((op>=4 && op<=7) || op==9 || op==10) role=TimeUse::Calendar;
    }
    return role;
}
// Deterministic integer rounded-rect hit test (identical to management_page.h).
inline bool inRRect(int dx,int dy,int w,int h,int rad) {
    if(dx<0 || dy<0 || dx>=w || dy>=h)return false;
    const int half=(w<h?w:h)/2;
    const int r=rad<0?0:(rad>half?half:rad);
    if(r<=1)return true;
    const int cx=dx<r?(r-1-dx):(dx>=w-r?dx-(w-r):0);
    const int cy=dy<r?(r-1-dy):(dy>=h-r?dy-(h-r):0);
    if(!cx || !cy)return true;
    return (2*cx+1)*(2*cx+1)+(2*cy+1)*(2*cy+1)<=4*r*r;
}
// Native free canvas uses column-major ink bits followed by 18 widget records.
// The 4.2-inch display instead consumes row-major, inverted ink planes.
inline bool frame(JsonObjectConst layout,uint8_t *buf,unsigned width=400) {
    const bool small=width!=400, highRes=width==250;
    const unsigned height=small?(highRes?122:104):300;
    const unsigned stride=highRes?16:13, plane=small?width*stride:15000;
    const unsigned records=highRes?8000:5520;
    if ((small && !classic(width,height)) || layout.size()!=3 ||
        layout["width"]!=width || layout["height"]!=height ||
        !layout["elements"].is<JsonArrayConst>() || layout["elements"].size()>128) return false;
    memset(buf,small?0:255,small?records+144:30000);
    unsigned fields=0;
    struct Rect {unsigned x,y,w,h;};
    Rect bounds[18];
    for (auto item:layout["elements"].as<JsonArrayConst>()) {
        if (!item.is<JsonObjectConst>()) return false;
        if (item["widget"].is<JsonArrayConst>()) {
            if (!small || item.size()!=1 || fields>=18 || item["widget"].size()!=8) return false;
            auto *a=buf+records+8*fields;
            for(unsigned j=0;j<8;++j){
                if(!item["widget"][j].is<uint8_t>())return false;
                a[j]=item["widget"][j].as<uint8_t>();
            }
            unsigned op=a[0],x=a[1],y=a[2],scale=a[3],w=highRes?10:9,h=highRes?18:14;
            if(!op || op>11 || !scale || scale>8 || a[4]>1 || a[7] ||
               ((op==1||op==3||op==8||op==11)&&a[4]))return false;
            if(op==9){
                if(scale!=1||a[5]<(highRes?20:18)||a[6]<(highRes?16:13))return false;
                w=7*a[5];h=6*a[6]+(highRes?16:13);
            }else if(op==11){
                if(scale!=1||!a[5]||!a[6])return false;
                w=a[5];h=a[6];
            }else{
                w=scale*(op==7?(highRes?16:14):w*(op==4?4:(op==1||op==8||op==10)?5:2));
                h*=scale;
                if(op==10 && a[5]+256*a[6]>=36525)return false;
            }
            if(x+w>width||y+h>height)return false;
            for(unsigned j=0;j<fields;++j){
                const auto &b=bounds[j];
                if(x<b.x+b.w && b.x<x+w && y<b.y+b.h && b.y<y+h)return false;
            }
            bounds[fields++]={x,y,w,h};
            continue;
        }
        const JsonObjectConst obj=item.as<JsonObjectConst>();
        for(JsonPairConst kv:obj){
            const char *k=kv.key().c_str();
            if(strcmp(k,"x") && strcmp(k,"y") && strcmp(k,"w") && strcmp(k,"size") &&
               strcmp(k,"red") && strcmp(k,"shape") && strcmp(k,"parts") &&
               strcmp(k,"inv") && strcmp(k,"r") && strcmp(k,"stroke") && strcmp(k,"dither") &&
               strcmp(k,"pct") && strcmp(k,"field") && strcmp(k,"cw") && strcmp(k,"rh") &&
               strcmp(k,"date") && strcmp(k,"rules") && strcmp(k,"lunar"))
                return false;
            if(kv.value().isNull())return false;
        }
        if(!item["red"].is<bool>())return false;
        for(const auto *key:{"x","y","w","size"}) if(!item[key].is<unsigned>())return false;
        unsigned x=item["x"],y=item["y"],w=item["w"],size=item["size"];
        if (x>=width || y>=height || !w || w>width-x || !size || size>height-y) return false;
        const bool red=item["red"];
        bool inv=false;
        if(!item["inv"].isNull()){
            if(!item["inv"].is<bool>())return false;
            inv=item["inv"].as<bool>();
        }
        const bool hasShape=!item["shape"].isNull();
        const bool hasParts=!item["parts"].isNull();
        if(hasShape==hasParts)return false;
        const char *shapeName=hasShape?(item["shape"].as<const char*>()?item["shape"].as<const char*>():""):"";
        const bool isRect=hasShape && !strcmp(shapeName,"rect");
        const bool isBar=hasShape && !strcmp(shapeName,"bar");
        const bool isCal=hasShape && !strcmp(shapeName,"cal");
        if(hasShape && !isRect && !isBar && !isCal)return false;
        unsigned radius=0,stroke=0,dither=0;
        if(!item["r"].isNull()){
            if((!isRect && !isBar) || !item["r"].is<unsigned>() || item["r"].as<unsigned>()>64)return false;
            radius=item["r"].as<unsigned>();
        }
        if(!item["stroke"].isNull()){
            if(!isRect || !item["stroke"].is<unsigned>() || item["stroke"].as<unsigned>()>16)return false;
            stroke=item["stroke"].as<unsigned>();
        }
        if(!item["dither"].isNull()){
            if((!isRect && !isBar) || !item["dither"].is<unsigned>() || item["dither"].as<unsigned>()>2)return false;
            dither=item["dither"].as<unsigned>();
        }
        auto plotAbs=[&](int ax,int ay,bool pRed,bool pInv){
            if(ax<0 || ay<0 || unsigned(ax)>=width || unsigned(ay)>=height)return;
            const unsigned ux=unsigned(ax),uy=unsigned(ay);
            const unsigned idx=small?stride*ux+uy/8:50*uy+ux/8;
            const uint8_t bit=128u>>((small?uy:ux)%8);
            if(pInv){
                if(small){buf[idx]&=~bit;buf[idx+plane]&=~bit;}
                else {buf[idx]|=bit;buf[idx+plane]|=bit;}
            }else if(small!=pRed){buf[idx]|=bit;buf[idx+plane]&=~bit;}
            else {buf[idx]&=~bit;buf[idx+plane]|=bit;}
        };
        auto pixel=[&](unsigned dx,unsigned dy){plotAbs(int(x+dx),int(y+dy),red,inv);};
        if(isRect || isBar){
            unsigned drawW=w;
            if(isBar){
                if(!item["pct"].is<unsigned>() || item["pct"].as<unsigned>()>100)return false;
                if(!item["field"].isNull()){
                    const char *fk=item["field"].as<const char*>();
                    if(!fk || !m3lines::sysField(fk) || item["field"].as<JsonString>().size()!=strlen(fk))return false;
                }
                drawW=(w*item["pct"].as<unsigned>())/100u;
            }else{
                if(!item["pct"].isNull() || !item["field"].isNull())return false;
            }
            if(!isCal && (!item["cw"].isNull() || !item["rh"].isNull() || !item["date"].isNull() ||
               !item["rules"].isNull() || !item["lunar"].isNull()))return false;
            const int iw=int(drawW),ih=int(size),st=int(stroke),rr=int(radius);
            const bool hollow=isRect && st>0 && iw>2*st && ih>2*st;
            const int ir=rr>st?rr-st:0;
            for(int j=0;j<ih;++j)for(int i=0;i<iw;++i){
                if(rr>1 && !inRRect(i,j,iw,ih,rr))continue;
                if(hollow && inRRect(i-st,j-st,iw-2*st,ih-2*st,ir))continue;
                const unsigned ax=x+unsigned(i),ay=y+unsigned(j);
                if(dither==1 && (ax%3 || ay%3))continue;
                if(dither==2 && ((ax+ay)&1))continue;
                pixel(unsigned(i),unsigned(j));
            }
        } else if(isCal){
            if(!item["pct"].isNull() || !item["field"].isNull() || !item["inv"].isNull())return false;
            if(!item["cw"].is<unsigned>() || !item["rh"].is<unsigned>() || !item["date"].is<const char*>())return false;
            const unsigned cw=item["cw"],rh=item["rh"];
            if(cw<20 || cw>60 || rh<22 || rh>50 || w<7*cw || size<132)return false;
            unsigned rules=0,showLunar=0;
            if(!item["rules"].isNull()){
                if(!item["rules"].is<unsigned>() || item["rules"].as<unsigned>()>1)return false;
                rules=item["rules"].as<unsigned>();
            }
            if(!item["lunar"].isNull()){
                if(!item["lunar"].is<unsigned>() || item["lunar"].as<unsigned>()>1)return false;
                showLunar=item["lunar"].as<unsigned>();
            }
            int yr=0,mo=0,curDay=0;
            if(!astro::parseYmd(item["date"].as<const char*>(),yr,mo,curDay))return false;
            auto drawBox=[&](int bx,int by,int bw,int bh,int rad,bool bRed,bool bInv){
                for(int j=0;j<bh;++j)for(int i=0;i<bw;++i){
                    if(rad>1 && !inRRect(i,j,bw,bh,rad))continue;
                    plotAbs(bx+i,by+j,bRed,bInv);
                }
            };
            auto textW=[&](const char *s,unsigned px)->int{
                int tw=0;
                const auto *p=reinterpret_cast<const uint8_t*>(s);
                const auto *end=p+strlen(s);
                while(p<end){
                    uint32_t cp=0;
                    if(!m3lines::decodeUtf8(p,end,cp))return 0;
                    const auto *g=m3lines::glyph(cp,px);
                    if(g)tw+=g[2];
                }
                return tw;
            };
            auto drawStr=[&](int sx,int sy,const char *s,unsigned px,bool bold,bool tRed,bool tInv){
                int cx=sx;
                const auto *p=reinterpret_cast<const uint8_t*>(s);
                const auto *end=p+strlen(s);
                while(p<end){
                    uint32_t cp=0;
                    if(!m3lines::decodeUtf8(p,end,cp))break;
                    const auto *g=m3lines::glyph(cp,px);
                    if(!g)continue;
                    const unsigned sw=g[2];
                    auto orig=[&](unsigned tx,unsigned ty)->bool{
                        return ((g[3+2*ty]*256u+g[4+2*ty])&(0x8000u>>tx))!=0;
                    };
                    for(unsigned ty=0;ty<px;++ty)for(unsigned tx=0;tx<sw;++tx){
                        const bool on=orig(tx,ty) || (bold && tx>0 && orig(tx-1,ty) && (tx+1>=sw || !orig(tx+1,ty)));
                        if(on)plotAbs(cx+int(tx),sy+int(ty),tRed,tInv);
                    }
                    cx+=int(sw);
                }
            };
            const int ox=int(x),oy=int(y),icw=int(cw),hw=18;
            drawBox(ox,oy,5*icw-1,hw,3,false,false);
            drawBox(ox+5*icw+1,oy,2*icw-1,hw,3,true,false);
            static constexpr const char *wds[7]={"一","二","三","四","五","六","日"};
            for(int c=0;c<7;++c){
                const int tw=textW(wds[c],12);
                drawStr(ox+c*icw+(icw-tw)/2,oy+3,wds[c],12,true,false,true);
            }
            const int firstCol=(astro::weekday(yr,mo,1)+6)%7;
            const int dim=astro::daysInMonth(yr,mo);
            const int rowCount=(firstCol+dim+6)/7;
            const int avail=int(size)-hw-4;
            const int step=(rowCount*int(rh)<=avail)?int(rh):(avail/rowCount);
            if(rules){
                for(int ri=1;ri<rowCount;++ri){
                    const int ry=oy+hw+4+ri*step-1;
                    if(ry>oy+hw)drawBox(ox+2,ry,7*icw-4,1,0,false,false);
                }
            }
            const auto tm=showLunar?astro::monthTerms(yr,mo):std::array<const char*,32>{};
            for(int d=1;d<=dim;++d){
                const int idx=firstCol+d-1,col=idx%7,ri=idx/7;
                const int cx=ox+col*icw,cy=oy+hw+4+ri*step;
                const bool isToday=(d==curDay),isWe=(col>=5);
                char ds[12];
                snprintf(ds,sizeof(ds),"%d",d);
                if(showLunar){
                    const unsigned dayPx=(step>=32)?16u:12u;
                    const int dayY=cy+(step>=32?1:0);
                    const int subY=cy+(step>=32?18:12);
                    if(isToday)drawBox(cx+2,cy+1,icw-4,step-3,4,true,false);
                    const int dtw=textW(ds,dayPx);
                    drawStr(cx+(icw-dtw)/2,dayY,ds,dayPx,true,isWe&&!isToday,isToday);
                    const auto lab=astro::label(yr,mo,d,tm);
                    std::string sub=lab.text;
                    const auto lu=astro::lunar(yr,mo,d);
                    if(lu.leap && lu.ld==1 && !lab.hi)sub=std::string("闰")+lab.text;
                    const int stw=textW(sub.c_str(),12);
                    if(stw<=icw)drawStr(cx+(icw-stw)/2,subY,sub.c_str(),12,false,(lab.hi||isWe)&&!isToday,isToday);
                }else{
                    const int boxH=(step-2<22)?(step-2):22;
                    const int boxY=cy+(step-boxH)/2;
                    if(isToday)drawBox(cx+3,boxY,icw-6,boxH,4,true,false);
                    const int dtw=textW(ds,16);
                    drawStr(cx+(icw-dtw)/2,cy+(step-16)/2,ds,16,true,isWe&&!isToday,isToday);
                }
            }
        } else {
            if(!item["pct"].isNull() || !item["field"].isNull() || !item["cw"].isNull() ||
               !item["rh"].isNull() || !item["date"].isNull() || !item["rules"].isNull() || !item["lunar"].isNull())
                return false;
            if(!item["parts"].is<JsonArrayConst>()||!item["parts"].size()||!m3lines::paint(item["parts"],w,size,16,pixel))return false;
        }
    }
    // Reserve white backgrounds under live fields, independent of z-order.
    for(unsigned i=0;i<fields;++i){
        const auto &b=bounds[i];
        for(unsigned y=b.y;y<b.y+b.h;++y)for(unsigned x=b.x;x<b.x+b.w;++x){
            auto idx=x*stride+y/8;
            buf[idx]&=~(128u>>(y%8));
            buf[idx+plane]&=~(128u>>(y%8));
        }
    }
    return true;
}
} // namespace screen
