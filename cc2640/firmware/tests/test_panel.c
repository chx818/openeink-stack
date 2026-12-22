#include "eink_panel.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>
static unsigned commands,activated,off_,resets,waits,wave_writes;static uint8_t last_x,last_y[2],wave[70];static size_t wave_len;static int fail;static uint8_t last_update,ram_option,border,vcom_register;
static int cmd(void*c,uint8_t op,const uint8_t*d,size_t n){(void)c;commands++;if(fail)return -1;
 /* Explicit forbid list for OTP/control functions: no hidden programming. */
 assert(op!=0x28&&op!=0x29&&op!=0x2A&&op!=0x2B&&op!=0x30&&op!=0x31&&op!=0x36&&op!=0x37);
 if(op==0x21){assert(n==1);ram_option=d[0];}if(op==0x3C){assert(n==1);border=d[0];}
 if(op==0x2C){assert(n==1);vcom_register=d[0];}
 if(op==0x22){assert(n==1);last_update=d[0];}if(op==0x20&&last_update==0xC7)activated++;if(op==0x4E){assert(n==1);last_x=d[0];}if(op==0x4F){assert(n==2);memcpy(last_y,d,2);}if(op==0x32){wave_writes++;wave_len=n;memcpy(wave,d,n);}return 0;
}
static int data(void*c,const uint8_t*d,size_t n){(void)c;(void)d;return n?0:-1;}
static int reset(void*c){(void)c;resets++;return 0;}
static uint32_t busy_ms, last_timeout;
static int wait_(void*c,uint32_t timeout){(void)c;waits++;last_timeout=timeout;return fail||busy_ms>timeout?-1:0;}
static void off(void*c){(void)c;off_++;}

int main(void){ep_panel p;ep_bus bus={0,cmd,data,reset,wait_,off};ek_io io;uint8_t b[4]={1,2,3,4};unsigned a;
 ep_panel_init(&p,&ek_xl3n,&bus);io=ep_panel_io(&p);assert(!io.prepare(io.context,1));assert(wave_len==70);assert(wave[7]==0x82&&wave[14]==0x50);
 for(a=0;a<7;a++)assert(!wave[a]&&!wave[a+21]&&!wave[a+28]);assert(activated==0);
 assert(!io.write(io.context,0x26,49,b,4));assert(last_x==49&&last_y[0]==43&&last_y[1]==1);assert(!io.write(io.context,0x24,50,b,4));assert(last_x==0&&last_y[0]==42);
 assert(io.write(io.context,0x24,14999,b,4));assert(io.write(io.context,0x25,0,b,4));assert(!io.refresh(io.context,1));assert(last_timeout==30000&&activated==1);io.off(io.context);assert(off_==1&&!p.awake);
 ep_panel_init(&p,&ek_m3,&bus);io=ep_panel_io(&p);a=resets;assert(io.prepare(io.context,1)&&resets==a);assert(!io.prepare(io.context,0));assert(!io.write(io.context,0x24,13,b,4));assert(last_x==0&&last_y[0]==210);
 fail=1;io.off(io.context);assert(off_==2);fail=0;
 ep_panel_init(&p,&ek_m3_experimental,&bus);io=ep_panel_io(&p);assert(!io.prepare(io.context,1)&&wave_len==70);io.off(io.context);
 assert(last_update==0xC3);a=wave_writes;
 /* Switching back to colour must select normal RAM, border and OTP loading,
    * without writing the differential waveform again or scanning early. */
 assert(!io.prepare(io.context,0));assert(last_update==0xB1&&wave_writes==a&&ram_option==0&&border==1);
#ifdef M3_STANDALONE
 busy_ms=45000;assert(!io.refresh(io.context,0)&&last_timeout==60000);busy_ms=0;
 io.off(io.context);
 assert(!io.prepare(io.context,1));
 busy_ms=927;assert(!io.refresh(io.context,1)&&last_timeout==10000);
 busy_ms=0;
#endif
 io.off(io.context);assert(last_update==0xC3&&!p.awake);

 ep_panel_init(&p,&ek_xl3n,&bus);io=ep_panel_io(&p);assert(!io.prepare(io.context,0));
 busy_ms=45000;assert(!io.refresh(io.context,0)&&last_timeout==60000);
 busy_ms=0;io.off(io.context);assert(!p.awake);
 assert(!io.prepare(io.context,0));
 busy_ms=61000;assert(io.refresh(io.context,0)&&last_timeout==60000);
 a=commands;unsigned prior_off=off_;io.off(io.context);assert(commands==a&&off_==prior_off+1);
 busy_ms=0;

 printf("panel PASS: no OTP writes, no premature scan, RAM counters, M3 gating, partial-to-full restore, power-off\n");return 0;}
