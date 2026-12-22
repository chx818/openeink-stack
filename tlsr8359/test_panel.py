from pathlib import Path
import subprocess,tempfile
from PIL import Image
root=Path(__file__).resolve().parent
fw=root.parent/'cc2640/firmware'
cc=fw.parent/'target-firmware/python-deps/ziglang/zig.exe'
with tempfile.TemporaryDirectory() as work:
    p=Path(work)
    for h in ('tl_common.h','drivers.h'): (p/h).touch()
    exe=p/'panel.exe'
    subprocess.run([cc,'cc','-std=gnu99','-I',p,'-I',root,'-I',fw/'include',root/'tests/panel_test.c',fw/'src/eink_panel.c','-o',exe],check=True)
    raw=subprocess.check_output([exe],input=(fw/'build/browser.raw').read_bytes())
    assert len(raw)==8000,len(raw)
    bw,red=[Image.frombytes('1',(128,250),raw[i:i+4000]).crop((0,0,122,250)).transpose(Image.Transpose.TRANSPOSE) for i in [0,4000]]
    img=bw.convert('RGB')
    img.paste('#bc2323',mask=red)
    img.resize((750,366),Image.Resampling.NEAREST).save(root/'dist/preview.png')
    print('Panel SPI simulation passed')
