"""Host SPI tests for ZKC42V. No hardware required."""
import subprocess,tempfile
from pathlib import Path
from test_native import PANEL_MOCK_HAL_H,PANEL_TEST_HARNESS_C,FW_DIR,find_host_cc
from gateway42_vector import vector

def test_screen42():
    host=PANEL_TEST_HARNESS_C.split('int main(void)')[0].replace('data[4096]','data[15000]')+r"""
extern void panel42_select(uint8_t);
extern int panel42_show(const uint8_t *,uint8_t);
int main(void){
    uint8_t frame[30000];
    for(unsigned i=0;i<sizeof frame;i++)frame[i]=(uint8_t)(i*17);
    panel_init_pins();
    panel_bind_hooks(mock_now_ms,mock_pump);
    for(int profile=-1;profile<=3;profile++){
        int partial=profile>=0;
#ifdef ZKC42_PARTIAL
        if(partial)panel42_select(profile);
        if(profile==3){assert(panel42_show(frame,1)!=0 && !spi_clk_on);break;}
#endif
        log_n=0;
#ifndef ZKC42_PARTIAL
        if(partial){assert(panel42_show(frame,1)!=0);break;}
#endif
        assert(panel42_show(frame,partial)==0);
        assert(!spi_clk_on && !(gpio_out & (1u<<PIN_EPD_EN)));
        assert(find_cmd(0x4e)->len==2);
        for(int plane=0;plane<2;plane++){
            const epd_cmd_log_t *log=find_cmd(plane?0x26:0x24);
            assert(log && log->len==15000 && !memcmp(log->data,frame+plane*15000,15000));
        }
        assert(logs[log_n-1].cmd==0x20 && logs[log_n-2].cmd==0x22);
        assert(logs[log_n-2].data[0]==(partial?0xcf:0xf7));
        assert(!find_cmd(3) && !find_cmd(4) && !find_cmd(0x2c));
        const epd_cmd_log_t *lut=find_cmd(0x32);
        if(partial){
            assert(find_cmd(0x22)->data[0]==0xb1 && lut && lut->len==227);
            for(int lane=0;lane<5;lane++){
                const uint8_t *v=lut->data+42*lane;
                int frames=0;
                int final=lane==2?1:lane==3?2:0;
                for(int group=0;group<6;group++,v+=7){
                    if(group>=(profile?3:1)){assert(!v[0]);continue;}
                    int len=!profile?16:group==0?2:group==1?(profile==1?6:4):(profile==1?40:50);
                    assert(v[0]==(!profile||group==2||(profile==1&&group==1)?1:2) && v[5]==1 && !v[6]);
                    assert(!v[3] && !v[4]);
                    int opposite=final?3-final:0;
                    assert(v[1]==((!profile||group==2?final:opposite)*64+len));
                    assert(v[2]==(!profile||group==2?0:final*64+len));
                    frames+=v[0]*((v[1]&63)+(v[2]&63));
                }
                assert(frames==(profile==2?74:profile==1?60:16));
            }
            assert(lut->data[224]==2);
        }else assert(!lut);
    }
    log_n=0;
    assert(panel42_show(NULL,0)==0);
    assert(find_cmd(0x24)->data[0]==42 && find_cmd(0x26)->data[14950]==12);
    busy_stuck=1;
    assert(panel42_show(frame,0)!=0);
    assert(!spi_clk_on && !(gpio_out & (1u<<PIN_EPD_EN)));
}
"""
    with tempfile.TemporaryDirectory() as tmp:
        root=Path(tmp)
        (root/'panel_mock_hal.h').write_text(PANEL_MOCK_HAL_H)
        (root/'pattern42.h').write_text('static const uint8_t pattern[30000]={[14950]=42,[15000]=12};')
        (root/'host.c').write_text(host)
        for flags in ([],['-DZKC42_PARTIAL']):
            exe=root/'check.exe'
            subprocess.run(find_host_cc()+['-std=c11','-Wall','-Wextra','-Werror','-DPANEL_HOST_MOCK','-DZKC42_TEST',*flags,
                f'-I{root}',f'-I{FW_DIR}',str(FW_DIR/'panel.c'),str(root/'host.c'),'-o',str(exe)],check=True)
            subprocess.run([str(exe)],check=True)
    from PIL import Image
    a=vector(3)
    assert a['bw']==0x3ee50f0c and a['red']==0x6bae2a18
    for n in (4,44):
        b=vector(n)
        assert a['red']==b['red'] and a['bw']!=b['bw']
    def pixels(n):
        with Image.open(FW_DIR.parent/'dist'/f'gateway42-{n}.png') as image:
            return list(image.get_flattened_data() if hasattr(image,"get_flattened_data") else image.getdata())
    changes=set(zip(pixels(3),pixels(44)))
    white,black,red=(255,255,255),(0,0,0),(255,0,0)
    assert changes=={(white,black),(black,white),(red,red),(white,white),(black,black)}
    print('PASS native rows, XIP orientation, 2 planes, full/partial, timeout shutdown and red stability')
if __name__=='__main__':
    test_screen42()

