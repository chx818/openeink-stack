"""Temporary 50s read-only Type4 NFC service; restores original BLE Flash."""
import argparse,json,struct,time
from project_paths import PROJECT_ROOT
from cjtag_diagnose import Probe
from cjtag_target import Tap,RawDap
from cjtag_flash import read_bytes
ROOT=PROJECT_ROOT/'target-firmware/nfc-research'
BASE=0x20002000

def main():
 ap=argparse.ArgumentParser(description=__doc__);ap.add_argument('--seconds',type=int,default=50);a=ap.parse_args()
 if not 5<=a.seconds<=50:ap.error('seconds must be 5..50')
 report={'flash_written':False,'eeprom_written':False,'events':[],'read_only_ndef':'XL3N RAM NFC TEST'}
 with Probe() as p:
  p.idle();p.ok([0x11,*int(100000).to_bytes(4,'little')]);p.ok([0x15,1,6]);p.command([2,3]);t=Tap(p)
  ident=t.scan(False,32);print('ICEPick',hex(ident),flush=True)
  if ident&0xfffffff!=0xb99a02f:raise RuntimeError('No target response')
  t.connect_icepick();t.select_cpu();t.scan(True,10,0x3fe)
  if t.scan(False,33)&0xffffffff!=0x4ba00477:raise RuntimeError('No DAP')
  d=RawDap(t);d.power_up();d.halt();p.ok([0x11,*int(1000000).to_bytes(4,'little')])
  try:
   d.write32(0x40082138,1)
   until=time.monotonic()+2
   while not d.read32(0x4008214c)&1:
    if time.monotonic()>until:raise RuntimeError('No GPIO power')
   d.write32(0x40082048,d.read32(0x40082048)|1);d.write32(0x40082028,1)
   code=(ROOT/'ram_nfc_t4t.bin').read_bytes();d.write_bytes(0x20000000,code)
   if read_bytes(d,0x20000000,len(code))!=code:raise RuntimeError('RAM mismatch')
   d.write32(BASE,0);d.run(0x20000000,0x20004f00);time.sleep(.05)
   if d.read32(BASE)!=0x4e465434:raise RuntimeError('NFC RAM service not running')
   print('NFC RAM service ACTIVE: lift phone then tap with TagInfo; read only; 50 second window',flush=True)
   until=time.monotonic()+a.seconds;last=0
   while time.monotonic()<until:
    h=d.read_words(BASE,10)
    total=h[2]+h[3]
    for seq in range(max(last+1,total-31),total+1):
     data=read_bytes(d,BASE+64+((seq-1)&31)*48,48)
     number,kind,length=struct.unpack_from('<3I',data)
     if number!=seq:continue
     evt={'seq':seq,'kind':'RX' if kind==1 else 'TX','data':data[12:12+min(length,32)].hex(),'flags':hex(struct.unpack_from('<I',data,44)[0])}
     report['events'].append(evt);print(evt,flush=True)
    last=total
    print('status RX',h[2],'TX',h[3],'CRC errors',h[4],'RF',hex(h[6]),flush=True)
    if h[1]==2:break
    time.sleep(2)
   d.write32(BASE+28,1);time.sleep(.03)
   report['final_header']=d.read_words(BASE,10)
  finally:
   d.halt();d.write32(0xe000edfc,0);d.write32(0xe000ed0c,0x05fa0004)
   report['restored_ble']=True
   (ROOT/'type4-ram-session-20261213.json').write_text(json.dumps(report,indent=2),encoding='utf-8')
   print('NFC RAM service stopped; restored original BLE firmware; EEPROM unchanged',flush=True)

if __name__=='__main__':main()
