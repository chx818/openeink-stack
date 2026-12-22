"""Snapshot suspected NFC-related MCU pins; no NFC bus/EEPROM transactions."""
import json
import time
from project_paths import PROJECT_ROOT
from cjtag_diagnose import Probe
from cjtag_target import Tap, RawDap

with Probe() as p:
    p.idle()
    p.ok([0x11,*int(100000).to_bytes(4,"little")])
    p.ok([0x15,1,6])
    if p.command([2,3])!=b"\x03": raise RuntimeError("cJTAG rejected")
    t=Tap(p)
    ident=t.scan(False,32)
    print("ICEPick",hex(ident),flush=True)
    if ident&0x0fffffff!=0x0b99a02f: raise RuntimeError("No valid target response")
    t.connect_icepick();t.select_cpu();t.scan(True,10,0x3fe)
    if t.scan(False,33)&0xffffffff!=0x4ba00477: raise RuntimeError("No CPU DAP")
    d=RawDap(t);d.power_up();d.halt()
    try:
        report={"chip_id":hex(ident),"nfc_chip_identified":False,"nfc_bus_transactions":False}
        for name,a in (("power_control",0x4008212c),("power_status",0x40082140),
                       ("gpio_clock",0x40082048),("io_latch",0x4009400c)):
            report[name]=hex(d.read32(a))
        report["pins"]={}
        for pin in (0,1,4,5,6,7,13,14,16,17,21,24,25,26,27):
            v=d.read32(0x40081000+4*pin)
            report["pins"][str(pin)]={"ioc":hex(v),"port":v&0x3f,
                "pull":(v>>13)&3,"input":bool(v&(1<<29)),"iomode":(v>>24)&7}
        if int(report["power_status"],16)&4:
            report["gpio_input"]=hex(d.read32(0x400220c0))
            report["gpio_output"]=hex(d.read32(0x40022080))
            report["gpio_enable"]=hex(d.read32(0x400220d0))
        path=PROJECT_ROOT/"target-firmware/nfc-research/mcu-snapshot.json"
        path.parent.mkdir(parents=True,exist_ok=True)
        path.write_text(json.dumps(report,indent=2),encoding="utf-8")
        print(json.dumps(report,indent=2),flush=True)
    finally:
        d.write32(0xe000edfc,0)
        d.write32(0xe000ed0c,0x05fa0004)
        print("Reset to original BLE firmware; no Flash or NFC storage write",flush=True)
