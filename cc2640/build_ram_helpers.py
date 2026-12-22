"""Build the bounded RAM helpers without connecting to any device."""
import argparse
from pathlib import Path
import struct
import subprocess
from project_paths import PROJECT_ROOT

HELPERS={
 'epd':('partial-reference/ram_epd.c','partial-reference/ram_epd.ld'),
 'nfc-probe':('nfc-research/ram_nfc_probe.c','nfc-research/ram_nfc_probe.ld'),
 'nfc-type4':('nfc-research/ram_nfc_t4t.c','nfc-research/ram_nfc_probe.ld'),
}

def main():
 p=argparse.ArgumentParser(description=__doc__)
 p.add_argument('helpers',nargs='*',choices=list(HELPERS))
 p.add_argument('--zig',type=Path,default=PROJECT_ROOT/'target-firmware/python-deps/ziglang/zig.exe')
 a=p.parse_args()
 if not a.zig.is_file():p.error('Zig compiler not installed; pass --zig PATH or install ziglang into target-firmware/python-deps')
 for name in a.helpers or list(HELPERS):
  src,ld=(PROJECT_ROOT/'target-firmware'/part for part in HELPERS[name])
  elf=src.with_suffix('.elf');binary=src.with_suffix('.bin')
  subprocess.run([str(a.zig),'cc','-target','thumb-freestanding-eabi','-mcpu=cortex_m3','-mthumb','-Oz',
    '-ffreestanding','-fno-builtin','-fno-stack-protector','-nostdlib',f'-Wl,-T,{ld}',
    '-Wl,-e,entry','-Wl,--build-id=none',str(src),'-o',str(elf)],check=True)
  h=struct.unpack_from('<16sHHIIIIIHHHHHH',elf.read_bytes())
  if h[0][:4]!=b'\x7fELF' or h[2]!=40 or h[4]!=0x20000001:
   raise RuntimeError(f'Unexpected Cortex-M3 RAM ELF entry: {elf}')
  subprocess.run([str(a.zig),'objcopy','-O','binary',str(elf),str(binary)],check=True)
  if binary.stat().st_size>0x1800:raise RuntimeError('Helper exceeds reserved executable RAM')
  print(f'{name}: {binary.stat().st_size} bytes; entry 0x{h[4]:08X}; no hardware access',flush=True)

if __name__=='__main__':main()
