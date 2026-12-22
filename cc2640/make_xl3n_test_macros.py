"""Create offline nRF Connect macros for the flashed XL3N ihopebleepd image.

Uses 19 data bytes per packet (20 with opcode) so the default ATT MTU suffices.
Pixel packing follows ihopebleepd/web_tools/js/dithering.js: x descending,
y ascending, MSB first. The author uses a 300x400 portrait canvas for 4.2-inch.
"""

from pathlib import Path
import json
import struct
import xml.etree.ElementTree as ET
import zlib


from project_paths import PROJECT_ROOT

SERVICE = "f000fff0-0451-4000-b000-000000000000"
CHAR = "f000fff1-0451-4000-b000-000000000000"
ROOT = PROJECT_ROOT / "target-firmware/phone-tests"
W, H = 300, 400


def pixel(x, y, mode):
    if mode == "red":
        return (255, 0, 0)
    if x < 4 or x >= W - 4 or y < 4 or y >= H - 4:
        return (0, 0, 0)
    # Three large colour bands; lower section is a black/white checkerboard.
    if y >= 300:
        return (0, 0, 0) if (x // 20 + y // 20) % 2 else (255, 255, 255)
    return ((255, 255, 255), (0, 0, 0), (255, 0, 0))[min(2, x // 100)]


def planes(mode):
    bw, red = bytearray(), bytearray()
    a = b = n = 0
    for x in range(W - 1, -1, -1):
        for y in range(H):
            rgb = pixel(x, y, mode)
            a = (a << 1) | int(rgb == (255, 255, 255))
            b = (b << 1) | int(rgb == (255, 0, 0))
            n += 1
            if n == 8:
                bw.append(a)
                red.append(b)
                a = b = n = 0
    assert n == 0 and len(bw) == len(red) == 15000
    return bytes(bw), bytes(red)


def png(mode):
    def chunk(name, data):
        return struct.pack(">I", len(data)) + name + data + struct.pack(">I", zlib.crc32(name + data))
    raw = bytearray()
    for y in range(H):
        raw.append(0)
        for x in range(W):
            raw.extend(pixel(x, y, mode))
    return (b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", struct.pack(">IIBBBBB", W, H, 8, 2, 0, 0, 0))
            + chunk(b"IDAT", zlib.compress(raw)) + chunk(b"IEND", b""))


def macro(mode):
    node = ET.Element("macro", name=f"XL3N {mode} 300x400 v1", icon="UPLOAD")
    service = ET.SubElement(node, "assert-service", uuid=SERVICE)
    char = ET.SubElement(service, "assert-characteristic", uuid=CHAR)
    ET.SubElement(char, "property", name="WRITE_WITHOUT_RESPONSE", requirement="MANDATORY")

    def sleep(ms):
        ET.SubElement(node, "sleep", timeout=str(ms))

    def write(data, description):
        ET.SubElement(node, "write", **{
            "service-uuid": SERVICE, "characteristic-uuid": CHAR,
            "type": "WRITE_COMMAND", "value": data.hex().upper(),
            "description": description,
        })

    write(b"\x00\x02", "Initialize black/white/red mode")
    sleep(10000)
    for opcode, data, name in zip((4, 5), planes(mode), ("BW", "RED")):
        write(bytes([opcode]), f"Prepare {name} plane")
        sleep(200)
        for offset in range(0, len(data), 19):
            write(b"\x02" + data[offset:offset + 19], f"{name} {offset}/{len(data)}")
            sleep(100)
    write(b"\x03", "Refresh once; keep power connected")
    sleep(45000)
    ET.indent(node, space="  ")
    return ET.tostring(node, encoding="utf-8", xml_declaration=True)


def validate(path, mode):
    tree = ET.fromstring(path.read_bytes())
    writes = tree.findall("write")
    assert bytes.fromhex(writes[0].get("value")) == b"\x00\x02"
    assert bytes.fromhex(writes[-1].get("value")) == b"\x03"
    captured = {4: bytearray(), 5: bytearray()}
    selected = None
    for op in writes[1:-1]:
        data = bytes.fromhex(op.get("value"))
        assert len(data) <= 20
        if data[0] in (4, 5):
            selected = data[0]
        else:
            assert data[0] == 2 and selected is not None
            captured[selected].extend(data[1:])
    assert tuple(bytes(captured[j]) for j in (4, 5)) == planes(mode)
    if mode == "red":
        assert captured[4] == bytes(15000)
        assert captured[5] == b"\xff" * 15000
    return len(writes)


def main():
    ROOT.mkdir(parents=True, exist_ok=True)
    for mode in ("test", "red"):
        path = ROOT / f"xl3n-{mode}.xml"
        path.write_bytes(macro(mode))
        (ROOT / f"xl3n-{mode}.png").write_bytes(png(mode))
        print(path, "validated writes:", validate(path, mode))
    (ROOT / "index.html").write_text('''<!doctype html><html lang="zh-CN"><meta charset="utf-8">
<meta name="viewport" content="width=device-width,initial-scale=1"><title>XL3N 测试图</title>
<style>body{font:18px system-ui;max-width:650px;margin:30px auto;padding:16px;line-height:1.7}
a{display:block;padding:16px;background:#e8f0ff;margin:12px 0;border-radius:12px}img{width:150px;border:1px solid #ccc}</style>
<h1>XL3N 4.2 寸测试图</h1><p>这是 nRF Connect 宏下载页，不需要浏览器蓝牙权限。</p>
<a href="xl3n-test.xml" download>下载黑白红测试图宏</a>
<a href="xl3n-red.xml" download>下载全红刷新宏</a><img src="xl3n-test.png" alt="测试图预览">
<ol><li>下载 XML 到手机。</li><li>用 nRF Connect 连接 Ihopeseral_uarttrans。</li>
<li>打开右下角 Macros，点导入/向下箭头，选择下载的 XML。</li>
<li>点运行一次，不要开启循环。约需 3–5 分钟，保持连接和供电。</li></ol>
<p>如果宏出错或蓝牙断开，停止后重新连接，再从头运行，不要跳过剩余步骤。
结束前会发送一次刷新；实际是否出图请观察屏幕。USB 五根线保持原样。</p></html>''', encoding="utf-8")
    manifest = {"canvas": [W, H], "plane_bytes": 15000, "payload_bytes": 19,
                "pacing_ms": 100, "source": "ihopebleepd web_tools + Nordic nRF Connect macro schema"}
    (ROOT / "manifest.json").write_text(json.dumps(manifest, indent=2), encoding="utf-8")


if __name__ == "__main__":
    main()
