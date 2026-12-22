"""Run one common page with legacy status samples, new profiles and invalid replies."""
import base64, io, json, re, subprocess, tempfile, shutil, zlib
from pathlib import Path
from PIL import Image
tests=Path(__file__).resolve().parent

def replay(page,big,custom=False):
    mock=(tests/'m3_editor.js').read_text(encoding='utf8')
    with tempfile.TemporaryDirectory(ignore_cleanup_errors=True) as tmp:
        path=Path(tmp)/'mock.html'
        path.write_text(page.replace('</html>','<script>'+mock+'</script></html>'),encoding='utf8')
        chrome=shutil.which('google-chrome') or 'C:/Program Files/Google/Chrome/Application/chrome.exe'
        html=subprocess.check_output([chrome,'--headless','--disable-gpu','--no-first-run',
             '--user-data-dir='+str(Path(tmp)/'profile'),'--dump-dom',path.as_uri()],timeout=40,stderr=subprocess.DEVNULL)
    m=re.search(rb'<samp>(.*?)</samp>',html,re.S)
    assert m and not m[1].startswith(b'ERROR'),m[1][:500] if m else html[-300:]
    data=json.loads(m[1])
    assert len(data)==6 and data[:2]==data[2:4]
    if custom:
        d=data[4+int(big)]
        for j,scene in enumerate(d['scenes']):
            dest=tests.parent.parent.parent/'tlsr8359/dist/clock' if big else tests.parent/'build'
            (dest/f'scene{j}.bin').write_bytes(base64.b64decode(scene['packets']))
            (dest/f'scene{j}.png').write_bytes(base64.b64decode(scene['png']))
            (dest/f'scene{j}.json').write_text(json.dumps(scene['json'],indent=2))
        return base64.b64decode(d['packets']),Image.open(io.BytesIO(base64.b64decode(d['png']))).convert('RGB')
    d=data[int(big)]
    packets=base64.b64decode(d['packets'])
    expected=base64.b64decode(d['expected'])
    count=108 if big else 79
    assert len(expected)==16*count and len(packets)==count*19+3*6+4*2
    assert packets[8:10]==bytes([5,66]) and int.from_bytes(packets[10:14],'little')==zlib.crc32(expected)
    for i in range(count):
        assert packets[14+19*i:14+19*(i+1)]==bytes([18,67,i])+expected[16*i:16*(i+1)]
    return packets,Image.open(io.BytesIO(base64.b64decode(d['png']))).convert('RGB')

def compare(preview,rendered):
    assert preview.size==rendered.size
    for channel in ('G','R'):
        assert preview.getchannel(channel).point(lambda x:255 if x>127 else 0).tobytes()==rendered.getchannel(channel).point(lambda x:255 if x>127 else 0).tobytes(),channel
    print('Native renderer and editor match on both planes',preview.size)


def check_scenes(exe,work,dest,big):
    for j in range(6):
        subprocess.run([exe,dest/f'scene{j}.bin','scene',str(j)],cwd=work,check=True)
        raw=(work/'browser.raw').read_bytes()
        n=4000 if big else 2756
        w,h=(250,122) if big else (212,104)
        bw,red=[Image.frombytes('1',(128 if big else 104,w),raw[i:i+n]).crop((0,0,h,w)).transpose(Image.Transpose.TRANSPOSE) for i in (0,n)]
        im=bw.convert('RGB')
        im.paste('#b92924',mask=red)
        compare(Image.open(dest/f'scene{j}.png').convert('RGB'),im)
        im.resize((w*3,h*3),Image.Resampling.NEAREST).save(dest/f'view{j}.png')
