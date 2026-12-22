"""M3 asset packs + gateway-side frame composition (simulation).

Division of labor that keeps Muse out of the minute loop:
- VPS renders static text strips (date line, event labels, unit
  words) once per day plan into small 1bpp bitmaps: the asset pack.
- The ESP32-S3 gateway caches the pack + schedule, then composes
  each minute's M3 frame locally: digit glyphs for HH:MM and
  minutes-to-next, pasted label bitmaps, progress-bar rectangles.
  No CJK font is needed on the gateway; digits are 12 tiny glyphs.
- This module simulates that composition in Python so the contract
  (bitmap sizes, layout coordinates) is testable before firmware.
"""
from __future__ import annotations

from PIL import Image, ImageDraw

from renderer import _font

M3_W, M3_H = 250, 122
DIGIT_W, DIGIT_H = 34, 56  # gateway digit glyph cell at clock size


def render_strip(text: str, font_size: int = 15) -> Image.Image:
    """Render one text strip to a tight 1bpp bitmap (VPS side)."""
    fnt = _font(font_size)
    probe = ImageDraw.Draw(Image.new("1", (4, 4), 1))
    w = int(probe.textlength(text, font=fnt)) + 2
    img = Image.new("1", (max(w, 1), font_size + 6), 1)
    ImageDraw.Draw(img).text((1, 1), text, font=fnt, fill=0)
    return img


def build_asset_pack(date_str: str, labels: list[str], weather: tuple[str, str] | None = None) -> dict:
    """Asset pack the VPS pushes to the gateway with the day plan.

    weather=(condition, temp_range) adds the M3 right-column strips;
    both are VPS-rendered text so the gateway needs no CJK font and
    no degree/tilde glyphs of its own."""
    pack = {"date_strip": render_strip(date_str)}
    for label in labels:
        pack[f"label:{label}"] = render_strip(label)
    pack["unit:minutes_later"] = render_strip("分钟后")
    pack["unit:running"] = render_strip("进行中")
    if weather:
        condition, temp_range = weather
        pack["weather_condition"] = render_strip(condition, 17)
        pack["weather_temp"] = render_strip(temp_range, 16)
    return pack


def _draw_digits(draw: ImageDraw.ImageDraw, text: str, x: int, y: int) -> int:
    """Gateway digit rendering: digits + colon only, built-in glyphs.
    Simulated here with the CJK font's digits at clock size."""
    fnt = _font(56)
    draw.text((x, y), text, font=fnt, fill=0)
    return x + int(draw.textlength(text, font=fnt))


def compose_m3_clock_frame(pack: dict, time_str: str, next_label: str | None, minutes_to_next: int | None) -> Image.Image:
    """Compose one M3 clock frame exactly as the gateway would:
    paste cached strips, draw digits, draw the divider. No text
    rendering beyond digits happens on the gateway."""
    frame = Image.new("1", (M3_W, M3_H), 1)
    draw = ImageDraw.Draw(frame)
    frame.paste(pack["date_strip"], (10, 2))
    _draw_digits(draw, time_str, 8, 24)
    draw.line([(10, 92), (240, 92)], fill=0, width=2)
    if next_label:
        x = 10
        frame.paste(pack[f"label:{next_label}"], (x, 98))
        x += pack[f"label:{next_label}"].width + 4
        if minutes_to_next is not None and minutes_to_next > 0:
            num = str(minutes_to_next)
            fnt = _font(15)
            draw.text((x, 98), num, font=fnt, fill=0)
            x += int(draw.textlength(num, font=fnt)) + 2
            frame.paste(pack["unit:minutes_later"], (x, 98))
        elif minutes_to_next == 0:
            frame.paste(pack["unit:running"], (x, 98))
    return frame


def compose_m3_timer_frame(pack: dict, label: str, remaining_display: str, elapsed_frac: float) -> Image.Image:
    frame = Image.new("1", (M3_W, M3_H), 1)
    draw = ImageDraw.Draw(frame)
    frame.paste(pack.get("label:剩余", render_strip("剩余")), (10, 4))
    _draw_digits(draw, remaining_display, 8, 22)
    frame.paste(pack[f"label:{label}"], (10, 88))
    draw.rectangle([10, 110, 240, 119], outline=0, width=2)
    draw.rectangle([12, 112, 10 + int(228 * max(0.0, min(1.0, elapsed_frac))), 117], fill=0)
    return frame
