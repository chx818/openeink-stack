"""Exercise the actual local 400x300 restore path with simulated LittleFS and NVS."""
import json
import shutil
import subprocess
import tempfile
import unittest
import zlib
from pathlib import Path
from test_m3_lines import GATEWAY

MOCK=r'''
#include <cassert>
#include <memory>
#include <string>
#include "screen_layout.h"
using String=std::string;
enum class PanelKind{Xl3};
struct DisplayConfig{PanelKind kind;bool localOnly;};
constexpr time_t MinimumTime=1700000000;
enum class Refresh{Full,Partial,Failed,Unchanged};
struct DisplayState{
    // CONTENT_POLICY
    bool albumHold=false,boardSaved=false;String boardLayout;unsigned boardCrc=0,boardPartials=0;};
auto &assetMemory=*ArduinoJson::detail::DefaultAllocator::instance();
bool fsReady=false;
namespace gallery {
    bool isPhoto(const String &s){return s.rfind("{\"picture\":",0)==0;}
    bool present=false;
    bool loadLast(const String &path,uint8_t*,unsigned){return present && path=="/board-B";}
}
auto ps_malloc=malloc;
String stateKey(const DisplayConfig&,char key){return String(1,key);}
struct {
    String value;
    auto &open(const String &path,const char*){assert(path=="/board-B.json");return *this;}
    operator bool()const{return true;}
    String readString(){return value;}
    size_t size(){return value.size();}
} LittleFS;
struct {
    bool hold=false;
    bool getBool(const char*,bool){return hold;}
    unsigned checksum=0;
    unsigned getULong(const char*,int){return checksum;}
    unsigned getUShort(const char* key,int){return *key=='I'?15:7;}
} prefs;
unsigned frameCrc(const uint8_t *data,size_t n){
    unsigned crc=~0u;
    while(n--){
        crc^=*data++;
        for(unsigned i=0;i<8;i++)crc=(crc>>1)^((crc&1)?0xedb88320u:0u);
    }
    return ~crc;
}
'''
MAIN=r'''
int main(){
    DisplayState s;
    DisplayConfig d{PanelKind::Xl3,true};
    LittleFS.value=R"(@SPEC@)";
    prefs.checksum=@CRC@u;
    loadDisplayState(d,s);
    assert(!s.boardSaved);
    assert(s.contentMinutes==15 && s.contentDue(MinimumTime));
    s.applied(Refresh::Full);
    auto when=s.lastContent;
    assert(!s.contentDue(when+899) && s.contentDue(when+900));
    s.applied(Refresh::Unchanged);s.applied(Refresh::Failed);
    assert(s.lastContent==when);
    DisplayState other;other.lastContent=when;
    assert(other.contentDue(when));
    fsReady=true;
    loadDisplayState(d,s);
    assert(s.boardSaved && s.boardLayout==LittleFS.value && s.boardPartials==7);
    d.localOnly=false;
    loadDisplayState(d,s);
    assert(!s.boardSaved && s.boardLayout.empty());
    d.localOnly=true;
    prefs.checksum^=1;
    loadDisplayState(d,s);
    assert(!s.boardSaved);
    prefs.checksum^=1;
    LittleFS.value=R"({"picture":0})";
    loadDisplayState(d,s);assert(!s.boardSaved);
    gallery::present=true;
    loadDisplayState(d,s);assert(s.boardSaved);
    prefs.hold=true;
    loadDisplayState(d,s);assert(s.albumHold && !s.boardSaved);
    prefs.hold=false;
    LittleFS.value.pop_back();
    loadDisplayState(d,s);
    assert(!s.boardSaved);
}
'''

class RestoreTests(unittest.TestCase):
    def test_board_reload(self):
        app=(GATEWAY/'src/main.cpp').read_text(encoding='utf8')
        startup=app[app.index('void setup() {'):]
        self.assertLess(startup.index('fsReady = LittleFS.begin('),startup.index('loadDisplayState('))
        code=app[app.index('void loadDisplayState('):app.index('    state.version = prefs.getULong64')]+ '}\n'
        mock=MOCK.replace('// CONTENT_POLICY',app[app.index('    uint16_t contentMinutes='):app.index('    String artLayout;')])
        spec=dict(width=400,height=300,elements=[])
        main=MAIN.replace('@SPEC@',json.dumps(spec)).replace('@CRC@',str(zlib.crc32(b'\xff'*30000)))
        with tempfile.TemporaryDirectory() as tmp:
            root=Path(tmp)
            (root/'restore.cpp').write_text(mock+code+main,encoding='utf8')
            subprocess.run([shutil.which('g++'),'-std=c++17','-I',GATEWAY/'include',
                '-I',GATEWAY/'.pio/libdeps/esp32s3_home/ArduinoJson/src',root/'restore.cpp','-o',root/'restore.exe'],check=True)
            subprocess.run([root/'restore.exe'],check=True,timeout=10)

    def test_read_only_reconfirmation(self):
        source=(GATEWAY/'src/panel.cpp').read_text(encoding='utf8')
        check=source[source.index('Refresh transfer(BLEClient'):source.index('        if (xl3->repaintCurrent')]
        test=r'''
#include <cassert>
#include <cstdint>
#include <ctime>
#include <cstring>
struct BLEClient{};
struct BLERemoteCharacteristic{};
struct Frame{};
struct Xl3Transfer {int partialCount=0;bool verifyOnly=true;};
enum class Refresh {Failed,Unchanged};
constexpr uint8_t Caps=48,Status=49;
constexpr int NativeWidth=104, NativeHeight=212;
struct Reply{unsigned size=20;uint8_t bytes[20]={};};
uint16_t read16(uint8_t *p){return p[0]|p[1]<<8;}
uint32_t read32(uint8_t *p){return read16(p)|(uint32_t(read16(p+2))<<16);}
int calls,scenario;
bool command(BLERemoteCharacteristic&,const uint8_t *opcode,int n,Reply &r){
    assert(n==1 && *opcode==(calls++?Status:Caps));
    if(*opcode==Caps){
        r.bytes[2]=1;r.bytes[4]=2;r.bytes[5]=scenario==1?0:4;
        r.bytes[6]=144;r.bytes[7]=1;r.bytes[8]=44;r.bytes[9]=1;
        r.bytes[12]=4;r.bytes[16]=scenario==2?41:42;
    }else{
        r.bytes[2]=scenario==3;r.bytes[4]=scenario==4?5:4;
        r.bytes[8]=scenario==5?76:77;r.bytes[14]=2;
    }
    return true;
}
'''+check+r'''
    }
    assert(false); // A check may never fall through to a refresh command.
    return Refresh::Failed;
}
int main(){
    BLEClient client;BLERemoteCharacteristic chr;Xl3Transfer tx;
    for(scenario=0;scenario<6;++scenario){
        calls=0;
        auto r=transfer(client,chr,nullptr,&tx,42,77,false,0,false);
        assert(calls==2 && r==(scenario?Refresh::Failed:Refresh::Unchanged));
    }
}
'''
        with tempfile.TemporaryDirectory() as folder:
            root=Path(folder)
            (root/'check.cpp').write_text(test,encoding='utf8')
            subprocess.run([shutil.which('g++'),'-DEINK_S3_WEB=1','-std=c++17',root/'check.cpp','-o',root/'check.exe'],check=True)
            subprocess.run([root/'check.exe'],check=True,timeout=10)
