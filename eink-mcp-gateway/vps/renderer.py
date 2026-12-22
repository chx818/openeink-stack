"""Server-side rendering: semantic fields -> panel-sized 1-bit image.

The server rasterizes Chinese text for display frames and gateway assets.
It can use a user-selected font file or discover a system CJK font.
"""
from __future__ import annotations

import glob
import json
import os
import re
from calendar import monthrange
from functools import lru_cache
from pathlib import Path

from PIL import Image, ImageDraw, ImageFont


@lru_cache(maxsize=1)
def _configured_fonts() -> dict[str, tuple[Path, int]]:
    override = os.environ.get("EINK_FONTS_CONFIG")
    path = Path(override) if override else Path(__file__).resolve().parents[1] / "fonts.local.json"
    if not override and not path.is_file():
        return {}
    data = json.loads(path.read_text(encoding="utf-8"))
    if not isinstance(data, dict) or set(data) - {"regular", "bold", "pixel12", "pixel16"} or (
            ("pixel12" in data) != ("pixel16" in data)) or not ({"regular", "bold"} & data.keys()):
        raise ValueError(f"{path}: expected regular or bold, optionally with both pixel12 and pixel16")
    fonts = {}
    for weight, entry in data.items():
        if not isinstance(entry, dict) or not isinstance(entry.get("path"), str) or not entry["path"]:
            raise ValueError(f"{path}: {weight} font needs a file path")
        index = entry.get("index", 0)
        if type(index) is not int or index < 0:
            raise ValueError(f"{path}: {weight} font index must be a nonnegative integer")
        font_path = Path(entry["path"]).expanduser()
        fonts[weight] = (path.parent / font_path, index)
    return fonts


@lru_cache(maxsize=2)
def _find_cjk_font(bold: bool = False) -> str | None:
    if bold:
        for pattern in ("/usr/share/fonts/**/NotoSansCJK-Bold.ttc", "C:/Windows/Fonts/msyhbd.ttc"):
            hits = glob.glob(pattern, recursive=True)
            if hits:
                return hits[0]
    for pattern in (
        "/usr/share/fonts/**/NotoSansCJK*.ttc",
        "/usr/share/fonts/**/NotoSerifCJK*.ttc",
        "/usr/share/fonts/**/wqy*.ttc",
        "/usr/share/fonts/**/DejaVuSans.ttf",
        "C:/Windows/Fonts/msyh.ttc",
        "C:/Windows/Fonts/simsun.ttc",
    ):
        hits = glob.glob(pattern, recursive=True)
        if hits:
            return hits[0]
    return None


@lru_cache(maxsize=64)
def _vector_font(size: int, bold: bool = False):
    if fonts := _configured_fonts():
        weight, alternate = ("bold", "regular") if bold else ("regular", "bold")
        path, index = fonts[weight] if weight in fonts else fonts[alternate]
        return ImageFont.truetype(str(path), size, index=index)
    font_path = _find_cjk_font(bold)
    if font_path:
        index = 2 if "NotoSansCJK" in font_path and font_path.endswith(".ttc") else 0
        return ImageFont.truetype(font_path, size, index=index)
    return ImageFont.load_default()


# Keep measurement, 1-bit M3 strips and supersampled XL3 masks on the same grid.
_CJK = re.compile(r"[\u3001-\u303f\u3400-\u9fff\uf900-\ufaff\uff01-\uff60\U00020000-\U000323af]")


@lru_cache(maxsize=2)
def _pixel_face(native):
    path, index = _configured_fonts()[f"pixel{native}"]
    return ImageFont.truetype(str(path), native, index=index)


@lru_cache(maxsize=4096)
def _cell(face, native, char):
    mask, (x, y) = face.getmask2(char, anchor="ls")
    if not mask.getbbox() or bytes(mask) == bytes(face.getmask(chr(0x10ffff))):
        return None
    cell = Image.new("L", (native, native))
    cell.paste(Image.frombytes("L", mask.size, bytes(mask)), (x, y + (9 if native == 12 else 14)))
    return cell


_HAN = re.compile(r"[\u3400-\u9fff\uf900-\ufaff\U00020000-\U000323af]")


@lru_cache(maxsize=2048)
def _weighted_han(native, char, pixels):
    """Add a right-hand pixel without filling counters or touching the next cell."""
    cell = _cell(_pixel_face(native), native, char)
    original = cell.resize((pixels, pixels), Image.Resampling.NEAREST)
    result = original.copy()
    src, dst = original.load(), result.load()
    for y in range(pixels):
        for x in range(1, pixels-1):
            if src[x-1, y] and not src[x+1, y]:
                dst[x, y] = 255
    return result


class _MixedFont:
    """Horizontal Pillow font for the renderer's default and left-top anchors."""
    def __init__(self, size, bold, scale, heavy_han):
        self.heavy_han = heavy_han
        self.scale = scale
        self.size = size * scale
        self.vector = _vector_font(self.size, bold)
        # Use the largest complete grid that fits, allowing a blank final row.
        self.native = 12 if size < 15 else max((12, 16), key=lambda n: ((size+1)//n*n, n))
        self.step = (max(1, (size+1)//self.native)*self.native if size >= 11 else size)*scale
        self.face = _pixel_face(self.native)

    def _runs(self, text):
        start = 0
        for match in _CJK.finditer(text):
            cell = _cell(self.face, self.native, match.group())
            if cell is None:
                continue
            if match.start() > start:
                yield text[start:match.start()], None
            yield match.group(), cell
            start = match.end()
        if start < len(text):
            yield text[start:], None

    def getlength(self, text, *args, **kwargs):
        return sum(self.step if cell is not None else self.vector.getlength(run)
                   for run, cell in self._runs(text))

    def getbbox(self, text, *args, **kwargs):
        if not _CJK.search(text):
            return self.vector.getbbox(text, *args, **kwargs)
        mask, (x, y) = self.getmask2(text, *args, **kwargs)
        return x, y, x+mask.size[0], y+mask.size[1]

    def getmask(self, text, *args, **kwargs):
        return self.getmask2(text, *args, **kwargs)[0]

    def getmask2(self, text, mode="", *args, **kwargs):
        if not _CJK.search(text):
            return self.vector.getmask2(text, mode, *args, **kwargs)
        parts = []
        x = height = 0
        for run, cell in self._runs(text):
            if cell is not None:
                if self.heavy_han and _HAN.fullmatch(run):
                    cell = _weighted_han(self.native, run, self.step//self.scale)
                part = cell.resize((self.step, self.step), Image.Resampling.NEAREST)
                advance = self.step
            else:
                glyph, _ = self.vector.getmask2(run, mode=mode, anchor="lt")
                part = Image.frombytes("L", glyph.size, bytes(glyph))
                advance = self.vector.getlength(run)
            parts.append((round(x), part))
            height = max(height, part.height)
            x += advance
        width = max(round(x), max(px+im.width for px, im in parts))
        line = Image.new("L", (width, height))
        for px, im in parts:
            line.paste(im, (px, (height-im.height)//2))
        bounds = line.getbbox()
        if bounds:
            line = line.crop((0, bounds[1], width, bounds[3]))
        return line.im, (0, 0)


@lru_cache(maxsize=96)
def _font(size: int, bold: bool = False, *, scale=1, heavy_han=False):
    if "pixel12" in _configured_fonts():
        return _MixedFont(size, bold, scale, heavy_han)
    return _vector_font(size*scale, bold)



def render_clock_calendar(fields: dict, width: int, height: int) -> Image.Image:
    """Mono rendering (BW plane only). fields: date_line, weekday,
    weather_line, countdown_line, next_line, note_line"""
    img = Image.new("1", (width, height), 1)  # white
    draw = ImageDraw.Draw(img)
    scale = max(width, height) / 400.0
    big = _font(max(20, int(44 * scale)))
    mid = _font(max(14, int(24 * scale)))
    small = _font(max(11, int(17 * scale)))

    y = int(10 * scale)
    draw.text((int(12 * scale), y), fields.get("date_line", ""), font=big, fill=0)
    y += int(54 * scale)
    draw.text((int(12 * scale), y), fields.get("weekday", ""), font=mid, fill=0)
    y += int(34 * scale)
    draw.line([(int(12 * scale), y), (width - int(12 * scale), y)], fill=0, width=2)
    y += int(12 * scale)
    for key in ("weather_line", "countdown_line", "next_line", "note_line"):
        text = fields.get(key, "")
        if text:
            draw.text((int(12 * scale), y), text, font=small, fill=0)
            y += int(26 * scale)
    return img


def render_clock_calendar_bwr(
    fields: dict, width: int, height: int, red_fields: set[str] | None = None
) -> tuple[Image.Image, Image.Image, Image.Image]:
    """BWR rendering for Hanshow Stellar M3 (250x122) / XL3 (400x300).

    Returns (bw_plane, red_plane, preview_rgb). Plane convention:
    mode "1", 1=white/clear, 0=ink present. Red-designated fields are
    drawn only on the red plane so the VPS can hash BW and red layers
    separately (red changes force a full refresh; BW-only changes can
    use the ~1.4 s partial path). Small panels (height < 200, e.g. M3)
    get a compact layout: date, one BW line, red countdown, next task.
    """
    red_fields = red_fields if red_fields is not None else {"countdown_line"}
    bw = Image.new("1", (width, height), 1)
    red = Image.new("1", (width, height), 1)
    db, dr = ImageDraw.Draw(bw), ImageDraw.Draw(red)

    def draw_line(key: str, xy: tuple[int, int], fnt) -> None:
        text = fields.get(key, "")
        if not text:
            return
        (dr if key in red_fields else db).text(xy, text, font=fnt, fill=0)

    if height < 200:  # Stellar M3 250x122 compact layout
        big, small = _font(30), _font(15)
        db.text((8, 6), fields.get("date_line", ""), font=big, fill=0)
        weekday = fields.get("weekday", "")
        if weekday:
            db.text((width - 8 - int(db.textlength(weekday, font=small)), 10), weekday, font=small, fill=0)
        db.line([(8, 44), (width - 8, 44)], fill=0, width=2)
        draw_line("weather_line", (8, 52), small)
        draw_line("countdown_line", (8, 74), small)
        draw_line("next_line", (8, 96), small)
    else:  # Stellar XL3 400x300 full layout
        big, mid, small = (_font(n, heavy_han=(width, height) == (400, 300)) for n in (44, 24, 17))
        db.text((12, 10), fields.get("date_line", ""), font=big, fill=0)
        db.text((12, 64), fields.get("weekday", ""), font=mid, fill=0)
        db.line([(12, 98), (width - 12, 98)], fill=0, width=2)
        y = 110
        for key in ("weather_line", "countdown_line", "next_line", "note_line"):
            if fields.get(key):
                draw_line(key, (12, y), small)
                y += 26

    preview = Image.new("RGB", (width, height), (255, 255, 255))
    px_b, px_r, px_p = bw.load(), red.load(), preview.load()
    for yy in range(height):
        for xx in range(width):
            if px_r[xx, yy] == 0:
                px_p[xx, yy] = (200, 0, 0)
            elif px_b[xx, yy] == 0:
                px_p[xx, yy] = (0, 0, 0)
    return bw, red, preview


def _preview(bw: Image.Image, red: Image.Image) -> Image.Image:
    w, h = bw.size
    preview = Image.new("RGB", (w, h), (255, 255, 255))
    px_b, px_r, px_p = bw.load(), red.load(), preview.load()
    for yy in range(h):
        for xx in range(w):
            if px_r[xx, yy] == 0:
                px_p[xx, yy] = (200, 0, 0)
            elif px_b[xx, yy] == 0:
                px_p[xx, yy] = (0, 0, 0)
    return preview


def render_xl3_dashboard(f: dict) -> tuple[Image.Image, Image.Image, Image.Image]:
    """Scheme A big screen: today dashboard. f: date_line, weekday,
    weather_line, timeline [(label, done)], countdown_line (red),
    progress_line."""
    bw, red = Image.new("1", (400, 300), 1), Image.new("1", (400, 300), 1)
    db, dr = ImageDraw.Draw(bw), ImageDraw.Draw(red)
    big, mid, small = _font(36), _font(19), _font(16)
    db.text((12, 8), f["date_line"], font=big, fill=0)
    db.text((12, 52), f"{f['weekday']}  {f['weather_line']}", font=mid, fill=0)
    db.line([(12, 82), (388, 82)], fill=0, width=2)
    y = 92
    for label, done in f["timeline"]:
        db.rectangle([14, y + 3, 26, y + 15], outline=0, width=2)
        if done:
            db.line([(16, y + 9), (20, y + 13), (25, y + 4)], fill=0, width=2)
        db.text((34, y), label, font=small, fill=0)
        y += 26
    dr.text((12, y + 4), f["countdown_line"], font=mid, fill=0)
    y += 34
    db.text((12, y), f["progress_line"], font=small, fill=0)
    return bw, red, _preview(bw, red)


def render_xl3_month(year: int, month: int, today: int, countdown_line: str, note_line: str):
    """Scheme B big screen: month calendar, today ringed in red."""
    import calendar as _cal

    bw, red = Image.new("1", (400, 300), 1), Image.new("1", (400, 300), 1)
    db, dr = ImageDraw.Draw(bw), ImageDraw.Draw(red)
    title, small, mid = _font(24), _font(16), _font(19)
    db.text((12, 8), f"{year}年{month}月", font=title, fill=0)
    headers = "一二三四五六日"
    col_w, row_h, x0, y0 = 54, 27, 14, 46
    for i, ch in enumerate(headers):
        db.text((x0 + i * col_w + 16, y0), ch, font=small, fill=0)
    first_wd, days = _cal.monthrange(year, month)  # Monday=0
    for d in range(1, days + 1):
        idx = first_wd + d - 1
        cx, cy = x0 + (idx % 7) * col_w, y0 + 26 + (idx // 7) * row_h
        if d == today:
            dr.ellipse([cx + 6, cy - 2, cx + 44, cy + 24], outline=0, width=3)
        db.text((cx + 16, cy), str(d), font=small, fill=0)
    y = y0 + 26 + 6 * row_h + 6
    dr.text((12, y), countdown_line, font=mid, fill=0)
    db.text((12, y + 28), note_line, font=small, fill=0)
    return bw, red, _preview(bw, red)


def render_xl3_study_board(f: dict):
    """Scheme C big screen: study board. f: title, tasks [(label, done)],
    retest_line, countdown_line (red), progress (done, total)."""
    bw, red = Image.new("1", (400, 300), 1), Image.new("1", (400, 300), 1)
    db, dr = ImageDraw.Draw(bw), ImageDraw.Draw(red)
    title, mid, small = _font(26), _font(19), _font(16)
    db.text((12, 8), f["title"], font=title, fill=0)
    db.line([(12, 44), (388, 44)], fill=0, width=2)
    y = 56
    for label, done in f["tasks"]:
        db.rectangle([14, y + 3, 26, y + 15], outline=0, width=2)
        if done:
            db.line([(16, y + 9), (20, y + 13), (25, y + 4)], fill=0, width=2)
        db.text((34, y), label, font=small, fill=0)
        y += 26
    db.text((12, y + 2), f["retest_line"], font=small, fill=0)
    y += 32
    done_n, total_n = f["progress"]
    db.text((12, y), f"本周进度 {done_n}/{total_n}", font=small, fill=0)
    db.rectangle([130, y + 2, 388, y + 16], outline=0, width=2)
    if total_n:
        db.rectangle([132, y + 4, 130 + int(256 * done_n / total_n), y + 14], fill=0)
    dr.text((12, y + 28), f["countdown_line"], font=mid, fill=0)
    return bw, red, _preview(bw, red)


def render_xl3_calendar_schedule(
    year: int,
    month: int,
    today: int,
    schedule: list[tuple[str, str, str]],
    bottom: dict,
):
    """User's XL3 layout: month calendar top-left (300 px wide), a
    content block below it, and a 100 px right strip with today's
    schedule (classes + study slots). schedule items are
    (time, label, state) with state in done|next|future. The next item
    is inverse-video (BW) so period changes stay on the partial path;
    red is reserved for today's calendar ring and bottom warnings.
    bottom: {"kind": "weather", lines:[(text, is_red)]} or
    {"kind": "countdown", countdown_line, task_line, progress:(d,t)}.
    """
    import calendar as _cal

    bw, red = Image.new("1", (400, 300), 1), Image.new("1", (400, 300), 1)
    db, dr = ImageDraw.Draw(bw), ImageDraw.Draw(red)
    title, head, num, small, mid = _font(20), _font(14), _font(15), _font(14), _font(19)

    # --- month calendar, left 300 px ---
    db.text((10, 6), f"{year}年{month}月", font=title, fill=0)
    col_w, x0, y_head, y_grid, row_h = 41, 10, 34, 56, 22
    for i, ch in enumerate("一二三四五六日"):
        db.text((x0 + i * col_w + 12, y_head), ch, font=head, fill=0)
    first_wd, days = _cal.monthrange(year, month)
    for d in range(1, days + 1):
        idx = first_wd + d - 1
        cx, cy = x0 + (idx % 7) * col_w, y_grid + (idx // 7) * row_h
        if d == today:
            dr.ellipse([cx + 2, cy - 2, cx + 38, cy + 19], outline=0, width=3)
        db.text((cx + 12, cy), str(d), font=num, fill=0)
    y_bottom = y_grid + 6 * row_h + 8
    db.line([(10, y_bottom), (292, y_bottom)], fill=0, width=2)

    # --- bottom-left block ---
    y = y_bottom + 8
    if bottom["kind"] == "weather":
        for text, is_red in bottom["lines"]:
            (dr if is_red else db).text((10, y), text, font=mid if y == y_bottom + 8 else small, fill=0)
            y += 26
    else:  # countdown
        dr.text((10, y), bottom["countdown_line"], font=mid, fill=0)
        y += 28
        db.text((10, y), bottom["task_line"], font=small, fill=0)
        y += 24
        done_n, total_n = bottom["progress"]
        db.text((10, y), f"本周 {done_n}/{total_n}", font=small, fill=0)
        db.rectangle([86, y + 2, 292, y + 15], outline=0, width=2)
        if total_n:
            db.rectangle([88, y + 4, 86 + int(204 * done_n / total_n), y + 13], fill=0)

    # --- right schedule strip, 100 px ---
    db.line([(300, 0), (300, 300)], fill=0, width=2)
    db.text((308, 6), "今日安排", font=_font(15), fill=0)
    db.line([(308, 28), (392, 28)], fill=0, width=1)
    tfont = _font(12)
    y = 34
    for time_str, label, state in schedule:
        lfont = _font(13)
        while db.textlength(label, font=lfont) > 86 and lfont.size > 9:
            lfont = _font(lfont.size - 1)
        if state == "next":
            db.rectangle([304, y - 2, 398, y + 29], fill=0)
            db.text((308, y), time_str, font=tfont, fill=1)
            db.text((308, y + 14), label, font=lfont, fill=1)
        else:
            db.text((308, y), time_str, font=tfont, fill=0)
            db.text((308, y + 14), label, font=lfont, fill=0)
            if state == "done":
                db.line([(378, y + 5), (382, y + 9), (389, y + 1)], fill=0, width=2)
        y += 32
    return bw, red, _preview(bw, red)


XL3_RETEST_SIZE = 18
XL3_BOTTOM_WIDTH = 282
XL3_RETEST_PREFIX = "待重测："
XL3_RETEST_SEPARATOR = "  ·  "
XL3_FONT_SCALE = 3


def _xl3_retest_spacing(line, font, width):
    # Center dots remain legible with tighter spacing in wider typefaces.
    normal = line.replace(XL3_RETEST_SEPARATOR, " · ")
    return normal if font.getlength(normal) <= width else line.replace(XL3_RETEST_SEPARATOR, "·")


def xl3_retest_lines(year, month, items):
    """Pack whole entries in queue order, reserving room for the overflow count."""
    if not items:
        return ["", ""]
    font = _font(XL3_RETEST_SIZE, bold=True, scale=XL3_FONT_SCALE)
    width = XL3_BOTTOM_WIDTH * XL3_FONT_SCALE
    indent = round(font.getlength(XL3_RETEST_PREFIX) / XL3_FONT_SCALE) * XL3_FONT_SCALE
    first_wd, days = monthrange(year, month)
    two_rows = first_wd + days <= 35

    def row(entries, omitted=0):
        text = XL3_RETEST_SEPARATOR.join(entries)
        if omitted:
            text += (" " if text else "") + f"+{omitted}"
        return text

    for shown in range(len(items), -1, -1):
        omitted = len(items) - shown
        for split in range(shown, -1, -1):
            if split < shown and (not two_rows or split == 0):
                continue
            first = XL3_RETEST_PREFIX + row(items[:split], omitted if split == shown else 0)
            second = row(items[split:shown], omitted) if split < shown else ""
            available = width - indent
            first_items = first.removeprefix(XL3_RETEST_PREFIX)
            if (font.getlength(_xl3_retest_spacing(first_items, font, available)) <= available and
                    font.getlength(_xl3_retest_spacing(second, font, available)) <= available):
                return [first, second]
    return [f"{XL3_RETEST_PREFIX}+{len(items)}", ""]


def render_xl3_office(year, month, today, schedule, bottom, milestones=(), *, preview=True):
    """XL3 office face, decided 2026-12-13 (M3 already covers clock,
    today's weather, next item, minimum task, so the XL3 shows the
    overview and horizon instead):

    - Month calendar top-left, today ringed red, milestone days
      dotted (registration/exam dates).
    - Right 100 px strip: the whole day timeline (classes + study),
      done ticked, next inverse-video.
    - Bottom block, daytime: red dual countdown, week progress bar,
      retest queue. Evening variant: tomorrow preview + tomorrow
      minimum task (renders only from the 23:58 rollover).
    - Refresh is red-driven (user rule 2026-12-13): no independent
      timed full refresh. The running schedule item carries a red
      bar, so the red layer changes at every segment boundary and
      daily (ring + countdown), giving a full refresh every few
      hours naturally. BW-only changes (done ticks, progress,
      retest line) ride partials.
    - A severe weather warning replaces the retest area in red.

    bottom: {"mode": "day", "countdown_line", "progress": (d, t),
             "streak": int, "retest_lines": [line1, line2]}
         or {"mode": "evening", "countdown_line", "tomorrow_line",
             "task_line"}"""
    bw, red = Image.new("1", (400, 300), 1), Image.new("1", (400, 300), 1)
    db, dr = ImageDraw.Draw(bw), ImageDraw.Draw(red)
    scale = XL3_FONT_SCALE
    coverage_threshold = 120

    def fitted(value, size, width):
        font = _font(size, bold=True, scale=scale, heavy_han=True)
        value = " ".join(value.splitlines())
        if font.getlength(value) > width * scale + 0.01:
            while value and font.getlength(value + "…") > width * scale + 0.01:
                value = value[:-1]
            value += "…"
        left, top, right, bottom_y = font.getbbox(value, anchor="lt")
        if left == right or top == bottom_y:
            return None
        # Resolve fractional glyph coverage before converting to the panel's 1-bit planes.
        w = (right-left+scale-1)//scale
        h = (bottom_y-top+scale-1)//scale
        gray = Image.new("L", (w*scale, h*scale))
        ImageDraw.Draw(gray).text((-left, -top), value, font=font, fill=255, anchor="lt")
        mask = gray.resize((w, h), Image.Resampling.BOX).point(
            lambda coverage: 255 if coverage >= coverage_threshold else 0, mode="1")
        bounds = mask.getbbox()
        return mask.crop(bounds) if bounds else None

    def text(plane, x, y, value, size, width, *, center=False):
        mask = fitted(value, size, width)
        if mask:
            plane.paste(0, (x-mask.width//2 if center else x, y), mask)

    text(bw, 10, 6, f"{year}年{month}月", 26, 282)
    col_w, x0, y_grid, row_h = 41, 10, 54, 23
    for i, ch in enumerate("一二三四五六日"):
        mask = fitted(ch, 18, 35)
        if mask:
            bw.paste(0, (x0+i*col_w+20-mask.width//2, 34+(18-mask.height)//2), mask)
    first_wd, days = monthrange(year, month)
    for d in range(1, days+1):
        idx = first_wd+d-1
        cx, cy = x0+(idx%7)*col_w, y_grid+(idx//7)*row_h
        if d == today:
            dr.ellipse([cx+2, cy-2, cx+38, cy+19], outline=0, width=3)
        text(bw, cx+20, cy+(0 if d in milestones else 1), str(d), 21, 34, center=True)
        if d in milestones:
            db.ellipse([cx+18, cy+17, cx+22, cy+20], fill=0)
    weeks = (first_wd + days + 6) // 7
    divider_y = y_grid + weeks*row_h + 4
    db.line([(10, divider_y), (292, divider_y)], fill=0, width=2)

    def wrap_red(value, size, entries=()):
        font = _font(size, bold=True, scale=scale)
        width = XL3_BOTTOM_WIDTH*scale
        if font.getlength(value) <= width:
            return [value]
        if len(entries) == 2 and all(font.getlength(entry) <= width for entry in entries):
            return entries
        split = len(value)
        while split > 0 and font.getlength(value[:split]) > width:
            split -= 1
        return [value[:split].rstrip(), value[split:].lstrip(" ·")]

    def masks_for(lines, size):
        return [mask for line in lines if (mask := fitted(line, size, XL3_BOTTOM_WIDTH))]

    warning = bottom.get("warning") if bottom["mode"] == "day" else ""
    countdown = " ".join(bottom["countdown_line"].splitlines())
    entries = [" ".join(entry.splitlines()) for entry in bottom.get("countdowns", ())]
    countdown_masks = masks_for(wrap_red(countdown, 23, entries), 23)
    warning_masks = masks_for(wrap_red(warning, XL3_RETEST_SIZE), XL3_RETEST_SIZE) if warning else []
    red_rows = countdown_masks + warning_masks
    y = divider_y+6
    # Reserve the progress row when a long warning and both countdowns fill a six-week month.
    gap = 2
    if warning and y + sum(mask.height + gap for mask in red_rows) + 22 > 298:
        for size in (21, 18):
            countdown_masks = masks_for(wrap_red(countdown, size, entries), size)
            red_rows = countdown_masks + warning_masks
            gap = 1
            if y + sum(mask.height + gap for mask in red_rows) + 22 <= 298:
                break
        else:
            gap = 0
    for mask in red_rows:
        red.paste(0, (10, y), mask)
        y += mask.height+gap
    if red_rows:
        y += 3

    if bottom["mode"] == "day":
        done_n, total_n = bottom["progress"]
        progress_y = y
        text(bw, 10, progress_y, f"本周备考 {done_n}/{total_n}段", 18, 133)
        db.rectangle([147, progress_y, 228, progress_y+14], outline=0, width=2)
        if total_n and done_n:
            length = max(1, int(78*min(done_n, total_n)/total_n))
            db.rectangle([149, progress_y+2, 148+length, progress_y+12], fill=0)
        text(bw, 235, progress_y, f"连{bottom['streak']}天", 18, 57)
        if not warning:
            retest_y = progress_y+21
            first, second = bottom.get("retest_lines", [bottom.get("retest_line", ""), ""])
            font = _font(XL3_RETEST_SIZE, bold=True, scale=scale)
            indent = round(font.getlength(XL3_RETEST_PREFIX)/scale)
            available = XL3_BOTTOM_WIDTH-indent
            if first.startswith(XL3_RETEST_PREFIX):
                text(bw, 10, retest_y, XL3_RETEST_PREFIX, XL3_RETEST_SIZE, indent)
                first_items = _xl3_retest_spacing(first.removeprefix(XL3_RETEST_PREFIX), font, available*scale)
                text(bw, 10+indent, retest_y, first_items, XL3_RETEST_SIZE, available)
            else:
                text(bw, 10, retest_y, first, XL3_RETEST_SIZE, XL3_BOTTOM_WIDTH)
            if second and weeks <= 5:
                second_items = _xl3_retest_spacing(second, font, available*scale)
                text(bw, 10+indent, retest_y+20, second_items, XL3_RETEST_SIZE, available)
    else:
        text(bw, 10, y, bottom["tomorrow_line"], 18, 282)
        text(bw, 10, y+23, bottom["task_line"], 18, 282)

    db.line([(300, 0), (300, 299)], fill=0, width=2)
    text(bw, 308, 6, "今日安排", 19, 86)
    db.line([(308, 28), (392, 28)], fill=0, width=1)
    row_height = min(34, 264 // max(1, len(schedule)))
    compact = row_height < 31
    y = 34
    for time_str, label, state in schedule:
        x = 311 if state == "running" else 308
        label_size = 17
        if not compact and "pixel12" in _configured_fonts() and _CJK.search(label):
            if _font(17, True, scale=scale).getlength(label) > 85*scale:
                label_size = 12
        if state == "next":
            left, top, right, bottom_y = 304, y-2, 398, y+row_height-3
            db.rectangle([left, top, right, bottom_y], fill=0)
            if compact:
                lines = [fitted(f"{time_str} {label}", 14, 87)]
            else:
                lines = [fitted(time_str, 16, 87), fitted(label, label_size, 87)]
            masks = [mask for mask in lines if mask is not None]
            gap = 1
            height = sum(mask.height for mask in masks) + gap*max(0, len(masks)-1)
            top += (bottom_y-top+1-height)//2
            for mask in masks:
                bw.paste(1, ((left+right+1-mask.width)//2, top), mask)
                top += mask.height+gap
        else:
            if state == "running":
                dr.rectangle([303, y-2, 307, y+row_height-3], fill=0)
            if compact:
                text(bw, x, y, time_str, 14, 36)
                limit = 382 if state == "done" else 396
                text(bw, x+36, y, label, 15, limit-x-36)
            else:
                text(bw, x, y, time_str, 16, 66)
                text(bw, x, y+14, label, label_size, 396-x)
            if state == "done":
                db.line([(384, y+5), (388, y+9), (395, y+1)], fill=0, width=2)
        y += row_height
    return (bw, red, _preview(bw, red)) if preview else (bw, red)


def render_m3_timer(remaining_str: str, label: str, elapsed_frac: float):
    """M3 study-timer mode: big remaining time, segment label, progress
    bar. BW only; updates on the minute partial path."""
    bw, red = Image.new("1", (250, 122), 1), Image.new("1", (250, 122), 1)
    db = ImageDraw.Draw(bw)
    db.text((10, 4), "剩余", font=_font(15), fill=0)
    db.text((8, 22), remaining_str, font=_font(56), fill=0)
    db.text((10, 88), label, font=_font(15), fill=0)
    db.rectangle([10, 110, 240, 119], outline=0, width=2)
    db.rectangle([12, 112, 10 + int(228 * max(0.0, min(1.0, elapsed_frac))), 117], fill=0)
    return bw, red, _preview(bw, red)


def render_m3_countdown(days: int, label: str):
    """M3 countdown plate: huge red day count. Changes daily, rides the
    morning full refresh."""
    bw, red = Image.new("1", (250, 122), 1), Image.new("1", (250, 122), 1)
    db, dr = ImageDraw.Draw(bw), ImageDraw.Draw(red)
    dr.text((10, 2), str(days), font=_font(72), fill=0)
    db.text((118, 30), "天", font=_font(28), fill=0)
    db.text((118, 66), label, font=_font(16), fill=0)
    db.line([(10, 92), (240, 92)], fill=0, width=2)
    db.text((10, 98), "先做最小一段，9分钟", font=_font(15), fill=0)
    return bw, red, _preview(bw, red)


def render_m3_clock(time_str: str, date_str: str, bottom_line: str, bottom_red: bool = False):
    """Small screen: big clock + one bottom line (next event or weather).
    BW plane only by default so minute updates stay on the partial path."""
    bw, red = Image.new("1", (250, 122), 1), Image.new("1", (250, 122), 1)
    db, dr = ImageDraw.Draw(bw), ImageDraw.Draw(red)
    clock, small = _font(56), _font(15)
    db.text((10, 2), date_str, font=small, fill=0)
    db.text((8, 24), time_str, font=clock, fill=0)
    db.line([(10, 92), (240, 92)], fill=0, width=2)
    (dr if bottom_red else db).text((10, 98), bottom_line, font=small, fill=0)
    return bw, red, _preview(bw, red)


def _fit(draw, text: str, size: int, max_w: int, *, heavy_han=False):
    f = _font(size, heavy_han=heavy_han)
    while size > 11 and draw.textlength(text, font=f) > max_w:
        size -= 1
        f = _font(size, heavy_han=heavy_han)
    return f


def render_m3_clock_v3(hour: int, minute: int, right_lines, line1, line2, progress=None):
    """M3 phase-1 clock (2026-12-13 design): red hour digits, red
    divider, clock raised to free a second line below, right column
    beside the clock. Red hour changes hourly, so the hour boundary
    takes a full refresh that also resets partial ghosting; minutes
    ride BW partials. No per-second content anywhere: each BLE
    connection costs ~20 s before the panel reacts, so everything
    updates at minute granularity, connections scheduled ahead of
    the minute boundary.

    right_lines: list of (text, is_red, font_size), top to bottom.
    line1/line2: (text, is_red). progress: (done, total) draws a
    segment progress bar on line 2's right side."""
    bw, red = Image.new("1", (250, 122), 1), Image.new("1", (250, 122), 1)
    db, dr = ImageDraw.Draw(bw), ImageDraw.Draw(red)
    clock = _font(58)
    hour_s = f"{hour:02d}"
    dr.text((6, 0), hour_s, font=clock, fill=0)
    hw = db.textlength(hour_s, font=clock)
    db.text((6 + hw, 0), f":{minute:02d}", font=clock, fill=0)
    # Right column beside the clock.
    y = 4
    for text, is_red, size in right_lines:
        (dr if is_red else db).text((170, y), text, font=_font(size), fill=0)
        y += size + 5
    # Red divider under the clock block.
    dr.line([(6, 68), (244, 68)], fill=0, width=3)
    t1, r1 = line1
    (dr if r1 else db).text((6, 74), t1, font=_fit(db, t1, 16, 238), fill=0)
    t2, r2 = line2
    max_w = 150 if progress else 238
    (dr if r2 else db).text((6, 98), t2, font=_fit(db, t2, 15, max_w), fill=0)
    if progress:
        done, total = progress
        db.rectangle([164, 102, 244, 113], outline=0, width=2)
        if total:
            db.rectangle([166, 104, 166 + int(76 * done / total), 111], fill=0)
    return bw, red, _preview(bw, red)


def render_m3_clock_v4(hour: int, minute: int, date_str: str, weather, line1, line2):
    """M3 phase-1 clock, final layout (user-refined 2026-12-13):
    date line on top (unchanged from the clock+next mockup), clock
    raised one line under it, red hour digits, red divider with a
    clear gap below the clock, weather + temperature range in the
    right column beside the clock, two text lines below the divider
    (next/running segment; minimum task). Red hour -> hourly full
    refresh doubles as ghosting reset; everything else BW partial
    at minute granularity (BLE connect ~20 s, scheduled ahead).

    weather: (condition, temp_range, extra) e.g. ("多云", "12~19°", "微风").
    line1/line2: (text, is_red)."""
    bw, red = Image.new("1", (250, 122), 1), Image.new("1", (250, 122), 1)
    db, dr = ImageDraw.Draw(bw), ImageDraw.Draw(red)
    db.text((8, 2), date_str, font=_font(15), fill=0)
    clock = _font(50)
    clock_y = 14
    hour_s = f"{hour:02d}"
    dr.text((6, clock_y), hour_s, font=clock, fill=0)
    hw = db.textlength(hour_s, font=clock)
    db.text((6 + hw, clock_y), f":{minute:02d}", font=clock, fill=0)
    # Weather block right of the clock.
    condition, temp_range, extra = weather
    db.text((168, clock_y + 4), condition, font=_font(17), fill=0)
    db.text((168, clock_y + 26), temp_range, font=_font(16), fill=0)
    if extra:
        db.text((168, clock_y + 45), extra, font=_font(12), fill=0)
    # Red divider placed from the actual glyph bottom + gap, so it
    # can never strike through the digits regardless of font metrics.
    glyph_bottom = db.textbbox((6, clock_y), f"{hour_s}:{minute:02d}", font=clock)[3]
    divider_y = glyph_bottom + 7
    dr.line([(6, divider_y), (244, divider_y)], fill=0, width=3)
    t1, r1 = line1
    (dr if r1 else db).text((6, divider_y + 6), t1, font=_fit(db, t1, 15, 238), fill=0)
    t2, r2 = line2
    (dr if r2 else db).text((6, divider_y + 23), t2, font=_fit(db, t2, 15, 238), fill=0)
    return bw, red, _preview(bw, red)
