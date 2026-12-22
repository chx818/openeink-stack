"""Run S3 transactions against the TLSR8359 native clock and a simulated panel."""
from pathlib import Path
import sys,tempfile,subprocess
from PIL import Image,ImageChops
import argparse
gw=Path(__file__).resolve().parents[1]
parser=argparse.ArgumentParser(description=__doc__)
parser.add_argument('--output',type=Path)
parser.add_argument('--firmware',type=Path,default=gw.parents[1]/'tlsr8359')
args=parser.parse_args()
if args.output:args.output.mkdir(parents=True,exist_ok=True)
sys.path[:0]=[str(gw/'test'),str(args.firmware.resolve())]
import replay_cc2640 as sim, native
shared=native.shared
with tempfile.TemporaryDirectory() as temp:
    tmp=Path(temp)
    for name in ['src/m3_clock.c','include/m3_clock.h','include/clock_assets.h']:
        src=shared/name
        (tmp/src.name).write_text(native.source(src.name,src.read_text(encoding='utf8')),encoding='utf8')
    (tmp/'test_clock.c').write_text((shared/'tests/test_clock.c').read_text().replace('2756','4000'))
    (tmp/'tag.c').write_text(sim.BRIDGE)
    (tmp/'Arduino.h').write_text('#include <cstddef>\n#include <cstdint>\n#include <ctime>\n')
    (tmp/'FS.h').write_text('namespace fs{class File{};}')
    panel=(gw/'src/panel.cpp').read_text(encoding='utf8')
    impl=panel[panel.index('namespace {\nbool clockCommand'):panel.index('\nbool exchangeTagClock')]
    main=r'''
#include "screen_layout.h"
int main(){
    tag_boot();tag_dump("start.raw");
    BLEClient client;BLERemoteCharacteristic chr;TagClockStatus st;
    assert(clockTransfer(client,chr,{},st));
    assert(st.width==250 && st.height==122 && st.activeCardCrc==frameCrc(screen::Initial250,1728) && st.styleCrc==frameCrc(screen::Style250,32));
    uint8_t card[1728]{};int8_t sources[5];JsonDocument doc;
    assert(!deserializeJson(doc,R"({"width":250,"rows":[[{"text":"高分辨率屏","gap":0,"limit":80}],null,null,null,null]})"));
    assert(screen::clock(screen::high,doc.as<JsonObjectConst>(),screen::Initial250,card,sources));
    assert(!memcmp(card+170,screen::Initial250+170,1558));
    auto send=[&](const uint8_t *p,const char *file){
        auto before=st.identity();
        TagClockTransfer tx;
        tx.allowPartial=true;tx.card=p;tx.cardSize=1728;tx.cardCrc=frameCrc(p,1728);tx.expected=&before;tx.localSeconds=fixedTime;
        TagClockStatus after;
        assert(clockTransfer(client,chr,tx,after) && after.cardApplied && after.refreshMode==2 && after.activeCardCrc==tx.cardCrc);
        st=after;tag_check(p);tag_dump(file);
    };
    send(card,"edit.raw");send(card,"same.raw");send(screen::Initial250,"undo.raw");
    assert(begins==2 && commits==2 && chunks==216);
    testCanvas(client,chr,st);
    tag_minute();tag_reboot();tag_check(screen::Initial250);
}
'''
    (tmp/'main.cpp').write_text(sim.common.HARNESS.split('uint32_t activeCrc')[0]+sim.LINK+impl+sim.CANVAS+main,encoding='utf8')
    def cmd(*args):subprocess.run(args,cwd=tmp,check=True)
    cmd('gcc','-std=c99','-I.', '-I',shared/'include','-c','m3_clock.c',shared/'src/eink.c','tag.c')
    cmd('g++','-std=c++17','-DEINK_S3_WEB=1','-I.', '-I',gw/'include','-I',gw/'.pio/libdeps/esp32s3_home/ArduinoJson/src','main.cpp','tag.o','m3_clock.o','eink.o','-o','check.exe')
    cmd(tmp/'check.exe')
    sim.check_canvas(tmp,250,'undo.raw')
    imgs={}
    for name in ('start','edit','same','undo'):
        data=(tmp/(name+'.raw')).read_bytes()
        assert len(data)==8000
        bw,red=[Image.frombytes('1',(128,250),data[i:i+4000]).crop((0,0,122,250)).transpose(Image.Transpose.TRANSPOSE) for i in (0,4000)]
        img=bw.convert('RGB');img.paste('#b72424',mask=red)
        imgs[name]=img
        if args.output:img.save(args.output/('high-'+name+'.png'))
    assert imgs['start'].tobytes()==imgs['undo'].tobytes() and imgs['edit'].tobytes()==imgs['same'].tobytes()
    bounds=ImageChops.difference(imgs['edit'],imgs['start']).getbbox()
    x,y,r,b=bounds
    assert x>=164 and y>=20 and r<=244 and b<=37
    print('PASS TLSR native simulated panel 250x122, 216 chunks, duplicate skip, undo, partial, reboot')
