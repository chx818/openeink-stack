#if EINK_S3_WEB
#include <Arduino.h>
#include <NetworkClientSecure.h>
#include <HTTPClient.h>
#include <esp_rom_crc.h>
#include <miniz.h>
#include <sodium.h>
#include <memory>
#include "qweather.h"
#include "qweather_data.h"
#include "screen_layout.h"

namespace qw {
namespace {
struct Config {
    string host,key,kid,iss,sub;
    int lat=0,lon=0;
    bool jwt=false;
    bool load(JsonObjectConst in) {
        host=in["host"]|"";
        if (!validHost(host) ||
            !in["lat"].is<int>() || !in["lon"].is<int>()) return false;
        lat=in["lat"].as<int>();
        lon=in["lon"].as<int>();
        if (lat < -9000 || lat>9000 || lon < -18000 || lon>18000) return false;
        key=in["secret"]|"";
        jwt=in["mode"]=="jwt";
        if (!jwt) return in["mode"]=="key" && token(key,128) && key.size()>=8;
        kid=in["kid"]|"";
        iss=in["iss"]|"";
        sub=in["sub"]|"";
        return token(kid,32) && token(sub,32) && token(iss,10) && iss.size()==10 &&
            iss[0]=='Q' && key.size()==64 && key.find_first_not_of("0123456789abcdefABCDEF")==string::npos;
    }
};
Config config;
Preferences *storage=nullptr;
uint32_t revision=0;
Schedule schedule;
ArduinoJson::Allocator *memory=nullptr;
uint32_t planRevision=0,ticket=0;
unsigned manualMask=0;
time_t manualAt=0;
const char *manualState="idle";
bool manualFailed=false;
int localMinute(time_t now) {
    tm t{};
    localtime_r(&now,&t);
    return t.tm_hour*60+t.tm_min;
}
void controlInfo(JsonObject out) {
    const auto now=time(nullptr);
    schedule.write(out["schedule"].to<JsonObject>());
    out["plan_revision"]=planRevision;
    out["idle_hours"]=schedule.idle(localMinute(now));
    out["ticket"]=ticket;
    out["manual"]=manualState;
    out["manual_at"]=manualAt;
}
bool saveSchedule(JsonObjectConst in,uint32_t rev) {
    Schedule next=schedule;
    if (!next.load(in)) return false;
    JsonDocument doc(memory);
    next.write(doc["schedule"].to<JsonObject>(),true);
    doc["revision"]=rev;
    String encoded;
    if (doc.overflowed() || serializeJson(doc,encoded)!=measureJson(doc) ||
        storage->putString("qw-plan",encoded)!=encoded.length()) return false;
    schedule=next;
    planRevision=rev;
    return true;
}
String result;
bool enabled=false,healthy=false,corrupt=false;
Reading reading,staged;
RainOutlook outlook;
AirQuality air;
bool dirty=false,verifyCredential=false;
// A verified copy can carry Muse updates through the very first provider outage.
struct SavedRows {
    char address[18];
    uint8_t rows[m3local::WeatherBytes];
    uint32_t checksum;
};
SavedRows previous{};
bool haveRows=false;
// Classic three-row overlays are display preferences, independent of the feed.
String overlays;
String overlayKey(const DisplayConfig &d) { return String("|")+d.storageName()+"@"+d.address+"|"; }
constexpr size_t MaxWire=32768, MaxJson=98304;
constexpr int InvalidBody=-101, InvalidAuth=-102, MemoryError=-103;
struct Request { int code=0; unsigned failures=0; int64_t retry=0; };
Request requests[FeedCount];
int64_t hold=0;
bool cacheError=false;
uint32_t elapsedMs=0;
// Volatile diagnostic counters. Never persist a counter per request.
uint32_t httpAttempts=0,cacheWrites=0;
uint64_t responseBytes=0;
uint32_t crc(const void *buf,size_t len) {
    return esp_rom_crc32_le(0,static_cast<const uint8_t *>(buf),len);
}
string encode(const unsigned char *data,size_t size) {
    constexpr int variant=sodium_base64_VARIANT_URLSAFE_NO_PADDING;
    string out(sodium_base64_encoded_len(size,variant),'\0');
    sodium_bin2base64(out.data(),out.size(),data,size,variant);
    out.resize(strlen(out.c_str()));
    return out;
}
string encode(const string &in) {
    return encode(reinterpret_cast<const unsigned char*>(in.data()),in.size());
}
bool header(const Config &c,int64_t now,string &name,string &value) {
    if (!c.jwt) {
        name="X-QW-Api-Key";
        value=c.key;
        return true;
    }
    if (now<1700000000) return false;
    auto iat=now-30;
    string msg=encode("{\"alg\":\"EdDSA\",\"kid\":\""+c.kid+"\"}")+"."+
        encode("{\"iss\":\""+c.iss+"\",\"sub\":\""+c.sub+"\",\"iat\":"+std::to_string(iat)+
               ",\"exp\":"+std::to_string(iat+900)+"}");
    unsigned char seed[crypto_sign_SEEDBYTES],pk[crypto_sign_PUBLICKEYBYTES],
                  sk[crypto_sign_SECRETKEYBYTES],sig[crypto_sign_BYTES];
    size_t count=0;
    bool ok=sodium_hex2bin(seed,sizeof seed,c.key.c_str(),c.key.size(),nullptr,&count,nullptr)==0 &&
        count==sizeof seed && crypto_sign_seed_keypair(pk,sk,seed)==0 &&
        crypto_sign_detached(sig,nullptr,reinterpret_cast<const unsigned char*>(msg.data()),msg.size(),sk)==0;
    sodium_memzero(sk,sizeof sk);
    sodium_memzero(seed,sizeof seed);
    if (!ok) return false;
    name="Authorization";
    value="Bearer "+msg+"."+encode(sig,sizeof sig);
    return true;
}

// Bound both sides of gzip, validate the trailer and require a single complete member.
uint32_t le32(const uint8_t *p) {
    return p[0] | uint32_t(p[1])<<8 | uint32_t(p[2])<<16 | uint32_t(p[3])<<24;
}
size_t gunzip(const uint8_t *src,size_t length,uint8_t *out,size_t capacity) {
    if (length<19 || src[0]!=31 || src[1]!=139 || src[2]!=8 || (src[3]&0xe0)) return 0;
    const size_t end=length-8;
    const size_t expected=le32(src+end+4);
    if (!expected || expected>capacity) return 0;
    size_t at=10;
    if (src[3]&4) {
        if (at+2>end) return 0;
        at+=2+src[10]+256*src[11];
    }
    for (int flag:{8,16}) if (src[3]&flag) {
        while (at<end && src[at]) ++at;
        ++at;
    }
    if (src[3]&2) {
        if (at+2>end || (crc(src,at)&65535)!=unsigned(src[at]+256*src[at+1])) return 0;
        at+=2;
    }
    if (at>=end) return 0;
    std::unique_ptr<tinfl_decompressor> state(new(std::nothrow) tinfl_decompressor);
    if (!state) return 0;
    tinfl_init(state.get());
    size_t input=end-at,written=capacity;
    auto result=tinfl_decompress(state.get(),src+at,&input,out,out,&written,TINFL_FLAG_USING_NON_WRAPPING_OUTPUT_BUF);
    if (result!=TINFL_STATUS_DONE || written!=expected || input!=end-at || crc(out,written)!=le32(src+end)) return 0;
    return written;
}

bool selfTest() {
    if (sodium_init()<0) return false;
    Config c;
    string name,value;
    c.key="test-only";
    if (!header(c,1800000000,name,value) || name!="X-QW-Api-Key" || value!=c.key) return false;
    c.jwt=true;
    c.iss="Q123456789"; c.kid="EXAMPLE001"; c.sub="EXAMPLE002";
    // Public, deterministic test vector. No network call or saved credential.
    c.key="000102030405060708090a0b0c0d0e0f101112131415161718191a1b1c1d1e1f";
    if (!header(c,1800000000,name,value) || name!="Authorization" ||
        value.substr(value.rfind('.')+1)!="A9aCOYbWLQQN87LvtmCZEqZiIMGf9U5n7srTUArcmpo2TmUHGE_fSDxizp7PR5pmxrwYQ0ZnUPUkVtB3hbM7BA") return false;
    uint8_t input[]={31,139,8,0,0,0,0,0,2,255,171,86,202,77,45,73,76,73,44,73,84,178,170,86,170,74,45,202,15,74,45,46,205,41,81,178,42,41,42,77,173,213,81,74,204,73,45,42,41,86,178,138,142,173,5,0,113,112,58,207,44,0,0,0};
    uint8_t out[128]{};
    if (gunzip(input,sizeof input,out,sizeof out)!=44 ||
        strcmp(reinterpret_cast<char*>(out),"{\"metadata\":{\"zeroResult\":true},\"alerts\":[]}")) return false;
    input[sizeof input-8]^=1;
    return !gunzip(input,sizeof input,out,sizeof out) && !gunzip(input,sizeof input-1,out,sizeof out);
}

struct Body : Stream {
    uint8_t *data=static_cast<uint8_t*>(ps_malloc(MaxWire));
    size_t used=0;
    bool failed=false;
    ~Body(){free(data);}
    int available() override {return 0;}
    int peek() override {return -1;}
    int read() override {return -1;}
    size_t write(uint8_t v) override {return write(&v,1);}
    size_t write(const uint8_t *bytes,size_t n) override {
        if (failed || n>MaxWire-used) { failed=true; setWriteError(); return 0; }
        memcpy(data+used,bytes,n);
        used+=n;
        return n;
    }
};
int fetch(Feed feed,time_t now) {
    string name,value;
    if (!header(config,now,name,value)) return InvalidAuth;
    Body body;
    if (!body.data) return MemoryError;
    NetworkClientSecure tls;
    tls.useBuiltinCACertBundle();
    tls.setHandshakeTimeout(10);
    HTTPClient http;
    http.setConnectTimeout(8000);
    http.setTimeout(10000);
    http.setReuse(false);
    http.setFollowRedirects(HTTPC_DISABLE_FOLLOW_REDIRECTS);
    if (!http.begin(tls,config.host.c_str(),443,path(feed,config.lat,config.lon).c_str(),true)) return -1;
    http.setAcceptEncoding("gzip");
    const char *keys[]={"Content-Encoding"};
    http.collectHeaders(keys,1);
    http.addHeader(name.c_str(),value.c_str());
    sodium_memzero(value.data(),value.size());
    ++httpAttempts;
    const int status=http.GET();
    if (status!=200) return status;
    const int size=http.getSize();
    if (size>int(MaxWire) || size==0) return InvalidBody;
    auto encoding=http.header("Content-Encoding");
    const int received=http.writeToStream(&body);
    responseBytes+=body.used;
    http.end();
    if (received<=0 || body.failed || size_t(received)!=body.used || (size>=0 && size!=received)) return InvalidBody;
    uint8_t *data=body.data;
    size_t count=body.used;
    std::unique_ptr<uint8_t,decltype(&free)> plain(nullptr,free);
    if (encoding.equalsIgnoreCase("gzip") || (count>=2 && data[0]==31 && data[1]==139)) {
        plain.reset(static_cast<uint8_t*>(ps_malloc(MaxJson)));
        if (!plain) return MemoryError;
        count=gunzip(data,count,plain.get(),MaxJson);
        if (!count) return InvalidBody;
        data=plain.get();
    } else if (encoding.length() && !encoding.equalsIgnoreCase("identity")) return InvalidBody;
    JsonDocument response(memory);
    if (deserializeJson(response,reinterpret_cast<char*>(data),count) || response.overflowed()) return InvalidBody;
    if(feed==Air)return air.update(response.as<JsonObjectConst>(),time(nullptr))?200:InvalidBody;
    if(feed>=BaseFeeds)return outlook.update(feed,response.as<JsonObjectConst>(),time(nullptr))?200:InvalidBody;
    int error=InvalidBody;
    if (!staged.update(feed,response.as<JsonObjectConst>(),time(nullptr),&error)) return error;
    return 200;
}

// The cache contains no credentials. An NVS blob is replaced atomically.
template<typename T> struct WeatherCache {
    uint32_t format;
    int lat,lon;
    T value;
    uint32_t checksum;
    uint32_t digest() const {
        return crc(this,reinterpret_cast<const uint8_t*>(&checksum)-reinterpret_cast<const uint8_t*>(this));
    }
};
using Cache = WeatherCache<Reading>;
using CacheV1 = WeatherCache<ReadingV1>;
// Preserve the exact pre-sunrise NVS layout. No write on boot: a rollback
// can still read the old blob until a successful weather refresh saves v3.
struct ReadingV2 : ReadingV1 {
    int feels=-100,humidity=-1,uv=-1;
    Forecast days[5]{};
};
using CacheV2 = WeatherCache<ReadingV2>;

template<class T>
bool readWeatherCache(T &data, uint32_t format) {
    return storage->getBytes("qw-cache",&data,sizeof data)==sizeof data &&
        data.format==format && data.lat==config.lat && data.lon==config.lon &&
        data.checksum==data.digest();
}

bool loadWeatherCache(Reading &out) {
    const auto length=storage->getBytesLength("qw-cache");
    if(length==sizeof(CacheV1)){
        CacheV1 old{};
        if(!readWeatherCache(old,1))return false;
        out=Reading{};
        static_cast<ReadingV1&>(out)=old.value;
        return true;
    }
    if(length==sizeof(CacheV2)){
        CacheV2 old{};
        if(!readWeatherCache(old,2))return false;
        out=Reading{};
        static_cast<ReadingV1&>(out)=old.value;
        out.feels=old.value.feels;
        out.humidity=old.value.humidity;
        out.uv=old.value.uv;
        std::copy_n(old.value.days,5,out.days);
        return true;
    }
    Cache data{};
    if(length!=sizeof data || !readWeatherCache(data,3))return false;
    out=data.value;
    return true;
}

void save() {
    if (!reading.ready()) return;
    Cache data{3,config.lat,config.lon,reading,0};
    data.checksum=data.digest();
    cacheError=storage->putBytes("qw-cache",&data,sizeof data)!=sizeof data;
    if (!cacheError) ++cacheWrites;
}
void load() {
    if (manualMask) { manualState="failed"; manualMask=0; }
    config=Config{};
    enabled=corrupt=cacheError=false;
    dirty=verifyCredential=false;
    haveRows=false;
    hold=0;
    staged=reading=Reading{};
    outlook=RainOutlook{};
    air=AirQuality{};
    for (auto &request:requests) request=Request{};
    if (!storage->isKey("qw-config")) return;
    JsonDocument doc;
    if (deserializeJson(doc,storage->getString("qw-config")) || !config.load(doc.as<JsonObjectConst>())) {
        corrupt=true;
        return;
    }
    enabled=true;
    haveRows=storage->isKey("qw-rows") && storage->getBytesLength("qw-rows")==sizeof previous &&
        storage->getBytes("qw-rows",&previous,sizeof previous)==sizeof previous &&
        previous.checksum==crc(&previous,offsetof(SavedRows,checksum)) &&
        previous.address[17]==0;
    if (!storage->isKey("qw-cache")) return;
    if(loadWeatherCache(reading))staged=reading;
}
int pending(int64_t now,bool baseOnly=false) {
    if (manualMask && now>=manualAt+300) { manualMask=0; manualState="failed"; }
    if (!healthy || !enabled || now<1700000000 || now<hold) return -1;
    int minute=localMinute(now);
    for (auto feed:{Alerts,Current,Daily,Hourly,Minutely,Air}) {
        if (baseOnly && feed>=BaseFeeds) break;
        if (now<requests[feed].retry) continue;
        if (manualMask) {
            if (manualMask & (1u<<feed)) return feed;
            continue;
        }
        int interval=schedule.seconds(feed,minute);
        if(feed==Air){
            if(interval && (!air.fetched || now<air.fetched || now-air.fetched>=interval))return feed;
            continue;
        }
        if(feed>=BaseFeeds){
            if(outlook.sequence(feed).due(now,interval))return feed;
            continue;
        }
        if (interval && (staged.due(feed,now,interval) || (verifyCredential && feed==Current))) return feed;
    }
    return -1;
}
bool staleFeed(Feed feed,time_t now) {
    auto interval=schedule.seconds(feed,localMinute(now));
    return reading.due(feed,now,interval?interval:60*schedule.minutes[feed]);
}
} // namespace

void begin(Preferences &store,ArduinoJson::Allocator &ram) {
    storage=&store;
    memory=&ram;
    healthy=selfTest();
    revision=store.getUInt("qw-revision",0);
    result=store.getString("qw-result","idle");
    ticket=store.getUInt("qw-ticket",0);
    if (ticket) manualState="unknown";
    if (store.isKey("qw-plan")) {
        JsonDocument doc(memory);
        Schedule next;
        if (!deserializeJson(doc,store.getString("qw-plan")) && next.load(doc["schedule"].as<JsonObjectConst>())) {
            schedule=next;
            planRevision=doc["revision"]|0u;
        }
    }
    load();
    overlays=store.getString("qw-overlays","|");
    if(!store.isKey("qw-overlays") && enabled) {
        JsonDocument old(memory);
        if(!deserializeJson(old,store.getString("qw-config"))){
            String id=old["id"]|"",mac=old["address"]|"";
            if(id.length() && mac.length()==17)overlays="|"+id+"@"+mac+"|";
        }
        store.putString("qw-overlays",overlays);
    }
}
bool setSchedule(JsonObjectConst input) { return saveSchedule(input,planRevision); }
bool refresh(const char *target) {
    unsigned wanted=(1u<<BaseFeeds)-1;
    if(target && *target){
        wanted=0;
        for(int i=0;i<FeedCount;i++)
            if(!strcmp(target,feedNames[i]))wanted=1u<<i;
        if(!wanted)return false;
    }
    const time_t now=time(nullptr);
    if (!healthy || !enabled || now<1700000000 || now<hold) {
        if (!manualMask) manualState="blocked";
        return false;
    }
    unsigned added=0;
    for (int i=0;i<FeedCount;i++) if ((wanted&(1u<<i)) && now>=requests[i].retry) added|=1u<<i;
    if (manualMask) {
        if (!added) return false;
        manualMask|=added;
        manualFailed|=added!=wanted;
        return true;
    }
    manualAt=now;
    manualMask=added;
    manualFailed=manualMask!=wanted;
    manualState=manualMask?"queued":"blocked";
    return manualMask!=0;
}
bool configure(JsonObjectConst in) {
    if (in["gateway"]!=GatewayId) return false;
    if (in["mode"]=="off") {
        if (storage->isKey("qw-config") && !storage->remove("qw-config")) return false;
        load();
        if (storage->isKey("qw-rows") && !storage->remove("qw-rows")) return false;
        return !storage->isKey("qw-cache") || storage->remove("qw-cache");
    }
    if (!healthy) return false;
    JsonDocument doc(memory);
    auto cfg=doc.to<JsonObject>();
    for (auto field:{"host","lat","lon","mode","secret"}) cfg[field]=in[field];
    if (in["mode"]=="jwt") for (auto field:{"kid","iss","sub"}) cfg[field]=in[field];
    if (in["reuse"]==true && enabled) {
        cfg["host"]=config.host;
        cfg["lat"]=config.lat; cfg["lon"]=config.lon;
    }
    if (in["reuse"]==true && !enabled) return false;
    if (in["keep"]==true) {
        if (!enabled || cfg["mode"]!=(config.jwt?"jwt":"key") ||
            config.host!=(cfg["host"]|"")) return false;
        cfg["secret"]=config.key;
    }
    Config check;
    if (doc.overflowed() || !check.load(doc.as<JsonObjectConst>())) return false;
    String encoded;
    serializeJson(doc,encoded);
    if (encoded.length()!=measureJson(doc) || storage->putString("qw-config",encoded)!=encoded.length()) return false;
    load();
    verifyCredential=true;
    return enabled && storage->getString("qw-config")==encoded;
}
bool classic(const DisplayConfig &screen) {
    return screen.tagClock && overlays.indexOf(overlayKey(screen))>=0;
}
bool setClassic(const DisplayConfig &screen,bool on) {
    if(!screen.tagClock)return false;
    String next=overlays,key=overlayKey(screen);
    if(on && next.indexOf(key)<0)next+=key.substring(1);
    if(!on)next.replace(key,"|");
    if(next==overlays)return true;
    if(storage->putString("qw-overlays",next)!=next.length())return false;
    overlays=next;
    return true;
}
bool selected(const DisplayConfig &screen) { return enabled && screen.enabled && classic(screen); }
bool ready() { return enabled && reading.ready(); }
static bool rainField(const char *id) {
    return !strcmp(id,"weather.chance") || !strcmp(id,"weather.nowcast") || (!strncmp(id,"weather.h",9) && isdigit(id[9]));
}
bool available(const char *id) {
    if(!enabled)return false;
    const int64_t now=time(nullptr);
    if(!strcmp(id,"weather.aqi"))return air.field(now)!="--";
    if(!strcmp(id,"weather.chance"))return rainChance(outlook,reading,now)!="降水概率--";
    if(rainField(id)){const auto v=outlook.field(id,now);return !v.empty() && v!="--";}
    if(!strcmp(id,"weather.sunrise"))return reading.available(id) && reading.sunrise[0]!=0;
    if(!strcmp(id,"weather.sunset"))return reading.available(id) && reading.sunset[0]!=0;
    return reading.available(id);
}
String field(const char *id) {
    if(!enabled)return {};
    if(!strcmp(id,"weather.aqi"))return String(air.field(time(nullptr)).c_str());
    if(!strcmp(id,"weather.chance"))return String(rainChance(outlook,reading,time(nullptr)).c_str());
    if(rainField(id))return String(outlook.field(id,time(nullptr)).c_str());
    return String(reading.field(id).c_str());
}
bool merge(const DisplayConfig &screen,uint16_t width,uint32_t style,uint8_t *bytes,uint32_t activeCrc,bool explicitRows) {
    if (corrupt) return false;
    if (!explicitRows && !selected(screen)) return true;
    if (width==250) {
        if (style!=crc(screen::Style250,32) || !reading.ready()) return false;
        uint8_t compact[1264];
        if(!reading.render(compact,sizeof compact))return false;
        memset(bytes,0,510);
        for(unsigned i=0;i<3;++i) for(unsigned j=0;j<15;++j)
            memcpy(bytes+i*170+(j+1)*10,compact+i*120+j*8,8);
        return true;
    }
    if (width!=212 || style!=crc(m3local::ClassicStyle,32)) return false;
    if (reading.ready()) return reading.render(bytes,sizeof m3local::Initial);
    if ((!haveRows || strcmp(previous.address,screen.address)) && crc(bytes,sizeof m3local::Initial)==activeCrc) {
        memcpy(previous.address,screen.address,sizeof previous.address);
        memcpy(previous.rows,bytes,sizeof previous.rows);
        previous.checksum=crc(&previous,offsetof(SavedRows,checksum));
        haveRows=storage->putBytes("qw-rows",&previous,sizeof previous)==sizeof previous;
    }
    if (!haveRows || strcmp(previous.address,screen.address)) return false;
    memcpy(bytes,previous.rows,sizeof previous.rows);
    return true;
}
bool due(time_t now) { return pending(now)>=0; }
void step(time_t now) {
    int index=pending(now);
    if (index<0) return;
    auto &request=requests[index];
    if (manualMask) manualState="running";
    uint32_t started=millis();
    request.code=fetch(Feed(index),now);
    if (index==Current) verifyCredential=false;
    elapsedMs=millis()-started;
    now=time(nullptr);
    if (request.code==200) {
        request.retry=0;
        request.failures=0;
        if(index<BaseFeeds)dirty=true;
    } else {
        request.failures=std::min(request.failures+1,6u);
        request.retry=now+(60u<<(request.failures-1));
        if (request.code==429) hold=now+3600;
        if (request.code==401 || request.code==403 || request.code==400 || request.code==InvalidAuth) {
            if(index<BaseFeeds) hold=now+21600;
            else request.retry=now+21600;
        }
    }
    if (manualMask) {
        manualFailed|=request.code!=200;
        manualMask&=~(1u<<index);
        if (hold>now) manualMask=0;
        if (!manualMask) manualState=manualFailed?"failed":"success";
    }
    // Publish one coherent change once base feeds complete, without waiting on optional feeds.
    if (dirty && pending(now,true)<0) {
        reading=staged;
        save();
        if (reading.ready() && !cacheError && haveRows && storage->remove("qw-rows")) haveRows=false;
        dirty=false;
    }
}
void describe(JsonObject out) {
    out["scope"]="gateway";
    controlInfo(out);
    schedule.write(out["schedule"].as<JsonObject>(),true);
    out["http_attempts"]=httpAttempts;
    out["body_bytes"]=responseBytes;
    out["cache_writes"]=cacheWrites;
    out["self_test"]=healthy;
    out["mode"]=corrupt?"invalid":!enabled?"off":config.jwt?"jwt":"key";
    if (!enabled) return;

    out["ready"]=reading.ready();
    out["cache_error"]=cacheError;
    out["hold_until"]=hold;
    out["observed"]=reading.observed;
    out["request_ms"]=elapsedMs;
    bool stale=false;
    for (int i=0;i<FeedCount;i++) {
        auto part=out["feeds"].add<JsonObject>();
        part["name"]=feedNames[i];
        part["ok_at"]=i<BaseFeeds?staged.success[i]:i==Air?air.fetched:outlook.sequence(Feed(i)).fetched;
        part["code"]=requests[i].code;
        part["retry_at"]=requests[i].retry;
        if (i<BaseFeeds && staleFeed(Feed(i),time(nullptr))) stale=true;
    }
    out["stale"]=stale;
}
void localInfo(JsonObject out) {
    out["revision"]=revision;
    out["result"]=result;
    if (!enabled) return;
    out["host"]=config.host;
    out["lat"]=config.lat;
    out["lon"]=config.lon;
    out["credential"]="••••••••";
    if (config.jwt) {
        out["iss"]=config.iss;
        out["sub"]=config.sub;
        out["kid"]=config.kid;
    }
}
void localOverride() {
    if (result!="local") storage->putString("qw-result","local");
    result="local";
}
void report(JsonObject out) {
    controlInfo(out);
    out["revision"]=revision;
    out["result"]=result;
    out["mode"]=corrupt?"invalid":!enabled?"off":config.jwt?"jwt":"key";
    out["scope"]="gateway";
    out["ready"]=reading.ready();
    out["observed"]=reading.observed;
    auto codes=out["codes"].to<JsonArray>();
    bool stale=false;
    if (enabled) for (int i=0;i<BaseFeeds;i++) {
        codes.add(requests[i].code);
        stale|=staleFeed(Feed(i),time(nullptr));
    }
    out["stale"]=stale;
}
void receive(JsonObjectConst reply) {
    auto rev=reply["revision"]|0u;
    if (reply["gateway"]!=GatewayId) return;
    auto plan=reply["plan_revision"]|0u;
    if (plan>planRevision && reply["schedule"].size()==7) saveSchedule(reply["schedule"].as<JsonObjectConst>(),plan);
    auto command=reply["refresh"]|0u;
    if (command>ticket && storage->putUInt("qw-ticket",command)==sizeof command) {
        ticket=command;
        refresh();
    }
    if (rev<=revision || !reply["settings"].is<JsonObject>()) return;
    auto cfg=reply["settings"].as<JsonObjectConst>();
    bool saved=configure(cfg);
    result=saved?"saved":"rejected";
    // Always write settings before acknowledging the revision. A retry after power loss is safe.
    if (storage->putString("qw-result",result)==result.length() &&
        storage->putUInt("qw-revision",rev)==sizeof rev) revision=rev;
}
}
#endif
