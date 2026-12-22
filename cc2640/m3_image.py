"""Checked 2.13-inch ihopebleepd image with factory BLE identity."""
import hashlib
ORIGINAL_SHA="47ae4be3dfcbf9459b11f156edf90fbb25f9e6a3196edfd0ca77a1d8adfa662b"
def factory_address_image(original):
    if len(original)!=0x20000 or hashlib.sha256(original).hexdigest()!=ORIGINAL_SHA:
        raise RuntimeError("Not the checked 2IN13 release")
    if original[0xB260:0xB266]!=bytes(range(6)) or original[0xACD0:0xACE2]!=bytes.fromhex("03a8dff85015c0e90023102003aafcf746fd"):
        raise RuntimeError("M3 fixed-address call differs")
    if original[0x1FFD0:0x1FFD8]!=bytes([255])*8:
        raise RuntimeError("M3 CCFG BLE override present")
    out=bytearray(original);out[0xACDE:0xACE2]=bytes.fromhex("00bf00bf")
    return bytes(out)


def test_planes():
    # ihopebleepd 2IN13 native RAM: 104x212; webpage canvas:212x104.
    width,height=212,104
    bw=bytearray();red=bytearray();a=b=n=0
    for x in range(width-1,-1,-1):
        for y in range(height):
            if x<3 or x>=width-3 or y<3 or y>=height-3:
                c=1
            elif y>=78:
                c=1 if (x//10+y//10)%2 else 0
            else:
                c=min(2,x*3//width)
            a=(a<<1)|int(c==0)
            b=(b<<1)|int(c==2)
            n+=1
            if n==8:
                bw.append(a);red.append(b);a=b=n=0
    assert n==0 and len(bw)==len(red)==2756
    return bytes(bw),bytes(red)
