"""Pixel oracle for both display sizes. Requires the sibling tag source trees."""
import subprocess
import sys
import tempfile
from pathlib import Path
from PIL import Image, ImageChops

root = Path(__file__).resolve().parents[1]
sys.path[:0] = [str(root/'vps'),str(root.parent/'tlsr8359')]
import native
from local_snapshot import layers
from tag_preview import simulate

RUNNER = r'''
#define main original_main
#include "test_clock.c"
#undef main
#include "m3_clock.c"
#include <stdlib.h>
int main(int argc,char **argv){
    assert(argc==3);
    memset(sectors,255,sizeof sectors);
    clock_init(&c);
    c.temperature=sensor;c.voltage_mv=voltage;
    temp=atoi(argv[2]);
    uint32_t sec=(uint32_t)strtoul(argv[1],0,10);
    assert(!cmd(0x41,sec) && !clock_paint(&c,&io));
    dump("classic.raw");
    FILE *f=fopen("card","wb");
    fwrite(initial_card,1,CARD_SIZE,f);fclose(f);
    f=fopen("canvas","rb");assert(f);
    assert(fread(photo+16,1,IMAGE_SIZE,f)==IMAGE_SIZE);fclose(f);
    assert(load_widgets(&c));
    face shape;layout(&shape,sec/60);shape.temperature=temp;
    unsigned step=BIG?16:13;
    for(unsigned x=0;x<(BIG?250:212);++x){
        compose(bw+x*step,x,&shape,&c,0);
        compose(red+x*step,x,&shape,&c,1);
    }
    dump("widgets.raw");
    return 0;
}
'''

def compare(tmp,width,kind,sec,temp):
    height=104 if width==212 else 122
    raw=(tmp/('card' if kind=='classic' else 'canvas')).read_bytes()
    pictures=layers(width,raw)
    simulate(dict(kind=kind,sampled_at=1,local_seconds=sec,temperature_c=temp,width=width),raw,pictures,1)
    actual=(tmp/(kind+'.raw')).read_bytes()
    for i,layer in enumerate(pictures):
        half=len(actual)//2
        expected=Image.frombytes('1',(height,width),actual[i*half:(i+1)*half]).transpose(Image.Transpose.TRANSPOSE)
        if i: expected=ImageChops.invert(expected)
        diff=ImageChops.difference(layer.convert('L'),expected.convert('L'))
        assert not diff.getbbox(), (kind,width,sec,temp,i,diff.getbbox())

def check(w):
    with tempfile.TemporaryDirectory() as folder:
        tmp=Path(folder)
        for name in ['src/m3_clock.c','include/m3_clock.h','include/clock_assets.h','tests/test_clock.c']:
            p=native.shared/name
            s=p.read_text(encoding='utf8')
            if w==250:
                s=s.replace('2756','4000') if name=='tests/test_clock.c' else native.source(p.name,s)
            (tmp/p.name).write_text(s,encoding='utf8')
        (tmp/'runner.c').write_text(RUNNER,encoding='utf8')
        subprocess.run(['gcc','-std=c99','-I.', '-I',native.shared/'include','runner.c',native.shared/'src/eink.c','-o','runner.exe'],cwd=tmp,check=True)
        groups=[
          [(1,0,0,2,0,0,0,0),(2,110,0,2,1,0,0,0),(3,162,0,2,0,0,0,0),
           (4,0,40,1,0,0,0,0),(5,45,40,1,1,0,0,0),(6,75,40,1,0,0,0,0),
           (7,107,40,1,1,0,0,0),(8,145,40,1,0,0,0,0),(10,0,70,1,0,0,46,0),(11,60,70,1,0,140,7,0)],
          [(9,0,0,1,0,20,16 if w==250 else 14,0)]]
        for g in groups:
            data=bytearray(5664 if w==212 else 8144)
            for i,r in enumerate(g):data[len(data)-144+i*8:len(data)-136+i*8]=bytes(r)
            (tmp/'canvas').write_bytes(data)
            for seconds,temp in [(0,0),(850638900,17),(852076799,-5),(852076800,38),(762523200,-18)]:
                subprocess.run([tmp/'runner.exe',str(seconds),str(temp)],cwd=tmp,check=True)
                for kind in ('classic','widgets'):
                    compare(tmp,w,kind,seconds,temp)
        print('PASS',w,'classic and widgets 1-11, 20 frames')
for size in (212,250):check(size)
