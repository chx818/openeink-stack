from PIL import ImageFont, Image
from fontTools.ttLib import TTFont
from base64 import b64encode
import struct
from pathlib import Path
root=Path(__file__).resolve().parent
gb=set(bytes([i,j]).decode('gb2312',errors='ignore') for i in range(176,248) for j in range(161,255))-{''}
def make(name,size,baseline):
    f=ImageFont.truetype(str(root/name),size)
    data=bytearray()
    supported=set()
    for cp in sorted(TTFont(root/name).getBestCmap()):
        if cp<32 or cp>65535 or 0xd800<=cp<=0xf8ff:continue
        c=chr(cp)
        advance=round(f.getlength(c))
        if advance<1 or advance>size: continue
        mask,(x,y)=f.getmask2(c,anchor='ls')
        y+=baseline
        bounds=mask.getbbox()
        if not bounds and c not in ' 　':continue
        if bounds and (x+bounds[0]<0 or y+bounds[1]<0 or x+bounds[2]>advance or y+bounds[3]>size):continue
        im=Image.new('1',(16,size))
        if bounds:
            ink=Image.frombytes('L',mask.size,bytes(mask)).point(lambda q:255 if q>=128 else 0,mode='1')
            im.paste(ink,(x,y))
        data.extend(struct.pack('>HB',cp,advance)+im.tobytes())
        supported.add(c)
    print(size,len(supported),'GB2312',len(gb&supported),'missing',''.join(sorted(gb-supported)))
    assert set('早读放学带水杯甜点手工糖计价单位：盒星期二晴天宜读书18–23°C℃ 08:30')<=supported
    return b64encode(data).decode()
