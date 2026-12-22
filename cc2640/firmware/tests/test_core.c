#include "eink.h"
#include "eink_panel.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>
static unsigned prepares,writes,refreshes,offs;static int fail_write,fail_refresh;
static uint8_t ram24[15000],ram26[15000];
static int prep(void*c,uint8_t mode){(void)c;(void)mode;prepares++;return 0;}
static int write_(void*c,uint8_t ram,uint16_t off,const uint8_t*d,uint8_t n){(void)c;writes++;if(fail_write)return -1;memcpy((ram==0x24?ram24:ram26)+off,d,n);return 0;}
static int refresh_(void*c,uint8_t mode){(void)c;(void)mode;refreshes++;return fail_refresh?-1:0;}
static void off_(void*c){(void)c;offs++;}
static ek_io io={0,prep,write_,refresh_,off_};
static void p16(uint8_t*p,uint16_t v){p[0]=v&255;p[1]=v>>8;}
static void p32(uint8_t*p,uint32_t v){p[0]=v&255;p[1]=v>>8;p[2]=v>>16;p[3]=v>>24;}
static uint32_t crc(const uint8_t*p,size_t n){return ek_crc32(0xffffffffu,p,n)^0xffffffffu;}
static uint8_t out[20],begin[16],packet[198];static uint32_t clock_;
static uint8_t call(ek_state*s,const uint8_t*q,size_t n){size_t k=ek_handle(s,q,n,out,clock_++);assert(k>=2&&k<=20);return out[1];}
static void begin_(ek_state*s,int mode,unsigned id,const uint8_t*new_,const uint8_t*red,unsigned bytes){begin[0]=EK_BEGIN;begin[1]=mode;p16(begin+2,id);p32(begin+4,s->revision);p32(begin+8,crc(new_,bytes));p32(begin+12,crc(red,bytes));}
static void stream(ek_state*s,const uint8_t*old,const uint8_t*new_,const uint8_t*red,unsigned bytes){unsigned off=0,n;while(off<bytes){n=bytes-off;if(n>64)n=64;packet[0]=EK_DATA;p16(packet+1,s->txid);p16(packet+3,off);packet[5]=n;
 if(s->mode&EK_MODE_PARTIAL){memcpy(packet+6,old+off,n);memcpy(packet+6+n,new_+off,n);memcpy(packet+6+2*n,red+off,n);}else{memcpy(packet+6,new_+off,n);memcpy(packet+6+n,red+off,n);}
 assert(call(s,packet,6+n*((s->mode&EK_MODE_PARTIAL)?3:2))==0);off+=n;}}
static void commit(ek_state*s){uint8_t q[3]={EK_COMMIT,0,0};p16(q+1,s->txid);assert(call(s,q,3)==0);}
static void small(ek_state*s){ek_profile p={2,1,1,16,2};ek_init(s,&p,&io);}
int main(void){ek_state s;uint8_t old[4]={255,255,0,0},new_[4]={0xF0,255,0,0},red[4]={0,0,255,255};uint8_t q[4];unsigned n,before;
 assert(crc((const uint8_t*)"123456789",9)==0xCBF43926u);
 small(&s);q[0]=EK_CAPS;assert(call(&s,q,1)==0&&out[5]==3&&out[11]==0);assert(sizeof(s)<512);
 begin_(&s,1,1,new_,red,4);assert(call(&s,begin,16)==EK_STATE);assert(prepares==0);
 begin_(&s,0,1,old,red,4);assert(call(&s,begin,16)==0);before=prepares;assert(call(&s,begin,16)==0&&prepares==before);
 q[0]=EK_COMMIT;p16(q+1,1);assert(call(&s,q,3)==EK_ORDER&&refreshes==0);
 stream(&s,0,old,red,4);before=writes;assert(call(&s,packet,14)==0&&writes==before); /* duplicate packet, no writes */
 packet[6]^=1;assert(call(&s,packet,14)==EK_ORDER);packet[6]^=1;
 commit(&s);assert(s.known&&s.revision==1&&s.bw_crc==crc(old,4)&&refreshes==1);
 q[0]=EK_COMMIT;p16(q+1,1);assert(call(&s,q,3)==0&&refreshes==1); /* commit retry */
 begin_(&s,0,1,old,red,4);assert(call(&s,begin,16)==EK_TRANSACTION);
 begin_(&s,1,2,new_,red,4);p32(begin+4,0);assert(call(&s,begin,16)==EK_REVISION);
 begin_(&s,1,2,new_,red,4);assert(call(&s,begin,16)==0);stream(&s,old,new_,red,4);assert(!memcmp(ram26,old,4)&&!memcmp(ram24,new_,4));commit(&s);assert(s.revision==2&&s.partial_count==1&&s.bw_crc==crc(new_,4));
 begin_(&s,1,3,old,red,4);assert(call(&s,begin,16)==0);stream(&s,new_,old,red,4);commit(&s);assert(s.partial_count==2&&s.bw_crc==crc(old,4));
 /* Modified red pixel must never reach panel RAM or activation. */
 begin_(&s,1,4,new_,red,4);assert(call(&s,begin,16)==0);packet[0]=EK_DATA;p16(packet+1,4);p16(packet+3,0);packet[5]=4;memcpy(packet+6,old,4);memcpy(packet+10,new_,4);memcpy(packet+14,red,4);packet[12]=1;before=writes;assert(call(&s,packet,18)==EK_RED&&writes==before&&s.known&&!s.active);
 /* CRC mismatch retains physical baseline (no activation). */
 begin_(&s,1,5,new_,red,4);assert(call(&s,begin,16)==0);packet[12]=0;packet[6]^=1;assert(call(&s,packet,18)==EK_TRANSACTION);p16(packet+1,5);assert(call(&s,packet,18)==0);q[0]=EK_COMMIT;p16(q+1,5);before=refreshes;assert(call(&s,q,3)==EK_CRC&&refreshes==before&&s.known);
 begin_(&s,1,6,new_,red,4);assert(call(&s,begin,16)==0);clock_+=EINK_TIMEOUT_MS;ek_poll(&s,clock_);assert(!s.active&&s.last_error==EK_TIMEOUT&&s.known);
 /* Cancel and replay rules. */
 begin_(&s,1,7,new_,red,4);assert(call(&s,begin,16)==0);q[0]=EK_ABORT;p16(q+1,8);assert(call(&s,q,3)==EK_TRANSACTION&&s.active);p16(q+1,7);assert(call(&s,q,3)==0&&!s.active);
 /* Wrap-safe timeout. */
 clock_=0xFFFFFFF0u;begin_(&s,1,8,new_,red,4);assert(call(&s,begin,16)==0);ek_poll(&s,clock_+EINK_TIMEOUT_MS);assert(!s.active);
 /* Activation timeout invalidates frame and forces full baseline. */
 begin_(&s,1,9,new_,red,4);assert(call(&s,begin,16)==0);stream(&s,old,new_,red,4);fail_refresh=1;q[0]=EK_COMMIT;p16(q+1,9);assert(call(&s,q,3)==EK_HARDWARE&&!s.known);fail_refresh=0;
 begin_(&s,1,10,old,red,4);assert(call(&s,begin,16)==EK_STATE);
 begin_(&s,0,10,old,red,4);assert(call(&s,begin,16)==0);stream(&s,0,old,red,4);commit(&s);assert(s.known&&s.partial_count==0);
 /* Gateway controls full-refresh scheduling: no20/255/65535 quota. */
 s.partial_count=20;begin_(&s,1,11,new_,red,4);assert(call(&s,begin,16)==0);stream(&s,old,new_,red,4);commit(&s);assert(s.partial_count==21);
 s.partial_count=65535;begin_(&s,1,12,old,red,4);assert(call(&s,begin,16)==0);stream(&s,new_,old,red,4);commit(&s);assert(s.partial_count==65535);
 q[0]=EK_STATUS;assert(call(&s,q,1)==0&&out[14]==255&&out[15]==255);
 begin_(&s,0,13,old,red,4);assert(call(&s,begin,16)==0);stream(&s,0,old,red,4);commit(&s);assert(s.partial_count==0);
 begin_(&s,EK_MODE_FLASH,14,old,red,4);
 assert(call(&s,begin,16)==EK_UNSUPPORTED&&!s.active);
 s.flash_available=1;
 q[0]=EK_CAPS;assert(call(&s,q,1)==0&&(out[5]&8));
 assert(call(&s,begin,16)==0);
 stream(&s,0,old,red,4);commit(&s);assert(s.partial_count==0&&!memcmp(ram26,red,4));
 begin_(&s,EK_MODE_FLASH|EK_MODE_PARTIAL,15,new_,red,4);assert(call(&s,begin,16)==0);
 stream(&s,old,new_,red,4);commit(&s);assert(s.partial_count==1&&!memcmp(ram26,old,4));
 ek_invalidate(&s);assert(!s.known);ek_init(&s,&ek_m3,&io);begin_(&s,1,12,new_,red,4);assert(call(&s,begin,16)==EK_UNSUPPORTED);
 /* Corrupt and truncated packets must not access the peripheral. */
 small(&s);for(n=0;n<256;n++){uint8_t junk[256];memset(junk,0xFF,sizeof(junk));junk[0]=(uint8_t)(EK_CAPS+n%6);before=refreshes;assert(ek_handle(&s,junk,n,out,clock_)<=20);assert(refreshes==before);}
 /* Real M3 geometry, chunks crossing row boundary and final short chunk. */
 {static uint8_t frame[2756],rplane[2756];memset(frame,255,sizeof(frame));memset(rplane,0,sizeof(rplane));
  ek_init(&s,&ek_m3,&io);begin_(&s,0,15,frame,rplane,2756);assert(call(&s,begin,16)==0);stream(&s,0,frame,rplane,2756);assert(s.next==2756);commit(&s);assert(s.known);
  ek_init(&s,&ek_m3_experimental,&io);assert(s.profile.partial&&s.profile.experimental);}
 printf("core PASS: framing, CRC, revision, replay, red exclusion, abort, deadlines, hardware failures, M3 gating; state=%u bytes\n",(unsigned)sizeof(s));return 0;
}
