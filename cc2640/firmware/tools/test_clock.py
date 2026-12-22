"""Run from firmware directory. No device access."""
import subprocess
from pathlib import Path
from PIL import Image

root = Path(__file__).resolve().parents[1]
build = root/'build'
build.mkdir(exist_ok=True)
cc = root.parent/'target-firmware/python-deps/ziglang/zig.exe'
subprocess.run([cc,'cc','-std=c99','-Wall','-Wextra','-Werror','-Iinclude',
                'src/eink.c','src/m3_clock.c','tests/test_clock.c','-o','build/test_clock.exe'],
               cwd=root,check=True)
subprocess.run([build/'test_clock.exe'],cwd=build,check=True)
for name in ('sample','boot','leap','march'):
    raw = (build/f'{name}.raw').read_bytes()
    bw,red = [Image.frombytes('1',(104,212),raw[i:i+2756]).transpose(Image.Transpose.TRANSPOSE)
              for i in (0,2756)]
    image = bw.convert('RGB')
    image.paste('#c02525',mask=red)
    image.resize((636,312),Image.Resampling.NEAREST).save(build/f'{name}.png')

