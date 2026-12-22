"""Use production C++ data parsing and rendering with offline fixtures only."""
from pathlib import Path
import io
import json
import shutil
import subprocess
import sys
import tempfile
import unittest
from unittest.mock import patch

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0,str(ROOT))
import qweather_usb as usb
import provision

CACHE = r'''
#include "qweather_data.h"
#include <cassert>
using namespace qw;
struct {int lat=2254,lon=11406;} config;
struct Nvs {
    const void *bytes=nullptr;
    size_t size=0;
    size_t getBytesLength(const char *)const{return size;}
    size_t getBytes(const char *,void *dst,size_t length) const{
        if(length!=size)return 0;
        memcpy(dst,bytes,length);return length;
    }
} nvs,*storage=&nvs;
uint32_t crc(const void *p,size_t length){
    auto b=static_cast<const uint8_t *>(p);
    uint32_t sum=0;
    while(length--)sum=sum*31u+*b++;
    return sum;
}
// CACHE_READER
void checkCache(){
    Reading out;
    CacheV1 v1{};
    v1.format=1;v1.lat=config.lat;v1.lon=config.lon;v1.value.temp=12;
    v1.checksum=v1.digest();nvs={&v1,sizeof v1};
    assert(loadWeatherCache(out)&&out.temp==12&&out.humidity==-1);
    struct Original : ReadingV1 {int feels,humidity,uv; Forecast days[5];};
    WeatherCache<Original> old{};
    old.format=2;old.lat=config.lat;old.lon=config.lon;old.value.temp=15;
    old.value.feels=13;old.value.uv=8;old.value.humidity=75;
    old.value.success[Daily]=1234;
    old.value.days[4].valid=true;old.value.days[4].rain=42;
    old.checksum=old.digest();nvs={&old,sizeof old};
    strcpy(out.sunrise,"05:43");
    assert(loadWeatherCache(out)&&out.temp==15&&out.feels==13&&out.uv==8&&out.humidity==75);
    assert(out.success[Daily]==1234 && out.days[4].valid && out.days[4].rain==42);
    assert(!out.sunrise[0]&&!out.sunset[0]);
    old.value.temp=8;assert(!loadWeatherCache(out)&&out.temp==15);
    old.checksum=old.digest();config.lat++;assert(!loadWeatherCache(out));config.lat--;
    --nvs.size;assert(!loadWeatherCache(out));
    Cache latest{3,config.lat,config.lon,out,0};
    strcpy(latest.value.sunrise,"07:05");
    latest.checksum=latest.digest();nvs={&latest,sizeof latest};
    assert(loadWeatherCache(out)&&out.field("weather.sunrise")=="07:05");
}
'''

TEST = r'''
#include "qweather_data.h"
#include "local_clock_policy.h"
#include <cassert>
using namespace qw;
int main() {
    checkCache();
    const uint8_t original[]={1,5,1,60,0,59,0,23,7,60,10,45};
    uint8_t policy[12]{};
    JsonDocument settings;
    localclock::describe(settings.to<JsonObject>(),original);
    assert(localclock::encode(settings.as<JsonObjectConst>(),policy) && !memcmp(original,policy,12));
    settings["policy"]["min_temp"]=-40;
    settings["policy"]["night_enabled"]=true;
    settings["policy"]["max_partials"]=1440;
    assert(localclock::encode(settings.as<JsonObjectConst>(),policy));
    assert(policy[1]==7 && policy[5]==160 && policy[6]==5 && int8_t(policy[10])==-40);
    settings["policy"]["night_start_hour"]=24;
    assert(!localclock::encode(settings.as<JsonObjectConst>(),policy));
    settings["policy"]["night_start_hour"]=23;
    settings["sync_interval_seconds"]=0;
    assert(!localclock::encode(settings.as<JsonObjectConst>(),policy));
    assert(validHost("a.b.qweatherapi.com") && validHost("example.qweatherapi.com"));
    for (auto bad:{"qweatherapi.com","ab.qweatherapi.com.evil","bad/q.qweatherapi.com",
                   "x.qweatherapi.com:80","x\r\nX.qweatherapi.com","..qweatherapi.com",
                   "a@b.qweatherapi.com","-ab.qweatherapi.com","ab-.qweatherapi.com"})
        assert(!validHost(bad));
    assert(path(Daily,-1,125)=="/weather/v1/daily/-0.01/1.25?lang=zh&days=5&localTime=true");
    assert(path(Alerts,1234,-4567)=="/weatheralert/v1/current/12.34/-45.67?lang=zh");
    assert(path(Current,0,0)=="/weather/v1/current/0.00/0.00?lang=zh");
    int64_t now=timestamp("2026-12-17T20:08+08:00");
    assert(now==timestamp("2026-12-17T12:08:00Z") && now==timestamp("2026-12-17T04:08-08:00"));
    assert(now && !timestamp("2026-02-29T00:00Z") && !timestamp("2026-12-17T12:08"));
    assert(path(Hourly,2254,11406)=="/weather/v1/hourly/22.54/114.06?lang=zh&hours=12&localTime=true");
    assert(path(Minutely,2254,11406)=="/v7/minutely/5m?location=114.06%2C22.54&lang=zh");
    assert(path(Air,2254,11406)=="/airquality/v1/current/22.54/114.06?lang=zh");
    AirQuality air;
    JsonDocument aq;
    assert(air.field(now)=="--");
    assert(!deserializeJson(aq,R"({"indexes":[{"code":"cn-mee-1h","aqi":20},{"code":"qaqi","aqi":1.5},{"code":"cn-mee","aqi":123}]})"));
    assert(air.update(aq.as<JsonObjectConst>(),now) && air.field(now)=="123");
    for(double invalid:{-1.,0.1,501.}){
        aq["indexes"][2]["aqi"]=invalid;
        assert(!air.update(aq.as<JsonObjectConst>(),now+300));
    }
    aq["indexes"].remove(2);
    assert(!air.update(aq.as<JsonObjectConst>(),now+300) && air.field(now+300)=="123");
    assert(air.field(now+86400)=="--" && air.field(now-1)=="--");
    Schedule plan;
    assert(!plan.seconds(Hourly,600) && !plan.seconds(Minutely,600));
    JsonDocument doc;
    plan.write(doc.to<JsonObject>(),true);
    assert(doc.size()==10 && !plan.seconds(Air,600));
    doc.remove("air");
    assert(plan.load(doc.as<JsonObjectConst>()) && !plan.seconds(Air,600));
    doc["air"]=60;
    doc["hourly"]=60;doc["minutely"]=15;
    assert(plan.load(doc.as<JsonObjectConst>()));
    assert(plan.seconds(Hourly,600)==3600 && plan.seconds(Minutely,600)==900);
    assert(plan.seconds(Hourly,0)==10800 && plan.seconds(Minutely,0)==10800);
    assert(plan.seconds(Air,0)==10800 && plan.seconds(Air,600)==3600);
    doc.remove("air");
    assert(plan.load(doc.as<JsonObjectConst>()) && plan.seconds(Air,600)==3600);
    doc["minutely"]=4;
    Schedule bad;
    assert(!bad.load(doc.as<JsonObjectConst>()));
    plan.write(doc.to<JsonObject>());
    assert(doc.size()==7 && !doc["hourly"].is<int>());
    doc["mode"]="pause";
    assert(plan.load(doc.as<JsonObjectConst>()) && !plan.seconds(Minutely,0) && plan.seconds(Minutely,600)==900);
    assert(plan.seconds(Air,600)==3600);
    RainOutlook rain;
    assert(rain.field("weather.nowcast",now)=="--" && rain.field("weather.h0.rain",now)=="--");
    assert(!deserializeJson(doc,R"({"hours":[{"forecastTime":"2026-12-17T20:00+08:00","precipitation":{"probability":0.65}},{"forecastTime":"2026-12-17T21:00+08:00","precipitation":{"probability":0}}]})"));
    assert(rain.update(Hourly,doc.as<JsonObjectConst>(),now));
    Reading fallback;
    assert(rainChance(rain,fallback,now)=="20时降水概率65%");
    assert(rainChance(rain,fallback,now+3600)=="21时降水概率0%");
    assert(rainChance(rain,fallback,now+7200)=="降水概率--");
    fallback.success[Daily]=now;
    fallback.dayEnd=now+10800;
    fallback.days[0].rain=100;
    assert(rainChance(rain,fallback,now+7200)=="白天降水概率100%");
    assert(rainChance(rain,fallback,now+10800)=="降水概率--");
    assert(rain.field("weather.h0.time",now)=="20:00" && rain.field("weather.h0.rain",now)=="65%");
    assert(rain.field("weather.h1.rain",now)=="0%" && rain.field("weather.h2.rain",now)=="--");
    assert(rain.field("weather.h0.rain",now+3600)=="0%" && rain.field("weather.h0.rain",now+7200)=="--");
    assert(!rain.hourly.due(now+3600,0) && rain.hourly.due(now+3600,3600));
    assert(!deserializeJson(doc,R"({"code":"200","minutely":[{"fxTime":"2026-12-17T20:05+08:00","precip":"0.0"},{"fxTime":"2026-12-17T20:10+08:00","precip":"0.1","type":"rain"},{"fxTime":"2026-12-17T20:15+08:00","precip":"0.0"}]})"));
    assert(rain.update(Minutely,doc.as<JsonObjectConst>(),now));
    assert(rain.field("weather.nowcast",now)=="预计20:10下雨");
    assert(rain.field("weather.nowcast",now+120)=="预计20:15雨停");
    assert(rain.field("weather.nowcast",now+720)=="--");
    doc["minutely"][1]["type"]="snow";
    assert(rain.update(Minutely,doc.as<JsonObjectConst>(),now));
    doc["minutely"][1]["precip"]="invalid";
    assert(!rain.update(Minutely,doc.as<JsonObjectConst>(),now));
    assert(rain.field("weather.nowcast",now)=="预计20:10下雪");
    doc["minutely"][1]["precip"]="0";
    assert(rain.update(Minutely,doc.as<JsonObjectConst>(),now));
    assert(rain.field("weather.nowcast",now)=="预计20:15前无雨");
    assert(rain.field("weather.nowcast",now+120)=="预计20:15前无雨");
    assert(rain.field("weather.nowcast",rain.minutes.first+600)=="--");
    doc["minutely"][1]["fxTime"]="2026-12-17T20:15+08:00";
    assert(!rain.update(Minutely,doc.as<JsonObjectConst>(),now));
    Reading r;
    auto apply=[&](Feed feed,const string &json) {
        JsonDocument obj;
        assert(!deserializeJson(obj,json));
        return r.update(feed,obj.as<JsonObjectConst>(),now);
    };
    uint8_t card[1264],ref[1264];
    memcpy(card,m3local::Initial,1264);
    auto current=R"({"validTime":"2026-12-17T12:05Z","condition":{"text":"多云"},"temperature":{"unit":"°C","value":-11.7},"wind":{"direction":{"degree":40},"scale":12}})";
    auto daily=R"({"days":[{"forecastStartTime":"2026-12-17T00:00+08:00","forecastEndTime":"2026-12-18T00:00+08:00","temperatureMin":{"value":-15.6,"unit":"°C"},"temperatureMax":{"value":-2.8,"unit":"°C"}}]})";
    auto none=R"({"metadata":{"zeroResult":true},"alerts":[]})";
    assert(!r.available("weather.alert") && !r.available("weather.range"));
    assert(apply(Current,current));
    assert(r.field("weather.direction")=="东北风" && r.available("weather.humidity"));
    assert(r.field("weather.range").empty() && !r.available("weather.alert_or_wind"));
    assert(apply(Daily,daily));
    assert(r.available("weather.d0.rain") && !r.available("weather.alert") && !r.ready());
    assert(!r.render(card,1264) && !memcmp(card,m3local::Initial,1264));
    assert(apply(Alerts,none) && r.ready() && r.render(card,1264));
    {
        auto original=r;
        assert(symbol("晴")=="S" && symbol("晴间多云")=="P" && symbol("阴")=="O");
        assert(symbol("雷阵雨")=="T" && symbol("雪")=="N" && symbol("阵雨")=="R");
        assert(symbol("雨夹雪")=="M" && symbol("霾")=="F" && symbol("强风")=="W");
        assert(r.field("weather.icon")=="C" && r.field("weather.d4.icon")=="?");
        assert(r.field("weather.d1.date")=="--" && r.field("weather.humidity")=="--");
        JsonDocument fixture;
        deserializeJson(fixture,current);
        fixture["feelsLike"]["unit"]="°C";fixture["feelsLike"]["value"]=-15;
        fixture["humidity"]=0.657;fixture["uvIndex"]=0;
        assert(r.update(Current,fixture.as<JsonObjectConst>(),now));
        assert(r.field("weather.humidity")=="66%" && r.field("weather.feels")=="-15°C" && r.field("weather.uv")=="0");
        deserializeJson(fixture,daily);
        for(int i=1;i<5;i++){
            auto day=fixture["days"][i];
            day["forecastStartTime"]="2026-12-"+std::to_string(17+i)+"T00:00+08:00";
            day["forecastEndTime"]="2026-12-"+std::to_string(18+i)+"T00:00+08:00";
            day["temperatureMin"]["value"]=-9;day["temperatureMin"]["unit"]="°C";
            day["temperatureMax"]["value"]=1;day["temperatureMax"]["unit"]="°C";
            day["daytime"]["condition"]["text"]="小雨";
            day["daytime"]["precipitation"]["probability"]=0.375;
        }
        fixture["days"][0]["astro"]["sunrise"]="2026-12-17T07:32:00+08:00";
        fixture["days"][0]["astro"]["sunset"]="2026-12-17T16:52:00+08:00";
        assert(r.update(Daily,fixture.as<JsonObjectConst>(),now));
        assert(r.field("weather.sunrise")=="07:32" && r.field("weather.sunset")=="16:52");
        assert(r.field("weather.d1.date")=="12/18" && r.field("weather.d4.date")=="12/21");
        assert(r.field("weather.d3.icon")=="R" && r.field("weather.d3.condition")=="小雨" && r.field("weather.d4.range")=="-9~1°C");
        assert(r.field("weather.d2.rain")=="38%" && r.field("weather.d5.date").empty());
        fixture["days"][0]["astro"]["sunrise"]="2026-12-18T07:33:00+08:00";
        fixture["days"][0]["astro"]["sunset"]=nullptr;
        fixture["days"][2]["forecastStartTime"]="bad";
        assert(r.update(Daily,fixture.as<JsonObjectConst>(),now));
        assert(r.field("weather.sunrise")=="--" && r.field("weather.sunset")=="--");
        assert(r.field("weather.d1.date")=="12/18" && r.field("weather.d3.date")=="--");
        assert(apply(Daily,daily) && r.field("weather.d1.condition")=="--" && r.field("weather.sunrise")=="--");
        r=original;
    }
    assert(r.field("weather.condition")=="多云" && r.field("weather.temp")=="-12°C");
    assert(r.field("weather.range")=="-16~-3°C" && r.field("weather.low")=="-16°C");
    assert(r.field("weather.high")=="-3°C" && r.field("weather.direction")=="东北风");
    assert(r.field("weather.wind")=="东北风12级" && r.field("weather.scale")=="12级");
    assert(r.field("weather.alert").empty() && r.field("weather.alert_or_wind")==r.field("weather.wind"));

    memcpy(ref,m3local::Initial,1264);
    assert(m3local::renderWeather({U"多云",U"-12°C",U"-16~-3°C",U"东北风12级",U""},ref,1264));
    assert(!memcmp(ref,card,1264));
    Schedule s;
    assert(!s.idle(1379) && s.idle(1380) && s.idle(419) && !s.idle(420));
    assert(s.seconds(Alerts,0)==10800 && s.seconds(Daily,0)==21600);
    assert(!r.due(Current,now+3599,s.seconds(Current,500)) && r.due(Current,now+3600,s.seconds(Current,500)));
    assert(r.due(Daily,r.dayEnd,21600) && !r.due(Alerts,now+899,1800));
    s.mode="pause";
    assert(!s.seconds(Alerts,1) && s.seconds(Alerts,420)==1800);
    s.mode="manual";
    assert(!s.seconds(Current,0) && !s.seconds(Daily,500));
    s.mode="normal";
    assert(s.seconds(Current,0)==3600);
    JsonDocument cfg;
    s.write(cfg.to<JsonObject>());
    cfg["mode"]="pause"; cfg["start"]=180; cfg["end"]=240;
    assert(s.load(cfg.as<JsonObjectConst>()) && s.idle(180) && !s.idle(240));
    cfg["start"]=240;
    assert(!s.load(cfg.as<JsonObjectConst>()));
    cfg["start"]=180; cfg["current"]=0;
    assert(!s.load(cfg.as<JsonObjectConst>()));
    assert(!apply(Current,"{}") && !apply(Daily,"{}"));
    auto replaced=[](string data,const string &a,const string &b){data.replace(data.find(a),a.size(),b);return data;};
    assert(!apply(Current,replaced(current,"°C","°F")));
    assert(!apply(Current,replaced(current,"12:05","03:05")));
    assert(!apply(Current,replaced(current,"多云","😀")));
    assert(!apply(Daily,replaced(daily,"-15.6","12")));
    assert(!apply(Daily,replaced(daily,"2026-12-18","2026-12-17")));
    assert(r.render(card,1264) && !memcmp(card,ref,1264));
    for (auto text:{"薄雾","极端降雨","毛毛雨/细雨","暴雨到大暴雨","大暴雨到特大暴雨"}) {
        assert(apply(Current,replaced(current,"多云",text)));
        assert(r.render(card,1264));
    }
    assert(apply(Current,replaced(current,"12}","12.0}")));
    assert(apply(Current,replaced(current,"12}","\"12\"}")));
    assert(!apply(Current,replaced(current,"12}","\"1x\"}")));
    assert(r.render(card,1264) && !memcmp(card,ref,1264));
    auto alerts=R"({"alerts":[{"messageType":{"code":"update"},"eventType":{"name":"大风"},"severity":"minor","color":{"code":"blue"},"expireTime":"2026-12-18T00:00Z"},{"messageType":{"code":"alert"},"eventType":{"name":"暴雨"},"severity":"extreme","color":{"code":"red"},"expireTime":"2026-12-17T12:10Z"}]})";
    assert(apply(Alerts,alerts) && r.due(Alerts,now+120,1800) && !strcmp(r.warning,"暴雨红预警"));
    assert(r.render(card,1264) && !memcmp(card,ref,240) && memcmp(card+240,ref+240,120));
    assert(!memcmp(card+360,ref+360,904));
    assert(r.field("weather.alert")=="暴雨红预警" && r.field("weather.alert_or_wind")=="暴雨红预警");
    assert(!apply(Alerts,"{}") && !apply(Alerts,R"({"alerts":[]})"));
    assert(!apply(Alerts,R"({"metadata":{"zeroResult":true},"alerts":[{}]})"));
    assert(!apply(Alerts,replaced(alerts,"12:10","bad")) && !strcmp(r.warning,"暴雨红预警"));
    assert(apply(Alerts,replaced(alerts,"12:10","12:01")) && !strcmp(r.warning,"大风蓝预警"));
    assert(apply(Alerts,replaced(alerts,"暴雨","超长灾害事件")) && !strcmp(r.warning,"红色预警"));
    assert(!apply(Alerts,R"({"alerts":[{"messageType":{"code":"cancel"}}]})"));
    assert(apply(Alerts,R"({"alerts":[{"messageType":{"code":"cancel","supersedes":["fixture"]}}]})"));
    assert(r.render(card,1264) && !memcmp(card,ref,1264));
    assert(apply(Current,replaced(current,"多云","雷阵雨伴有冰雹")));
    assert(r.render(card,1264) && memcmp(card,ref,120) && !memcmp(card+120,ref+120,1144));
    // Simulate a new VPS card, followed by overlay expiry back to the original bottom.
    memcpy(ref,card,360);
    memset(card,0xea,1264);
    assert(r.render(card,1264) && !memcmp(card,ref,360));
    for (unsigned i=360;i<1264;i++) assert(card[i]==0xea);
    memset(card,0x51,360);
    memcpy(card+360,m3local::Initial+360,904);
    assert(r.render(card,1264) && !memcmp(card,ref,1264));
    assert(r.render(card,1264) && !memcmp(card,ref,1264));
    assert(!r.render(card,1263) && !memcmp(card,ref,1264));
}
'''


class WeatherTests(unittest.TestCase):
    def test_local_provision(self):
        from argparse import Namespace
        with patch("builtins.input",return_value="fixture"), patch.object(provision.getpass,"getpass",
                side_effect=["wi-fi","example_password_123"]):
            setup=provision.settings_for(Namespace(local=True,set_web_password=False))
        self.assertTrue(setup['local_only'])
        self.assertNotIn('token',setup)
        self.assertEqual(setup['ssid'],'fixture')

    def test_production_reader(self):
        with tempfile.TemporaryDirectory() as tmp:
            path = Path(tmp)
            src=(ROOT/'src/qweather.cpp').read_text(encoding='utf8')
            reader=src[src.index('template<typename T> struct WeatherCache'):src.index('void save()')]
            (path/'test.cpp').write_text(CACHE.replace('// CACHE_READER',reader)+TEST,encoding='utf8')
            exe = path/'test.exe'
            subprocess.run([shutil.which('g++'),'-std=c++17','-Wall','-Wextra','-Werror',
                            '-I',ROOT/'include','-I',ROOT/'.pio/libdeps/esp32s3_home/ArduinoJson/src',
                            path/'test.cpp','-o',exe], check=True)
            subprocess.run([exe],check=True,timeout=15)

    def test_host_and_coordinates(self):
        self.assertEqual(usb.host("https://Ab.C.qweatherapi.com/"), "ab.c.qweatherapi.com")
        for h in ("a.qweatherapi.com:443","evil.example","a.qweatherapi.com/path"):
            with self.assertRaises(ValueError):
                usb.host(h)
        self.assertEqual(usb.coordinate("-1.115",90),-112)
        for raw in ("NaN","90.01","garbage","-91"):
            with self.assertRaises(ValueError):
                usb.coordinate(raw,90)

    def test_wrong_gateway_never_gets_credential(self):
        class Port:
            def __init__(self, reply):
                self.sent=[]
                self.reply=iter([reply,b'QW_SAVED\n'])
            def write(self,data):
                self.sent.append(data)
            def readline(self):
                return next(self.reply)
        msg = dict(gateway="gw-home",secret="SYNTHETIC")
        port=Port(b"QW_V1 gw-office\n")
        with self.assertRaises(ValueError):
            usb.write(port,msg)
        self.assertNotIn(b"SYNTHETIC",b"".join(port.sent))
        port=Port(b"QW_V1 gw-home\n")
        usb.write(port,msg)
        self.assertEqual(json.loads(port.sent[1]),msg)

    def test_gateway_setup_without_display(self):
        with patch.object(usb, "hidden", side_effect=["example.qweatherapi.com", "SYNTHETIC"]), \
             patch("builtins.input", side_effect=["22.54", "114.06"]):
            msg = usb.settings("key", "gw-home", False)
        self.assertNotIn("id", msg)
        self.assertEqual((msg["lat"], msg["lon"]), (2254, 11406))

    def test_switch_without_reentering_location(self):
        with patch.object(usb,"hidden",return_value="SYNTHETIC"):
            config=usb.settings("key","gw-home",True)
        self.assertTrue(config["reuse"])
        self.assertNotIn("host",config)
        self.assertNotIn("kid",config)
        from cryptography.hazmat.primitives import serialization as fmt
        from cryptography.hazmat.primitives.asymmetric.ed25519 import Ed25519PrivateKey
        with patch("builtins.input",side_effect=["","Q123456789","EXAMPLE002","EXAMPLE001"]), \
             patch("sys.stdout",new_callable=io.StringIO) as output:
            jwt=usb.settings("jwt","gw-home",True)
        self.assertNotIn(jwt["secret"],output.getvalue())
        public=fmt.load_pem_public_key(output.getvalue().split("\n",1)[1].encode())
        signer=Ed25519PrivateKey.from_private_bytes(bytes.fromhex(jwt["secret"]))
        public.verify(signer.sign(b"fixture"),b"fixture")
        self.assertNotIn("secret",usb.settings("off","gw-home",False))

    def test_device_signature_vector(self):
        from cryptography.hazmat.primitives.asymmetric.ed25519 import Ed25519PrivateKey
        from base64 import urlsafe_b64encode
        encode=lambda s:urlsafe_b64encode(s).rstrip(b'=')
        message = encode(b'{"alg":"EdDSA","kid":"EXAMPLE001"}')+b'.'+encode(
            b'{"iss":"Q123456789","sub":"EXAMPLE002","iat":1799999970,"exp":1800000870}')
        sig=Ed25519PrivateKey.from_private_bytes(bytes(range(32))).sign(message)
        self.assertIn(encode(sig),(ROOT/'src/qweather.cpp').read_bytes())
