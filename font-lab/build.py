"""Build self-contained experimental M3 pages. Requires Pillow and fonttools."""
from pathlib import Path
from PIL import ImageFont, Image
from fontTools.ttLib import TTFont
from html import escape
from base64 import b64encode
import os, struct
root=Path(__file__).resolve().parent
os.chdir(root)
from bitmap import make
large=make('ZhengGeDianHei-16.ttf',16,14)
small=make('fusion-pixel-12px-monospaced-zh_hans.ttf',12,10)
for cc,src,out in [(True,'cc2640-original.html','cc2640-pixel.html'),(False,'tlsr8359-original.html','tlsr8359-pixel.html')]:
    page=Path(src).read_text(encoding='utf8')
    name='CC2640 M3 · 212 × 104' if cc else '泰凌 M3 · 250 × 122'
    notices=['ZhengGe-OFL.txt']+(['OFL.txt',*sorted(Path('LICENSES').rglob('*.txt'))] if cc else [])
    credit='16 px 字模取自正格点黑 16（yzdnn）'+('，12 px 字模取自缝合像素字体简体等宽版（TakWolf）' if cc else '')
    licenses='\n\n'.join(escape(Path(n).read_text(encoding='utf8')) for n in notices)
    page=page.replace('<h1>我的小钟</h1>','<h1>小钟 · 字体试用</h1>').replace('选择 M3-CLK- 加地址末六位的价签','按地址末六位选择自己的小钟').replace('<title>','<title>点阵试用 · '+name+' · ')
    page=page.replace('<canvas',f'<div style="color:#116058;font-weight:bold">仅适用 {name}</div><canvas')
    sizes='右上 12 px · 日程 16 px' if cc else '右上和日程 16 px'
    page=page.replace('<div><small id="fontState">',f'''<div style="margin:12px 0 4px"><label>两区字体
<select id="mode" style="font:inherit;padding:6px;border:1px solid #ced3ca;border-radius:6px">
<option value="dots">原生点阵 · {sizes}</option>
<option value="yahei">微软雅黑粗体 · 原版</option>
</select></label></div>
<small id="hint" role="status"></small>
<div id="yahei" hidden><small id="fontState">''')
    anchor='<footer class="site-credit">' if '<footer class="site-credit">' in page else '</main>'
    page=page.replace(anchor,f'<details><summary>字模来源及许可</summary><small>{credit}。随附的 M3 字模按 SIL OFL 1.1 提供。</small><pre style="white-space:pre-wrap;overflow-wrap:anywhere;font-size:12px">{licenses}</pre></details>'+anchor,1)
    code=Path('pixels.js').read_text(encoding='utf8').replace('@LARGE@',large).replace('@SMALL@',small if cc else '')
    page=page.replace('function preview(){',code+'\nfunction preview(){\n  const errors=[];')
    page=page.replace('      let size=step-2;', '''      if(dots()){
        const error=drawLine(el.value,x,y+i*step,w,step);
        el.setCustomValidity(error);
        if(error){fits=false;errors.push(el.getAttribute('aria-label')+' '+error)}
        continue;
      }
      let size=step-2;''')
    page=page.replace('  return fits?card:null;',"""  $('#hint').textContent=errors.join(' / ') || (dots()?'按原始点阵显示，超宽时请缩短文字。':'');
  $('#hint').style.color=errors.length?'#ae3024':'';
  return fits?card:null;""")
    page=page.replace('!fontReady','!dots() && !fontReady').replace('button,input','button,input,select').replace("statusLine.textContent='请缩短过长的文字'","statusLine.textContent=$('#hint').textContent||'请缩短过长的文字'")
    Path(out).write_text(page,encoding='utf8')

