/* Host test of the same code compiled into the XL3N. No BLE or hardware. */
#include <assert.h>
#include <stdio.h>
#include <string.h>
#include "xl3_album.h"
#include "ti_xl3n_nor.h"
static uint8_t nor[0x80000],pixels[30000],ram[30000],reply[20],last[15000];
static unsigned writes,full,partial,opened,disabled;
static ek_state state;
static uint32_t now;
int album_nor_open(void){if(disabled)return -1;assert(!opened);opened=1;return 0;}
void xl3n_nor_end(void){opened=0;}
static void bounds(unsigned a,unsigned n){assert(opened && a>=0x10000 && a+n<=0x5a000);}
int album_nor_read(uint32_t a,uint8_t *p,unsigned n){bounds(a,n);memcpy(p,nor+a,n);return 0;}
int album_nor_write(uint32_t a,const uint8_t *p,unsigned n){
 bounds(a,n);for(unsigned i=0;i<n;i++)assert((nor[a+i]&p[i])==p[i]);
 memcpy(nor+a,p,n);writes++;return 0;
}
int album_nor_clear(uint32_t a,unsigned n){bounds(a,n);assert(a%n==0);memset(nor+a,255,n);writes++;return 0;}
static int prep(void *ctx,uint8_t m){(void)ctx;(void)m;memset(ram,0,sizeof ram);return 0;}
static int fill(void *ctx,uint8_t r,uint16_t a,const uint8_t *p,uint8_t n){
 (void)ctx;assert(a+n<=15000 && (r==0x26||r==0x24));memcpy(ram+a+(r==0x26?15000:0),p,n);return 0;
}
static int refresh(void *ctx,uint8_t m){
 (void)ctx;
 if(m){assert(!memcmp(last,ram+15000,15000));partial++;}
 else full++;
 memcpy(last,ram,15000);return 0;
}
static void off(void *ctx){(void)ctx;}
static const ek_io io={0,prep,fill,refresh,off};
static int cmd(uint8_t *q,size_t n){
 assert(album_command(&state,&io,q,n,reply,now)==16 && reply[0]==q[0]);return reply[1];
}
static int ctrl(unsigned op,unsigned arg){
 uint8_t q[]={0x65,op,arg,arg>>8};return cmd(q,4);
}
static void boot(void){opened=0;ek_init(&state,&ek_xl3n,&io);album_boot(now);}
static void photo(int slot,int pattern,int red,int cut){
 memset(pixels,255,15000);memset(pixels+15000,0,15000);
 pixels[1]=pattern;pixels[15002]=red;
 uint8_t q[67]={0x61,slot};
 uint32_t b=~ek_crc32(~0u,pixels,15000),r=~ek_crc32(~0u,pixels+15000,15000);
 memcpy(q+2,&b,4);memcpy(q+6,&r,4);
 assert(!cmd(q,10));
 for(unsigned i=0;i<30000;i+=64){
  unsigned n=30000-i<64?30000-i:64;
  q[0]=0x62;q[1]=i;q[2]=i>>8;memcpy(q+3,pixels+i,n);
  if(i==0 && cut==2)q[3]^=1;
  assert(!cmd(q,n+3));assert(!cmd(q,n+3));
  if(cut==1)return;
 }
 q[0]=0x63;assert(cmd(q,1)==(cut==2?EK_CRC:0));
}
int main(void){
 memset(nor,255,sizeof nor);disabled=1;boot();assert(!album_available());
 disabled=0;nor[0x52fff]=0;boot();assert(!album_available()&&!writes);
 nor[0x52fff]=255;boot();assert(album_available());
 assert(ctrl(1,1)==EK_LENGTH);
 for(int i=0;i<8;i++)photo(i,i+1,i<2?0:3,0);
 assert(reply[4]==255);assert(!ctrl(3,0) && full==1 && ram[1]==1);
 assert(!ctrl(3,1) && partial==1 && ram[1]==2);
 assert(!ctrl(3,2) && full==2 && ram[15002]==3);
 photo(0,77,0,1);boot();assert(!ctrl(3,0)&&ram[1]==1);
 photo(0,77,0,2);assert(!ctrl(3,1));assert(!ctrl(3,0)&&ram[1]==1);
 photo(0,77,0,0);assert(!ctrl(3,0)&&ram[1]==77);
 assert(!ctrl(1,1));boot();assert(album_running());
 unsigned w=writes;
 now+=5001;album_tick(&state,&io,now);assert(ram[1]==77);
 now+=60000;album_tick(&state,&io,now);assert(ram[1]==2 && state.partial_count==1);
 assert(writes==w);assert(!ctrl(0,0));assert(!ctrl(2,1));assert(reply[4]==253);
 boot();assert(!album_running());assert(ctrl(3,1)==EK_CRC);
 puts("PASS 8 slots, unknown NOR, old/new partial planes, red full, retry, torn upload, CRC, replace, restart, autonomous timer, no playback writes, stop and delete");
}
