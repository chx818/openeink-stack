from verify_backup import compare, SIZE, digest
from pathlib import Path
import json, tempfile, zlib, unittest, uuid

ROOT=Path(__file__).resolve().parent

class Offline(unittest.TestCase):
    def setUp(self):
        tmp=tempfile.TemporaryDirectory()
        self.addCleanup(tmp.cleanup)
        self.a,self.b=[Path(tmp.name)/n for n in ('a','b')]
        self.raw=bytearray(b'\xff'*SIZE)
        self.raw[8:12]=b'KNLT'
        self.raw[0x76000:0x76006]=bytes.fromhex('873a60ea7de0')
        self.a.write_bytes(self.raw)
        self.b.write_bytes(self.raw)

    def test_good(self):
        report=compare(self.a,self.b)
        self.assertEqual(report['name_if_public'],'M3-CLK-603A87')
        self.assertTrue(report['pages']['0x71000']['erased'])
        self.assertEqual(report['KNLT_offsets'],['0x0'])
        self.assertEqual(report['sha256'],digest(self.raw))

    def test_bad(self):
        with self.assertRaises(ValueError): compare(self.a,self.a)
        self.b.write_bytes(b'123')
        with self.assertRaises(ValueError): compare(self.a,self.b)
        self.raw[-1]=0
        self.b.write_bytes(self.raw)
        with self.assertRaisesRegex(ValueError,'0x7FFFF'): compare(self.a,self.b)
        for raw in (bytes(SIZE),b'\xff'*SIZE,bytes(range(256))*(SIZE//256)):
            self.a.write_bytes(raw)
            self.b.write_bytes(raw)
            with self.assertRaises(ValueError): compare(self.a,self.b)

    def test_fifo_skip(self):
        import hashlib
        raw=hashlib.shake_256(b'M3').digest(SIZE)
        self.a.write_bytes(raw)
        self.b.write_bytes(raw)
        self.assertEqual(compare(self.a,self.b)['sha256'],digest(raw))
        faulty=bytes(raw[(i+(i%4096)//48)%SIZE] for i in range(SIZE))
        self.a.write_bytes(faulty)
        self.b.write_bytes(faulty)
        with self.assertRaisesRegex(ValueError,'128/128'): compare(self.a,self.b)

    def test_image(self):
        self.check_image(ROOT/'dist','m3-tlsr8359-candidate.bin')

    def test_clock_image(self):
        dist=ROOT/'dist/clock'
        if not dist.exists(): self.skipTest("build.py --clock first")
        self.check_image(dist,'m3-tlsr8359-clock.bin')
        self.assertEqual(json.loads((dist/'manifest.json').read_text())['refresh'],'minute-100-byte-8-frame')

    def check_image(self,dist,name):
        raw=(dist/name).read_bytes()
        self.assertEqual(digest(raw),json.loads((dist/'manifest.json').read_text())['sha256'])
        self.assertEqual(raw[8:12],b'KNLT')
        self.assertEqual(int.from_bytes(raw[24:28],'little'),len(raw)-4)
        self.assertEqual(zlib.crc32(raw[:-4]),int.from_bytes(raw[-4:],'big'))
        self.assertIn(b'M3-CLK-',raw)
        for lo in ('0','1'):
            uid=uuid.UUID('f000fff'+lo+'-0451-4000-b000-000000000000')
            self.assertIn(uid.bytes[::-1],raw)
        if name.endswith('-clock.bin'):
            import native
            self.assertEqual((dist/'m3-clock.html').read_text(encoding='utf8'),native.page())
        else:
            self.assertEqual((dist/'m3-clock.html').read_bytes(),
                             (ROOT.parent/'cc2640/firmware/tools/m3-clock.html').read_bytes())

if __name__=='__main__':
    unittest.main()

