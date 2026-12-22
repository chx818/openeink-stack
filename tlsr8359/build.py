"""Build locally with Telink TC32 for the TLSR8359 M3 candidate, no device access."""
from pathlib import Path
import argparse, hashlib, json, os, shutil, struct, subprocess, tempfile, zlib
import native
root=Path(__file__).resolve().parent
shared=root.parent/'cc2640/firmware'
sdk=root/'atc/Firmware'
parser=argparse.ArgumentParser()
parser.add_argument('--clock',action='store_true',help='build the standalone automatic clock without lab commands')
parser.add_argument('--output',type=Path,help='artifact directory relative to tlsr8359, or absolute')
args=parser.parse_args()
clock=args.clock
dest=root/'dist'
if clock: dest=dest/'clock'
if args.output: dest=root/args.output
dest.mkdir(exist_ok=True,parents=True)
stage=Path(tempfile.mkdtemp(prefix='m3tc32-'))
cache=stage.parent/'m3-tc32-tools'
if not cache.exists(): shutil.copytree(root/'tc32',cache)
tc=cache/'bin'
os.environ['PATH']=str(tc)+os.pathsep+os.environ['PATH']
def run(tool,*args):
    return subprocess.run([tc/f'tc32-elf-{tool}.exe',*args],cwd=stage,check=True,
                          stdout=subprocess.PIPE).stdout
print('Stage',stage,flush=True)
for d in ['components','static_src']:
    shutil.copytree(sdk/d,stage/d)
# Only enable the read-only MID and UID helpers in the staged SDK.
flash=stage/'components/drivers/8258/flash.c'
s=flash.read_bytes()
start=s.index(b'_attribute_ram_code_ void flash_read_mid(')
end=s.index(b'_attribute_ram_code_ void flash_lock(',start)
flash.write_bytes(s[:start]+b'#endif\n'+s[start:end]+b'#if 0\n'+s[end:])
src=stage/'src'
src.mkdir()
shutil.copy2(sdk/'src/app_config.h',src)
for p in [*root.glob('*.c'),root/'board.h',root/'canvas.h',*shared.joinpath('include').glob('*.h'),
          *[shared/'src'/x for x in ('m3_clock.c','eink.c')]]:
    text=p.read_text(encoding='utf8')
    if clock: text=native.source(p.name,text)
    if p.name in ('m3_clock.c','m3_clock.h'):
        text=text.replace('clock_init(', 'clock_init_state(')
    (src/p.name).write_text(text,encoding='utf8')
files=['static_src/cstartup_825x.S','components/boot/div_mod.S',
       'components/vendor/common/blt_common.c','components/common/string.c',
       'components/common/utility.c']
files+=['components/drivers/8258/'+n+'.c' for n in
        'adc aes analog bsp clock flash gpio_8258 timer uart watchdog rf_pa'.split()]
files+=['src/'+p.name for p in sorted(src.glob('*.c'))]
flags='-ffunction-sections -fdata-sections -Wall -O2 -fpack-struct -fshort-enums -finline-small-functions -std=gnu99 -funsigned-char -fshort-wchar -fms-extensions -Wno-unused -DCHIP_TYPE=CHIP_TYPE_8258 -Icomponents -Isrc'.split()
if clock: flags.append('-DM3_AUTO_CLOCK=1')
objects=[]
for i,f in enumerate(files):
    obj=f'{i}.o'
    run('gcc',*(['-DMCU_STARTUP_825X'] if f.endswith('.S') else flags),'-c',f,'-o',obj)
    objects.append(obj)
run('ld','--gc-sections','-Lcomponents/proj_lib','-Tstatic_src/boot.link','-Map=clock.map',
    '-o','clock.elf',*objects,'-llt_8258')
run('objcopy','-O','binary','clock.elf','clock.bin')
raw=(stage/'clock.bin').read_bytes()
size=struct.unpack_from('<I',raw,24)[0]
print('Length',len(raw),'header',size,run('size','clock.elf').decode())
assert raw[8:12]==b'KNLT' and len(raw)==size and size+4<0x70000
symbols={p[2]:int(p[0],16) for line in run('nm','clock.elf').decode().splitlines()
         if len(p:=line.split())==3}
base=symbols['__RAM_START_ADDR']
assert symbols['_retention_data_end_']<=base+0x8000
assert symbols['_end_bss_']+4096<=base+symbols['__RAM_SIZE_MAX']
result=raw+struct.pack('>I',zlib.crc32(raw))
for f in ('clock.elf','clock.map'):shutil.copy2(stage/f,dest)
(dest/('m3-tlsr8359-clock.bin' if clock else 'm3-tlsr8359-candidate.bin')).write_bytes(result)
for asset in ('m3-clock.html','FONT-LICENSES.txt'):
    shutil.copy2(shared/'tools'/asset,dest/asset)
if clock: shutil.copy2(shared/'GATEWAY-CLOCK.md',dest/'README.md')
manifest=dict(chip='TLSR8359F512ET32',panel='Stellar-M3@ E31A 122x250 candidate',
    refresh='minute-100-byte-8-frame' if clock else 'manual-full-with-opt-in-partial-lab',hardware_tested=False,pinout_verified=False,flash_bytes=524288,card_pages=['0x70000','0x71000'],image_pages=['0x72000','0x73000'] if clock else [],
    partial_scratch='0x74000' if clock else None,mac_page='0x76000',size=len(result),sha256=hashlib.sha256(result).hexdigest(),
    sdk_commit=subprocess.check_output(['git','-C',root/'atc','rev-parse','HEAD'],text=True).strip(),
    compiler=run('gcc','--version').decode().splitlines()[0])
if clock:
    manifest.update(policy_version=1,policy_opcodes=['0x53','0x54'],telemetry_opcode='0x55',
        refresh_policy='persisted autonomous interval, night interval, full-age and partial-count quotas',
        partial_counter='successful partials since last successful full, per boot',
        successful_refresh_counter='successful full and partial refreshes, per boot',
        policy_storage='CRC-protected suffix in atomically committed legacy card sector')
(dest/'manifest.json').write_text(json.dumps(manifest,indent=2))
print(manifest)
def retry_cleanup(fn,path,exc):
    os.chmod(path,0o700)
    fn(path)
shutil.rmtree(stage,onerror=retry_cleanup)






