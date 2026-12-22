"""Asymmetric 400 x 300 visual check. One bit per pixel per plane."""
from PIL import Image, ImageDraw, ImageFont
import os

def generate(stage, out):
    image = Image.new("L", (400,300),255)
    d=ImageDraw.Draw(image)
    def text(x,y,s,size,c=0):
        font=ImageFont.truetype(os.environ.get("TEST42_FONT","arialbd.ttf" if os.name=="nt" else "DejaVuSans-Bold.ttf"),size)
        d.text((x,y),s,font=font,fill=c,anchor="lt")
    d.rectangle((0,0,399,299),outline=0,width=2)
    d.polygon([(18,39),(34,13),(50,39)],fill=128)
    text(61,18,"TOP",25,128)
    text(252,17,"400 x 300",24)
    d.line((16,55,383,55),0,2)
    text(17,72,"ZKC42V",54)
    text(294,84,"02",40,128)
    for i,title in enumerate(("BLACK","WHITE","RED")):
        x=16+i*125
        d.rectangle((x,132,x+115,204),fill=(0,255,128)[i],outline=0,width=2)
        text(x+8,214,title,18)
    for x in range(36):
        for y in range(3):
            if (x+y)%2==0:d.rectangle((16+x*10,252+y*10,25+x*10,261+y*10),fill=0)
    d.rectangle((376,252,385,281),fill=128)
    # Map antialiased pixels to the three discrete levels using nearest level.
    # Red is only drawn in dedicated areas.
    bw,red=bytearray(),bytearray()
    for y in range(300):
        for x in range(0,400,8):
            a=b=0
            for k in range(8):
                v=image.getpixel((x+k,y))
                is_red=(y<50 and x+k<150) or (66<y<126 and x+k>=290) or (266<=x+k<=381 and 132<=y<=204 and v==128) or (x+k>=376 and y>=252 and v==128)
                r=is_red and 0<v<192
                black=not r and v<128
                a=a*2+int(not black)
                b=b*2+int(r)
            bw.append(a)
            red.append(b)
    assert len(bw)==len(red)==15000
    assert all(not (r & ~w) for w,r in zip(bw,red))
    preview=Image.frombytes("1",image.size,bytes(bw)).convert("RGB")
    preview.paste("#bc1828",mask=Image.frombytes("1",image.size,bytes(red)))
    preview.save(out/"pattern.png")
    (out/"pattern.bin").write_bytes(bw+red)
    (stage/"pattern42.h").write_text("static const uint8_t pattern[30000] = {\n"+",\n".join(",".join(map(str,(bw+red)[i:i+50])) for i in range(0,30000,50))+"\n};\n")
