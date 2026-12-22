"""Run from om6626. Pass target BLE MAC address as the first argument."""
import asyncio, sys
if not __debug__:
    raise RuntimeError("Run with assertions enabled")
from bleak import BleakScanner,BleakClient
async def main():
 addr=sys.argv[1] if len(sys.argv)>1 else input("Enter ZKC42V BLE MAC address: ").strip()
 d=await BleakScanner.find_device_by_address(addr,timeout=10)
 print(d)
 if not d:raise RuntimeError("No advertising")
 assert d.name=="ZKC42V-DD9BDD"
 async with BleakClient(d,timeout=18) as c:
  u='f000fff1-0451-4000-b000-000000000000'
  q=asyncio.Queue()
  await c.start_notify(u,lambda _,b:q.put_nowait(bytes(b)))
  async def send(p):
   await c.write_gatt_char(u,p,response=False)
   b=await asyncio.wait_for(q.get(),73)
   assert b[0]==p[0]
   return b
  import struct
  caps=await send(b'0')
  state=await send(b'1')
  diag=await send(b'F')
  print(caps.hex(),state.hex(),diag.hex(),c.mtu_size)
  assert diag[6:16]==b'ZKC42VM-NA'
  import sys,zlib,time
  from gateway42_vector import vector
  from PIL import Image
  def pixels(n):
   v=vector(n)
   im=Image.open(f'dist/gateway42-{n}.png')
   bw=im.getchannel('R').convert('1').transpose(Image.Transpose.FLIP_TOP_BOTTOM).tobytes()
   red=bytes(a^b for a,b in zip(bw,im.getchannel('G').convert('1').transpose(Image.Transpose.FLIP_TOP_BOTTOM).tobytes()))
   assert zlib.crc32(bw)==v['bw'] and zlib.crc32(red)==v['red']
   return bw,red
  rev=int.from_bytes(state[4:8],'little')
  print("sleep", (await send(b"G")).hex())
  if len(sys.argv)==2 and sys.argv[1]=='trim':
   reply=await send(b'I')
   if len(reply)!=4:raise RuntimeError('firmware lacks trim diagnostic')
   print('trim start',reply[1],'factory',reply[2],'live',reply[3])
   return
  if len(sys.argv)==1:return
  assert not state[2] and caps[4]==2
  if sys.argv[1]=='profiles':
   assert caps[5]&16
   def profile(id):
    return bytes([72,0,id])+b'Z42P'
   initial=await send(b'H')
   print('initial',initial)
   assert initial[1]==0 and initial[3:]==b'Z42P'
   try:
    for id in (0,1,3,2):
     response=await send(bytes([72,id]))
     print('set',id,response)
     assert response==profile(id)
     check=await send(b'H')
     assert check==profile(id)
     flags=(await send(b'0'))[5]
     assert (flags&1)==(id!=3)
    invalid=await send(bytes([72,4]))
    assert invalid[1]==2
    assert (await send(b'1'))==state
   finally:
    print('restored',await send(bytes([72,initial[2]])))
   return
  n=int(sys.argv[1])
  bw,red=pixels(n)
  partial=len(sys.argv)>2
  if partial:
   old,oldred=pixels(int(sys.argv[2]))
   assert oldred==red and caps[5]&5==5 and caps[16:]==struct.pack('<I',zlib.crc32(old)) and state[8:12]==struct.pack('<I',zlib.crc32(red))
  else:assert not rev
  tx=100+rev
  start=time.monotonic()
  begin=struct.pack('<BBHIII',50,partial,tx,rev,zlib.crc32(bw),zlib.crc32(red))
  response=await send(begin)
  assert response[1]==0,response
  size=min(64,(c.mtu_size-9)//(2+partial))
  for i in range(0,15000,size):
   k=min(size,15000-i)
   p=struct.pack('<BHHB',51,tx,i,k)+(old[i:i+k] if partial else b'')+bw[i:i+k]+red[i:i+k]
   a=await send(p)
   assert a[1]==0 and int.from_bytes(a[4:6],'little')==i+k,a
  commit=time.monotonic()
  print('transfer',commit-start,flush=True)
  cmd=struct.pack('<BH',52,tx)
  result=await send(cmd)
  print('commit',time.monotonic()-commit,result.hex())
  if result!=struct.pack('<BBI',52,0,rev+1):
   raise RuntimeError((result.hex(), (await send(b'F')).hex()))
  replay=await send(cmd)
  assert replay==result
  print((await send(b'0')).hex(),(await send(b'1')).hex(),(await send(b'F')).hex())
if __name__=="__main__":
 asyncio.run(main())

