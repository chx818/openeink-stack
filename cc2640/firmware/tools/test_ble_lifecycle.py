"""Live BLE discovery/reconnect qualification. Never sends screen refresh commands."""
import argparse,asyncio,json,struct,sys,time
from pathlib import Path
from datetime import datetime,timezone
FW=Path(__file__).resolve().parents[1]
sys.path.insert(0,str(FW.parent/'target-firmware/python-deps'))
from bleak import BleakClient,BleakScanner
CHAR='f000fff1-0451-4000-b000-000000000000'
async def main():
    p=argparse.ArgumentParser(description=__doc__);p.add_argument('--address',required=True,help='Target BLE MAC address, e.g. AA:BB:CC:DD:EE:FF')
    p.add_argument('--seconds',type=int,default=90);p.add_argument('--cycles',type=int,default=5)
    p.add_argument('--output',type=Path,required=True);a=p.parse_args()
    start=time.monotonic();events=[];devices={};windows=[];cycles=[]
    def received(dev,adv):
        if dev.address.upper()==a.address.upper():
            devices['target']=dev;events.append({'time':time.monotonic()-start,'rssi':adv.rssi,'name':adv.local_name,'uuids':adv.service_uuids})
    report={'utc':datetime.now(timezone.utc).isoformat(),'address':a.address,'pass':False,'windows':windows,'cycles':cycles,'events':events,'screen_commands_sent':0}
    try:
        async with BleakScanner(received):
            for elapsed in range(0,a.seconds,10):
                before=len(events);await asyncio.sleep(min(10,a.seconds-elapsed));n=len(events)-before
                windows.append({'elapsed_seconds':round(time.monotonic()-start,2),'advertising_events':n})
                print('SCAN',windows[-1],flush=True)
            if not events:raise RuntimeError('No target advertisements received')
        for cycle in range(a.cycles):
            discover_start=time.monotonic();dev=await BleakScanner.find_device_by_address(a.address,timeout=15)
            if not dev:raise RuntimeError(f'Not rediscovered for cycle{cycle}')
            q=asyncio.Queue();responses=[]
            async with BleakClient(dev,timeout=20) as c:
                await c.start_notify(CHAR,lambda sender,data:q.put_nowait(bytes(data)))
                for opcode in (0x30,0x31,0x36):
                    await c.write_gatt_char(CHAR,bytes([opcode]),response=False)
                    answer=await asyncio.wait_for(q.get(),5)
                    if len(answer)!=20 or answer[:2]!=bytes([opcode,0]):raise RuntimeError(f'Invalid reply{answer.hex()}')
                    responses.append(answer.hex())
                diag=bytes.fromhex(responses[-1]);loops,restarts,connections,drops=struct.unpack_from('<4I',diag,4)
            await asyncio.sleep(1)
            reappear=time.monotonic();found=await BleakScanner.find_device_by_address(a.address,timeout=15)
            if not found:raise RuntimeError(f'Advertising did not resume after cycle{cycle}')
            cycles.append({'cycle':cycle,'total_seconds':round(time.monotonic()-discover_start,3),'rediscover_after_disconnect_seconds':round(time.monotonic()-reappear,3),'loops':loops,'advertising_enables':restarts,'connections':connections,'response_drops':drops,'replies':responses})
            print('CONNECT',cycles[-1],flush=True)
        report['pass']=all(w['advertising_events'] for w in windows) and len(cycles)==a.cycles
        if not report['pass']:raise RuntimeError('One or more discovery windows empty')
    finally:
        report['duration_seconds']=time.monotonic()-start;a.output.parent.mkdir(parents=True,exist_ok=True)
        a.output.write_text(json.dumps(report,indent=2),encoding='utf-8')
    print('BLE QUALIFICATION PASS',flush=True)
if __name__=='__main__':asyncio.run(main())
