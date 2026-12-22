"""M3 lab client. Status is read-only, each explicit action is sent once."""
import argparse, asyncio, datetime, struct, sys, time
from pathlib import Path
sys.path.insert(0,str(Path(__file__).resolve().parent.parent/'cc2640/target-firmware/python-deps'))
from bleak import BleakClient,BleakScanner
ops={'status':0x46,'probe':0x47,'base':0x48,'blocks':0x49,'step':0x4a,'auto':0x4b,'sync':0x41,'restore':0x45}
parser=argparse.ArgumentParser()
parser.add_argument('action',choices=ops)
parser.add_argument('--layout',type=int,choices=(100,153))
parser.add_argument('--frames',type=int,choices=range(3,17),default=8)
parser.add_argument('--address',required=True,help='Target clock BLE MAC address, e.g. AA:BB:CC:DD:EE:FF')
args=parser.parse_args()
epoch=datetime.datetime(2000,1,1)
async def main():
    op=ops[args.action]
    if op>=0x49 and args.layout is None: parser.error('select --layout')
    dev=None
    for _ in range(3):
        dev=await BleakScanner.find_device_by_address(args.address,timeout=10)
        if dev: break
    if not dev or dev.name!='M3-CLK-'+args.address.replace(':','')[-6:].upper():
        raise RuntimeError(f'No matching clock: {dev}')
    q=asyncio.Queue()
    async with BleakClient(dev,timeout=25) as client:
        ch=client.services.get_characteristic('f000fff1-0451-4000-b000-000000000000')
        await client.start_notify(ch,lambda _,v:q.put_nowait(bytes(v)))
        async def ask(packet):
            await client.write_gatt_char(ch,packet,response=False)
            v=await asyncio.wait_for(q.get(),78)
            if len(v)!=20 or v[0]!=packet[0] or v[1] or v[17:]!=b'M3C': raise RuntimeError(v.hex())
            return v
        async def status():
            v=await ask(b'\x46')
            print(datetime.datetime.now(), 'probe',v[4:9].hex(' '),'temp',int.from_bytes(v[9:10],'little',signed=True),
                  'busy_ms',int.from_bytes(v[10:12],'little'),'last',hex(v[12]),'failed',v[13])
            v=await ask(b'\x40')
            sec,gen,m=struct.unpack_from('<III',v,4)
            print('flags',v[3],'time',epoch+datetime.timedelta(seconds=sec) if sec!=0xffffffff else None,
                  'frame',epoch+datetime.timedelta(minutes=m) if v[3]&1 and m!=0xffffffff else None)
        await status()
        if op==0x46:return
        packet=bytes([op])
        if op==0x41: packet+=struct.pack('<I',int((datetime.datetime.now()-epoch).total_seconds()))
        elif op>=0x47: packet+=b'M3'+bytes([args.layout or 0,args.frames])
        print('sending once',packet.hex(),flush=True)
        await ask(packet)
        await asyncio.sleep(.4)
        await status()
asyncio.run(main())
