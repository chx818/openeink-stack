import sys
import unittest
from pathlib import Path
from unittest.mock import patch

from PIL import Image

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / 'vps'))
import renderer


class PixelTypeTests(unittest.TestCase):
    def setUp(self):
        folder = ROOT / 'fonts' / 'pixel'
        files = {12: folder / 'fusion-pixel-12px-monospaced-zh_hans.ttf',
                 16: folder / 'ZhengGeDianHei-16.ttf'}
        if not all(p.is_file() for p in files.values()):
            self.skipTest('optional pixel fonts unavailable')
        config = {f'pixel{n}': (p, 0) for n, p in files.items()}
        config['regular'] = (files[16], 0)
        for fn in (renderer._font, renderer._vector_font, renderer._pixel_face, renderer._cell):
            fn.cache_clear()
            self.addCleanup(fn.cache_clear)
        self.enterContext(patch.object(renderer, '_configured_fonts', return_value=config))

    def test_grid_and_latin(self):
        for size, step in [(12, 12), (14, 12), (15, 16), (18, 16), (26, 24), (32, 32), (52, 48)]:
            font = renderer._font(size)
            self.assertEqual(font.getlength('日期'), step*2)
            self.assertEqual(font.getlength('12:34'), font.vector.getlength('12:34'))
            self.assertEqual(font.getlength('第2天'), step*2 + font.vector.getlength('2'))

    def test_supersampling_keeps_native_pixels(self):
        for size in (12, 15, 24, 32):
            def mask(scale):
                data = renderer._font(size, scale=scale).getmask('星期二')
                return Image.frombytes('L', data.size, bytes(data))
            one, high = mask(1), mask(3)
            self.assertEqual(high.size, (one.width*3, one.height*3))
            self.assertEqual(one.resize(high.size, Image.Resampling.NEAREST).tobytes(), high.tobytes())
            self.assertEqual(set(one.tobytes()), {0, 255})

    def test_date_strip_fits(self):
        font = renderer._font(15, True)
        _, _, w, h = font.getbbox('2026年12月15日 星期二', anchor='lt')
        self.assertLessEqual(w, 204)
        self.assertLessEqual(h, 15)

    def test_only_han_gets_extra_ink(self):
        for size in (12, 16, 24, 32):
            for scale in (1, 3):
                normal = renderer._font(size, scale=scale)
                heavy = renderer._font(size, scale=scale, heavy_han=True)
                for text in ('08:30 ABC', '2026', '\uff11\uff12\uff1a'):
                    self.assertEqual(bytes(normal.getmask(text)), bytes(heavy.getmask(text)))
                text = '\u5e7412\u6708'
                def ink(font):
                    data = font.getmask(text)
                    return Image.frombytes('L', data.size, bytes(data))
                a, b = ink(normal), ink(heavy)
                self.assertEqual(a.size, b.size)
                box = (heavy.step, 0, a.width-heavy.step, a.height)
                self.assertEqual(a.crop(box).tobytes(), b.crop(box).tobytes())
                self.assertGreater(sum(b.tobytes()), sum(a.tobytes()))
                self.assertEqual(normal.getlength(text), heavy.getlength(text))

    def test_home_schedule_weight(self):
        import templates
        def schedule():
            layers, *_ = templates.render(templates.PRESETS['home_minimal'],
                                          dict(width=400, height=300), dict(line2='重测19:30'))
            return layers[0].crop((9, 70, 391, 86))
        current = schedule()
        def regular(size, bold=False, **kw):
            return renderer._font(size, bold, **dict(kw, heavy_han=False))
        with patch.object(templates, '_font', side_effect=regular):
            old = schedule()
        self.assertGreater(current.histogram()[0], old.histogram()[0])
        digits = (32, 0, current.width, current.height)
        self.assertGreater(current.crop(digits).histogram()[0], 0)
        self.assertEqual(current.crop(digits).tobytes(), old.crop(digits).tobytes())

    def test_large_home_notes_and_red_isolation(self):
        from templates import PRESETS, render
        def layers(body):
            values = dict(date_line='12月16日 星期三', countdown_short='教资笔试 80天',
                          line1='数量资料10题', line2='19:30 复习 · 20:20 练习 · 21:40 检查',
                          notes=[dict(title='每日速记', body=body)]*3)
            return render(PRESETS['home_minimal'], dict(width=400, height=300), values)[0]
        black, red = layers('中文'*70)
        changed, same_red = layers('复习')
        self.assertEqual(red.tobytes(), same_red.tobytes())
        self.assertNotEqual(black.tobytes(), changed.tobytes())
        for y in (150, 199, 248):
            self.assertGreater(red.crop((9, y, 194, y+24)).histogram()[0], 0)
            self.assertGreater(black.crop((9, y+26, 391, y+42)).histogram()[0], 0)
        for layer in (black, red):
            self.assertEqual(layer.crop((0, 295, 400, 300)).histogram()[0], 0)


class HomeReadabilityTests(unittest.TestCase):
    def test_long_schedule_uses_two_rows_above_divider(self):
        from templates import PRESETS, render
        info = dict(width=400, height=300)
        def paint(schedule):
            return render(PRESETS['home_minimal'], info, {'line2': schedule})[0]
        blank, red = paint('')
        bw, updated_red = paint('19:30 Evening review · 20:20 Practice · 21:40 Homework')
        self.assertEqual(red.tobytes(), updated_red.tobytes())
        for y in (76, 95):
            self.assertGreater(bw.crop((14, y, 386, y+18)).histogram()[0], 0)
        box = (0, 116, 400, 300)
        self.assertEqual(blank.crop(box).tobytes(), bw.crop(box).tobytes())
