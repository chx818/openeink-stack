"""Local S3 layout vectors with independent pixel and wire CRCs."""
import json,zlib
from pathlib import Path
from PIL import Image,ImageDraw

def vector(number):
    items=[]
    planes=[Image.new("1",(400,300),255) for _ in range(2)]
    def box(x,y,w,h,red=False):
        items.append(dict(x=x,y=y,w=w,size=h,red=red,shape="rect"))
        ImageDraw.Draw(planes[int(red)]).rectangle((x,y,x+w-1,y+h-1),fill=0)
    box(12,12,376,10,True)
    box(12,22,10,50,True)
    box(12,276,376,8)
    for x,n in zip((70,220),str(number).zfill(2)):
        segments=[(0,0,110,18),(92,0,18,105),(92,95,18,105),(0,182,110,18),(0,95,18,105),(0,0,18,105),(0,91,110,18)]
        for i in {'0':'012345','3':'01236','4':'1256'}[n]:
            dx,dy,w,h=segments[int(i)]
            box(x+dx,48+dy,w,h)
    if number==44:box(98,166,48,48)
    bw,red=(p.tobytes() for p in planes)
    def wire(b):
        return b''.join(b[i:i+50] for i in range(14950,-1,-50))
    png=planes[0].convert('RGB')
    png.paste('red',mask=planes[1].point(lambda v:255-v))
    png.save(Path(__file__).parent/'dist'/f'gateway42-{number}.png')
    return dict(config=dict(width=400,height=300,elements=items),line_crc=zlib.crc32(bw+red),
        bw=zlib.crc32(wire(bw)),red=zlib.crc32(wire(bytes(v^255 for v in red))))
if __name__=='__main__':
    import sys
    print(json.dumps(vector(int(sys.argv[1]))))

