"""Finite NFC interface probe, using RAM and five candidate pins only."""
import argparse
import itertools
import json
import struct
import time
from project_paths import PROJECT_ROOT
from cjtag_diagnose import Probe
from cjtag_target import Tap, RawDap
from cjtag_flash import read_bytes

BASE=0x20002000
PINS=(4,5,6,13,16)
ROOT=PROJECT_ROOT/'target-firmware/nfc-research'

class Mailbox:
    def __init__(self,dap):self.dap=dap
    def call(self,op,payload=b'',size=64):
        if payload:self.dap.write_bytes(BASE+32,payload)
        self.dap.write32(BASE+8,len(payload))
        self.dap.write32(BASE+4,op)
        until=time.monotonic()+10
        while time.monotonic()<until:
            h=self.dap.read_words(BASE,8)
            if h[1]==0:
                if h[3]:raise RuntimeError(f'NFC RAM error: {h}')
                return h,read_bytes(self.dap,BASE+32,size)
            time.sleep(.01)
        raise RuntimeError('NFC SRAM timeout')

def main():
    ap=argparse.ArgumentParser(description=__doc__)
    ap.add_argument('--stage',choices=('baseline','i2c','spi','confirm','capture'),default='baseline')
    ap.add_argument('--enable-low',action='store_true',help='test an unused candidate as active-low enable')
    a=ap.parse_args()
    report={'enable_low':a.enable_low,'stage':a.stage,'candidate_pins':list(PINS),'flash_modified':False,'nfc_storage_written':False,'samples':[]}
    with Probe() as p:
        p.idle();p.ok([0x11,*int(100000).to_bytes(4,'little')]);p.ok([0x15,1,6])
        if p.command([2,3])!=b'\x03':raise RuntimeError('cJTAG rejected')
        t=Tap(p);ident=t.scan(False,32);print('ICEPick',hex(ident),flush=True)
        if ident&0xfffffff!=0xb99a02f:raise RuntimeError('Target not identified')
        t.connect_icepick();t.select_cpu();t.scan(True,10,0x3fe)
        if t.scan(False,33)&0xffffffff!=0x4ba00477:raise RuntimeError('CPU DAP not identified')
        d=RawDap(t);d.power_up();d.halt();p.ok([0x11,*int(1000000).to_bytes(4,'little')])
        m=Mailbox(d)
        try:
            reference=(PROJECT_ROOT/'target-firmware/prebuilt_4IN2/ble5_simple_peripheral_cc2640r2lp_app_FlashROM_StackLibrary.bin').read_bytes()
            if read_bytes(d,0,64)!=reference[:64]:raise RuntimeError('Unexpected target Flash vectors')
            report['ioc_before']={str(pin):hex(d.read32(0x40081000+4*pin)) for pin in PINS}
            d.write32(0x40082138,1)
            until=time.monotonic()+2
            while not d.read32(0x4008214c)&1:
                if time.monotonic()>until:raise RuntimeError('GPIO domain unavailable')
            d.write32(0x40082048,d.read32(0x40082048)|1);d.write32(0x40082028,1)
            code=(ROOT/'ram_nfc_probe.bin').read_bytes();d.write_bytes(0x20000000,code)
            if read_bytes(d,0x20000000,len(code))!=code:raise RuntimeError('SRAM code mismatch')
            d.write32(BASE,0);d.run(0x20000000,0x20004f00);time.sleep(.05)
            if d.read32(BASE)!=0x4e464331:raise RuntimeError('SRAM program not ready')
            h,data=m.call(1,size=12)
            report['baseline']={label:hex(value) for label,value in zip(('floating','pull_up','pull_down'),struct.unpack('<3I',data))}
            print('Baseline',report['baseline'],flush=True)
            if a.stage=='capture':
                for index in range(5):
                    h,data=m.call(5,size=64)
                    r={'regs2_14':data[2:15].hex(),'count':data[16],'frame':data[32:32+data[16]].hex(),'dio13':(h[6]>>13)&1}
                    report['samples'].append(r)
                    print('CAPTURE',index,r,flush=True)
                    time.sleep(.25)
            elif a.stage=='confirm':
                for index in range(12):
                    h,data=m.call(3,bytes([4,6,5,16,255]),size=64)
                    r={'cs':4,'clk':6,'mosi':5,'miso':16,'regs':data[16:24].hex(),'repeat':data[24:32].hex(),'eeprom_3a0_3bf':data[32:64].hex(),'gpio_inputs':hex(h[6]),'dio13':(h[6]>>13)&1}
                    report['samples'].append(r)
                    print('CONFIRM',index,r,flush=True)
                    time.sleep(.5)
            elif a.stage=='i2c':
                pairs=[(scl,sda,en) for scl,sda in itertools.permutations(PINS,2) for en in (tuple(pin for pin in PINS if pin not in (scl,sda)) if a.enable_low else (255,))]
                for scl,sda,en in pairs:
                    h,data=m.call(2,bytes([scl,sda,en]),size=136)
                    hits=[addr for addr in range(8,120) if data[16+addr]==1]
                    r={'enable_low':en,'scl':scl,'sda':sda,'idle':data[2],'acks':hits,'stuck_clock':sum(v==2 for v in data[24:136])}
                    report['samples'].append(r)
                    print('I2C',r,flush=True)
            elif a.stage=='spi':
                for index,(cs,clk,mosi,miso) in enumerate(itertools.permutations(PINS,4)):
                    en=next(pin for pin in PINS if pin not in (cs,clk,mosi,miso)) if a.enable_low else 255
                    h,data=m.call(3,bytes([cs,clk,mosi,miso,en]),size=64)
                    first,repeat=data[16:24],data[24:32]
                    ee=data[32:64]
                    candidate=len(set(first+ee))>=3 and first[1:]==repeat[1:] and ee[:4]==bytes.fromhex('44000420') and ee[16:18]==bytes.fromhex('0572')
                    r={'enable_low':en,'cs':cs,'clk':clk,'mosi':mosi,'miso':miso,'regs':first.hex(),'repeat':repeat.hex(),'eeprom_3a0_3bf':ee.hex(),'candidate':candidate}
                    report['samples'].append(r)
                    if candidate or index%20==0:print('SPI',index,r,flush=True)
                print('SPI candidates',[r for r in report['samples'] if r['candidate']],flush=True)
        finally:
            try:m.call(4,size=0)
            except Exception:pass
            try:
                d.halt();d.write32(0xe000edfc,0);d.write32(0xe000ed0c,0x05fa0004)
                report['reset_to_ble']=True
            except Exception as e:
                report['reset_error']=str(e)
            (ROOT/f'blind-{a.stage}{"-enable-low" if a.enable_low else ""}-20261213.json').write_text(json.dumps(report,indent=2),encoding='utf-8')
            print('Restored original BLE firmware; report saved',flush=True)

if __name__=='__main__':main()
