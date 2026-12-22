"""Replay S3 canvas recovery after an acknowledged or interrupted policy change."""
from pathlib import Path
import subprocess
import tempfile
import unittest
from test_m3_lines import GATEWAY

MOCK=r"""
#include <cassert>
#include <map>
#include <array>
#include <memory>
#include <string>
#include "screen_layout.h"
using String=std::string;
struct DisplayConfig{};
struct Status{
    uint32_t width=212,height=104,generation=6,styleCrc=4,activeCardCrc=9;
    bool valid=true,digestAvailable=false;unsigned canvasCrc=0;
    unsigned flags=1,view=2,sensorFlags=32,policyRevision=65535;
    std::array<uint8_t,32> style{};
    std::array<uint8_t,12> policy{};
};
struct Tag{Status status; String cloudGrant="wx|test";};
struct DisplayState{
    Tag tag;
    uint32_t artGeneration=0,artCard=0,artStyle=0,artCrc=0;
    String artLayout;
    screen::TimeUse artTime=screen::TimeUse::None;
};
struct File{
    String &s;size_t pos=0;
    File &operator=(const File &f){assert(&s==&f.s);pos=f.pos;return *this;}
    size_t size(){return s.size();}
    operator bool()const{return true;}
    size_t write(const uint8_t *p,size_t n){s.append((const char*)p,n);return n;}
    size_t print(const String &v){s+=v;return v.size();}
    size_t read(uint8_t *p,size_t n){auto r=s.copy((char*)p,n,pos);pos+=r;return r;}
    String readString(){return s.substr(pos);}
    void close(){}
};
struct {
    std::map<String,String> files;
    bool exists(const String &k){return files.count(k);}
    File open(const String &k,const char *mode){if(*mode=='w')files[k].clear();return File{files[k]};}
    bool rename(const String &a,const String &b){files[b]=files[a];files.erase(a);return true;}
} LittleFS;
struct {
    String data;
    size_t putBytes(const char*,const void *p,size_t n){data.assign((const char*)p,n);return n;}
    size_t getBytes(const char*,void *p,size_t n){return data.copy((char*)p,n);}
    unsigned getULong(const char*,int){return 0;}
    void remove(const char*){data.clear();}
} prefs;
String stateKey(const DisplayConfig&,char k){return String(1,k);}
bool localWeatherGrant(const DisplayConfig&,Tag&){return false;}
bool nextGrant(const DisplayConfig&,Tag&,const Status&){return false;}
bool saveClockGrant(const DisplayConfig&,Tag&,bool){return false;}
auto &assetMemory=*ArduinoJson::detail::DefaultAllocator::instance();
bool fsReady=true;
auto ps_malloc=malloc;
"""
MAIN=r"""
int main(){
    DisplayConfig d;
    DisplayState s;
    auto &t=s.tag.status;
    memcpy(t.style.data(),screen::low.style,32);
    t.style[29]=2;
    String json=R"({"width":212,"height":104,"elements":[{"widget":[1,1,1,1,0,0,0,0]}]})";
    JsonDocument doc;
    assert(!deserializeJson(doc,json));
    uint8_t pixels[5664];
    assert(screen::frame(doc.as<JsonObjectConst>(),pixels,212));
    ArtHeader h{6,9,4,frameCrc(pixels,sizeof pixels),frameCrc((const uint8_t*)json.data(),json.size())};
    assert(stageArt(artPath(d),h,json));
    recoverCanvas(d,s);
    assert(timedCanvas(s));
    t.digestAvailable=true;t.canvasCrc=h.crc^1;
    assert(!ownCanvas(s));
    recoverCanvas(d,s);assert(!ownCanvas(s)); // external HTML changed only photo
    t.canvasCrc=h.crc;assert(timedCanvas(s));
    // Lost connection before writing the next weather frame.
    auto next=h;next.generation++;next.crc^=1;
    assert(stageArt(artPath(d)+".next",next,json));
    DisplayState pending;pending.tag=s.tag;
    pending.tag.status.digestAvailable=false;
    recoverCanvas(d,pending);assert(!verifiedCanvas(pending));
    pending.tag.status.digestAvailable=true;
    pending.tag.status.canvasCrc=next.crc;
    recoverCanvas(d,pending);assert(!verifiedCanvas(pending));
    pending.tag.status.canvasCrc=h.crc;
    pending.tag.status.flags=4;
    recoverCanvas(d,pending);assert(!verifiedCanvas(pending));
    pending.tag.status.flags=1;
    recoverCanvas(d,pending);assert(timedCanvas(pending) && pending.artLayout==json);
    assert(LittleFS.exists(artPath(d)+".next"));
    LittleFS.files.erase(artPath(d)+".next");
    ++t.generation;recoverCanvas(d,s);assert(!ownCanvas(s)); // committed external style
    --t.generation;t.policy[2]=5;
    assert(stagePolicy(d,s,t.policy.data()));
    // No BLE commit yet. Recovery still sees the unchanged original.
    recoverCanvas(d,s);
    assert(timedCanvas(s));
    t.generation++;
    recoverCanvas(d,s);
    assert(!ownCanvas(s)); // revision mismatch
    t.policyRevision=1;
    t.policy[2]=7;
    recoverCanvas(d,s);
    assert(!ownCanvas(s)); // different policy
    t.policy[2]=5;
    recoverCanvas(d,s);
    assert(timedCanvas(s) && prefs.data.empty());
    DisplayState reboot;
    reboot.tag=s.tag;
    recoverCanvas(d,reboot);
    assert(timedCanvas(reboot) && reboot.artLayout==json);
    reboot.tag.status.generation++;
    recoverCanvas(d,reboot);
    assert(!ownCanvas(reboot));
}
"""

class CanvasRecovery(unittest.TestCase):
    def test_policy_receipt(self):
        code=(GATEWAY/'src/main.cpp').read_text(encoding='utf8')
        path=code[code.index('struct ArtHeader {'):code.index('void managementSnapshot();',code.index('struct ArtHeader {'))]
        path=path.replace('.isEmpty()', '.empty()').replace('.startsWith(', '.starts_with(')
        from test_board_restore import MOCK as mock
        crc=mock[mock.index('unsigned frameCrc'):]
        with tempfile.TemporaryDirectory() as folder:
            src=Path(folder)/'test.cpp'
            src.write_text(MOCK+crc+path+MAIN,encoding='utf8')
            exe=src.with_suffix('.exe')
            subprocess.run(['g++','-std=c++20','-I',GATEWAY/'include','-I',
                GATEWAY/'.pio/libdeps/esp32s3_home/ArduinoJson/src',src,'-o',exe],check=True)
            subprocess.run([exe],check=True)
