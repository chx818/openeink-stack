"""Compare monochrome YaHei Bold card rendering with the same M3 BLE layout."""
from pathlib import Path
from PIL import Image,ImageDraw,ImageFont
import subprocess,tempfile,re,base64
root=Path(__file__).resolve().parent
page=(root.parent/'font-lab/cc2640-original.html').read_text(encoding='utf8')
start=page.index('      ctx.save();ctx.beginPath();')
end=page.index('    }\n    const im=',start)
replacement="""      const layer=document.createElement('canvas'), scale=4;
      layer.width=w*scale;layer.height=step*scale;
      const g=layer.getContext('2d',{willReadFrequently:true});
      g.fillStyle='white';g.fillRect(0,0,layer.width,layer.height);
      g.fillStyle='black';g.font='700 '+(size*scale)+'px ClockYaHei, "Microsoft YaHei", "微软雅黑", sans-serif';
      const m=g.measureText(el.value);
      const top=Math.round((layer.height+m.actualBoundingBoxAscent-m.actualBoundingBoxDescent)/2);
      g.fillText(el.value,0,top,layer.width);
      const px=g.getImageData(0,0,layer.width,layer.height).data;
      for(let row=0;row<step;row++)for(let col=0;col<w;col++){
        let sum=0;
        for(let j=0;j<4;j++)for(let k=0;k<4;k++)sum+=255-px[4*((row*4+j)*layer.width+4*col+k)+1];
        if(sum>=16*128)ctx.fillRect(x+col,y+i*step+row,1,1);
      }
"""
alt=page[:start]+replacement+page[end:]
dest=root/'dist/cc2640-font-test.html'

def render(text):
    mock="""<script>
    (async()=>{ await fontLoaded;
    const data=preview(),el=document.createElement('pre');
    el.textContent=btoa(String.fromCharCode(...data));document.body.append(el)})();
    </script>"""
    with tempfile.TemporaryDirectory(ignore_cleanup_errors=True) as tmp:
        path=Path(tmp)/'test.html'
        path.write_text(text.replace('</html>',mock+'</html>'),encoding='utf8')
        html=subprocess.check_output(['C:/Program Files/Google/Chrome/Application/chrome.exe','--headless','--disable-gpu','--no-first-run','--user-data-dir='+str(Path(tmp)/'user'),'--dump-dom',path.as_uri()],stderr=subprocess.DEVNULL)
        raw=base64.b64decode(re.search(rb'<pre>([A-Za-z0-9+/=]+)</pre>',html)[1])
        assert len(raw)==1264
        return Image.frombytes('1',(200,36),raw[360:1260]).convert('L').point(lambda v:255-v)
hint=page[:start]+"""      ctx.save();ctx.beginPath();ctx.rect(x,y+i*step,w,step);ctx.clip();
      ctx.textBaseline='alphabetic';
      const bounds=ctx.measureText(el.value);
      ctx.fillText(el.value,x,y+i*step+Math.round((step+bounds.actualBoundingBoxAscent-bounds.actualBoundingBoxDescent)/2));
      ctx.restore();
"""+page[end:]
hint=hint.replace('4*j+1]<140','4*j+1]<120')
dest.write_text(hint.replace('我的小钟 · M3','CC2640 小钟 · 字体测试版').replace('选择 M3-CLK- 加地址末六位的价签','仅用于 CC2640 的 212 × 104 小钟'),encoding='utf8')
im=Image.new("L",(856,650),245)
dc=ImageDraw.Draw(im)
for j,(label,text) in enumerate([('原配置页',page),('4 倍采样后转黑白',alt),('整数基线与较轻笔画',hint)]):
    dc.text((28,10+j*212),label,font=ImageFont.truetype("C:/Windows/Fonts/msyhbd.ttc",22),fill=20)
    im.paste(render(text).resize((800,144),Image.Resampling.NEAREST),(28,52+j*212))
im.save(root/'dist/cc2640-text.png')
