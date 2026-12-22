"""Protocol v1 BLE client; never sends legacy image commands as fallback."""
import argparse,asyncio,json,secrets,struct,sys,time
from dataclasses import asdict
from datetime import datetime,timezone
from pathlib import Path
FW=Path(__file__).resolve().parents[1]
sys.path.insert(0,str(FW));sys.path.insert(0,str(FW.parent/'target-firmware/python-deps'))
from host.wire import Frame,Capabilities,packets,check_reply,crc,CAPS,STATUS,BEGIN,DATA,COMMIT,ABORT
SERVICE='f000fff0-0451-4000-b000-000000000000';CHAR='f000fff1-0451-4000-b000-000000000000'
async def main():
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument('action',choices=('caps','full','partial','led'))
    p.add_argument('--address',required=True)
    p.add_argument('--frame',type=Path)
    p.add_argument('--baseline',type=Path,help='previous acknowledged frame JSON for THIS device/revision')
    p.add_argument('--save-baseline',type=Path)
    p.add_argument('--allow-experimental',action='store_true')
    p.add_argument('--flash',action='store_true',help='stage this frame in XL3N SPI NOR')
    p.add_argument('--off',action='store_true',help='turn off the XL3N blue LED early')
    p.add_argument('--report',type=Path,help='save acknowledged protocol/timing evidence (physical appearance still needs observation)')
    p.add_argument('--cached-services',action='store_true',help='use cached Windows GATT discovery')
    a=p.parse_args()
    if a.action in ('full','partial') and (not a.frame or not a.save_baseline):p.error('full/partial need --frame and --save-baseline')
    if a.action=='partial' and not a.baseline:p.error('partial needs --baseline')
    if a.off and a.action!='led':p.error('--off requires the led action')
    if a.flash and a.action not in ('full','partial'):p.error('--flash requires full or partial')
    from bleak import BleakClient,BleakScanner
    dev=await BleakScanner.find_device_by_address(a.address,timeout=15)
    if dev is None:raise RuntimeError('Specified device not advertising')
    queue=asyncio.Queue()
    options = {'winrt': {'use_cached_services': True}} if a.cached_services else {}
    async with BleakClient(dev,timeout=30,services=[SERVICE],**options) as c:
        char=c.services.get_characteristic(CHAR)
        if char is None or char.service_uuid!=SERVICE:raise RuntimeError('EPD service absent')
        await c.start_notify(char,lambda sender,data:queue.put_nowait(bytes(data)))
        timings=[]
        async def command(q,timeout=10,match=None):
            started=time.perf_counter()
            await c.write_gatt_char(char,q,response='write' in char.properties)
            deadline=started+timeout
            while True:
                r=await asyncio.wait_for(queue.get(),max(0,deadline-time.perf_counter()))
                if len(r)<2 or r[0]!=q[0]:continue
                if match and not r[1] and not match(r):continue
                break
            timings.append({'opcode':q[0],'request_bytes':len(q),'seconds':time.perf_counter()-started,'reply':r.hex()})
            # Old firmware uses FD; make absence of v1 capability explicit.
            if q[0]==CAPS and (len(r)!=20 or r[:2]!=bytes([CAPS,0])):
                raise RuntimeError('Installed firmware lacks protocol v1; no partial command sent')
            return check_reply(r,q[0])
        if a.action=='led':
            led_on=int(not a.off)
            reply=await command(bytes([0x37,led_on]))
            if reply!=bytes([0x37,0,led_on]):raise RuntimeError('Unexpected LED acknowledgement')
            print('LED pulse acknowledged (3 seconds)' if led_on else 'LED off acknowledged')
            return
        caps=Capabilities.parse(await command(bytes([CAPS])))
        status=await command(bytes([STATUS]));print(caps);print('status',status.hex())
        if a.action=='caps':return
        if a.flash and not caps.flash_staging:raise RuntimeError('Connected tag does not offer Flash staging')
        new=Frame.load(a.frame)
        if (new.width,new.height)!=(caps.width,caps.height):raise ValueError('Device/frame geometry mismatch')
        if status[2]:raise RuntimeError('Device has active transaction; explicitly abort/resolve first')
        old=None
        if a.action=='partial':
            if not caps.partial:raise RuntimeError('Partial is disabled for this panel (M3 not qualified)')
            if caps.flags&2 and not a.allow_experimental:raise RuntimeError('Explicit --allow-experimental required for measured experimental waveform')
            metadata=json.loads(a.baseline.read_text(encoding='utf-8'))
            if metadata.get('address','').upper()!=a.address.upper() or metadata.get('revision')!=caps.revision:
                raise ValueError('Baseline belongs to another device/revision')
            old=Frame.load(a.baseline)
            if not caps.known or caps.bw_crc!=crc(old.bw) or struct.unpack_from('<I',status,8)[0]!=crc(old.red):raise ValueError('Device baseline invalid/different; send an explicit full frame')
        max_write=c.mtu_size-3
        if 'write' not in char.properties:max_write=min(max_write,char.max_write_without_response_size)
        block=min(caps.block,(max_write-6)//(3 if old else 2))
        if block<1:raise RuntimeError('MTU too small')
        last_commit=struct.unpack_from('<H',status,18)[0]
        txid=secrets.randbelow(65535)+1
        while txid==last_commit:txid=secrets.randbelow(65535)+1
        try:
            for index,q in enumerate(packets(new,revision=caps.revision,txid=txid,block=block,old=old,flash=a.flash)):
                if q[0]==COMMIT:
                    commit_timeout = 85 if a.flash else 75 if caps.panel == 2 and old is None else 40
                    try:reply=await command(q,commit_timeout)
                    except asyncio.TimeoutError:
                        recovered=await command(bytes([STATUS]))
                        if recovered[2] or struct.unpack_from('<H',recovered,18)[0]!=txid or struct.unpack_from('<I',recovered,4)[0]!=caps.revision+1:raise
                        reply=bytes([COMMIT,0])+struct.pack('<I',caps.revision+1)
                    if len(reply)!=6 or struct.unpack_from('<I',reply,2)[0]!=caps.revision+1:raise RuntimeError('Commit revision mismatch')
                else:
                    expected=0 if q[0]==BEGIN else struct.unpack_from('<H',q,3)[0]+q[5]
                    def matches(reply):
                        return len(reply)==8 and struct.unpack_from('<HH',reply,2)==(txid,expected)
                    if q[0]==DATA:
                        try:reply=await command(q,2,match=matches)
                        except TimeoutError:
                            # Firmware acknowledges an identical repeat of the last DATA block.
                            reply=await command(q,match=matches)
                    else:
                        reply=await command(q,match=matches)
                if index%100==0:print('acknowledged packets',index,flush=True)
        except BaseException:
            try:await command(struct.pack('<BH',ABORT,txid),2)
            except Exception:pass
            raise
        new.save(a.save_baseline,address=a.address,revision=caps.revision+1)
        commit_times=[item['seconds'] for item in timings if item['opcode']==COMMIT]
        print('Commit acknowledgement seconds:',commit_times,flush=True)
        if a.report:
            report={'utc':datetime.now(timezone.utc).isoformat(),'address':a.address,'action':a.action,'flash_staging':a.flash,'capabilities_before':asdict(caps),'txid':txid,'revision_after':caps.revision+1,'bw_crc':crc(new.bw),'red_crc':crc(new.red),'block':block,'mtu':c.mtu_size,'commit_ack_seconds':commit_times,'commands':timings,'physical_appearance_confirmed':False}
            a.report.parent.mkdir(parents=True,exist_ok=True)
            a.report.write_text(json.dumps(report,indent=2),encoding='utf-8')
        print('Refresh completion acknowledged; baseline saved. Observe actual panel.')
if __name__=='__main__':asyncio.run(main())
