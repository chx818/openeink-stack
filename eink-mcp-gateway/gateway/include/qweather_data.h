#pragma once
#include <ArduinoJson.h>
#include "m3_local.h"
#include <cmath>
#include <cstdio>
#include <string>
#include <algorithm>
#include <array>

namespace qw {
using std::string;
enum Feed { Current, Daily, Alerts, Hourly, Minutely, Air, FeedCount };
constexpr int BaseFeeds=Hourly; // Stable NVS and VPS schema
inline constexpr const char *feedNames[]={"current","daily","alerts","hourly","minutely","air"};
struct Schedule {
    int minutes[FeedCount]={60,360,30,0,0,0};
    int start=23*60,end=7*60,floor=180;
    string mode="slow";
    bool load(JsonObjectConst obj) {
        const char *keys[]={"current","daily","alerts","start","end","floor"};
        // Seven keys from VPS, nine from earlier S3 builds, ten locally.
        if (obj.size()!=7 && obj.size()!=9 && obj.size()!=10) return false;
        if(obj.size()>=9) {
            const int endFeed=obj.size()==9?int(Air):int(FeedCount);
            for(int i=BaseFeeds;i<endFeed;i++){
                auto v=obj[feedNames[i]];
                if(!v.is<int>() || v.as<int>()<0 || v.as<int>()>1440 ||
                   (i==Minutely && v.as<int>() && v.as<int>()<5))return false;
                minutes[i]=v.as<int>();
            }
        }
        for (auto k:keys) if (!obj[k].is<int>()) return false;
        for (int i=0;i<BaseFeeds;i++) {
            minutes[i]=obj[keys[i]].as<int>();
            if (minutes[i]<1 || minutes[i]>1440) return false;
        }
        start=obj["start"]; end=obj["end"]; floor=obj["floor"];
        mode=obj["mode"]|"";
        return start>=0 && start<1440 && end>=0 && end<1440 && floor>=1 && floor<=1440 &&
            (mode=="normal" || mode=="manual" || ((mode=="pause" || mode=="slow") && start!=end));
    }
    void write(JsonObject obj,bool local=false) const {
        if(local)for(int i=BaseFeeds;i<FeedCount;i++)obj[feedNames[i]]=minutes[i];
        obj["current"]=minutes[Current]; obj["daily"]=minutes[Daily]; obj["alerts"]=minutes[Alerts];
        obj["start"]=start; obj["end"]=end; obj["floor"]=floor; obj["mode"]=mode;
    }
    bool idle(int minute) const {
        return (mode=="pause" || mode=="slow") &&
            (start<end ? minute>=start && minute<end : minute>=start || minute<end);
    }
    int seconds(Feed feed,int minute) const {
        if (!minutes[feed] || mode=="manual" || (idle(minute) && mode=="pause")) return 0;
        return 60*std::max(minutes[feed],idle(minute)?floor:0);
    }
};
inline bool validHost(const string &host) {
    const string suffix=".qweatherapi.com";
    if (host.size()<=suffix.size() || host.size()>120 ||
        host.compare(host.size()-suffix.size(),suffix.size(),suffix)) return false;
    size_t len=0;
    char last=0;
    for (char c:host) {
        if (c=='.') {
            if (!len || len>63 || last=='-') return false;
            len=0;
        } else {
            if (!(c>='a' && c<='z') && !(c>='0' && c<='9') && !(len && c=='-')) return false;
            ++len;
        }
        last=c;
    }
    return true;
}
inline bool token(const string &s,size_t limit) {
    return !s.empty() && s.size()<=limit &&
        s.find_first_not_of("abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789_-")==string::npos;
}
inline string path(Feed feed,int lat,int lon) {
    if(feed==Minutely) {
        char url[96];
        snprintf(url,sizeof url,"/v7/minutely/5m?location=%.2f%%2C%.2f&lang=zh",lon/100.,lat/100.);
        return url;
    }
    char pos[40];
    snprintf(pos,sizeof pos,"/%.2f/%.2f?lang=zh",lat/100.,lon/100.);
    if(feed==Air)return string("/airquality/v1/current")+pos;
    const char *routes[]={"/weather/v1/current","/weather/v1/daily","/weatheralert/v1/current","/weather/v1/hourly"};
    return string(routes[feed])+pos+(feed==Daily?"&days=5&localTime=true":feed==Hourly?"&hours=12&localTime=true":"");
}

// Parse the provider's ISO timestamps without depending on the gateway timezone.
inline int64_t timestamp(const string &s) {
    int y,m,d,h,n,t=0,offset=0,len=0;
    if (sscanf(s.c_str(),"%4d-%2d-%2dT%2d:%2d%n",&y,&m,&d,&h,&n,&len)!=5 || len!=16) return 0;
    if (s[len]==':') {
        if (sscanf(s.c_str()+len,":%2d",&t)!=1) return 0;
        len+=3;
    }
    if (size_t(len)>=s.size()) return 0;
    if (s[len]=='+' || s[len]=='-') {
        int oh,om;
        if (s.size()!=size_t(len+6) || sscanf(s.c_str()+len+1,"%2d:%2d",&oh,&om)!=2 ||
            oh<0 || oh>14 || om<0 || om>59) return 0;
        offset=(oh*60+om)*(s[len]=='-'?-1:1);
    } else if (s[len]!='Z' || s.size()!=size_t(len+1)) return 0;
    auto leap=[](int yr){return yr%4==0 && (yr%100!=0 || yr%400==0);};
    int lengths[]={31,28+leap(y),31,30,31,30,31,31,30,31,30,31};
    if (y<2000 || y>2100 || m<1 || m>12 || d<1 || d>lengths[m-1] ||
        h<0 || h>23 || n<0 || n>59 || t<0 || t>59) return 0;
    int64_t days=d-1;
    for (int i=1970;i<y;i++) days+=365+leap(i);
    for (int i=1;i<m;i++) days+=lengths[i-1];
    return ((days*24+h)*60+n-offset)*60+t;
}

inline bool temperature(JsonVariantConst v, int &out) {
    if (v["unit"]!="°C" || !v["value"].is<double>()) return false;
    double value=v["value"].as<double>();
    if (!std::isfinite(value) || value < -99 || value>99) return false;
    out=int(std::round(value));
    return true;
}

// All glyphs are BMP characters. Reject unsupported input before touching a card.
inline bool append(m3local::Row &row,const string &text,unsigned gap=0) {
    if (text.empty() || text.size()>32) return false;
    char32_t chars[33]{};
    unsigned n=0;
    for (size_t i=0;i<text.size();) {
        uint8_t c=text[i++];
        if (!c || c>=0xf0 || (c>=128 && c<194)) return false;
        int remaining=c<128?0:c<224?1:2;
        char32_t cp=remaining?(c & (remaining==1?31:15)):c;
        for (int j=0;j<remaining;j++) {
            if (i==text.size() || (text[i]&0xc0)!=0x80) return false;
            cp=(cp<<6)|(text[i++]&63);
        }
        if (remaining==2 && cp<2048) return false;
        chars[n++]=cp;
    }
    auto next=row;
    if (!next.append(chars,gap)) return false;
    row=next;
    return true;
}

// Keep the original NVS payload readable after an offline upgrade.
struct ReadingV1 {
    int64_t success[BaseFeeds]{},observed=0,dayEnd=0,alertEnd=0;
    int temp=0,low=0,high=0,scale=0,dir=0;
    char condition[32]{},warning[32]{};
};
inline int percent(JsonVariantConst v) {
    const double n=v.is<double>()?v.as<double>():-1;
    return n>=0 && n<=1 ? int(std::round(n*100)) : -1;
}
inline string compactCondition(string text) {
    if (text=="晴间多云") return "晴多云";
    if (text=="雷阵雨伴有冰雹") return "雷雨冰雹";
    if (text=="毛毛雨/细雨") return "毛毛雨";
    if (text=="暴雨到大暴雨") return "暴~大暴雨";
    if (text=="大暴雨到特大暴雨") return "大暴~特大";
    return text;
}
inline string symbol(const string &text) {
    auto has=[&](const char *term){return text.find(term)!=string::npos;};
    if(has("雷"))return "T";
    if(has("雪") && has("雨"))return "M";
    if(has("雪"))return "N";
    if(has("雨") || has("雹"))return "R";
    if(has("雾") || has("霾") || has("沙") || has("尘"))return "F";
    if(has("阴"))return "O";
    if(has("晴多云") || has("少云") || has("晴间"))return "P";
    if(has("云"))return "C";
    if(has("晴"))return "S";
    if(has("风"))return "W";
    return "?";
}
// Optional feeds stay in RAM. Expiry never forces a provider call.
struct AirQuality {
    int64_t fetched=0;
    int value=-1;
    bool update(JsonObjectConst root,int64_t now){
        if(!root["error"].isNull())return false;
        for(JsonObjectConst row:root["indexes"].as<JsonArrayConst>()){
            if(row["code"]!="cn-mee")continue;
            // Do not substitute the hourly index or a different country's scale.
            auto number=row["aqi"];
            if(!number.is<double>())return false;
            double n=number.as<double>();
            if(!(n>=0 && n<=500 && n==std::floor(n)))return false;
            value=int(n);
            fetched=now;
            return true;
        }
        return false;
    }
    string field(int64_t now) const {
        return value<0 || now<fetched || now-fetched>=86400?"--":std::to_string(value);
    }
};
struct RainOutlook {
    struct Slot { char time[6]{}; int8_t value=-1; };
    struct Sequence {
        int64_t fetched=0,first=0;
        Slot slots[25]{};
        unsigned count=0;
        bool due(int64_t now,int interval) const {
            return interval && (!fetched || now<fetched || now-fetched>=interval);
        }
        unsigned cursor(int64_t now,int step) const {
            if(!count || now<fetched || now>=first+step*count)return count;
            return now<=first?0:unsigned((now-first)/step);
        }
    };
    Sequence hourly,minutes;
    const Sequence &sequence(Feed feed) const {return feed==Hourly?hourly:minutes;}
    bool update(Feed feed,JsonObjectConst root,int64_t now) {
        const bool detail=feed==Minutely;
        if((!detail && feed!=Hourly) || !root["error"].isNull())return false;
        if(detail && root["code"]!="200")return false;
        const int step=detail?300:3600;
        auto rows=root[detail?"minutely":"hours"].as<JsonArrayConst>();
        if(!rows.size() || rows.size()>(detail?25u:12u))return false;
        Sequence next;
        next.fetched=now;
        for(auto row:rows){
            string time=row[detail?"fxTime":"forecastTime"]|"";
            auto at=timestamp(time);
            if(!at || at>now+(detail?7500:13*3600))return false;
            if(!next.count)next.first=at;
            if(at!=next.first+int64_t(next.count)*step)return false;
            auto &slot=next.slots[next.count++];
            memcpy(slot.time,time.data()+11,5);
            if(detail){
                auto v=row["precip"];
                double mm=-1;
                if(v.is<double>())mm=v.as<double>();
                else if(v.is<const char*>()){
                    const char *raw=v.as<const char*>();
                    char *end=nullptr;
                    mm=strtod(raw,&end);
                    if(end==raw || *end)return false;
                }
                if(!std::isfinite(mm) || mm<0)return false;
                slot.value=mm==0?0:row["type"]=="snow"?2:1;
            } else {
                slot.value=percent(row["precipitation"]["probability"]);
            }
        }
        if(next.first>now+step || next.cursor(now,step)==next.count ||
           (detail && next.first<now-3600))return false;
        (detail?minutes:hourly)=next;
        return true;
    }
    string field(const string &id,int64_t now) const {
        if(id=="weather.nowcast"){
            const auto &m=minutes;
            unsigned i=m.cursor(now,300);
            if(i==m.count)return "--";
            const int current=m.slots[i].value;
            const string kind=current==2?"雪":"雨";
            for(unsigned j=i+1;j<m.count;j++){
                auto &p=m.slots[j];
                if(current && !p.value)return string("预计")+p.time+kind+"停";
                if(!current && p.value)return string("预计")+p.time+(p.value==2?"下雪":"下雨");
            }
            if(current)return kind+"持续";
            // Never extend an old forecast by another two hours at display time.
            if(i+1==m.count && now>=m.first+300*i)return "--";
            return string("预计")+m.slots[m.count-1].time+"前无雨";
        }
        if(id.size()>11 && id.compare(0,9,"weather.h")==0 && id[9]>='0' && id[9]<='5' && id[10]=='.'){
            const auto i=hourly.cursor(now,3600)+unsigned(id[9]-'0');
            if(i>=hourly.count)return "--";
            auto &slot=hourly.slots[i];
            if(id.substr(11)=="time")return slot.time;
            if(id.substr(11)=="rain")return slot.value<0?"--":std::to_string(slot.value)+"%";
        }
        return "";
    }
};
struct Forecast {
    char date[6]{},condition[32]{};
    int8_t low=0,high=0,rain=-1;
    bool valid=false;
};
struct Reading : ReadingV1 {
    int feels=-100,humidity=-1,uv=-1;
    char sunrise[6]{},sunset[6]{};
    Forecast days[5]{};
    // A blank warning is valid only after a successful alert query.
    bool available(const string &id) const {
        if(id=="weather.alert")return success[Alerts];
        if(id=="weather.alert_or_wind")return success[Alerts] && (warning[0] || success[Current]);
        if(id=="weather.range" || id=="weather.low" || id=="weather.high" ||
           id=="weather.sunrise" || id=="weather.sunset" ||
           (id.size()>10 && id.compare(0,9,"weather.d")==0 && id[10]=='.'))return success[Daily];
        return success[Current];
    }
    string field(const string &id) const {
        if(!available(id) || dir<0 || dir>8 || warning[31] || condition[31])return "";
        const char *directions[]={"北","东北","东","东南","南","西南","西","西北",""};
        const auto direction=string(directions[dir])+"风";
        const auto force=std::to_string(scale)+"级";
        if(id=="weather.feels")return feels==-100?"--":std::to_string(feels)+"°C";
        if(id=="weather.humidity")return humidity<0?"--":std::to_string(humidity)+"%";
        if(id=="weather.uv")return uv<0?"--":std::to_string(uv);
        if(id=="weather.sunrise")return sunrise[0]?sunrise:"--";
        if(id=="weather.sunset")return sunset[0]?sunset:"--";
        if(id.size()>11 && id.compare(0,9,"weather.d")==0 && id[9]>='0' && id[9]<='4' && id[10]=='.'){
            const auto &d=days[id[9]-'0'];
            const auto key=id.substr(11);
            if(key=="icon")return symbol(d.condition);
            if(key=="date")return d.date[0]?d.date:"--";
            if(key=="condition")return d.condition[0]?d.condition:"--";
            if(key=="range")return d.valid?std::to_string(d.low)+"~"+std::to_string(d.high)+"°C":"--";
            if(key=="rain")return d.rain<0?"--":std::to_string(d.rain)+"%";
        }
        if(id=="weather.icon")return symbol(condition);
        if(id=="weather.condition")return condition;
        if(id=="weather.temp")return std::to_string(temp)+"°C";
        if(id=="weather.low")return std::to_string(low)+"°C";
        if(id=="weather.high")return std::to_string(high)+"°C";
        if(id=="weather.range")return std::to_string(low)+"~"+std::to_string(high)+"°C";
        if(id=="weather.direction")return dir==8?"":direction;
        if(id=="weather.scale")return force;
        if(id=="weather.wind")return direction+force;
        if(id=="weather.alert")return warning;
        if(id=="weather.alert_or_wind")return warning[0]?string(warning):direction+force;
        return "";
    }
    bool ready() const { return success[Current] && success[Daily] && success[Alerts]; }
    bool due(Feed feed,int64_t now,int interval) const {
        if(feed>=BaseFeeds)return false;
        const auto at=success[feed];
        return !at || at>now || now-at>=interval ||
            (feed==Daily && now>=dayEnd) ||
            (feed==Alerts && alertEnd && now>=alertEnd);
    }
    bool render(uint8_t *card,size_t size) const {
        if (!ready() || !card || size!=sizeof m3local::Initial || dir<0 || dir>8 ||
            condition[31] || warning[31]) return false;
        m3local::Row a,b,c;
        if (!append(a,condition)) return false;
        string value=std::to_string(temp);
        if (!append(a,value+"°C",4)) append(a,value+"°",4);
        if (!append(b,std::to_string(low)+"~"+std::to_string(high)+"°C")) return false;
        const char *directions[]={"北","东北","东","东南","南","西南","西","西北",""};
        string wind=string(directions[dir])+"风"+std::to_string(scale)+"级";
        if (!append(c,warning[0]?string(warning):wind)) return false;
        memcpy(card,a.pixels,m3local::RowBytes);
        memcpy(card+m3local::RowBytes,b.pixels,m3local::RowBytes);
        memcpy(card+2*m3local::RowBytes,c.pixels,m3local::RowBytes);
        return true;
    }
    bool parseAlerts(JsonObjectConst root,int64_t now) {
        auto rows=root["alerts"].as<JsonArrayConst>();
        bool zero=root["metadata"]["zeroResult"]==true;
        if (zero && (rows.size() || (!root["alerts"].isNull() && rows.isNull()))) return false;
        if (!zero && !rows.size()) return false;
        int best=-1;
        string label;
        int64_t until=0;
        for (JsonObjectConst item:rows) {
            string kind=item["messageType"]["code"]|"";
            if (kind=="cancel") {
                if (!item["messageType"]["supersedes"].as<JsonArrayConst>().size()) return false;
                continue;
            }
            if (kind!="alert" && kind!="update") return false;
            auto end=timestamp(item["expireTime"]|"");
            if (!end) return false;
            if (end<=now || item["urgency"]=="past") continue;
            string severity=item["severity"]|"",color=item["color"]["code"]|"";
            const char *levels[]={"unknown","minor","moderate","severe","extreme"};
            const char *colors[]={"","blue","yellow","orange","red","white","gray","green","purple","black","amber"};
            const char *names[]={"","蓝","黄","橙","红","白","灰","绿","紫","黑","黄"};
            int rank=0,shade=0;
            for (int i=1;i<5;i++) if (severity==levels[i]) rank=i;
            for (int i=1;i<11;i++) if (color==colors[i]) shade=i;
            int weight=shade<5?shade:0;
            int score=(rank?rank:weight)*10+weight;
            if (score<=best) continue;
            string event=item["eventType"]["name"]|"";
            if (event.empty()) return false;
            string candidate=event+names[shade]+"预警";
            m3local::Row test;
            if (!append(test,candidate)) {
                candidate=event+names[shade]+"警";
                if (!append(test,candidate)) candidate=shade?string(names[shade])+"色预警":"天气预警";
            }
            best=score;
            label=candidate;
            until=end;
        }
        alertEnd=until;
        snprintf(warning,sizeof warning,"%s",label.c_str());
        return true;
    }
    bool update(Feed feed,JsonObjectConst root,int64_t now,int *error=nullptr) {
        auto reject=[&](int code) { if (error) *error=code; return false; };
        if(feed>=BaseFeeds)return false;
        Reading r=*this;
        if (root.isNull() || !root["error"].isNull()) return false;
        if (feed==Current) {
            r.observed=timestamp(root["validTime"]|"");
            if (!r.observed) return reject(-104);
            if (r.observed>now+600 || r.observed<now-7200 || r.observed<observed) return reject(-105);
            if (!temperature(root["temperature"],r.temp)) return reject(-106);
            r.feels=-100;
            temperature(root["feelsLike"],r.feels);
            r.humidity=percent(root["humidity"]);
            const double uv=root["uvIndex"]|-1.0;
            r.uv=uv>=0 && uv<=15 ? int(std::round(uv)) : -1;
            string text=compactCondition(root["condition"]["text"]|"");
            m3local::Row test;
            if (!append(test,text)) return reject(-107);
            snprintf(r.condition,sizeof r.condition,"%s",text.c_str());
            auto wind=root["wind"];
            double scale=wind["scale"]|-1.0;
            if (wind["scale"].is<const char*>()) {
                string digits=wind["scale"]|"";
                if (digits.empty() || digits.size()>2 || digits.find_first_not_of("0123456789")!=string::npos)
                    return reject(-108);
                scale=atoi(digits.c_str());
            }
            if (!std::isfinite(scale) || scale<0 || scale>20) return reject(-108);
            r.scale=int(std::round(scale));
            const double degree=wind["direction"]["degree"]|-1.0;
            r.dir=degree>=0 && degree<=360?int((degree+22.5)/45)%8:8;
        } else if (feed==Daily) {
            auto day=root["days"][0];
            auto start=timestamp(day["forecastStartTime"]|"");
            r.dayEnd=timestamp(day["forecastEndTime"]|"");
            if (!start || now<start || now>=r.dayEnd || r.dayEnd-start>26*3600 ||
                !temperature(day["temperatureMin"],r.low) || !temperature(day["temperatureMax"],r.high) ||
                r.low>r.high) return false;
            // Use provider-local daytime dates, including across month/year boundaries.
            // Never reuse yesterday's tail if a response only contains a few days.
            r.sunrise[0]=0; r.sunset[0]=0;
            auto parseClock=[&](JsonVariantConst v,char (&dst)[6]){
                string s=v|"";
                const auto ts=timestamp(s);
                if(ts>=start && ts<r.dayEnd && s.size()>=16 && s[10]=='T' && s[13]==':'){
                    memcpy(dst,s.data()+11,5);
                    dst[5]=0;
                }
            };
            auto astro=day["astro"];
            parseClock(astro["sunrise"],r.sunrise);
            parseClock(astro["sunset"],r.sunset);
            for(auto &d:r.days)d=Forecast{};
            int64_t expected=start;
            for(unsigned i=0;i<5;i++){
                auto row=root["days"][i];
                if(row.isNull())break;
                string from=row["forecastStartTime"]|"";
                const auto a=timestamp(from),b=timestamp(row["forecastEndTime"]|"");
                if(a!=expected || b<=a || b-a>26*3600)break;
                expected=b;
                auto &d=r.days[i];
                auto daylight=row["daytime"];
                string local=daylight["forecastStartTime"]|"";
                if(timestamp(local)<a || timestamp(local)>=b)local=from;
                memcpy(d.date,local.data()+5,5);
                d.date[2]='/';
                int lo=0,hi=0;
                if(temperature(row["temperatureMin"],lo) && temperature(row["temperatureMax"],hi) && lo<=hi){
                    d.low=lo;d.high=hi;d.valid=true;
                }
                d.rain=percent(daylight["precipitation"]["probability"]);
                const auto summary=compactCondition(daylight["condition"]["text"]|"");
                if(summary.size()<sizeof d.condition && summary.size()<=15)
                    memcpy(d.condition,summary.c_str(),summary.size()+1);
            }
        } else if (!r.parseAlerts(root,now)) return false;
        r.success[feed]=now;
        *this=r;
        return true;
    }
};
// Always label the period. A missing hourly sample can use the daily
// forecast, but never imply an hourly probability for that whole day.
inline string rainChance(const RainOutlook &rain,const Reading &base,int64_t now) {
    auto i=rain.hourly.cursor(now,3600);
    if(i<rain.hourly.count){
        auto &slot=rain.hourly.slots[i];
        if(slot.value>=0)return string(slot.time,2)+"时降水概率"+std::to_string(slot.value)+"%";
    }
    if(base.success[Daily] && now>=base.success[Daily] && now<base.dayEnd && base.days[0].rain>=0)
        return "白天降水概率"+std::to_string(base.days[0].rain)+"%";
    return "降水概率--";
}
} // namespace qw
