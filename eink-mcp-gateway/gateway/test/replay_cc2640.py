"""Offline S3 -> CC2640 M3C integration. Uses sibling tag sources and simulated Flash and panel."""
from pathlib import Path
import subprocess
import tempfile
import argparse
import zlib
import test_clock_protocol as common
from test_m3_lines import SAMPLE,expected,BASE
import json
from PIL import Image, ImageChops

BRIDGE = r'''
#define main original_test_main
#include "test_clock.c"
#undef main
void tag_boot(void) {
    memset(sectors,255,sizeof sectors);
    memset(photo,255,sizeof photo);
    clock_init(&c); c.temperature=sensor; c.voltage_mv=voltage;
    assert(!cmd(0x41,850638900u) && !clock_paint(&c,&io));
}
unsigned tag_exchange(const uint8_t *q,unsigned n,uint8_t *out) {
    unsigned len=clock_command(&c,q,n,out,0);
    assert(!clock_paint(&c,&io));
    return len;
}
void tag_dump(const char *name) { dump(name); }
void tag_check(const uint8_t *card) {
    assert(c.generation && !memcmp(card_sector(c.slot)+16,card,CARD_SIZE));
}
void tag_minute(void) {
    unsigned before=c.refresh_count;
    clock_advance(&c,c.updated_ms+61000);
    assert(!clock_paint(&c,&io) && mode && c.refresh_count==before+1);
}
void tag_reboot(void) { clock_init(&c); c.temperature=sensor; c.voltage_mv=voltage; }
'''

LINK = r'''
#include "m3_local.h"
extern "C" {
    void tag_boot();
    void tag_dump(const char *);
    unsigned tag_exchange(const uint8_t *,unsigned,uint8_t *);
    void tag_check(const uint8_t *);
    void tag_minute();
    void tag_reboot();
}
unsigned begins=0,chunks=0,commits=0;
unsigned canvasWrites=0,canvasCommits=0;
bool dropCanvasAck=false,dropRead=false;
bool exchange(BLERemoteCharacteristic &,const uint8_t *q,size_t n,Reply &r,unsigned) {
    if(q[0]==0x42) ++begins;
    if(q[0]==0x43) ++chunks;
    if(q[0]==0x44) ++commits;
    if(q[0]==0x50)++canvasWrites;
    if(q[0]==0x40 && dropRead){dropRead=false;return false;}
    r.size=tag_exchange(q,n,r.bytes);
    if(q[0]==0x4f){
        ++canvasCommits;
        if(dropCanvasAck){dropCanvasAck=false;dropRead=true;r={};return false;}
    }
    return true;
}
uint32_t fixedTime(){return 850638900u;}
'''

CANVAS = r'''
#include "screen_layout.h"
void testCanvas(BLEClient &client,BLERemoteCharacteristic &chr,TagClockStatus &st){
    const auto initial=st;
    uint8_t bytes[8144]{};
    JsonDocument layout;
    assert(!deserializeJson(layout,R"({"elements":[{"widget":[1,4,4,2,0,0,0,0]},{"x":5,"y":60,"w":150,"size":3,"shape":"rect","red":true},{"x":12,"y":70,"w":120,"size":16,"red":false,"parts":[{"text":"Hello","gap":0,"limit":100}]}]})"));
    layout["width"]=st.width;layout["height"]=st.height;
    assert(screen::frame(layout.as<JsonObjectConst>(),bytes,st.width));
    auto id=st.identity();
    TagClockTransfer tx;
    tx.expected=&id;tx.canvas=bytes;tx.canvasBytes=st.width==212?5664:8144;
    TagClockStatus fresh;
    ++id.generation;
    assert(!clockTransfer(client,chr,tx,fresh));
    --id.generation;
    for(unsigned i=1;i<=2;++i){
        dropCanvasAck=i==2;
        assert(clockTransfer(client,chr,tx,fresh));
        assert(!dropRead && !dropCanvasAck && canvasWrites==i && canvasCommits==i);
        assert(!confirmedCanvas(fresh,id,0,false));
        assert(!confirmedCanvas(fresh,fresh.identity(),fresh.successfulCount,false));
        assert(fresh.view==2 && fresh.generation==initial.generation+i && (fresh.sensorFlags&32));
        assert(fresh.activeCardCrc==initial.activeCardCrc && fresh.policy==initial.policy);
        id=fresh.identity();
        tag_dump("canvas.raw");
    }
    assert(fresh.sensorFlags&128);
    assert(fresh.digestAvailable && fresh.canvasCrc==frameCrc(bytes,tx.canvasBytes));
    // Even unchanged style and generation cannot authorize writing over another bitmap.
    auto changed=id;
    changed.canvasCrc^=1;
    tx.expected=&changed;
    assert(!clockTransfer(client,chr,tx,fresh));
    assert(canvasWrites==2 && canvasCommits==2);
    tx.expected=&id;
    TagClockTransfer adjust;
    adjust.expected=&id;
    auto policy=fresh.policy;
    policy[2]=policy[2]==5?6:5;
    adjust.policy=policy.data();
    assert(!clockTransfer(client,chr,adjust,fresh)); // no authorization
    adjust.canvasPolicy=true;
    for(unsigned i=0;i<2;i++){
        auto before=fresh;
        assert(clockTransfer(client,chr,adjust,fresh));
        assert(fresh.view==2 && fresh.generation==id.generation+1);
        assert(fresh.styleCrc==id.style && fresh.activeCardCrc==id.crc);
        assert(fresh.policy==policy && (fresh.sensorFlags&32));
        assert(fresh.policyRevision!=before.policyRevision);
        assert(!clockTransfer(client,chr,adjust,fresh)); // stale snapshot
        id=fresh.identity();
        policy=initial.policy;
    }
    tx.allowPartial=true;
    // Change black only, then red, then black on a static weather canvas.
    for(unsigned step=0;step<4;++step){
        if(step==1)bytes[st.width==212?2756:4000]^=8;
        else if(step==2)memset(bytes+tx.canvasBytes-144,0,144);
        else bytes[1]^=16;
        assert(clockTransfer(client,chr,tx,fresh));
        assert(fresh.refreshMode==(step==1?1:2));
        id=fresh.identity();
    }
    TagClockTransfer redraw;
    redraw.expected=&id;redraw.repaintCurrent=true;
    const auto count=fresh.successfulCount;
    assert(clockTransfer(client,chr,redraw,fresh));
    assert(fresh.refreshMode==1 && !fresh.partialCount && fresh.successfulCount==count+1);
    assert(fresh.fullSince(count) && !fresh.fullSince(count+1));
    auto rolled=fresh;
    ++rolled.successfulCount;rolled.refreshMode=2;rolled.partialCount=1;
    assert(rolled.fullSince(count) && !rolled.fullSince(count+1));
    rolled.flags=2;assert(!rolled.fullSince(count));
    tx.canvas=nullptr;tx.canvasBytes=0;tx.restoreClassic=true;
    assert(clockTransfer(client,chr,tx,st));
    assert(st.view==0 && st.style==initial.style && st.activeCardCrc==initial.activeCardCrc);
    assert(st.generation==initial.generation+9 && st.successfulCount>=initial.successfulCount+3);
    tag_dump("classic.raw");
}
'''

def check_canvas(folder,width,original):
    plane,stride=(2756,13) if width==212 else (4000,16)
    image=(folder/'canvas.raw').read_bytes()
    assert len(image)==2*plane and any(image[:plane])
    red=bytearray(plane)
    for x in range(5,155):
        for y in range(60,63):
            red[x*stride+y//8]|=128>>(y%8)
    assert image[plane:]==red
    assert (folder/'classic.raw').read_bytes()==(folder/original).read_bytes()
    print('PASS: native canvas',width,'write, replace, plane check, restore classic')

# Minimal Arduino and storage stand-ins for the first binding. No network or
# previously downloaded card is available, even as a fallback.
LOCAL = r'''
#include <memory>
#include <sstream>
#include <map>
#include "screen_layout.h"
// STRUCT_LOCAL_LINES
constexpr int HEX=16;
struct String:std::string {
    using std::string::string;
    String(std::string s):std::string(s){}
    String(unsigned v,int base=10) {
        std::ostringstream out;
        if(base==HEX) out<<std::hex;
        out<<v;
        assign(out.str());
    }
    bool isEmpty() const { return empty(); }
    bool startsWith(const String &s) const { return find(s)==0; }
    bool endsWith(const String &s) const { return size()>=s.size() && compare(size()-s.size(),s.size(),s)==0; }
    size_t lastIndexOf(char c) const { return rfind(c); }
    String substring(size_t start,size_t end) const { return substr(start,end-start); }
};
struct DisplayConfig { const char *id,*address; bool localOnly; const char *storageName() const {return id;} };
struct TagClockState {
    TagClockStatus status;
    String cloudGrant,pendingWeather,cache;
    std::unique_ptr<LocalLines> lines;
    bool inspect=false;
    uint32_t retryAt=0;
    std::unique_ptr<m3local::Baseline> pinned;
};
struct {
    String grant;
    size_t putString(const char *,const String &v) { grant=v; return v.size(); }
    String getString(const char *) { return grant; }
} prefs;
String stateKey(const DisplayConfig &,char) { return "G"; }
String pinnedMarker(const DisplayConfig &,const m3local::Baseline &) { assert(false);return ""; }
bool pinClockBase(const DisplayConfig &,TagClockState &) { return false; }
struct ManagementCommand { String lineVersion,clockConfig; uint32_t lineCrc; bool takeLocal=false; };
constexpr time_t MinimumTime=1700000000;
auto &assetMemory=*ArduinoJson::detail::DefaultAllocator::instance();
void strlcpy(char *dst,const char *src,size_t capacity) {
    assert(strlen(src)<capacity);strcpy(dst,src);
}
bool decodeClockCard(JsonObjectConst,unsigned,uint8_t*) { assert(false);return false; }
namespace qw {
    bool selected(const DisplayConfig &) { return false; }
    bool ready(){return false;}
    bool merge(const DisplayConfig &,unsigned,unsigned,uint8_t*,unsigned,bool=false) {assert(false);return false;}
}
// Simulate file durability and corruption. Integrity here is a test double.
void sha16(const uint8_t *p,size_t n,char *out){ snprintf(out,17,"%016x",frameCrc(p,n)); }
struct {
    std::map<std::string,std::vector<uint8_t>> files;
    struct File {
        std::vector<uint8_t> &v;
        operator bool()const {return true;}
        size_t size()const{return v.size();}
        size_t read(uint8_t *p,size_t n){assert(n<=size());memcpy(p,v.data(),n);return n;}
        size_t write(const uint8_t *p,size_t n){v.assign(p,p+n);return n;}
        void close(){}
    };
    File open(String name,const char*){return {files[name]};}
} LittleFS;
'''

MAIN = r'''
int main(){
    using namespace m3local;
    tag_boot();
    tag_dump("initial.raw");
    BLEClient client;
    BLERemoteCharacteristic chr;
    TagClockStatus st;
    assert(clockTransfer(client,chr,{},st));
    assert(st.activeCardCrc==frameCrc(Initial,sizeof Initial) && st.styleCrc==frameCrc(ClassicStyle,32));
    const DisplayConfig desk{"desk","12:34:56:78:9A:BC",true};
    TagClockState tag;
    tag.status=st;
    tag.status.activeCardCrc^=1;
    assert(!enableLocalWeather(desk,tag) && prefs.grant.empty());
    tag.status=st;
    assert(enableLocalWeather(desk,tag) && localWeatherGrant(desk,tag) && !cloudOwnsClock(desk,tag));
    assert(!localWeatherGrant({"desk","12:34:56:78:9A:BD",true},tag));
    uint8_t card[1264];
    memcpy(card,Initial,sizeof Initial);
    for(auto warning : {U"暴雨预警暴雨预警",U"🧩"}) {
        assert(!renderWeather({U"晴",U"23°C",U"16~23°C",U"东北风3级",warning},card,sizeof card));
        assert(!memcmp(card,Initial,sizeof Initial));
    }
    Row row;
    assert(row.append(U"多云") && row.append(U"23°C",4) && row.width==52);
    assert(!row.append(U"多云"));
    Row full;
    assert(full.append(U"多云") && full.append(U"-12°C",10) && full.width==64);
    assert(!renderWeather({U"多云",U"23°C",U"16~23°C",U"风",U""},card,1263));
    Baseline custom;
    for (size_t i=0;i<sizeof custom.bytes;i++) custom.bytes[i]=uint8_t(37*i+5);
    assert(custom.index(frameCrc));
    uint8_t gatewayBuffer[1728]={};
    memset(gatewayBuffer+1264,0xab,464);
    for (auto ex : {Example::Clear,Example::Warning,Example::Clear,Example::Original}) {
        assert(compose(ex,gatewayBuffer,custom.bytes));
        assert(custom.identify(frameCrc(gatewayBuffer,1264))==ex);
        assert(!memcmp(gatewayBuffer+360,custom.bytes+360,904));
        assert(gatewayBuffer[1264]==0xab && gatewayBuffer[1727]==0xab);
        gatewayBuffer[1263]^=1;
        assert(custom.identify(frameCrc(gatewayBuffer,1264))==Example::Unknown);
    }
    auto show=[&](Example sample,const char *file,bool same=false){
        auto previous=st.identity();
        auto priorCount=st.successfulCount;
        auto priorCommits=commits;
        assert(compose(sample,card));
        assert(!memcmp(card+360,Initial+360,904));
        TagClockTransfer tx;
        tx.card=card;tx.cardSize=sizeof card;tx.cardCrc=frameCrc(card,sizeof card);
        tx.expected=&previous;tx.localSeconds=fixedTime;tx.allowPartial=true;
        TagClockStatus after;
        assert(clockTransfer(client,chr,tx,after));
        assert(after.cardApplied && after.activeCardCrc==tx.cardCrc);
        assert(after.successfulCount==priorCount+!same && commits==priorCommits+!same);
        assert(same || after.refreshMode==2);
        assert(saveClockGrant(desk,tag,nextGrant(desk,tag,after)));
        tag=TagClockState{};
        tag.status=after;
        tag.cloudGrant=prefs.getString("G");
        assert(localWeatherGrant(desk,tag));
        ++tag.status.generation;
        assert(!localWeatherGrant(desk,tag));
        tag.status=after;
        ++tag.status.styleCrc;
        assert(!localWeatherGrant(desk,tag));
        tag.status=after;
        tag.status.view=2;
        assert(!localWeatherGrant(desk,tag));
        tag.status=after;
        tag_check(card);
        tag_dump(file);
        st=after;
    };
    show(Example::Clear,"weather.raw");
    show(Example::Clear,"same.raw",true);
    show(Example::Warning,"warning.raw");
    show(Example::Clear,"cleared.raw");
    show(Example::Original,"restored.raw");
    assert(begins==4 && commits==4 && chunks==4*79);
    auto edit=[&](const char *layout,uint32_t crc,int slot,const char *output) {
        auto grant=tag.cloudGrant;
        ManagementCommand cmd{lineVersion(desk,tag),layout,crc^1u};
        applyClockLines(desk,tag,cmd);
        assert(grant==tag.cloudGrant);
        cmd.lineCrc=crc;
        cmd.lineVersion="stale";
        applyClockLines(desk,tag,cmd);
        assert(grant==tag.cloudGrant);
        cmd.lineVersion=lineVersion(desk,tag);
        applyClockLines(desk,tag,cmd);
        assert(tag.lines && tag.pinned && grant!=tag.cloudGrant);
        auto marker=tag.cloudGrant.substring(3,tag.cloudGrant.lastIndexOf('|'));
        tag=TagClockState{};
        tag.cloudGrant=prefs.getString("G");
        tag.status=st;
        auto &bytes=LittleFS.files[linePath(desk,slot)];
        bytes.back()^=1;
        assert(!readClockLines(desk,slot,marker,tag.lines,tag.pinned));
        assert(!localWeatherGrant(desk,tag));
        bytes.back()^=1;
        assert(readClockLines(desk,slot,marker,tag.lines,tag.pinned));
        assert(localWeatherGrant(desk,tag) && !strcmp(tag.lines->layout,layout));
        if(strstr(layout,"width")) assert(!memcmp(tag.pinned->bytes+120,Initial+120,1144));
        else assert(!memcmp(tag.pinned->bytes,Initial,360));
        assert(!memcmp(tag.pinned->bytes+1260,Initial+1260,4));
        auto before=st.identity();
        TagClockTransfer tx;
        tx.card=tag.pinned->bytes;tx.cardSize=1264;tx.cardCrc=tag.pinned->original;
        tx.expected=&before;tx.localSeconds=fixedTime;
        TagClockStatus after;
        assert(clockTransfer(client,chr,tx,after)&&after.cardApplied);
        assert(saveClockGrant(desk,tag,nextGrant(desk,tag,after)));
        tag.status=st=after;
        assert(confirmedClockCard(desk,tag,card));
        tag_check(card);
        tag_dump(output);
    };
    // LOCAL_EDITS
    assert(begins==9 && commits==9 && chunks==9*79);
    testCanvas(client,chr,st);
    tag.cloudGrant=nextGrant(desk,tag,st);
    tag_minute();
    tag_reboot();
    tag_check(Initial);
    assert(clockReadSnapshot(chr,st) && st.activeCardCrc==0x497e1d4d && !st.timeKnown);
    tag.status=st;
    assert(localWeatherGrant(desk,tag));
}
'''


def run(firmware, output=None):
    with tempfile.TemporaryDirectory() as directory:
        root = Path(directory)
        (root/'Arduino.h').write_text('#include <cstdint>\n#include <cstddef>\n#include <ctime>\n')
        (root/'FS.h').write_text('namespace fs { class File {}; }\n')
        (root/'tag.c').write_text(BRIDGE,encoding='utf8')
        source = (common.GATEWAY/'src/panel.cpp').read_text(encoding='utf8')
        protocol = source[source.index('namespace {\nbool clockCommand'):source.index('\nbool exchangeTagClock')]
        prefix = common.HARNESS.split('uint32_t activeCrc')[0]
        app=(common.GATEWAY/'src/main.cpp').read_text(encoding='utf8')
        grants=app[app.index('String clockFingerprint('):app.index('bool pinClockBase(')]
        start=app.index('bool enableLocalWeather(const DisplayConfig &d,TagClockState &tag) {')
        grants+=app[start:app.index('\n#endif',start)]
        structs=app[app.index('struct LocalLines {'):app.index('static_assert(sizeof(m3local::Initial)')]
        local=LOCAL.replace('// STRUCT_LOCAL_LINES',structs)
        start=app.index('String lineVersion(const DisplayConfig &d,const TagClockState &tag) {')
        edits=app[start:app.index('bool pinClockBase(',start)]
        cases=([SAMPLE[0],None],SAMPLE,[None,None])
        calls=[]
        for index,(rows,name) in enumerate(zip(cases,['one','both','undo'])):
            body=json.dumps({'rows':rows},ensure_ascii=False,separators=(',',':'))
            check=zlib.crc32(expected(rows)[360:1260])
            calls.append(f'edit(R"({body})",{check}u,{index%2},"{name}.raw");')
        for i,(row,name) in enumerate([([], 'side'),(None,'five_undo')]):
            body=json.dumps(dict(width=212,rows=[row,None,None,None,None]),separators=(',',':'))
            check=zlib.crc32(BASE if row is None else bytes(120)+BASE[120:])
            calls.append(f'edit(R"({body})",{check}u,{1-i},"{name}.raw");')
        main=MAIN.replace('// LOCAL_EDITS','\n'.join(calls))
        (root/'test.cpp').write_text(prefix+LINK+protocol+CANVAS+local+grants+edits+main,encoding='utf8')
        def execute(*args):
            subprocess.run(args,cwd=root,check=True,timeout=60)
        execute('gcc','-std=c99','-I',firmware/'include','-I',firmware/'tests','-c',
                firmware/'src/eink.c',firmware/'src/m3_clock.c','tag.c')
        execute('g++','-std=c++17','-DEINK_S3_WEB=1','-I',root,'-I',common.GATEWAY/'include',
                '-I',common.GATEWAY/'.pio/libdeps/esp32s3_home/ArduinoJson/src',
                'test.cpp','eink.o','m3_clock.o','tag.o','-o','replay.exe')
        execute(root/'replay.exe')
        check_canvas(root,212,'five_undo.raw')
        images={}
        for name in ('initial','weather','same','warning','cleared','restored','one','both','undo','side','five_undo'):
            raw = (root/(name+'.raw')).read_bytes()
            assert len(raw)==5512
            black,red = [Image.frombytes('1',(104,212),raw[i:i+2756]).transpose(Image.Transpose.TRANSPOSE)
                         for i in (0,2756)]
            if name=='initial':
                red_reference=red.tobytes()
            assert red.tobytes()==red_reference
            image=black.convert('RGB')
            image.paste('#c02525',mask=red)
            images[name]=image
            print(name, 'plane CRC32 %08X'%zlib.crc32(raw))
        def diff(a,b):
            return ImageChops.difference(images[a],images[b]).getbbox()
        assert not diff('weather','same') and not diff('weather','cleared') and not diff('initial','restored')
        assert not diff('initial','undo') and not diff('initial','five_undo')
        x,y,r,b=diff('initial','side')
        assert 144<=x<r<=208 and 16<=y<b<=31
        for i,(before,after) in enumerate([('initial','one'),('one','both')]):
            x,y,r,b=diff(before,after)
            assert 6<=x<r<=206 and 67+18*i<=y<b<=85+18*i
        x,y,r,b=diff('initial','weather')
        assert x>=144 and y>=16 and r<=208 and b<=61
        for i in range(3):
            region=(144,16+15*i,208,31+15*i)
            assert images['initial'].crop(region).tobytes()!=images['weather'].crop(region).tobytes()
        x,y,r,b=diff('weather','warning')
        assert x>=144 and y>=46 and r<=208 and b<=61
        if output:
            output.mkdir(parents=True,exist_ok=True)
            for name,image in images.items():
                image.save(output/(name+'.png'))
        print('PASS: no cloud, changed card protected, 9 commits, 711 chunks, no duplicate, isolated weather/line edits, restore, next minute partial, reboot.')


if __name__=='__main__':
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--firmware',type=Path,default=common.GATEWAY.parents[1]/'cc2640/firmware')
    parser.add_argument('--output',type=Path)
    args=parser.parse_args()
    run(args.firmware.resolve(),args.output)
