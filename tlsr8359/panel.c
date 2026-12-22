#include <stdint.h>
#include "tl_common.h"
#include "drivers.h"
#include "board.h"
#include "eink_panel.h"
#include "canvas.h"

extern void radio_step(int allow_suspend);
static void output(GPIO_PinTypeDef pin,int level) {
    gpio_set_func(pin,AS_GPIO);
    gpio_write(pin,level);
    gpio_set_input_en(pin,0);
    gpio_set_output_en(pin,1);
}
static void delay_ms(unsigned ms) {
    u32 start=clock_time();
    while(clock_time()-start < ms*CLOCK_16M_SYS_TIMER_CLK_1MS) radio_step(0);
}
static void off(void *ctx) {
    output(PIN_CS,0);
    output(PIN_DC,0);
    output(PIN_RST,0);
    output(PIN_SCK,0);
    output(PIN_DATA,0);
    /* Factory idle path releases PB7 with pull-up. */
    gpio_set_func(PIN_PWR,AS_GPIO);
    gpio_set_output_en(PIN_PWR,0);
    gpio_setup_up_down_resistor(PIN_PWR,PM_PIN_PULLUP_10K);
}
static int wait_idle(void *ctx,uint32_t timeout) {
    u32 start=clock_time();
    delay_ms(2);
    while(!!gpio_read(PIN_BUSY)==BUSY_ACTIVE) {
        if(clock_time()-start >= timeout*CLOCK_16M_SYS_TIMER_CLK_1MS) return -1;
        radio_step(timeout>=30000);
    }
    return 0;
}
static int reset(void *ctx) {
    off(ctx);
    delay_ms(10);
    gpio_setup_up_down_resistor(PIN_PWR,PM_PIN_UP_DOWN_FLOAT);
    output(PIN_PWR,PWR_ACTIVE);
    delay_ms(100);
    gpio_write(PIN_CS,1);
    gpio_write(PIN_RST,1);
    delay_ms(10);
    gpio_write(PIN_RST,0);
    delay_ms(10);
    gpio_write(PIN_RST,1);
    delay_ms(10);
    return wait_idle(ctx,2000);
}
static void send(int dc,const u8 *p,size_t n) {
    while(n--) {
        gpio_write(PIN_CS,0);
        gpio_write(PIN_DC,dc);
        u8 v=*p++;
        for(int b=7;b>=0;b--) {
            gpio_write(PIN_SCK,0);
            gpio_write(PIN_DATA,(v>>b)&1);
            gpio_write(PIN_SCK,1);
        }
        gpio_write(PIN_CS,1);
    }
}
static int command(void *ctx,u8 cmd,const u8 *p,size_t n) {
    send(0,&cmd,1);
    if(n) send(1,p,n);
    return 0;
}
static int data(void *ctx,const u8 *p,size_t n) {
    send(1,p,n);
    radio_step(0);
    return 0;
}
/* Read both temperature bytes in one transaction, MSB first. */
static int temperature(void) {
    command(0,0x1b,0,0);
    gpio_set_output_en(PIN_DATA,0);
    gpio_set_input_en(PIN_DATA,1);
    gpio_write(PIN_CS,0);
    gpio_write(PIN_SCK,0);
    gpio_write(PIN_DC,1);
    unsigned v=0;
    for(int i=0;i<16;i++) {
        v=(v<<1)|!!gpio_read(PIN_DATA);
        gpio_write(PIN_SCK,1);
        gpio_write(PIN_SCK,0);
    }
    gpio_write(PIN_CS,1);
    output(PIN_DATA,0);
    return (int8_t)(v>>8);
}

static int last_temp=-128;
int panel_temperature(void){ return last_temp; }
static int cold,completed,part;
static u8 layout_bytes,drive_frames;
u8 panel_info[10];
void panel_select(u8 width,u8 frames) { layout_bytes=width; drive_frames=frames; }
#define CMD(op,...) command(0,op,(const u8[]){__VA_ARGS__},sizeof((const u8[]){__VA_ARGS__}))
static void read_bytes(u8 op,u8 *dst,int n,int late) {
    command(0,op,0,0);
    gpio_set_output_en(PIN_DATA,0);
    gpio_set_input_en(PIN_DATA,1);
    gpio_write(PIN_CS,0);
    gpio_write(PIN_SCK,0);
    gpio_write(PIN_DC,1);
    while(n--) {
        u8 b=0;
        for(int i=0;i<8;i++) {
            if(late) gpio_write(PIN_SCK,1);
            b=(b<<1)|!!gpio_read(PIN_DATA);
            if(!late) gpio_write(PIN_SCK,1);
            gpio_write(PIN_SCK,0);
        }
        *dst++=b;
    }
    gpio_write(PIN_CS,1);
    output(PIN_DATA,0);
}
/* Volatile register only. No display activation during identification. */
int panel_probe(void) {
    static u8 test[153],got[153];
    if(reset(0)) { off(0); return -1; }
    CMD(0x12);
    if(wait_idle(0,2000)) { off(0); return -1; }
    read_bytes(0x2f,panel_info,1,0);
    for(int i=0;i<153;i++) test[i]=(i*37+0x53)&0x77;
    for(int phase=0;phase<2;phase++) {
        command(0,0x32,test,153);
        read_bytes(0x33,got,153,phase);
        int n=0;
        while(n<153 && got[n]==test[n]) n++;
        panel_info[1+phase]=n;
        panel_info[3+phase]=got[0];
    }
    CMD(0x12);
    int rc=wait_idle(0,2000);
    off(0);
    return rc;
}
static void differential(void) {
    /* Old in 0x26, new in 0x24. Only LUT1 and LUT2 drive changed pixels.
       Keep the voltage settings loaded by the panel's own OTP. */
    u8 table[153]={0};
    unsigned stride=layout_bytes==153 ? 12 : 10;
    table[stride]=0x80;
    table[2*stride]=0x40;
    table[5*stride]=drive_frames;
    if(layout_bytes==153) for(int i=144;i<150;i++) table[i]=0x22;
    CMD(0x21,0);
    CMD(0x3c,0xc0);
    command(0,0x32,table,layout_bytes);
}
static int start_frame(void *ctx,u8 partial) {
    part=partial;
    panel_info[6]=panel_info[7]=0;
    completed=cold=0;
    if(partial && ((layout_bytes!=100 && layout_bytes!=153) ||
                   drive_frames<3 || drive_frames>16)) return -1;
    if(reset(ctx)) return -1;
    CMD(0x12);
    if(wait_idle(ctx,2000)) return -1;
    CMD(0x74,0x54); CMD(0x7e,0x3b);
    CMD(0x2b,4,0x63); CMD(0x0c,0x8b,0x9c,0x96,0x0f);
    CMD(0x01,249,0,0); CMD(0x11,1); CMD(0x18,0x80);
    CMD(0x44,0,15); CMD(0x45,249,0,0,0); CMD(0x3c,1);
    CMD(0x22,0xa1); CMD(0x20);
    if(wait_idle(ctx,3000)) return -1;
    int temp=temperature();
    panel_info[5]=temp;
    last_temp=temp>=-40 && temp<=85 ? temp : -128;
    if(partial && (temp<10 || temp>45)) return -2;
    cold=temp<10;
    if(cold) {
        CMD(0x3d,9,9); CMD(0x3e,1,0x11,0x0c); CMD(0x3f,7);
    }
    CMD(0x22,0xb1); CMD(0x20);
    if(wait_idle(ctx,3000)) return -1;
    if(partial) differential();
    else CMD(0x21,3);
    return 0;
}
static int stream(void *ctx,u8 ram,uint16_t offset,const u8 *pixels,u8 count) {
    if(!offset) {
        CMD(0x4e,0); CMD(0x4f,249,0); CMD(ram);
    }
    /* The clock renderer already supplies red as 1 = ink. */
    return data(ctx,pixels,count);
}
static int finish_frame(void *ctx,u8 partial);
static void sleep_frame(void *ctx);
/* Four test squares, two fixed side bars and a red reference line. */
int panel_blocks(int change) {
    if(start_frame(0,change)) { off(0); return -1; }
    for(int plane=0;plane<2;plane++) {
        for(unsigned x=0;x<250;x++) {
            u8 row[16];
            for(int y=0;y<16;y++) row[y]=(!plane || change)?255:0;
            if(x>=49 && x<201 && (x-49)%40<32) {
                int index=(x-49)/40;
                if(!plane || change) {
                    int black=change && !plane ? (index==0 || index==2) : index<2;
                    if(black) row[5]=row[6]=row[7]=row[8]=0;
                }
            }
            if(x>=19 && x<231) {
                if(plane && !change) row[10]=0x3c;
                if((!plane || change) && (x<23 || x>=227)) row[5]=row[6]=row[7]=row[8]=0;
            }
            stream(0,plane?0x26:0x24,x*16,row,16);
        }
    }
    int rc=finish_frame(0,change);
    sleep_frame(0);
    return rc;
}
static int write_frame(void *ctx,u8 ram,uint16_t offset,const u8 *pixels,u8 count) {
#ifdef M3_AUTO_CLOCK
    if((ram!=0x24 && ram!=0x26) || offset+count>4000 || count%16 || offset%16) return -1;
    return stream(ctx,ram,offset,pixels,count);
#else
    ek_io target={ctx,0,stream,0,0};
    return canvas_write(&target,part,ram,offset,pixels,count);
#endif
}
static int finish_frame(void *ctx,u8 partial) {
    if(partial!=part || (partial && !layout_bytes)) return -1;
    CMD(0x22,0xc7); CMD(0x20);
    /* The stock driver samples BUSY after 100 ms. Require an actual
       busy phase before accepting idle as completion of a full frame. */
    u32 start=clock_time();
    while(!!gpio_read(PIN_BUSY)!=BUSY_ACTIVE) {
        if(clock_time()-start>=1000u*CLOCK_16M_SYS_TIMER_CLK_1MS) return -1;
        radio_step(0);
    }
    if(wait_idle(ctx,60000)) return -1;
    unsigned ms=(clock_time()-start)/CLOCK_16M_SYS_TIMER_CLK_1MS;
    panel_info[6]=ms;
    panel_info[7]=ms>>8;
    completed=1;
    return 0;
}
static void sleep_frame(void *ctx) {

    if(completed) {
        if(cold) CMD(0x72,0x80);
        CMD(0x10,1);
    }
    off(ctx);
}
ek_io panel_init(void) {
    gpio_set_func(PIN_BUSY,AS_GPIO);
    gpio_set_output_en(PIN_BUSY,0);
    gpio_set_input_en(PIN_BUSY,1);
    gpio_setup_up_down_resistor(PIN_BUSY,PM_PIN_PULLUP_1M);
    off(0);
    ek_io io={0,start_frame,write_frame,finish_frame,sleep_frame};
    return io;
}
