"""Replay unmodified HTML packets into both M3 tag builds and check the digest."""
import base64
import json
from pathlib import Path
import subprocess
import sys
import tempfile

from playwright.sync_api import sync_playwright

root=Path(__file__).resolve().parents[1]
sys.path.insert(0,str(root.parent/'tlsr8359'))
import native

RUNNER=r'''
#define main testmain
#include "test_clock.c"
#undef main
int main(void){
    memset(sectors,255,sizeof sectors);
    memset(photo,255,sizeof photo);
    clock_init(&c);c.temperature=sensor;c.voltage_mv=voltage;
    FILE *f=fopen("html.bin","rb");
    assert(f);
    uint8_t q[20];
    int n=0,images=0;
    while((n=fgetc(f))!=EOF){
        assert(n>=1 && n<=20 && fread(q,1,n,f)==(unsigned)n);
        clock_command(&c,q,n,reply,0);
        assert(!reply[1]);
        if(q[0]==0x50 || q[0]==0x52 || q[0]==0x4f){
            const uint8_t query=0x56;
            uint32_t count=c.refresh_count;
            clock_command(&c,&query,1,reply,0);
            assert(count==c.refresh_count);
            if(q[0]==0x50)assert(reply[1]!=0);
            if(q[0]==0x4f && c.image_ok){
                assert(!reply[1] && reply[16]==1);
                uint32_t crc,gen,len;
                memcpy(&crc,reply+4,4);memcpy(&gen,reply+8,4);memcpy(&len,reply+12,4);
                assert(len==(CARD_SIZE==1264?5664:8144));
                assert(gen==c.generation && crc==~ek_crc32(~0u,photo+16,len));
                images++;
            }
        }
        assert(!clock_paint(&c,&io));
    }
    fclose(f);assert(images);
    const uint8_t query=0x56;
    photo[16]^=1;
    clock_command(&c,&query,1,reply,0);
    assert(reply[1]!=0);
    return 0;
}
'''
with tempfile.TemporaryDirectory() as tmp, sync_playwright() as pw:
    folder=Path(tmp)
    mock=(native.shared/'tests/m3_editor.js').read_text(encoding='utf8')
    path=folder/'mock.html'
    path.write_text(native.page().replace('</html>','<script>'+mock+'</script></html>'),encoding='utf8')
    with pw.chromium.launch(channel='chrome') as browser:
        page=browser.new_page()
        page.goto(path.as_uri())
        page.wait_for_function("document.querySelector('samp')?.textContent.length>0")
        result=page.locator('samp').inner_text()
        assert not result.startswith('ERROR'),result[:300]
        scenes=json.loads(result)
    for hi in [False,True]:
        for f in ['src/m3_clock.c','include/m3_clock.h','include/clock_assets.h','tests/test_clock.c']:
            p=native.shared/f
            s=p.read_text(encoding='utf8')
            if hi:
                s=s.replace('2756','4000') if f=='tests/test_clock.c' else native.source(p.name,s)
            (folder/p.name).write_text(s,encoding='utf8')
        (folder/'main.c').write_text(RUNNER)
        subprocess.run(['gcc','-I.', '-I',native.shared/'include','main.c','m3_clock.c',native.shared/'src/eink.c','-o','run.exe'],cwd=folder,check=True)
        for scene in scenes[4+int(hi)]['scenes'][2:]:
            (folder/'html.bin').write_bytes(base64.b64decode(scene['packets']))
            subprocess.run([folder/'run.exe'],cwd=folder,check=True)
        print('PASS',250 if hi else 212,'HTML canvas writes, generation, non-mutating read, invalid flash')
