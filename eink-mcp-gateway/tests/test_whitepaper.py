"""Every documented route must exist, and new handlers need an index entry."""
import ast
from pathlib import Path
import re
import unittest

ROOT = Path(__file__).resolve().parents[1]


class WhitepaperTest(unittest.TestCase):
    def test_route_index(self):
        routes = set()
        for path in (ROOT / 'vps').glob('*.py'):
            for node in ast.walk(ast.parse(path.read_text(encoding='utf-8-sig'))):
                if not isinstance(node, ast.FunctionDef):
                    continue
                for dec in node.decorator_list:
                    if not (isinstance(dec, ast.Call) and isinstance(dec.func, ast.Attribute)
                            and isinstance(dec.func.value, ast.Name) and dec.func.value.id == 'app'
                            and dec.func.attr in ('get','post','put','delete','patch')):
                        continue
                    url = re.sub(r'<(?:\w+:)?(\w+)>', r'{\1}', dec.args[0].value)
                    routes.add(dec.func.attr.upper() + ' ' + url)
        code = (ROOT / 'gateway/src/management.cpp').read_text(encoding='utf8')
        for url, method in re.findall(r'server\.on\("([^"]+)",\s*HTTP_(\w+)', code):
            routes.add(method + ' ' + url)
        doc = (ROOT / 'docs/API-WHITEPAPER.zh-CN.md').read_text(encoding='utf8')
        doc = doc.split('## 附录 A', 1)[1]
        index = re.findall(r'^\| `((?:GET|POST|PUT|PATCH|DELETE) /[^`]*)` \|',doc,re.M)
        self.assertEqual(set(index), routes)
        self.assertEqual(len(index),len(routes))
