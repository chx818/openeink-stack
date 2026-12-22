"""Prepare separate IAR projects without editing the original source tree."""
import argparse
import json
import shutil
from pathlib import Path
import xml.etree.ElementTree as ET

FW=Path(__file__).resolve().parents[1]
WORK=FW.parent
UPSTREAM=WORK/'target-firmware/ihopebleepd'
PROJECT='5.14_advance_peripheral_uarttrans'

def prepare(panel,output,m3_experimental=False):
    output=output.resolve()
    output.mkdir(parents=True,exist_ok=True)
    # Copy only the small project and board definitions; no SDK vendoring.
    source=UPSTREAM/PROJECT
    target=output/PROJECT
    shutil.copytree(source,target,dirs_exist_ok=True,ignore=shutil.ignore_patterns('Exe','Obj','List','Browse','settings','*.dep'))
    shutil.copytree(WORK/'target-firmware/cc2640BleEpd/target',output/'target',dirs_exist_ok=True)
    app=target/'src/app'
    dest=app/'eink'
    for part in ('include','src','ports'):
        shutil.copytree(FW/part,dest/part,dirs_exist_ok=True)
    # Existing declarations remain. Our task is compiled instead of task_epd.c.
    tree=ET.parse(target/'tirtos/iar/app/cc2640r2lp_app.ewp')
    root=tree.getroot()
    removed=[]
    for group in root.iter('group'):
        for file in list(group.findall('file')):
            name=file.findtext('name','').replace('\\','/')
            if name.endswith(('/task_epd.c','/epd2in13.c')):
                group.remove(file);removed.append(name)
    if len(removed)!=2:raise RuntimeError(f'Expected old task+driver, got {removed}')
    for option in root.iter('option'):
        if option.findtext('name')=='CCDefines':
            for state in list(option.findall('state')):
                if state.text=='SIZE_4IN2':option.remove(state)
            if panel=='xl3n':ET.SubElement(option,'state').text='SIZE_4IN2'
            if panel=='m3' and m3_experimental:ET.SubElement(option,'state').text='EINK_M3_PARTIAL_EXPERIMENT'
        if option.findtext('name')=='CCIncludePath2':
            ET.SubElement(option,'state').text=r'$PROJ_DIR$\..\..\..\src\app\eink\include'
    group=ET.SubElement(root,'group');ET.SubElement(group,'name').text='Eink protocol v1'
    for file in ('src/eink.c','src/eink_panel.c','ports/ti_epd_port.c','ports/task_epd_v1.c'):
        node=ET.SubElement(group,'file')
        ET.SubElement(node,'name').text=('$PROJ_DIR$/../../../src/app/eink/'+file).replace('/',chr(92))
    # No shared test identity in source-level builds.
    ble=app/'peripheral_uarttrans.c'
    if 'HCI_EXT_SetBDADDRCmd(bdAddress)' in ble.read_text(encoding='utf-8'):
        raise RuntimeError('Source still overrides factory BLE address')
    out=target/f'tirtos/iar/app/eink_{panel}.ewp'
    ET.indent(tree,space='    ');tree.write(out,encoding='utf-8',xml_declaration=True)
    metadata={'panel':panel,'project':str(out),'stack_project':str(target/'tirtos/iar/stack/cc2640r2lp_stack.ewp'),
      'full_firmware_linked':False,'partial_available':panel=='xl3n' or m3_experimental,'m3_experimental':m3_experimental,'m3_partial':'unqualified experimental candidate' if m3_experimental else 'disabled, needs separate waveform qualification',
      'original_tree_modified':False,'sdk_required':'TI SimpleLink CC2640R2 SDK 1.40.00.45','compiler_required':'IAR EWARM (upstream uses 8.11)'}
    (output/'integration.json').write_text(json.dumps(metadata,indent=2),encoding='utf-8')
    return metadata

def main():
    p=argparse.ArgumentParser(description=__doc__);p.add_argument('--panel',choices=('m3','xl3n'),required=True)
    p.add_argument('--output',type=Path)
    p.add_argument('--m3-experimental',action='store_true',help='bench only; not panel-qualified')
    a=p.parse_args()
    print(json.dumps(prepare(a.panel,a.output or FW/'build'/('ti_'+a.panel+('_experimental' if a.m3_experimental else '')),a.m3_experimental),indent=2))
if __name__=='__main__':main()
