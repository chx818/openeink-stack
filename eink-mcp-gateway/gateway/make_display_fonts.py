"""Generate compact original DIN and Round heavy display glyph headers & JS data.

100% original procedural geometry (zero third-party font licensing issues).
Covers digits, clock/weather punctuation, and compact badge letters at exact
heights 16, 24, 32, 36, 48, 64 px for crisp 1-bit BWR e-ink rendering.
"""
import base64
import struct
from pathlib import Path
from PIL import Image, ImageDraw

ROOT = Path(__file__).resolve().parent / "include"
CHARS = "0123456789:.-+~%°C/ AQINO"
HEIGHTS = (16, 24, 32, 36, 48, 64)
STYLES = ("din", "round")

W_MAP = {
    "0": 0.62, "1": 0.38, "2": 0.60, "3": 0.60, "4": 0.64,
    "5": 0.60, "6": 0.62, "7": 0.58, "8": 0.62, "9": 0.62,
    ":": 0.24, ".": 0.24, "-": 0.44, "+": 0.56, "~": 0.56,
    "%": 0.72, "°": 0.30, "C": 0.60, "/": 0.40, " ": 0.28,
    "A": 0.64, "Q": 0.66, "I": 0.26, "N": 0.66, "O": 0.64,
}


def render_glyph(ch, height, style):
    """Render a single crisp 1-bit glyph mask with uniform integer stem width."""
    ss = 4
    H = height * ss
    W = max(ss, int(round(height * W_MAP[ch])) * ss)
    t1 = max(2, int(round(height * (0.145 if style == "din" else 0.16))))
    t = t1 * ss
    img = Image.new("L", (W, H), 0)
    d = ImageDraw.Draw(img)

    x0, y0, x1, y1 = 0, 0, W - 1, H - 1
    xm, ym = W // 2, H // 2
    rad = int(min(W, H) * (0.28 if style == "din" else 0.44))

    def hbar(y, a=x0, b=x1):
        d.rectangle([a, y, b, min(y1, y + t - 1)], fill=255)

    def vbar(x, a=y0, b=y1):
        d.rectangle([x, a, min(x1, x + t - 1), b], fill=255)

    def rbox(xa, ya, xb, yb, r):
        d.rounded_rectangle([xa, ya, xb, yb], radius=r, fill=255)
        ix0, iy0, ix1, iy1 = xa + t, ya + t, xb - t, yb - t
        if ix1 > ix0 and iy1 > iy0:
            d.rounded_rectangle([ix0, iy0, ix1, iy1], radius=max(0, r - t), fill=0)

    def cap_bar(p0, p1, thick):
        d.line([p0, p1], fill=255, width=thick)
        if style == "round":
            rr = thick // 2
            d.ellipse([p0[0] - rr, p0[1] - rr, p0[0] + rr, p0[1] + rr], fill=255)
            d.ellipse([p1[0] - rr, p1[1] - rr, p1[0] + rr, p1[1] + rr], fill=255)

    if ch in ("0", "O"):
        rbox(x0, y0, x1, y1, rad)
    elif ch == "1":
        if style == "din":
            vx = max(0, W - t - ss)
            d.rectangle([vx, y0, vx + t - 1, y1], fill=255)
            d.polygon([
                (vx, y0),
                (max(0, vx - int(W * 0.52)), int(H * 0.18)),
                (max(0, vx - int(W * 0.52)), int(H * 0.18) + int(t * 0.95)),
                (vx, int(t * 1.0)),
            ], fill=255)
        else:
            vx = xm - t // 2
            d.rounded_rectangle([vx, y0, vx + t - 1, y1], radius=t // 2, fill=255)
            d.rounded_rectangle([max(0, vx - t), y0, vx + t - 1, y0 + t - 1], radius=t // 2, fill=255)
    elif ch == "2":
        top_h = int(H * 0.50)
        rbox(x0, y0, x1, top_h + t // 2, min(rad, top_h // 2))
        d.rectangle([x0, int(H * 0.30), xm + t // 4, top_h + t // 2], fill=0)
        d.polygon([
            (x1, int(H * 0.38)),
            (x1 - int(t * 1.05), int(H * 0.38)),
            (x0, y1 - t),
            (x0, y1),
            (x0 + int(t * 1.05), y1),
            (x1, int(H * 0.50)),
        ], fill=255)
        hbar(y1 - t + 1)
    elif ch == "3":
        rbox(x0, y0, x1, ym + t // 2, min(rad, ym // 2))
        rbox(x0, ym - t // 2, x1, y1, min(rad, ym // 2))
        d.rectangle([x0, y0 + t, xm - t // 3, y1 - t], fill=0)
    elif ch == "4":
        vx = int(W * 0.60)
        vbar(vx, y0, y1)
        by = int(H * 0.60)
        hbar(by, x0, x1)
        d.polygon([
            (vx + t // 2, y0),
            (vx - t // 2, y0),
            (x0, by),
            (x0, by + t - 1),
            (x0 + t, by + t - 1),
            (vx + t // 2, y0 + int(t * 1.15)),
        ], fill=255)
    elif ch == "5":
        hbar(y0, x0, x1 - t // 4)
        vbar(x0, y0, int(H * 0.50))
        rbox(x0, int(H * 0.38), x1, y1, min(rad, int(H * 0.28)))
        d.rectangle([x0, int(H * 0.38) + t, xm - t // 3, int(H * 0.78)], fill=0)
    elif ch == "6":
        rbox(x0, y0, x1, y1, rad)
        d.rectangle([x0 + t, y0 + t, x1, int(H * 0.44)], fill=0)
        hbar(int(H * 0.42), x0, x1 - t // 3)
        rbox(x0, int(H * 0.42), x1, y1, min(rad, int(H * 0.28)))
    elif ch == "7":
        hbar(y0, x0, x1)
        d.polygon([
            (x1, y0),
            (x1, y0 + int(t * 1.05)),
            (int(W * 0.42), y1),
            (max(x0, int(W * 0.42) - int(t * 1.05)), y1),
            (x1 - int(t * 1.10), y0 + int(t * 0.8)),
        ], fill=255)
    elif ch == "8":
        rbox(x0 + ss, y0, x1 - ss, ym + t // 2, min(rad, ym // 2))
        rbox(x0, ym - t // 2, x1, y1, min(rad, ym // 2))
    elif ch == "9":
        rbox(x0, y0, x1, y1, rad)
        d.rectangle([x0, int(H * 0.56), x1 - t, y1 - t], fill=0)
        rbox(x0, y0, x1, int(H * 0.58), min(rad, int(H * 0.28)))
    elif ch == ":":
        s = max(ss, int(t * 1.02))
        cx = xm - s // 2
        fn = d.ellipse if style == "round" else d.rectangle
        fn([cx, int(H * 0.24), cx + s, int(H * 0.24) + s], fill=255)
        fn([cx, int(H * 0.64), cx + s, int(H * 0.64) + s], fill=255)
    elif ch == ".":
        s = max(ss, int(t * 1.02))
        cx = xm - s // 2
        fn = d.ellipse if style == "round" else d.rectangle
        fn([cx, y1 - s, cx + s, y1], fill=255)
    elif ch == "-":
        hbar(ym - t // 2, x0 + ss, x1 - ss)
    elif ch == "+":
        hbar(ym - t // 2, x0 + ss, x1 - ss)
        vbar(xm - t // 2, int(H * 0.24), int(H * 0.76))
    elif ch == "~":
        thick = max(2 * ss, int(t * 0.78))
        cap_bar((x0 + ss, ym + t // 3), (xm - ss, ym - t // 2), thick)
        cap_bar((xm - ss, ym - t // 2), (xm + ss, ym + t // 2), thick)
        cap_bar((xm + ss, ym + t // 2), (x1 - ss, ym - t // 3), thick)
    elif ch == "%":
        st = max(2 * ss, int(t * 0.75))
        cap_bar((x1 - ss, y0 + ss), (x0 + ss, y1 - ss), st)
        rr = max(2 * ss, int(H * 0.16))
        ir = max(0, rr - max(ss, int(t * 0.65)))
        for ox, oy in ((x0, y0), (x1 - rr * 2, y1 - rr * 2)):
            d.ellipse([ox, oy, ox + rr * 2, oy + rr * 2], fill=255)
            if ir >= ss:
                d.ellipse([ox + rr - ir, oy + rr - ir, ox + rr + ir, oy + rr + ir], fill=0)
    elif ch == "°":
        rr = max(ss * 2, int(H * 0.145))
        cy = y0 + rr
        d.ellipse([xm - rr, cy - rr, xm + rr, cy + rr], fill=255)
        ir = max(0, rr - max(2 * ss, int(t * 0.72)))
        if ir >= ss:
            d.ellipse([xm - ir, cy - ir, xm + ir, cy + ir], fill=0)
    elif ch == "C":
        rbox(x0, y0, x1, y1, rad)
        d.rectangle([xm + t // 3, int(H * 0.30), x1, int(H * 0.70)], fill=0)
    elif ch == "/":
        cap_bar((x1 - ss, y0), (x0 + ss, y1), max(2 * ss, int(t * 0.78)))
    elif ch == "A":
        d.polygon([(xm - t // 2, y0), (xm + t // 2, y0), (x1, y1), (x1 - t, y1),
                   (xm, y0 + t * 2), (x0 + t, y1), (x0, y1)], fill=255)
        hbar(int(H * 0.62), int(W * 0.22), int(W * 0.78))
    elif ch == "Q":
        rbox(x0, y0, x1, y1, rad)
        cap_bar((xm, int(H * 0.62)), (x1 - ss, y1 - ss), max(2 * ss, int(t * 0.85)))
    elif ch == "I":
        vbar(xm - t // 2, y0, y1)
    elif ch == "N":
        vbar(x0, y0, y1)
        vbar(x1 - t + 1, y0, y1)
        d.polygon([(x0, y0), (x0 + t, y0), (x1, y1 - t // 2), (x1, y1), (x1 - t, y1), (x0, y0 + t)], fill=255)
    elif ch == " ":
        return Image.new("1", (max(2, W // ss), height), 0)

    small = img.resize((max(1, W // ss), height), Image.Resampling.BOX)
    return small.point(lambda v: 255 if v >= 120 else 0, mode="1")


def build_blob():
    """Pack glyphs into a compact self-describing binary table.

    Layout:
      Header: uint8 num_styles, uint8 num_heights, uint8 num_chars
      Heights: uint8[num_heights]
      Chars:   uint16be[num_chars] (Unicode codepoint)
      For each (style, height, char):
        uint8 width, uint8 row_bytes, uint8[row_bytes * height] (MSB-first 1bpp)
      Total table preceded by uint32 offsets table for O(1) lookup!
        uint32le[num_styles * num_heights * num_chars] (offset relative to bitmap data start)
    """
    header = bytearray([len(STYLES), len(HEIGHTS), len(CHARS)])
    header += bytes(HEIGHTS)
    for ch in CHARS:
        header += struct.pack(">H", ord(ch))

    offsets = bytearray()
    data = bytearray()
    for style in STYLES:
        for h in HEIGHTS:
            for ch in CHARS:
                im = render_glyph(ch, h, style)
                w, hh = im.size
                rb = (w + 7) // 8
                px = im.load()
                offsets += struct.pack("<I", len(data))
                data.append(w)
                data.append(rb)
                for y in range(hh):
                    for bi in range(rb):
                        byte = 0
                        for bit in range(8):
                            x = bi * 8 + bit
                            if x < w and px[x, y]:
                                byte |= 128 >> bit
                        data.append(byte)
    return bytes(header + offsets + data)


def main():
    raw = build_blob()
    print(f"display_fonts blob size: {len(raw)} bytes ({len(raw)/1024:.2f} KiB)")

    lines = [
        "#pragma once",
        "#include <cstdint>",
        "#include <cstddef>",
        "// Generated by make_display_fonts.py (100% original geometric bitmaps).",
        "namespace display_fonts {",
        f"inline constexpr unsigned StyleCount={len(STYLES)}, HeightCount={len(HEIGHTS)}, CharCount={len(CHARS)};",
        "inline constexpr uint8_t Data[]={",
    ]
    for i in range(0, len(raw), 24):
        lines.append("    " + ",".join(str(b) for b in raw[i:i + 24]) + ",")
    lines += [
        "};",
        "inline int styleId(const char *name) {",
        '    if(!name) return -1;',
        '    if(name[0]==\'d\' && name[1]==\'i\' && name[2]==\'n\' && !name[3]) return 0;',
        '    if(name[0]==\'r\' && name[1]==\'o\' && name[2]==\'u\' && name[3]==\'n\' && name[4]==\'d\' && !name[5]) return 1;',
        "    return -1;",
        "}",
        "struct Glyph { const uint8_t *rows; uint8_t w, h, rowBytes, gap; };",
        "inline bool lookup(int style, unsigned size, uint32_t cp, Glyph &out) {",
        "    if(style<0 || style>=int(StyleCount)) return false;",
        "    const uint8_t *heights=Data+3;",
        "    int hi=-1;",
        "    for(unsigned i=0;i<HeightCount;++i) if(heights[i]==size) { hi=int(i); break; }",
        "    if(hi<0) return false;",
        "    const uint8_t *chars=heights+HeightCount;",
        "    int ci=-1;",
        "    for(unsigned i=0;i<CharCount;++i) {",
        "        uint32_t c=(uint32_t(chars[2*i])<<8)|chars[2*i+1];",
        "        if(c==cp) { ci=int(i); break; }",
        "    }",
        "    if(ci<0) return false;",
        "    const uint8_t *offs=chars+2*CharCount;",
        "    const size_t idx=(size_t(style)*HeightCount+size_t(hi))*CharCount+size_t(ci);",
        "    const uint8_t *o=offs+4*idx;",
        "    const size_t off=uint32_t(o[0])|(uint32_t(o[1])<<8)|(uint32_t(o[2])<<16)|(uint32_t(o[3])<<24);",
        "    const uint8_t *rec=offs+4*StyleCount*HeightCount*CharCount+off;",
        "    out={rec+2, rec[0], uint8_t(size), rec[1], uint8_t(size/14<2?2:size/14)};",
        "    return true;",
        "}",
        "} // namespace display_fonts",
    ]
    (ROOT / "display_fonts.h").write_text("\n".join(lines) + "\n", encoding="utf8")

    # Sync compact base64 blob into management_page.h between generated markers
    b64 = base64.b64encode(raw).decode("ascii")
    page_path = ROOT / "management_page.h"
    src = page_path.read_text(encoding="utf8")
    start_tag = "// BEGIN generated display fonts"
    end_tag = "// END generated display fonts"
    block = f"{start_tag}\nconst displayFontB64='{b64}';\n{end_tag}"
    if start_tag in src and end_tag in src:
        s_idx = src.index(start_tag)
        e_idx = src.index(end_tag, s_idx) + len(end_tag)
        src = src[:s_idx] + block + src[e_idx:]
        page_path.write_text(src, encoding="utf8")
        print("Updated management_page.h display fonts block")
    else:
        print("Markers not yet present in management_page.h (skip JS inject)")


if __name__ == "__main__":
    main()
