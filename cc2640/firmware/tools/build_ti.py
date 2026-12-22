"""Build full TI BLE firmware with installed licensed IAR/SDK, never flashes."""
import argparse,json,os,shutil,subprocess
from pathlib import Path
from prepare_ti_project import prepare,FW

def main():
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument('--panel',choices=('m3','xl3n'),required=True)
    p.add_argument('--m3-experimental',action='store_true',help='explicit unqualified panel test build')
    p.add_argument('--iarbuild',type=Path)
    p.add_argument('--sdk',type=Path,default=Path(os.environ.get('SIMPLELINK_CC2640R2_SDK','C:/ti/simplelink_cc2640r2_sdk_1_40_00_45')))
    p.add_argument('--varfile',type=Path,help='IAR exported TI SDK/XDC custom variables file')
    a=p.parse_args()
    directory=FW/'build'/('ti_'+a.panel+('_experimental' if a.m3_experimental else ''))
    meta=prepare(a.panel,directory,a.m3_experimental)
    iar=a.iarbuild or (Path(shutil.which('IarBuild.exe')) if shutil.which('IarBuild.exe') else None)
    problems=[]
    if iar is None or not iar.is_file():problems.append('IarBuild.exe not installed/found; supply --iarbuild')
    if not (a.sdk/'source/ti/ble5stack').is_dir():problems.append('SimpleLink CC2640R2 BLE5 SDK 1.40.00.45 missing; supply --sdk')
    if a.varfile is None or not a.varfile.is_file():problems.append('IAR TI SDK/XDC custom variables file missing; supply --varfile')
    status={'panel':a.panel,'ready':not problems,'full_firmware_linked':False,'problems':problems,'projects':meta}
    (directory/'build-status.json').write_text(json.dumps(status,indent=2),encoding='utf-8')
    if problems:
        print(json.dumps(status,indent=2));return 2
    for project,config in ((meta['stack_project'],'FlashROM_Library'),(meta['project'],'FlashROM_StackLibrary')):
        subprocess.run([str(iar),project,'-build',config,'-log','all','-varfile',str(a.varfile.resolve())],check=True)
    status['full_firmware_linked']=True
    (directory/'build-status.json').write_text(json.dumps(status,indent=2),encoding='utf-8')
    print('Full firmware build completed; no device was flashed')
    return 0
if __name__=='__main__':raise SystemExit(main())
