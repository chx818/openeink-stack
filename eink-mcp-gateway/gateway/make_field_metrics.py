"""Generate compact VPS font advances from the gateway's exact bitmap fonts."""
from pathlib import Path
from make_layout_demo import blob
import struct
import zlib

def metrics():
    raw=bytearray(2*65536)
    for offset,size,header,name in [(0,12,'panel_assets.h','Font12'),(65536,16,'m3_line_font.h','Font')]:
        for code,width,*_ in struct.iter_unpack(f'>HB{size}H',blob(header,name)):
            raw[offset+code]=width
    return zlib.compress(raw,9)

if __name__=='__main__':
    target=Path(__file__).resolve().parents[1]/'vps/field_widths.bin'
    target.parent.mkdir(exist_ok=True)
    target.write_bytes(metrics())
