"""Generate the M3's offline date glyphs from a CJK font supported by Pillow."""

import argparse
from pathlib import Path

from PIL import Image, ImageDraw, ImageFont


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('font', help='Path to a CJK .ttf or .ttc font')
    parser.add_argument('--index', type=int, default=0, help='Font face index within a collection')
    args = parser.parse_args()
    width, height = 14, 15
    font = ImageFont.truetype(args.font, 14, index=args.index)
    lines = [
        '#pragma once', '#include <cstdint>', '',
        f'constexpr unsigned DateGlyphWidth = {width};',
        f'constexpr unsigned DateGlyphHeight = {height};',
        'constexpr uint16_t DateGlyphs[][DateGlyphHeight] = {',
    ]
    for ch in '0123456789年月日星期一二三四五六':
        image = Image.new('1', (width, height))
        draw = ImageDraw.Draw(image)
        box = draw.textbbox((0, 0), ch, font=font, anchor='lt')
        left = 0 if ch.isascii() else (width - box[2] - box[0])//2
        draw.text((left, 0), ch, font=font, fill=1, anchor='lt')
        rows = [sum(1 << (width-1-x) for x in range(width) if image.getpixel((x, y))) for y in range(height)]
        lines.append('    {' + ', '.join(f'0x{word:04x}' for word in rows) + '}, // ' + ch)
    lines += ['};', '']
    Path(__file__).with_name('include').joinpath('date_glyphs.h').write_text('\n'.join(lines), encoding='utf-8')


if __name__ == '__main__':
    main()
