"""Check both rows against the standalone M3 bitmap format and real glyphs."""
from pathlib import Path
import json
import re
import shutil
import struct
import subprocess
import tempfile
import unittest
import zlib

GATEWAY=Path(__file__).resolve().parents[1]
FONT=bytes(map(int,re.findall(r'\d+',(GATEWAY/'include/m3_line_font.h').read_text(
    encoding='utf8').split('Font[] = {',1)[1])))
GLYPHS={chr(code):(advance,rows) for code,advance,*rows in struct.iter_unpack('>HB16H',FONT)}
BASE=bytes(map(int,re.findall(r'\d+',(GATEWAY/'include/m3_local_assets.h').read_text(
    encoding='utf8').split('Initial[1264] = {',1)[1].split('};')[0])))
def part(text,gap=0,limit=0):
    return dict(text=text,gap=gap,limit=limit)

SAMPLE=[[part('19:30',0,40),part('复习数学',4,80)], [part('记得带伞',4),part('A B',8)]]

def expected(rows,base=BASE):
    out=bytearray(base)
    for i,row in enumerate(rows):
        if row is None:
            continue
        start=360+i*450
        out[start:start+450]=bytes(450)
        x=0
        for piece in row:
            x+=piece['gap']
            for ch in piece['text']:
                advance,bits=GLYPHS[ch]
                for y,ink in enumerate(bits,1):
                    for dx in range(advance):
                        if ink & (32768>>dx):
                            out[start+25*y+(x+dx)//8]|=128>>((x+dx)%8)
                x+=advance
    return bytes(out)

CPP=r'''
#include "m3_lines.h"
#include "m3_local.h"
#include <cstdio>
#include <cassert>
#ifdef _WIN32
#include <fcntl.h>
#include <io.h>
#endif
int main(){
#ifdef _WIN32
    _setmode(_fileno(stdout),_O_BINARY);
#endif
    char input[2048]{};
    uint8_t result[1264];
    while(fgets(input,sizeof input,stdin)){
        JsonDocument request;
        memset(result,0x5a,sizeof result);
        assert(!deserializeJson(request,input));
        bool ok=m3lines::compose(request.as<JsonObjectConst>(),m3local::Initial,result);
        putchar(ok?1:0);
        if(!ok) for (auto b:result) assert(b==0x5a);
        else {
            uint8_t same[1264];
            memcpy(same,m3local::Initial,sizeof same);
            assert(m3lines::compose(request.as<JsonObjectConst>(),same,same));
            assert(!memcmp(same,result,sizeof same));
            fwrite(result,1,sizeof result,stdout);
        }
    }
}
'''

class LineTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.tmp=tempfile.TemporaryDirectory()
        folder=Path(cls.tmp.name)
        (folder/'test.cpp').write_text(CPP,encoding='utf8')
        cls.bin=folder/'lines.exe'
        subprocess.run([shutil.which('g++'),'-std=c++17','-Wall','-Wextra','-Werror',
            '-I',GATEWAY/'include','-I',GATEWAY/'.pio/libdeps/esp32s3_home/ArduinoJson/src',
            folder/'test.cpp','-o',cls.bin],check=True)
    @classmethod
    def tearDownClass(cls):
        cls.tmp.cleanup()
    def render(self,obj):
        return subprocess.run([self.bin],input=(json.dumps(obj,ensure_ascii=False)+'\n').encode(),
                              stdout=subprocess.PIPE,check=True,timeout=10).stdout
    def test_exact_pixels(self):
        self.assertEqual(len(GLYPHS),13579)
        self.assertEqual(zlib.crc32(BASE),0x497e1d4d)
        for rows in [SAMPLE,[None,None],[[],None],[None,[]], [[],[]],
                     [[part('A'*25)], [part('学'*12+'1')]],
                     [[part('a'),part('B',1),part('复',3),part('习',60)],None],
                     [[part('下雨',168)],[part('课',8,192)]]]:
            with self.subTest(rows=rows):
                actual=self.render({'rows':rows})
                self.assertEqual(actual,b'\1'+expected(rows))
                self.assertEqual(actual[1:361],BASE[:360])
                self.assertEqual(actual[-4:],BASE[-4:])
    def test_reject_without_partial_write(self):
        for row in [[part('a'*26)],[part('学'*13)],[part('学',185)],[part('🧩')],
                    [part('A',-1)],[part('A',1.5)],[part('A',0,-5)],[part('A',0,201)],
                    [part('复',0,15)],[part('A',0,100),part('b',1,100)],
                    [part('A')]*5,[part('')],[part('A\0B')],[None],['A'],[{}],True,0,'']:
            with self.subTest(row=row):
                self.assertEqual(self.render({'rows':[SAMPLE[0],row]}),b'\0')
        for obj in [{},{'rows':[None]},{'rows':{}},{'rows':[None,[],None]},
                    {'rows':[None,[]],'extra':0}]:
            self.assertEqual(self.render(obj),b'\0')
