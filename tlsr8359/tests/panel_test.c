#include <assert.h>
#include <stdio.h>
#include <string.h>
#include <stdint.h>
#ifdef _WIN32
#include <io.h>
#include <fcntl.h>
#endif
typedef uint8_t u8;
typedef uint32_t u32;
typedef int GPIO_PinTypeDef;
enum { GPIO_PA1, GPIO_PB4, GPIO_PB5, GPIO_PB6, GPIO_PB7, GPIO_PD4, GPIO_PD7,
 AS_GPIO, PM_PIN_PULLUP_10K, PM_PIN_UP_DOWN_FLOAT, PM_PIN_PULLUP_1M,
 CLOCK_16M_SYS_TIMER_CLK_1MS=16000 };
#include "../board.h"
static int pins[7],enabled[7],temp,reads,cmd,cold_count,trigger,asleep,stuck;
static unsigned count[2],byte,bits;
static u8 frame[2][4000];
static u8 lut[153];
static int lut_count;
static void gpio_set_func(int pin,int fn){}
static void gpio_set_input_en(int pin,int en){}
static void gpio_setup_up_down_resistor(int pin,int pull){}
static void gpio_set_output_en(int pin,int en){enabled[pin]=en;}
static void gpio_write(int pin,int val) {
    if(pin==PIN_SCK && val && !pins[pin] && !pins[PIN_CS] && enabled[PIN_DATA]){
        byte=byte*2+pins[PIN_DATA];
        if(++bits==8){
            if(!pins[PIN_DC]) cmd=byte;
            else if(cmd==0x32) {assert(lut_count<153);lut[lut_count++]=byte;}
            else if(cmd==0x24 || cmd==0x26){
                int p=cmd==0x26;
                assert(count[p]<4000);
                frame[p][count[p]++]=byte;
            } else if(cmd==0x3d && byte==9) cold_count++;
            else if(cmd==0x22 && byte==0xc7) trigger++;
            else if(cmd==0x10 && byte==1) asleep++;
            byte=bits=0;
        }
    }
    pins[pin]=val;
}
static int busy_samples;
static int gpio_read(int pin){
    if(pin==PIN_BUSY) return stuck || (trigger && busy_samples++<3);
    assert(cmd==0x1b && !enabled[PIN_DATA] && reads<16);
    return ((temp<<8)>>(15-reads++))&1;
}
static u32 clock_time(void){static u32 t;return t+=16000;}
void radio_step(int suspend){}
#include "panel.c"
int main(void){
#ifdef _WIN32
    /* Pixel bytes must not undergo the CRT's LF/CRLF conversion. */
    _setmode(_fileno(stdin),_O_BINARY);
    _setmode(_fileno(stdout),_O_BINARY);
#endif
    ek_io io=panel_init();
    u8 src[2][2756];
    assert(fread(src,1,sizeof src,stdin)==sizeof src);
    assert(io.prepare(io.context,1)!=0 && io.refresh(io.context,1)!=0 && !trigger);
    for(int run=0;run<3;run++){
        int partial=0;
        temp=run==0 ? 10 : run==1 ? 9 : 255;
        busy_samples=reads=count[0]=count[1]=cold_count=trigger=asleep=0;
        assert(!io.prepare(io.context,partial));
        for(int p=0;p<2;p++){
            for(int j=0;j<2756;j+=52)
                assert(!io.write(io.context,p?0x26:0x24,j,src[p]+j,52));
            assert(count[p]==4000);
            for(int x=0;x<250;x++) for(int y=0;y<128;y++){
                int bit=partial||!p;
                if(x>=19 && x<231 && y>=9 && y<113)
                    bit=!!(src[p][(x-19)*13+(y-9)/8]&(128>>((y-9)%8)));
                assert(bit==!!(frame[p][x*16+y/8]&(128>>(y%8))));
            }
        }
        assert(!io.refresh(io.context,partial));
        io.off(io.context);
        assert(reads==(partial?0:16) && cold_count==((run==1||run==2)?2:0));
        assert(trigger==1 && asleep==1 && !enabled[PIN_PWR]);
        if(!run) fwrite(frame,1,sizeof frame,stdout);
    }
    trigger=asleep=0;
    reads=0; busy_samples=10;
    assert(!io.prepare(io.context,0));
    assert(io.refresh(io.context,0)!=0);
    io.off(io.context);
    assert(!asleep && !enabled[PIN_PWR]);
    stuck=1;
    assert(io.prepare(io.context,0)!=0);
    io.off(io.context);
    assert(!enabled[PIN_PWR]);
    stuck=0; temp=23;
    for(int run=0;run<3;run++){
        busy_samples=reads=count[0]=count[1]=cold_count=trigger=asleep=lut_count=0;
        int lut_size=run==2?153:100;
        panel_select(lut_size,8);
        assert(!panel_blocks(run!=0));
        assert(trigger==1 && asleep==1 && count[0]==4000 && count[1]==4000);
        if(run){
            int stride=run==2?12:10;
            assert(lut_count==lut_size && lut[stride]==128 && lut[2*stride]==64 && lut[5*stride]==8);
            for(int x=0;x<250;x++) for(int j=0;j<16;j++){
                int diff=(x>=89 && x<121)||(x>=129 && x<161);
                assert((frame[0][16*x+j]^frame[1][16*x+j])==((diff && j>=5 && j<=8)?255:0));
            }
        } else assert(lut_count==0);
    }
}


