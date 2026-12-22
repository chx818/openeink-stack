from pathlib import Path
import os, tempfile, subprocess, re, base64, json, zlib
from PIL import Image,ImageDraw,ImageFont
root=Path(__file__).resolve().parent
os.chdir(root)
chrome='C:/Program Files/Google/Chrome/Application/chrome.exe'
mock="""<script>
(async()=>{
 const node=document.createElement('samp');
 document.body.append(node);
 try{
 await fontLoaded;
 const output={fontReady};
 const enc=card=>btoa(String.fromCharCode(...card));
 const samples=[['晴天','18–23°C','宜读书','08:30  早读','放学记得带水杯'],['星期二','晴转多云','请带雨伞','甜点手工糖  课间操','计价单位：盒  早读']];
 function fill(a){fields.forEach((el,i)=>el.value=a[i]);return preview()}
 output.dots=samples.map(a=>enc(fill(a)));
 if($('#mode')){
   output.missing=fill(['🐋','','','',''])===null;
   output.wide=fill(['晴'.repeat(6),'','','',''])===null;
   output.limit=!!fill(['晴'.repeat(5),'','','','']);
   output.clear=enc(fill(['','','','','']));
   fill(samples[0]);
   const packets=[];
   characteristic={properties:{write:false},async writeValueWithoutResponse(q){
     packets.push(Array.from(q));
     const r=new Uint8Array(20);
     r.set([q[0],0,1,1]);r.set([77,51,67],17);
     if(q[0]===67)r[16]=q[1]+1;
     pending.resolve(new DataView(r.buffer));
   }};
   await update(68);
   output.packets=packets;
   $('#mode').value='yahei';$('#mode').onchange();
   output.yahei=samples.map(a=>enc(fill(a)));
 }
 node.textContent=JSON.stringify(output);
 }catch(e){node.textContent=String(e)}
})();
</script>"""
def run(path):
    with tempfile.TemporaryDirectory(ignore_cleanup_errors=True) as tmp:
        page=Path(tmp)/'page.html'
        page.write_text(Path(path).read_text(encoding='utf8').replace('</html>',mock+'</html>'),encoding='utf8')
        response=subprocess.check_output([chrome,'--headless','--disable-gpu','--no-first-run','--user-data-dir='+str(Path(tmp)/'profile'),'--dump-dom',page.as_uri()],timeout=35,stderr=subprocess.DEVNULL)
        match=re.search(rb'<samp>(.*?)</samp>',response)
        assert match, response[-500:]
        d=json.loads(match[1])
        assert d['fontReady']
        return d
for cc,stem,original,count,top,bot in [(True,'cc2640','../cc2640/firmware/tools/m3-clock.html',79,(64,45),(200,36)),(False,'tlsr8359','../tlsr8359/dist/clock/m3-clock.html',108,(80,51),(232,42))]:
    a=run(stem+'-original.html')
    b=run(stem+'-pixel.html')
    assert a['dots']==b['yahei']
    assert b['missing'] and b['wide'] and b['limit']
    assert not any(base64.b64decode(b['clear']))
    packets=b['packets']
    assert [p[0] for p in packets]==[66]+[67]*count+[68,64]
    raw=base64.b64decode(b['dots'][0])
    assert len(raw)==16*count
    assert zlib.crc32(raw)==int.from_bytes(packets[0][1:],'little')
    for i,p in enumerate(packets[1:-2]):assert p==[67,i,*raw[i*16:(i+1)*16]]
    print(stem,count,'chunks, CRC, clear, missing, width, original YaHei OK')
    def split(text):
        data=base64.b64decode(text)
        t=top[0]*top[1]//8
        return [Image.frombytes('1',dim,bits).convert('L').point(lambda v:255-v) for dim,bits in [(top,data[:t]),(bot,data[t:])]]
    for k in ['dots','yahei']:
        first,second=map(split,b[k])
        if k=='dots':
            assert all(im.getextrema()==(0,255) for im in first+second)
        samp=Image.new('L',(bot[0]+top[0]+10,bot[1]*2+6),255)
        samp.paste(second[1],(0,0))
        samp.paste(first[1],(0,bot[1]+6))
        samp.paste(second[0],(bot[0]+10,0))
        samp.paste(first[0].crop((0,0,top[0],top[1]//3*2)),(bot[0]+10,top[1]+2))
        samp.save(stem+'-'+k+'-1x.png')
    w,h=samp.size
    im=Image.new('RGB',(4*w+64,8*h+212),'#eef3f2')
    draw=ImageDraw.Draw(im)
    def label(x,y,txt,size,ink='#163b40'):
        draw.text((x,y),txt,font=ImageFont.truetype('C:/Windows/Fonts/msyhbd.ttc',size),fill=ink,anchor='lt')
    label(32,23,('CC2640 M3   /   212 × 104' if cc else '泰凌 M3   /   250 × 122'),27)
    label(4*w-289,26,'蓝牙图像数据   ·   逐像素放大 4 倍',19)
    for j,k in enumerate(['yahei','dots']):
        y=83+j*(4*h+69)
        label(32,y,('原版   /   微软雅黑粗体' if not j else '点阵   /   正格点黑 16 px'),22)
        label(32+4*(bot[0]+10),y,(['右上 13 px','缝合像素 12 px'] if cc else ['右上 15 px','正格点黑 16 px'])[j],21)
        patch=Image.open(stem+'-'+k+'-1x.png')
        im.paste(patch.resize((4*w,4*h),Image.Resampling.NEAREST),(32,y+37))
        draw.line((32+4*bot[0]+18,y+37,32+4*bot[0]+18,y+37+4*h-1),fill='#eef3f2',width=20)
    im.save(stem+'-comparison.png')

