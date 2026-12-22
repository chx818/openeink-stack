"""Compile and run native behavioral tests; compile ARM Cortex-M3 core objects."""
import argparse,json,subprocess,sys
from pathlib import Path
FW=Path(__file__).resolve().parents[1]
def main():
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument('--zig',type=Path,default=FW.parent/'target-firmware/python-deps/ziglang/zig.exe')
    a=p.parse_args();out=FW/'build';out.mkdir(exist_ok=True)
    cc=[str(a.zig),'cc','-std=c99','-Wall','-Wextra','-Werror','-Wno-misleading-indentation','-I'+str(FW/'include')]
    results=[]
    for name in ('core','panel'):
        binary=out/f'test_{name}.exe'
        source=[str(FW/'src/eink.c')]
        if name=='panel':source.append(str(FW/'src/eink_panel.c'))
        subprocess.run(cc+source+[str(FW/f'tests/test_{name}.c'),'-o',str(binary)],check=True)
        r=subprocess.run([str(binary)],check=True,capture_output=True,text=True)
        print(r.stdout,end='');results.append(r.stdout.strip())
    for name in ('eink','eink_panel'):
        subprocess.run(cc+['-target','thumb-freestanding-eabi','-mcpu=cortex_m3','-mthumb','-Os','-ffreestanding','-fno-builtin','-c',str(FW/f'src/{name}.c'),'-o',str(out/f'{name}.arm.o')],check=True)
    standalone=out/'panel-cold.exe'
    subprocess.run(cc+['-DM3_STANDALONE',str(FW/'src/eink.c'),str(FW/'src/eink_panel.c'),str(FW/'tests/test_panel.c'),'-o',standalone],check=True)
    subprocess.run([standalone],check=True)
    experiment=out/'test_panel_experiment.exe'
    subprocess.run(cc+['-DEINK_M3_PARTIAL_EXPERIMENT',str(FW/'src/eink.c'),str(FW/'src/eink_panel.c'),str(FW/'tests/test_panel.c'),'-o',str(experiment)],check=True)
    r=subprocess.run([str(experiment)],check=True,capture_output=True,text=True)
    print('experimental profile:',r.stdout,end='');results.append(r.stdout.strip())
    subprocess.run(cc+[str(FW/'src/eink.c'),str(FW/'tests/wire_runner.c'),'-o',str(out/'wire_runner.exe')],check=True)
    r=subprocess.run([sys.executable,str(FW/'tests/test_host.py')],check=True,capture_output=True,text=True)
    print(r.stdout+r.stderr,end='');results.append((r.stdout+r.stderr).strip())
    report={'native_tests':results,'arm_objects':['eink.arm.o','eink_panel.arm.o'],'full_ti_firmware_built':False,'hardware_tested':False}
    (out/'offline-validation.json').write_text(json.dumps(report,indent=2),encoding='utf-8')
    print('Offline validation passed; ARM objects are not a flashable BLE firmware')
if __name__=='__main__':main()
