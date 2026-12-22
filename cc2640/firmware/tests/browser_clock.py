"""Chrome mock transport -> real M3C packet parser and native display planes."""
from pathlib import Path
import subprocess,sys
from editor_replay import replay,compare
from PIL import Image

fw = Path(__file__).resolve().parents[1]
build = fw/'build'
subprocess.run([sys.executable,fw/'tools/test_clock.py'],check=True)
page = (fw/'tools/m3-clock.html').read_text(encoding='utf8')
data,preview=replay(page,False)
(build/'packets.bin').write_bytes(data)
subprocess.run([build/'test_clock.exe','packets.bin'],cwd=build,check=True)
raw=(build/'browser.raw').read_bytes()
bw,red=[Image.frombytes('1',(104,212),raw[i:i+2756]).transpose(Image.Transpose.TRANSPOSE)
        for i in (0,2756)]
image=bw.convert('RGB')
image.paste('#c02525',mask=red)
compare(preview,image)
image.resize((636,312),Image.Resampling.NEAREST).save(build/'browser.png')
print('Browser to firmware packet replay passed')


data,preview=replay(page,False,True)
(build/'packets.bin').write_bytes(data)
subprocess.run([build/'test_clock.exe','packets.bin','custom'],cwd=build,check=True)
raw=(build/'browser.raw').read_bytes()
bw,red=[Image.frombytes('1',(104,212),raw[i:i+2756]).transpose(Image.Transpose.TRANSPOSE)
        for i in (0,2756)]
image=bw.convert('RGB')
image.paste('#c02525',mask=red)
compare(preview,image)
image.resize((636,312),Image.Resampling.NEAREST).save(build/'custom.png')
print('Browser to firmware packet replay passed')


from editor_replay import check_scenes
check_scenes(build/'test_clock.exe',build,build,False)
