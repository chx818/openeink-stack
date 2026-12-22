"""Convert an image for the XL3N and send its two planes to the ESP32."""
import argparse
from pathlib import Path
import struct
import time
import zlib

from PIL import Image, ImageOps
import serial

parser = argparse.ArgumentParser()
parser.add_argument('image', type=Path)
parser.add_argument('--port', default='COM6')
args = parser.parse_args()

src = Image.open(args.image)
src = ImageOps.exif_transpose(src).convert('RGBA')
background = Image.new('RGBA', src.size, 'white')
background.alpha_composite(src)
landscape = ImageOps.fit(background.convert('RGB'), (400, 300), method=Image.Resampling.LANCZOS)
portrait = landscape.transpose(Image.Transpose.ROTATE_90)
palette = Image.new('P', (1, 1))
palette.putpalette([255, 255, 255, 0, 0, 0, 255, 0, 0] + [0, 0, 0] * 253)
indexed = portrait.quantize(palette=palette, dither=Image.Dither.FLOYDSTEINBERG)
preview = indexed.convert('RGB').transpose(Image.Transpose.ROTATE_270)
preview.save(Path(__file__).with_name('last-image-preview.png'))
planes = [bytearray(), bytearray()]
for x in range(299, -1, -1):
    for y in range(0, 400, 8):
        bw = red = 0
        for dy in range(8):
            pixel = indexed.getpixel((x, y + dy))
            bw = (bw << 1) | (pixel == 0)
            red = (red << 1) | (pixel == 2)
        planes[0].append(bw)
        planes[1].append(red)
payload = bytes(planes[0] + planes[1])
assert len(payload) == 30000
print('Preview saved; CRC32 %08x' % zlib.crc32(payload), flush=True)

with serial.Serial(args.port, 115200, timeout=1, write_timeout=30) as port:
    time.sleep(3)
    port.reset_input_buffer()
    port.write(b'i')
    deadline = time.monotonic() + 15
    while time.monotonic() < deadline:
        line = port.readline().decode(errors='replace').strip()
        if line:
            print(line, flush=True)
        if 'IMAGE READY' in line:
            break
    else:
        raise RuntimeError('ESP32 did not request image')
    port.write(struct.pack('<I', zlib.crc32(payload)) + payload)
    port.flush()
    deadline = time.monotonic() + 150
    while time.monotonic() < deadline:
        line = port.readline().decode(errors='replace').strip()
        if line:
            print(line, flush=True)
        if 'IMAGE ERROR' in line or 'TRANSFER FAILED' in line:
            raise RuntimeError(line)
        if 'TEST ENDED' in line:
            break
    else:
        raise RuntimeError('Timed out waiting for image transfer')
