import json,struct,sys,tempfile,unittest,subprocess
from pathlib import Path
sys.path.insert(0,str(Path(__file__).resolve().parents[1]))
from host.wire import *
class WireTests(unittest.TestCase):
 def test_geometry(self):
  for w,h in ((104,212),(400,300)):
   n=w//8*h;f=Frame(w,h,b'\xff'*n,bytes(n));self.assertEqual(len(f.bw),n)
  with self.assertRaises(ValueError):Frame(105,212,b'',b'')
 def test_stream_and_limits(self):
  old=Frame(16,2,bytes([255,255,0,0]),bytes([0,0,255,255]));new=old.rectangle(0,0,4,1,True)
  q=list(packets(new,revision=8,txid=42,block=4,old=old));self.assertEqual(len(q),3);self.assertEqual(len(q[0]),16);self.assertEqual(len(q[1]),18)
  self.assertEqual(q[1][6:],old.bw+new.bw+old.red)
  self.assertEqual(struct.unpack('<BBHIII',q[0]),(BEGIN,1,42,8,crc(new.bw),crc(new.red)))
  with self.assertRaises(ValueError):old.rectangle(0,1,1,1,False)
 def test_red_change(self):
  old=Frame(8,1,b'\xff',b'\0');new=Frame(8,1,b'\xff',b'\x80')
  with self.assertRaises(ValueError):list(packets(new,revision=1,txid=2,old=old))
 def test_caps(self):
  b=struct.pack('<BBBBBBHHBBII',CAPS,0,1,0,2,7,400,300,64,20,17,0x12345678)
  c=Capabilities.parse(b);self.assertTrue(c.known and c.partial);self.assertEqual(c.revision,17)
  self.assertFalse(c.gateway_controls_refresh)
  gateway=bytearray(b);gateway[11]=0
  self.assertTrue(Capabilities.parse(bytes(gateway)).gateway_controls_refresh)
  with self.assertRaises(ValueError):Capabilities.parse(bytes([CAPS,0xfd]))
 def test_serialization(self):
  f=Frame(8,1,b'\xff',b'\0')
  with tempfile.TemporaryDirectory() as p:
   name=Path(p)/'f.json';f.save(name,address='A',revision=4);self.assertEqual(Frame.load(name),f)
 def test_crc(self):self.assertEqual(crc(b'123456789'),0xCBF43926)

class CrossLanguageTests(unittest.TestCase):
 def test_native_protocol_transactions(self):
  fw=Path(__file__).resolve().parents[1]
  for label,w,h in (('m3',104,212),('xl3n',400,300)):
   with self.subTest(panel=label):
    n=w//8*h;bw=bytes([255])*n;red=bytes(n);old=Frame(w,h,bw,red);new=old.rectangle(8,8,16,16,True)
    stream=[bytes([CAPS]),*packets(old,revision=0,txid=1,block=64),bytes([CAPS]),bytes([STATUS])]
    if label=='xl3n':stream += [*packets(new,revision=1,txid=2,old=old,block=37),bytes([CAPS])]
    data=b''.join(bytes([len(q)])+q for q in stream)
    p=subprocess.run([str(fw/'build/wire_runner.exe'),label],input=data,capture_output=True,check=True)
    cursor=0;answers=[]
    for q in stream:
     size=p.stdout[cursor];cursor+=1;reply=p.stdout[cursor:cursor+size];cursor+=size
     check_reply(reply,q[0]);answers.append(reply)
    self.assertEqual(cursor,len(p.stdout));caps=Capabilities.parse(answers[-1] if label=='xl3n' else answers[-2])
    self.assertTrue(caps.known);self.assertEqual(caps.revision,2 if label=='xl3n' else 1)
    self.assertEqual(caps.bw_crc,crc(new.bw if label=='xl3n' else old.bw))
    self.assertEqual(caps.partial,label=='xl3n')
    self.assertTrue(caps.gateway_controls_refresh)

if __name__=='__main__':
 unittest.main(verbosity=2)
