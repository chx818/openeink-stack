"""Replay the high-resolution page through the actual clock parser and renderer."""
from pathlib import Path
from native import root,shared,source,page
from PIL import Image
import subprocess,tempfile,sys
sys.path.insert(0,str(shared/'tests'))
from editor_replay import replay,compare
cc=shared.parent/'target-firmware/python-deps/ziglang/zig.exe'
dest=root/'dist/clock'
with tempfile.TemporaryDirectory(ignore_cleanup_errors=True) as tmp:
    work=Path(tmp)
    for p in [shared/'src/m3_clock.c',shared/'include/m3_clock.h',shared/'include/clock_assets.h']:
        (work/p.name).write_text(source(p.name,p.read_text(encoding='utf8')),encoding='utf8')
    t=(shared/'tests/test_clock.c').read_text()
    for a,b in [('2756','4000'),('upload(card,79)','upload(card,108)'),('card[360]','card[510]'),
                ('bw[144*13+2]&128','bw[164*16+2]&8'),('bw[6*13+8]&16','bw[9*16+9]&4')]:
        t=t.replace(a,b)
    (work/'test.c').write_text(t,encoding='utf8')
    subprocess.run([cc,'cc','-std=c99','-Wall','-Wextra','-Werror','-I.', '-I',shared/'include',
          'm3_clock.c',shared/'src/eink.c','test.c','-o','test.exe'],cwd=work,check=True)
    subprocess.run([work/'test.exe'],cwd=work,check=True)
    packets,preview=replay(page(),True)
    (work/'packets.bin').write_bytes(packets)
    subprocess.run([work/'test.exe','packets.bin'],cwd=work,check=True)
    for name in ['sample','browser']:
        data=(work/(name+'.raw')).read_bytes()
        assert len(data)==8000
        bw,red=[Image.frombytes('1',(128,250),data[i:i+4000]).crop((0,0,122,250)).transpose(Image.Transpose.TRANSPOSE) for i in (0,4000)]
        img=bw.convert('RGB')
        img.paste('#b72424',mask=red)
        if name=='browser':compare(preview,img)
        img.resize((750,366),Image.Resampling.NEAREST).save(dest/(name+'.png'))
    print('All 108 BLE chunks, 250 x 122 and 1440 minutes passed')


    packets,preview=replay(page(),True,True)
    (work/'packets.bin').write_bytes(packets)
    subprocess.run([work/'test.exe','packets.bin','custom'],cwd=work,check=True)
    for name in ['browser']:
        data=(work/(name+'.raw')).read_bytes()
        assert len(data)==8000
        bw,red=[Image.frombytes('1',(128,250),data[i:i+4000]).crop((0,0,122,250)).transpose(Image.Transpose.TRANSPOSE) for i in (0,4000)]
        img=bw.convert('RGB')
        img.paste('#b72424',mask=red)
        if name=='browser':compare(preview,img)
        img.resize((750,366),Image.Resampling.NEAREST).save(dest/('custom.png'))
    print('All 108 BLE chunks, 250 x 122 and 1440 minutes passed')


    from editor_replay import check_scenes
    check_scenes(work/'test.exe',work,dest,True)
