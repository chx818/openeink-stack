"""Native TLSR M3 layout. Never edit the shared CC2640 source or its page."""
from pathlib import Path

root=Path(__file__).resolve().parent
shared=root.parent/'cc2640/firmware'

def assets():
    return (root/'native_assets.h').read_text(encoding='utf8')

def source(name,text):
    if name=='m3_clock.h':return text.replace('1264u','1728u')
    if name=='clock_assets.h':return assets()
    if name!='m3_clock.c':return text
    return text.replace('0x3143334d','0x3243334d')

def page():
    return (shared/'tools/m3-clock.html').read_text(encoding='utf8')
