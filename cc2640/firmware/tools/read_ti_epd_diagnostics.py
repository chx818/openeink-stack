"""Read BUSY timings and optionally select bounded experimental pulse count in SRAM. No Flash writes."""
import argparse,json,re,sys
from pathlib import Path
from datetime import datetime,timezone
FW=Path(__file__).resolve().parents[1];ROOT=FW.parent
sys.path.insert(0,str(ROOT));sys.path.insert(0,str(ROOT/'target-firmware/python-deps'))
from cjtag_diagnose import Probe
from cjtag_target import Tap,RawDap
from cjtag_flash import read_bytes

def main():
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--build',type=Path,default=FW/'dist/m3-experimental')
    parser.add_argument('--address',required=True,help='Expected target factory BLE MAC, e.g. AA:BB:CC:DD:EE:FF')
    parser.add_argument('--output',type=Path,required=True)
    parser.add_argument('--pulse-frames',type=int,choices=(4,6,8),help='bench M3 only: change volatile RAM setting; resets to8 at reboot')
    parser.add_argument('--partial-vcom',choices=('reference-zero','previous-5a'),help='bench M3 only: select partial VCOM0 or0x5A in SRAM; no source voltage changes')
    args=parser.parse_args();mapping=(args.build/'firmware.map').read_text()
    def symbol(name):
        m=re.search(r'^([0-9a-f]+)\s+'+name+r'\s*$',mapping,re.M)
        if not m:raise RuntimeError('Missing map symbol '+name)
        return int(m[1],16)
    addresses={name:symbol(name) for name in ('ti_epd_diagnostics','ti_epd_wait_records')}
    with Probe() as probe:
        probe.ok([0x11,*int(1000000).to_bytes(4,'little')]);probe.ok([0x15,1,6])
        if probe.command([2,3])!=b'\x03':raise RuntimeError('cJTAG rejected')
        tap=Tap(probe)
        if tap.scan(False,32)&0x0fffffff!=0x0b99a02f:raise RuntimeError('Wrong ICEPick')
        tap.connect_icepick();tap.select_cpu();tap.scan(True,10,0x3fe)
        if tap.scan(False,33)&0xffffffff!=0x4ba00477:raise RuntimeError('Wrong CPU DAP')
        dap=RawDap(tap);dap.power_up();was_halted=bool(dap.read32(0xe000edf0)&(1<<17));dap.halt()
        try:
            factory=read_bytes(dap,0x500012e8,8)[:6][::-1].hex(':').upper()
            if factory!=args.address.upper():raise RuntimeError('Wrong target '+factory)
            if read_bytes(dap,0,64)!=(args.build/'firmware.bin').read_bytes()[:64]:raise RuntimeError('Live vectors differ from build')
            pulse_address=symbol('eink_m3_pulse_frames')
            previous_pulse=dap.read32(pulse_address)
            if previous_pulse not in (4,6,8):raise RuntimeError('Experimental pulse setting corrupt')
            vcom_address=symbol('eink_m3_partial_vcom');previous_vcom=dap.read32(vcom_address)
            if previous_vcom not in (0,0x5A):raise RuntimeError('Experimental VCOM setting corrupt')
            if args.pulse_frames is not None:
                dap.write32(pulse_address,args.pulse_frames)
                if dap.read32(pulse_address)!=args.pulse_frames:raise RuntimeError('SRAM pulse setting readback differs')
            if args.partial_vcom is not None:
                vcom=0 if args.partial_vcom=='reference-zero' else 0x5A
                dap.write32(vcom_address,vcom)
                if dap.read32(vcom_address)!=vcom:raise RuntimeError('SRAM VCOM setting readback differs')
            def words(name,n):
                data=read_bytes(dap,addresses[name],n*4)
                return [int.from_bytes(data[i:i+4],'little') for i in range(0,len(data),4)]
            counts=words('ti_epd_diagnostics',5);raw=words('ti_epd_wait_records',48);records=[]
            for sequence in range(max(0,counts[0]-16),counts[0]):
                slot=(sequence%16)*3;duration,high,limit=raw[slot:slot+3]
                records.append(dict(sequence=sequence,milliseconds=duration,busy_high_polls=high,timeout_ms=limit))
            report=dict(utc=datetime.now(timezone.utc).isoformat(),factory_address=factory,wait_count=counts[0],wait_failures=counts[3],records=records,flash_modified=False,previous_pulse_frames=previous_pulse,pulse_frames=dap.read32(pulse_address),previous_partial_vcom=previous_vcom,partial_vcom=dap.read32(vcom_address),ram_setting_changed=args.pulse_frames is not None or args.partial_vcom is not None)
        finally:
            if not was_halted:dap.write32(0xe000edf0,0xa05f0001)
    args.output.parent.mkdir(parents=True,exist_ok=True);args.output.write_text(json.dumps(report,indent=2),encoding='utf-8');print(json.dumps(report,indent=2))
if __name__=='__main__':main()
