"""Offline comparison only. Never opens a programmer or modifies an input."""
from pathlib import Path
import json, hashlib, sys

SIZE = 0x80000
INBOX = Path(__file__).resolve().parent / "backups" / "incoming"

def digest(data):
    return hashlib.sha256(data).hexdigest()

def check_stride(data):
    # A 48-byte FIFO read may consume 49 bytes. Each 4 KiB restart then
    # repeats the start of the next sector, including wrap at end of flash.
    tail = {j+j//48-4096:j for j in range(4096) if j+j//48>=4096}
    pairs = [(j,tail[j+j//48]) for j in range(85) if j+j//48 in tail]
    informative = [i for i in range(0,SIZE,4096) if len(set(data[i:i+80]))>=5]
    matches = [i for i in informative if all(
        data[i+j]==data[(i-4096+k)%SIZE] for j,k in pairs)]
    if len(matches)>=2:
        raise ValueError(f"疑似每 48 字节漏读 1 字节，{len(matches)}/{len(informative)} 个有效边界吻合，每处 {len(pairs)} 字节。请重新读取，勿用于恢复")

def compare(first, second):
    if first.samefile(second):
        raise ValueError("需要两次独立读回的文件，不能重复使用同一文件")
    for path in (first, second):
        if path.stat().st_size != SIZE:
            raise ValueError(f"{path.name} 长度为 {path.stat().st_size}，应为 {SIZE} 字节")
    a, b = first.read_bytes(), second.read_bytes()
    if len(a)!=SIZE or len(b)!=SIZE:
        raise ValueError("读取期间文件长度改变")
    if a != b:
        offsets = [i for i,(x,y) in enumerate(zip(a,b)) if x!=y]
        raise ValueError(f"{len(offsets)} 个字节不同，首处 0x{offsets[0]:05X}，末处 0x{offsets[-1]:05X}")
    if len(set(a))<3 or any(a[:n]* (SIZE//n)==a for n in (4096,65536,131072,262144)):
        raise ValueError("疑似空读或地址回绕，不能当作可靠备份")
    check_stride(a)
    pages = {}
    for addr in (0x70000,0x71000,0x76000,0x77000):
        data = a[addr:addr+4096]
        pages[hex(addr)] = dict(erased=data==b'\xff'*4096, sha256=digest(data))
    mac = a[0x76000:0x76006][::-1]
    plausible = len(set(mac))>1 and not mac[0]&1
    return dict(result="two matching files", bytes=SIZE, sha256=digest(a),
                inputs=[first.name,second.name], pages=pages,
                KNLT_offsets=[hex(i) for i in range(0,SIZE,4096) if a[i+8:i+12]==b'KNLT'],
                sdk_mac_candidate=mac.hex(':').upper() if plausible else None,
                name_if_public="M3-CLK-"+mac[-3:].hex().upper() if plausible else None)

if __name__=="__main__":
    paths = list(map(Path,sys.argv[1:])) or [INBOX/"read1.bin",INBOX/"read2.bin"]
    if len(paths)!=2:
        sys.exit("python verify_backup.py [read1.bin read2.bin]")
    try:
        report=compare(*paths)
        out=paths[0].parent/("comparison-"+report["sha256"][:16]+".json")
        data=json.dumps(report,ensure_ascii=False,indent=2)
        if not out.exists():
            with out.open("x",encoding="utf8") as f:
                f.write(data)
        elif out.read_text(encoding="utf8")!=data:
            raise ValueError("已有同名报告，未覆盖")
        print(data)
        print(out)
    except (ValueError,OSError) as e:
        sys.exit(str(e))

