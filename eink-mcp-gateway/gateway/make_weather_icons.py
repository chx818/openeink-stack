"""Build original monochrome weather symbols for the gateway and browser."""
from pathlib import Path
from PIL import Image, ImageDraw
import math

ROOT = Path(__file__).resolve().parent / 'include'
SYMBOLS = 'SPCORTNFWM?'


def draw(code):
    im = Image.new('1', (32, 32))
    d = ImageDraw.Draw(im)

    def sun(x, y, radius):
        d.ellipse((x-radius, y-radius, x+radius, y+radius), fill=1)
        for angle in range(0, 360, 45):
            cs, sn = math.cos(math.radians(angle)), math.sin(math.radians(angle))
            for r in range(radius+3, radius+7):
                u, v = round(x+r*cs), round(y+r*sn)
                d.rectangle((u-1,v-1,u,v), fill=1)

    def cloud(y, solid=False):
        parts = [(1,y-11,13,y+1), (7,y-19,23,y-3), (16,y-13,30,y+1)]
        def shape(inset, color):
            for a,b,c,e in parts:
                d.ellipse((a+inset,b+inset,c-inset,e-inset),fill=color)
            d.rectangle((7,y-8,23,y+1-inset),fill=color)
        if code=='P':shape(-2,0)
        shape(0,1)
        if not solid:shape(3,0)

    if code=='S':sun(16,16,8)
    if code=='P':
        sun(10,10,4)
        cloud(28)
    if code in 'CO':cloud(25,code=='O')
    if code in 'RTM':
        cloud(19,True)
        if code=='T':
            d.polygon([(15,21),(21,21),(17,25),(20,25),(10,31),(14,26),(11,26)],fill=1)
        else:
            for x in (7,16,25):
                d.polygon([(x,23),(x+3,23),(x,29),(x-3,29)],fill=1)
            if code=='M':
                d.rectangle((11,22,21,31),fill=0)
                d.line((16,22,16,31),fill=1,width=2)
                d.line((12,26,21,26),fill=1,width=2)
    if code=='N':
        for angle in range(0,360,60):
            def pt(r,h):
                cs,sn=math.cos(math.radians(angle)),math.sin(math.radians(angle))
                return (round(15.5+r*cs-h*sn), round(15.5+r*sn+h*cs))
            d.line((pt(0,0),pt(15,0)),fill=1,width=3)
            d.line((pt(12,-5),pt(7,0),pt(12,5)),fill=1,width=2)
    if code=='F':
        cloud(19)
        d.rectangle((2,23,25,25),fill=1)
        d.rectangle((7,28,30,30),fill=1)
    if code=='W':
        d.line((1,11,17,11),fill=1,width=3)
        d.arc((11,2,21,12),178,450,fill=1,width=3)
        d.line((3,17,26,17),fill=1,width=3)
        d.arc((20,8,30,18),180,450,fill=1,width=3)
        d.line((1,23,17,23),fill=1,width=3)
        d.arc((12,22,21,31),270,540,fill=1,width=3)
    if code=='?':
        d.rectangle((5,15,13,17),fill=1)
        d.rectangle((18,15,26,17),fill=1)
    return im


def draw_line(code):
    """Balanced uniform-weight outlined icons matching bold bitmap typography."""
    im = Image.new('1', (32, 32))
    d = ImageDraw.Draw(im)

    def sun(x, y, radius):
        d.ellipse((x-radius, y-radius, x+radius, y+radius), outline=1, width=3)
        for angle in range(0, 360, 45):
            cs, sn = math.cos(math.radians(angle)), math.sin(math.radians(angle))
            x0, y0 = round(x+(radius+3)*cs), round(y+(radius+3)*sn)
            x1, y1 = round(x+(radius+6)*cs), round(y+(radius+6)*sn)
            d.line((x0, y0, x1, y1), fill=1, width=2)

    def cloud(y, clear=False):
        parts = [(2,y-11,14,y+1), (8,y-18,23,y-3), (17,y-12,30,y+1)]
        if clear:
            for a,b,c,e in parts:
                d.ellipse((a-2,b-2,c+2,e+2),fill=0)
            d.rectangle((6,y-10,25,y+3),fill=0)
        for a,b,c,e in parts:
            d.ellipse((a,b,c,e),fill=1)
        d.rectangle((8,y-7,23,y+1),fill=1)
        for a,b,c,e in parts:
            d.ellipse((a+3,b+3,c-3,e-3),fill=0)
        d.rectangle((9,y-6,22,y-2),fill=0)

    if code=='S':sun(16,16,7)
    if code=='P':
        sun(22,10,4)
        cloud(27,clear=True)
    if code in 'CO':
        cloud(24)
        if code=='O':
            d.line((10,21,21,21),fill=1,width=2)
    if code in 'RTM':
        cloud(19)
        if code=='T':
            d.polygon([(16,20),(21,20),(17,25),(20,25),(11,31),(14,26),(11,26)],fill=1)
        else:
            for x in (9,16,23):
                d.line((x,22,x-2,29),fill=1,width=2)
            if code=='M':
                d.line((16,22,16,30),fill=1,width=2)
                d.line((12,26,20,26),fill=1,width=2)
    if code=='N':
        for angle in range(0,360,60):
            cs,sn=math.cos(math.radians(angle)),math.sin(math.radians(angle))
            d.line((round(15.5-12*cs),round(15.5-12*sn),round(15.5+12*cs),round(15.5+12*sn)),fill=1,width=2)
    if code=='F':
        cloud(18)
        d.line((4,23,24,23),fill=1,width=2)
        d.line((8,28,28,28),fill=1,width=2)
    if code=='W':
        d.line((2,10,18,10),fill=1,width=2)
        d.arc((12,2,22,12),178,450,fill=1,width=2)
        d.line((4,17,26,17),fill=1,width=2)
        d.arc((20,9,30,19),180,450,fill=1,width=2)
        d.line((2,24,18,24),fill=1,width=2)
        d.arc((12,22,22,31),270,540,fill=1,width=2)
    if code=='?':
        d.rectangle((5,14,13,17),fill=1)
        d.rectangle((18,14,26,17),fill=1)
    return im


def main():
    rows = {key:[int.from_bytes(draw(key).tobytes()[i:i+4],'big') for i in range(0,128,4)]
            for key in SYMBOLS}
    line_rows = {key:[int.from_bytes(draw_line(key).tobytes()[i:i+4],'big') for i in range(0,128,4)]
                 for key in SYMBOLS}
    table = {k:','.join(f'0x{n:08x}' for n in values) for k,values in rows.items()}
    line_table = {k:','.join(f'0x{n:08x}' for n in values) for k,values in line_rows.items()}
    header = ['#pragma once','#include <cstdint>','#include <cstring>',
              '// Generated by make_weather_icons.py. Rows are MSB first.',
              'namespace weather_icons {',
              f'inline constexpr char keys[]="{SYMBOLS}";',
              'inline constexpr uint32_t masks[][32]={']
    header += ['    {'+row+'}, // '+k for k,row in table.items()]
    header += ['};','inline constexpr uint32_t lineMasks[][32]={']
    header += ['    {'+row+'}, // '+k for k,row in line_table.items()]
    header += ['};','inline const uint32_t *mask(char key,bool line=false) {',
               '    const auto *p=key?strchr(keys,key):nullptr;',
               '    const size_t i=p?size_t(p-keys):sizeof(keys)-2;',
               '    return (line?lineMasks:masks)[i];','}','}']
    (ROOT/'weather_icons.h').write_text('\n'.join(header)+'\n',encoding='utf8')
    page=ROOT/'management_page.h'
    src=page.read_text(encoding='utf8')
    start=src.index('// BEGIN generated weather symbols')
    end=src.index('// END generated weather symbols',start)
    js='// BEGIN generated weather symbols\nconst weatherMasks={\n'
    js+=''.join(" '"+k+"':["+row+"],\n" for k,row in table.items())+'};\n'
    js+='const weatherMasksLine={\n'
    js+=''.join(" '"+k+"':["+row+"],\n" for k,row in line_table.items())+'};\n'
    page.write_text(src[:start]+js+src[end:],encoding='utf8')


if __name__=='__main__':
    main()
