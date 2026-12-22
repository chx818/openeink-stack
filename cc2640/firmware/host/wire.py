"""Little-endian, CRC32 checked transactions for eink protocol v1."""
from dataclasses import dataclass
import binascii,json,struct
from pathlib import Path
CAPS,STATUS,BEGIN,DATA,COMMIT,ABORT=range(0x30,0x36)
ERRORS={1:'bad length',2:'unsupported panel/command',3:'no baseline/transaction',4:'stale revision',5:'packet order/incomplete',6:'CRC mismatch',7:'red pixels changed',8:'panel failure',9:'transaction expired',10:'device limit (older firmware: partial quota; gateway-policy firmware: revision exhausted)',11:'busy',12:'transaction ID mismatch'}
def crc(data):return binascii.crc32(data)&0xffffffff
@dataclass(frozen=True)
class Frame:
    width:int
    height:int
    bw:bytes
    red:bytes
    def __post_init__(self):
        if self.width%8 or not 0<self.width<=400 or not 0<self.height<=300:
            raise ValueError('Use byte-aligned native geometry, at most 400x300')
        if len(self.bw)!=self.width//8*self.height or len(self.red)!=len(self.bw):
            raise ValueError('Both native-order planes must have exactly width/8*height bytes')
    @classmethod
    def load(cls,path):
        d=json.loads(Path(path).read_text(encoding='utf-8'))
        return cls(d['width'],d['height'],bytes.fromhex(d['bw']),bytes.fromhex(d['red']))
    def save(self,path,**metadata):
        d=dict(metadata,width=self.width,height=self.height,bw=self.bw.hex(),red=self.red.hex(),bw_crc=crc(self.bw),red_crc=crc(self.red))
        Path(path).write_text(json.dumps(d,indent=2),encoding='utf-8')
    def rectangle(self,x,row,width,height,black):
        if min(x,row)<0 or min(width,height)<1 or x+width>self.width or row+height>self.height:
            raise ValueError('Rectangle outside native frame')
        data=bytearray(self.bw)
        for y in range(row,row+height):
            for xx in range(x,x+width):
                offset=y*(self.width//8)+xx//8;mask=1<<(7-xx%8)
                value=(data[offset]&~mask) if black else (data[offset]|mask)
                if (data[offset]^value)&self.red[offset]:raise ValueError('Rectangle would change a red pixel')
                data[offset]=value
        return Frame(self.width,self.height,bytes(data),self.red)
@dataclass(frozen=True)
class Capabilities:
    panel:int;flags:int;width:int;height:int;block:int;limit:int;revision:int;bw_crc:int
    @classmethod
    def parse(cls,b):
        if len(b)!=20 or b[:2]!=bytes([CAPS,0]) or b[2]!=1:
            raise ValueError('Device is not source-integrated eink protocol v1; legacy firmware cannot partial-refresh')
        return cls(b[4],b[5],*struct.unpack_from('<HHBBII',b,6))
    @property
    def known(self):return bool(self.flags&4)
    @property
    def partial(self):return bool(self.flags&1)
    @property
    def gateway_controls_refresh(self):return self.limit==0
    @property
    def flash_staging(self):return bool(self.flags&8)
def check_reply(reply,opcode):
    if len(reply)<2 or reply[0]!=opcode:raise ValueError('Misaligned notification')
    if reply[1]:raise RuntimeError(ERRORS.get(reply[1],f'device error {reply[1]}'))
    return reply
def packets(new,*,revision,txid,block=4,old=None,flash=False):
    if not 1<=block<=64 or not 1<=txid<=65535 or not 0<=revision<0xffffffff:raise ValueError('Invalid transaction limits')
    partial=old is not None
    if partial:
        if (old.width,old.height)!=(new.width,new.height):raise ValueError('Geometry mismatch')
        if old.red!=new.red:raise ValueError('Red plane must stay identical')
        if any((a^b)&c for a,b,c in zip(old.bw,new.bw,new.red)):raise ValueError('Transition on red pixels')
    yield struct.pack('<BBHIII',BEGIN,int(partial)|(2 if flash else 0),txid,revision,crc(new.bw),crc(new.red))
    for offset in range(0,len(new.bw),block):
        count=min(block,len(new.bw)-offset)
        payload=(old.bw[offset:offset+count] if partial else b'')+new.bw[offset:offset+count]+new.red[offset:offset+count]
        yield struct.pack('<BHHB',DATA,txid,offset,count)+payload
    yield struct.pack('<BH',COMMIT,txid)
