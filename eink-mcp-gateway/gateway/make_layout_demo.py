"""Build an offline, hardware-free copy of the gateway template editor."""
import argparse
import base64
from pathlib import Path
import html
import re

HERE=Path(__file__).resolve().parent

def blob(header, name):
    data=(HERE/'include'/header).read_text(encoding='utf8').split(name+'[] = {',1)[1].split('};',1)[0]
    return bytes(map(int,re.findall(r'\d+',data)))

def page():
    text=(HERE/'include/management_page.h').read_text(encoding='utf8').split('R"eink(')[1].split(')eink"')[0]
    head=text.split('<main>')[0].replace('墨水屏网关','墨水屏 · 模板试排').replace('<title>',"""<meta http-equiv="Content-Security-Policy" content="default-src 'none'; style-src 'unsafe-inline'; script-src 'unsafe-inline'; connect-src 'none'"><title>""")
    body='<section id="lines">'+text.split('<section id="lines" hidden>')[1].split('</section>')[0]+'</section>'
    body=body.replace('关闭</button>','重置示例</button>').replace('应用到此屏</button>','下载预览 PNG</button>')
    body=body.replace('href="/clock-font-license12" target="_blank"','href="#license"').replace('href="/clock-font-license" target="_blank"','href="#license"')
    body=body.replace('id="line-save"', 'id="download"').replace('<button type="button" id="line-reload">重新读取</button>', '')
    s='\n'.join(line for line in text.splitlines() if line.startswith(('const by=','const el=','function button(')))
    s+='\n'+text[text.index('const line=k=>'):text.index('async function loadFont(')]
    for size,header,name in [(12,'panel_assets.h','Font12'),(16,'m3_line_font.h','Font')]:
        raw=base64.b64encode(blob(header,name)).decode()
        s+="\n{const b=Uint8Array.from(atob('"+raw+"'),c=>c.charCodeAt(0)),glyphs=new Map(),step="+str(2*size+3)+";\n"
        s+=next(t for t in text.splitlines() if 'glyphs.set(' in t)+'\nfonts.set('+str(size)+',glyphs)}\n'
    s+=text[text.index('function bottomCrc('):text.index('function currentLine(')]
    s+="""
function lineStatus(){
  line('store').disabled=line('export').disabled=by('download').disabled=!editor.valid;
  line('add').disabled=editor.items.length>=128;
}
"""
    s+=text[text.index('function region('):text.index('async function openLines(')]
    s+=text[text.index("line('add').onclick"):text.index("line('save').onclick")]
    s+="""
function reset(){
  const width=Number(by('screen').value),c=geometries[width],board=width===400;
  const data={width,rows:[0,1,2,[entry('19:30'),entry('复习数学',4,80)],[entry('记得带伞')]]};
  if(!board){
    data.base=btoa(String.fromCharCode(...new Uint8Array(c.n)));
    const weather=new Uint8Array(region(c,3).off);
    ['多云 23°','16~23°C','东北风3级'].forEach((v,i)=>{
      const r=region(c,i);
      paintParts([entry(v)],r.w,r.size,(x,y)=>{
        weather[r.off+(Math.floor((r.h-r.size)/2)+y)*r.w/8+(x>>3)]|=128>>(x%8);
      });
    });
    data.weather=btoa(String.fromCharCode(...weather));
  }
  const d={id:'试排',demo:true,local_only:true,weather_local_base:true};
  // No hardware baseline in a demo. Seed a blank fixture and render the example.
  showLayout(d,data);
  if(!board)freeDraft(starter(c));
  editor.original=JSON.stringify(editor.config);drawLines();line('library').open=true;
}
line('close').onclick=()=>{if(!editor?.dirty||confirm('重置会丢弃当前草稿，继续吗？'))reset()};
by('screen').onchange=()=>{if(editor?.dirty&&!confirm('切换尺寸会丢弃草稿，继续吗？')){by('screen').value=editor.c.w;return}reset()};
function download(href,name){const a=el('a','');a.href=href;a.download=name;a.click()}
by('download').onclick=()=>download(line('preview').querySelector('canvas').toDataURL(),'layout-'+editor.c.w+'.png');
reset();
"""
    s=s.replace('if(!editor.valid||editor.saved&&editor.visibleCrc!==d.layout_crc)','if(!editor.valid)')
    terms='\n'.join((HERE/'include'/h).read_text(encoding='utf8').split('R"ofl(')[1].split(')ofl"')[0] for h in ('panel_assets.h','m3_line_font.h'))
    return head+"""<main><h1>墨水屏模板试排</h1>
<p>本地演示 · 不连接设备，我的模板仅保存在当前浏览器</p>
<label>画布<select id="screen"><option value="212">2.13 寸 · 低分 212×104</option><option value="250">2.13 寸 · 高分 250×122</option><option value="400">4.2 寸 · 400×300</option></select></label><br>
"""+body+'<details id="license"><summary>字体许可</summary><pre style="white-space:pre-wrap;overflow-wrap:anywhere">'+html.escape(terms)+'</pre></details><footer class="site-credit">© 2026 chx818 · <a href="https://github.com/chx818/openeink-stack" target="_blank" rel="noopener noreferrer">OpenEink Stack</a> · GPL-3.0-or-later</footer></main><script>'+s+'</script></body></html>'

if __name__=='__main__':
    parser=argparse.ArgumentParser()
    parser.add_argument('output',type=Path)
    args=parser.parse_args()
    args.output.parent.mkdir(parents=True,exist_ok=True)
    args.output.write_text(page(),encoding='utf8')
