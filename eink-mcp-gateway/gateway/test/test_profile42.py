"""Compile the actual S3 ZKC42V profile exchange against a simulated label."""
from pathlib import Path
import subprocess
import tempfile
import unittest

class Profile42Tests(unittest.TestCase):
    def test_profile(self):
        source=(Path(__file__).resolve().parents[1]/'src/panel.cpp').read_text(encoding='utf8')
        start=source.index('static Refresh profile42(')
        code=source[start:source.index('#endif',start)]
        mock=r"""
#include <cstdint>
#include <cstring>
#include <cassert>
enum class Refresh{Failed,Unchanged};
struct BLERemoteCharacteristic{};
struct Reply{uint8_t size,bytes[20];};
struct Xl3Transfer{int8_t profileRequest,profileRead=-1;};
constexpr uint8_t Caps=48;
int fault,writes,current;
int read16(uint8_t *p){return p[0]+256*p[1];}
bool command(BLERemoteCharacteristic&,const uint8_t *q,int n,Reply &r,int timeout=1350){
    if(q[0]==Caps){
        r={20,{48,0,1,0,2,16,144,1,44,1}};
        if(fault==1)r.bytes[5]=4;
        if(fault==2)r.bytes[4]=1;
        return true;
    }
    assert(q[0]==72);
    if(n==2){
        ++writes;
        if(fault!=4)current=q[1];
        if(fault==5)return false;
    }
    r={7,{72,0,uint8_t(current),'Z','4','2','P'}};
    if(fault==3)r.bytes[3]='X';
    return true;
}
"""
        cases=r"""
int main(){
    BLERemoteCharacteristic c;
    for(fault=0;fault<=5;fault++){
        for(int8_t id=-1;id<=4;id++){
            current=2;writes=0;
            Xl3Transfer t{id};
            bool ok=profile42(c,t)==Refresh::Unchanged;
            bool write=id>=0 && id<=3 && id!=2 && (!fault||fault>=4);
            assert(writes==int(write));
            assert(ok==(id<4 && (!fault || (fault>=4 && !write))));
            if(ok)assert(t.profileRead==(id<0?2:id));
        }
    }
}
"""
        with tempfile.TemporaryDirectory() as tmp:
            root=Path(tmp)
            (root/'test.cpp').write_text(mock+code+cases,encoding='utf8')
            exe=root/'test.exe'
            subprocess.run(['g++','-std=c++17',root/'test.cpp','-o',exe],check=True)
            subprocess.run([exe],check=True)
