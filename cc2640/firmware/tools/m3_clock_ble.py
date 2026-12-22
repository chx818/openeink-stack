"""Query or synchronize one standalone M3 clock using its factory BLE address."""
import argparse
import asyncio
from datetime import datetime, timedelta
import struct
from eink_client import SERVICE, CHAR
from bleak import BleakClient, BleakScanner

EPOCH = datetime(2000, 1, 1)

async def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--address', required=True)
    parser.add_argument('--sync', action='store_true')
    args = parser.parse_args()
    device = await BleakScanner.find_device_by_address(args.address, timeout=25)
    if not device:
        raise RuntimeError('Clock not advertising at the requested address')
    print(device, flush=True)
    queue = asyncio.Queue()
    async with BleakClient(device, timeout=30, services=[SERVICE]) as client:
        char = client.services.get_characteristic(CHAR)
        if not char or char.service_uuid != SERVICE:
            raise RuntimeError('Missing M3 characteristic')
        await client.start_notify(char, lambda sender, data: queue.put_nowait(bytes(data)))
        async def request(op):
            packet = bytes([op])
            if op == 0x41:
                packet += struct.pack('<I', int((datetime.now()-EPOCH).total_seconds()))
            await client.write_gatt_char(char, packet, response=False)
            data = await asyncio.wait_for(queue.get(), 55)
            if len(data)!=20 or data[:3]!=bytes([op,0,1]) or data[17:]!=b'M3C':
                raise RuntimeError('Unexpected response '+data.hex())
            seconds,generation,shown = struct.unpack_from('<III',data,4)
            current = EPOCH + timedelta(seconds=seconds) if seconds!=0xffffffff else None
            display = EPOCH + timedelta(minutes=shown) if data[3]&1 and shown!=0xffffffff else None
            print(f'{datetime.now()} clock={current} displayed={display} flags={data[3]} generation={generation}',flush=True)
            return data[3], current, display
        await request(0x40)
        if args.sync:
            await request(0x41)
            flags,current,display = await request(0x40)
            if flags&2 or not current or current.replace(second=0)!=display:
                raise RuntimeError('Display update not confirmed')

if __name__=='__main__':
    asyncio.run(main())
