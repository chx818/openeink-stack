"""Build real CC2640R2 BLE firmware with TI CGT+XDC, no CCS GUI/IAR required.

Uses the SDK's own CCS project specifications for source/library selection.
All generated files live in an ASCII staging directory; SDK remains unmodified.
"""
import argparse,concurrent.futures,hashlib,json,os,re,shlex,shutil,subprocess,sys,time,zipfile
from datetime import datetime,timezone
from pathlib import Path
import xml.etree.ElementTree as ET
FW=Path(__file__).resolve().parents[1]
WORK=FW.parent

def main():
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument('--panel',choices=('m3','xl3n'),required=True)
    p.add_argument('--m3-experimental',action='store_true')
    p.add_argument('--ti-root',type=Path,default=Path('D:/ti'))
    p.add_argument('--stage',type=Path)
    p.add_argument('--output',type=Path,help='artifact directory; defaults to dist/<panel>[-experimental]')
    p.add_argument('--jobs',type=int,default=4)
    p.add_argument('--standalone',action='store_true',help='M3 local clock with BLE card editor')
    a=p.parse_args()
    if a.standalone:
        if a.panel!='m3':p.error('--standalone requires --panel m3')
        a.m3_experimental=True
    ti=a.ti_root.resolve();sdk=ti/'simplelink_cc2640r2_sdk_1_40_00_45';cgt=ti/'ti-cgt-arm_16.9.3.LTS';xdc=ti/'xdctools_3_50_02_20_core'
    for f in (cgt/'bin/armcl.exe',xdc/'xs.exe',sdk/'source/ti/ble5stack/config/build_components.opt'):
        if not f.is_file():raise RuntimeError(f'Missing installed prerequisite: {f}')
    stage=a.stage or Path(os.environ.get('TEMP','C:/tmp'))/('eink-ti-cgt-'+a.panel+('-clock' if a.standalone else '-experiment' if a.m3_experimental else ''))
    stage=stage.resolve();stage.mkdir(parents=True,exist_ok=True)
    if not str(stage).isascii() or ' ' in str(stage):raise RuntimeError('Use an ASCII staging path without spaces')
    src=stage/'src';src.mkdir(exist_ok=True)
    upstream=WORK/'target-firmware/ihopebleepd/5.14_advance_peripheral_uarttrans'
    for part in ('app','profile','stack'):
        shutil.copytree(upstream/'src'/part,src/part,dirs_exist_ok=True)
    shutil.copytree(WORK/'target-firmware/cc2640BleEpd/target',src/'board',dirs_exist_ok=True)
    for part in ('include','src','ports'):shutil.copytree(FW/part,src/'app/eink'/part,dirs_exist_ok=True)
    # Rewritten BLE application lifecycle; keep TI stack and existing GATT UUIDs.
    shutil.copy2(FW/'ports/ti_main.c',src/'app/main.c')
    shutil.copy2(FW/'ports/ti_ble_app.c',src/'app/peripheral_uarttrans.c')
    service=src/'profile/uarttrans_service.c'
    service_text=service.read_text(encoding='utf-8')
    if 'EPDTask_parseCommand(pCurValue, len);' not in service_text:raise RuntimeError('Unexpected GATT receive integration')
    service.write_text('extern void EinkBLE_receive(unsigned char*, unsigned char);\n'+service_text.replace('EPDTask_parseCommand(pCurValue, len);','EinkBLE_receive(pCurValue, len);'),encoding='utf-8')
    if 'HCI_EXT_SetBDADDRCmd(' in (src/'app/peripheral_uarttrans.c').read_text(encoding='utf-8'):
        raise RuntimeError('Source must preserve the factory BLE address')
    bdir=sdk/'source/ti/ble5stack';example=sdk/'examples/rtos/CC2640R2_LAUNCHXL/ble5stack/simple_peripheral';specdir=example/'tirtos/ccs'
    stack=stage/'stack';app=stage/'app'
    for d in (stack,app):d.mkdir(exist_ok=True);(d/'obj').mkdir(exist_ok=True)
    tools=stack/'TOOLS';tools.mkdir(exist_ok=True)
    shutil.copy2(upstream/'tirtos/iar/stack/build_config.opt',tools/'build_config.opt')
    env=os.environ.copy();env['PATH']=str(cgt/'bin')+os.pathsep+str(xdc)+os.pathsep+env.get('PATH','')
    env['XDCPATH']=';'.join(map(str,[sdk/'source',sdk/'kernel/tirtos/packages',bdir]))
    logdir=stage/'logs';logdir.mkdir(exist_ok=True)
    def run(cmd,name,cwd=stage):
        logfile=logdir/(name+'.log')
        with logfile.open('w',encoding='utf-8') as log:
            log.write(subprocess.list2cmdline(list(map(str,cmd)))+'\n');log.flush()
            r=subprocess.run(list(map(str,cmd)),cwd=cwd,env=env,stdout=log,stderr=subprocess.STDOUT)
        if r.returncode:
            print(logfile.read_text(encoding='utf-8',errors='replace')[-14000:],flush=True)
            raise RuntimeError(f'{name} failed ({r.returncode}); {logfile}')
        return logfile
    print('TI CGT build stage:',stage,flush=True)
    run([sdk/'tools/ble5stack/lib_search/lib_search.exe',tools/'build_config.opt',bdir/'blelib',stack/'lib_linker.cmd','cc2640',sdk/'tools/ble5stack/lib_search/lib_search.xml',bdir/'symbols'],'lib_search',stack)
    print('BLE library selection complete.',flush=True)
    # Match TI project flags. Resolve workspace/library references ourselves.
    def spec(name):return ET.parse(specdir/name).getroot().find('project')
    sspec=spec('ble5_simple_peripheral_cc2640r2lp_stack_library.projectspec');aspec=spec('ble5_simple_peripheral_cc2640r2lp_app.projectspec')
    vars={'SRC_BLE_DIR':bdir.as_posix(),'CG_TOOL_ROOT':cgt.as_posix(),'XDC_CG_ROOT':xdc.as_posix(),'XDC_INCLUDE_PATH':(xdc/'packages').as_posix(),'XDC_SYMBOLS':'xdc_target_types__=ti/targets/std.h','PROJECT_LOC':stack.as_posix(),'WORKSPACE_LOC':stage.as_posix()}
    def expand(s):
        for k,v in vars.items():s=s.replace('${'+k+'}',v)
        return s
    def flags(project):
        opts=shlex.split(expand(project.find('configuration').get('compilerBuildOptions')))
        result=[]
        for opt in opts:
            if opt.startswith('--cmd_file=') and 'ble5_simple_peripheral_cc2640r2lp_stack_library/TOOLS' in opt:opt='--cmd_file='+str(tools/'build_config.opt')
            if '${' in opt:raise RuntimeError('Unresolved option '+opt)
            result.append(opt)
        return result
    sflags=flags(sspec)
    # App uses the tag board and a dedicated display task, RC LF clock (no crystal required).
    vars['PROJECT_LOC']=app.as_posix()
    aflags=flags(aspec)
    aflags=[x for x in aflags if not x.startswith(('-DCC2640R2_LAUNCHXL','-DBOARD_DISPLAY_USE_UART=','-DBOARD_DISPLAY_USE_UART_ANSI=','-DICALL_MAX_NUM_TASKS='))]
    aflags += ['-DCC2640R2MOD_RGZ','-DBOARD_DISPLAY_USE_UART=0','-DBOARD_DISPLAY_USE_UART_ANSI=0','-DICALL_MAX_NUM_TASKS=4','-DUSE_RCOSC','-DDisplay_DISABLE_ALL','-DMAX_NUM_BLE_CONNS=1','-DMAX_PDU_SIZE=135']
    if a.panel=='xl3n':
        # Keep SRAM available for central-side GATT discovery. The display
        # protocol already negotiates the frame chunk length from the ATT MTU.
        aflags.remove('-DMAX_PDU_SIZE=135')
        aflags += ['-DSIZE_4IN2', '-DMAX_PDU_SIZE=87', '-DMAX_NUM_PDU=3']
    if a.m3_experimental:
        if a.panel!='m3':raise RuntimeError('Experimental M3 flag only valid for M3')
        aflags+=['-DEINK_M3_PARTIAL_EXPERIMENT']
    linker=bdir/'common/cc26xx/ccs/cc26xx_app.cmd'
    if a.standalone:
        aflags+=['-DM3_STANDALONE']
        script=linker.read_text()
        marker='#define NUM_RESERVED_FLASH_PAGES   1'
        if script.count(marker)!=1:raise RuntimeError('Check clock Flash reservation')
        linker=app/'clock.cmd'
        script=script.replace(marker,'#define NUM_RESERVED_FLASH_PAGES   7')
        script=script.replace('  FLASH_LAST_PAGE (RX)', '  BLE_NV (R) : origin = 0x1e000, length = PAGE_SIZE\n  FLASH_LAST_PAGE (RX)')
        linker.write_text(script)
    includes=[src/'app',src/'profile',src/'board',src/'board/LAUNCHIOT_CC2640R2MOD_RGZ',src/'app/eink/include',bdir/'common/cc26xx/rcosc',bdir/'profiles/roles',bdir/'profiles/roles/cc26xx',bdir/'profiles/dev_info',xdc/'packages',sdk/'source',sdk/'kernel/tirtos/packages']
    aflags=['-I'+x.as_posix() for x in includes]+aflags
    sflags=['-I'+x.as_posix() for x in includes]+sflags+['-I'+bdir.as_posix()]
    # Extract precise SDK C source set, replacing only sample application/profile/board.
    def sources(project,kind):
        files=[]
        for f in project.findall('file'):
            path=f.get('path','')
            if not path.endswith('.c') or f.get('excludeFromBuild')=='true':continue
            if path.startswith('SRC_BLE_DIR/'):
                source=bdir/path[len('SRC_BLE_DIR/'):]
            elif path.startswith('EXAMPLE_BLE_ROOT/'):
                source=example/path[len('EXAMPLE_BLE_ROOT/'):]
            else:raise RuntimeError(path)
            if kind=='app':
                if source.name in ('simple_peripheral.c','simple_peripheral_menu.c','two_btn_menu.c','simple_gatt_profile.c'):continue
                if source.name=='main.c':source=src/'app/main.c'
                if source.name=='board.c':source=src/'board/board.c'
                if source.name=='ccfg_app_ble.c':continue
            if kind=='stack' and source.name=='osal_icall_ble.c':source=src/'stack/osal_icall_ble.c'
            files.append(source)
        if kind=='app':
            files += [src/'app/peripheral_uarttrans.c',src/'profile/uarttrans_service.c',bdir/'common/cc26xx/rcosc/rcosc_calibration.c',bdir/'common/cc26xx/rcosc/ccfg_app_ble_rcosc.c']
            files += [src/'app/eink'/x for x in ('src/eink.c','src/eink_panel.c','ports/ti_epd_port.c','ports/task_epd_v1.c')]
            if a.standalone:
                files.extend([src/'app/eink/src/m3_clock.c',src/'app/eink/ports/ti_clock_store.c'])
            if a.panel=='xl3n':
                files.extend([src/'app/eink/ports/ti_xl3n_nor.c',src/'app/eink/ports/xl3_album.c'])
        for source in files:
            if not source.is_file():raise RuntimeError('Missing source '+str(source))
        return list(dict.fromkeys(files))
    # Use SDK configuration, only adding Event task support and symbol flags.
    cfg=app/'app_ble.cfg';shutil.copy2(specdir/'config/app_ble.cfg',cfg)
    cfg.write_text(cfg.read_text()+'\nvar Event = xdc.useModule("ti.sysbios.knl.Event");\n')
    print('Generating TI-RTOS configuration...',flush=True)
    run([xdc/'xs.exe','--xdcpath='+env['XDCPATH'],'xdc.tools.configuro','-o','configPkg','-t','ti.targets.arm.elf.M3','-p','ti.platforms.simplelink:CC2640R2F','-r','release','-c',cgt,'--compileOptions','-mv7M3 --code_state=16 --abi=eabi -me -g --c99 -DDeviceFamily_CC26X0R2 -DICALL_EVENTS -DSTACK_LIBRARY -DPOWER_SAVING','--cfgArgs','{USE_EVENTS:1}',cfg],'configuro',app)
    opt=app/'configPkg/compiler.opt'
    # Configuro provides generated headers in the app working directory.
    sflags+=['--cmd_file='+opt.as_posix(),'-I'+app.as_posix()]
    aflags+=['--cmd_file='+opt.as_posix(),'-I'+app.as_posix()]
    headers=hashlib.sha256()
    for header in sorted(src.rglob('*.h')):
        headers.update(header.relative_to(src).as_posix().encode());headers.update(header.read_bytes())
    config_hash=hashlib.sha256(b''.join(x.read_bytes() for x in (tools/'build_config.opt',bdir/'config/build_components.opt',bdir/'config/factory_config.opt'))).digest()
    manifest={'panel':a.panel,'m3_experimental':a.m3_experimental,'sdk':str(sdk),'cgt':str(cgt),'xdc':str(xdc),'stage':str(stage),'sources':{},'full_link_complete':False,'built_utc':datetime.now(timezone.utc).isoformat(),'hardware_tested':False}
    def compile_set(kind,project,cflags):
        directory=stack if kind=='stack' else app
        files=sources(project,kind);manifest['sources'][kind]=[str(x) for x in files]
        def compile_one(pair):
            i,source=pair;obj=directory/'obj'/f'{i:02d}_{source.stem}.obj'
            signature=hashlib.sha256((str(source)+' '.join(cflags)).encode()+source.read_bytes()+opt.read_bytes()+headers.digest()+config_hash).hexdigest()
            stamp=obj.with_suffix('.sha256')
            if obj.exists() and stamp.exists() and stamp.read_text()==signature:return obj
            run([cgt/'bin/armcl.exe',*cflags,'--compile_only',source,'--output_file='+obj.as_posix()],f'{kind}_{i:02d}_{source.stem}',app)
            stamp.write_text(signature);return obj
        print('Compiling',kind,len(files),'sources...',flush=True)
        with concurrent.futures.ThreadPoolExecutor(max_workers=max(1,a.jobs)) as pool:return list(pool.map(compile_one,enumerate(files)))
    try:
        sobjs=compile_set('stack',sspec,sflags)
        lib=stack/'ble_stack.lib'
        if lib.exists():lib.unlink()
        run([cgt/'bin/armar.exe','rq',lib,*sobjs],'stack_archive',stack)
        aobjs=compile_set('app',aspec,aflags)
        config=app/'configPkg/linker.cmd'
        # These two ABI warnings are suppressed by the SDK's own CCS project:
        # prebuilt BLE libraries use 32-bit wchar_t; ROM symbols have no AEABI tags.
        # No application interfaces use wchar_t. Keep other diagnostics enabled.
        lflags=['-mv7M3','--code_state=16','--abi=eabi','-me','-z','--rom_model','--reread_libs','--warn_sections','--display_error_number','--diag_wrap=off','--diag_suppress=16002,16032','--define=CC26X0ROM=2','--search_path='+str(cgt/'lib'),'--map_file='+str(app/'firmware.map'),'--xml_link_info='+str(app/'link-info.xml'),'--output_file='+str(app/'firmware.out')]
        libs=[sdk/'source/ti/devices/cc26x0r2/driverlib/bin/ccs/driverlib.lib',sdk/'kernel/tirtos/packages/ti/dpl/lib/dpl_cc26x0r2.aem3',sdk/'source/ti/drivers/lib/drivers_cc26x0r2.aem3',sdk/'source/ti/drivers/rf/lib/rf_singleMode_cc26x0r2.aem3',sdk/'source/ti/display/lib/display.aem3',sdk/'source/ti/grlib/lib/grlib.aem3',sdk/'source/ti/mw/lcd/lib/lcd.aem3']
        symbols=stack/'ble_r2.symbols'
        inputs=[*aobjs,lib,stack/'lib_linker.cmd',symbols,config,linker,*libs,cgt/'lib/rtsv7M3_T_le_eabi.lib']
        run([cgt/'bin/armcl.exe',*lflags,*inputs],'link',app)
        run([cgt/'bin/armhex.exe','--order=MS','--memwidth=8','--romwidth=8','--intel','-o',app/'firmware.hex',app/'firmware.out'],'hex',app)
        # Conversion and validation use the existing IntelHex dependency.
        sys.path.insert(0,str(WORK/'target-firmware/python-deps'))
        from intelhex import IntelHex
        h=IntelHex(str(app/'firmware.hex'))
        if a.standalone:
            # The SDK binds its NV_FLASH initializer to the reserved BLE NV
            # sector. Retain the address binding in the ELF for runtime use,
            # and omit those bytes from the programming image.
            for address in list(h.addresses()):
                if 0x1e000<=address<0x1f000:del h[address]
            h.write_hex_file(str(app/'firmware.hex'))
        if h.minaddr()!=0 or h.maxaddr()>0x1ffff:raise RuntimeError('HEX outside 128KiB main Flash')
        image=h.tobinarray(start=0,size=0x20000).tobytes()
        import struct
        sp,entry=struct.unpack_from('<2I',image)
        if not 0x20000000<sp<=0x20005000 or not entry&1 or entry>=0x20000:raise RuntimeError('Invalid reset vector')
        if image[0x1ffd0:0x1ffd8]!=b'\xff'*8:raise RuntimeError('BLE address override not erased')
        if not int.from_bytes(image[0x1ffdc:0x1ffe0],'little')&0x100 or image[0x1ffe6]!=0xc5:raise RuntimeError('Debug/erase access not preserved')
        (app/'firmware.bin').write_bytes(image)
        memory={}
        maptext=(app/'firmware.map').read_text()
        for match in re.finditer(r'^\s+(FLASH|FLASH_LAST_PAGE|SRAM)\s+([0-9a-f]+)\s+([0-9a-f]+)\s+([0-9a-f]+)\s+([0-9a-f]+)\s',maptext,re.M):
            memory[match[1]]=dict(zip(('origin','length','used','unused'),(int(match[i],16) for i in range(2,6))))
        heap={name:int(re.search(r'^([0-9a-f]+)\s+'+name+r'\s*$',maptext,re.M)[1],16) for name in ('heapStart','heapEnd')}
        # Linker auto-size heap starts at an unaligned symbol; allocator aligns it.
        heap['aligned_capacity']=heap['heapEnd']-((heap['heapStart']+7)&~7)
        manifest.update(full_link_complete=True,sha256=hashlib.sha256(image).hexdigest(),image_bytes=len(image),reset_vector=hex(entry),stack_pointer=hex(sp),memory=memory,heap=heap,protocol_version=1,geometry=[104,212] if a.panel=='m3' else [400,300],partial_enabled=a.panel=='xl3n' or a.m3_experimental)
        dest=a.output or FW/'dist'/(a.panel+('-clock' if a.standalone else '-experimental' if a.m3_experimental else ''));dest=dest.resolve();dest.mkdir(parents=True,exist_ok=True)
        manifest.update(refresh_policy='gateway',max_partial_quota=0,partial_counter='saturating uint16; observation only')
        if a.standalone:
            if memory['FLASH']['length']!=0x19000 or image[0x19000:0x1f000]!=b'\xff'*24576:
                raise RuntimeError('Clock storage overlaps firmware')
            manifest.update(refresh_policy='persisted autonomous interval, night interval, full-age and partial-count quotas',protocol='M3C',
                            policy_version=1,policy_opcodes=['0x53','0x54'],telemetry_opcode='0x55',
                            max_partial_quota=59,partial_counter='successful partials since last successful full, per boot',
                            successful_refresh_counter='successful full and partial refreshes, per boot',
                            policy_storage='CRC-protected suffix in atomically committed legacy card sector',
                            programming_image_excluded_sectors=[0x1a000,0x1b000,0x1c000,0x1d000,0x1e000],
                            partial_scratch=0x19000,image_sectors=[0x1a000,0x1b000],card_sectors=[0x1c000,0x1d000])
        for name in ('firmware.out','firmware.hex','firmware.bin','firmware.map','link-info.xml'):shutil.copy2(app/name,dest/name)
        if a.standalone:
            for asset in ('m3-clock.html','FONT-LICENSES.txt'):
                shutil.copy2(FW/'tools'/asset,dest/asset)
            shutil.copy2(FW/'GATEWAY-CLOCK.md',dest/'README.md')
        with zipfile.ZipFile(dest/'build-evidence.zip','w',zipfile.ZIP_DEFLATED) as archive:
            if a.standalone:archive.write(linker,'build/clock.cmd')
            for file in sorted(src.rglob('*')):
                if file.is_file():archive.write(file,'src/'+file.relative_to(src).as_posix())
            for file in sorted(logdir.glob('*.log')):archive.write(file,'logs/'+file.name)
            for file in (cfg,tools/'build_config.opt',stack/'lib_linker.cmd',Path(__file__)):
                archive.write(file,'build/'+file.name)
        manifest['artifact_sha256']={name:hashlib.sha256((dest/name).read_bytes()).hexdigest() for name in ('firmware.out','firmware.hex','firmware.bin','firmware.map','link-info.xml','build-evidence.zip')}
        (dest/'manifest.json').write_text(json.dumps(manifest,indent=2),encoding='utf-8')
        print('COMPLETE full source BLE build:',dest,manifest['sha256'],flush=True)
    finally:
        (stage/'build-manifest.json').write_text(json.dumps(manifest,indent=2),encoding='utf-8')
        status=FW/'build';status.mkdir(exist_ok=True)
        shutil.copy2(stage/'build-manifest.json',status/('ti-cgt-'+a.panel+('-clock' if a.standalone else '-experimental' if a.m3_experimental else '')+'.json'))
if __name__=='__main__':main()
