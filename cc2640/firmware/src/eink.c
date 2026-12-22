#include "eink.h"
#include "eink_memory.h"
const ek_profile ek_xl3n={2,1,1,400,300};
/* M3 partial intentionally unavailable until its own waveform is measured. */
const ek_profile ek_m3={1,0,0,104,212};
/* Explicit bench build only: same transition recipe is a candidate, not qualified. */
const ek_profile ek_m3_experimental={1,1,1,104,212};
static uint16_t get16(const uint8_t*p){return (uint16_t)(p[0]|((uint16_t)p[1]<<8));}
static uint32_t get32(const uint8_t*p){return (uint32_t)p[0]|((uint32_t)p[1]<<8)|((uint32_t)p[2]<<16)|((uint32_t)p[3]<<24);}
static void put16(uint8_t*p,uint16_t v){p[0]=(uint8_t)v;p[1]=(uint8_t)(v>>8);}
static void put32(uint8_t*p,uint32_t v){p[0]=(uint8_t)v;p[1]=(uint8_t)(v>>8);p[2]=(uint8_t)(v>>16);p[3]=(uint8_t)(v>>24);}
uint32_t ek_crc32(uint32_t c,const uint8_t*p,size_t n){size_t i;uint8_t b;for(i=0;i<n;i++){c^=p[i];for(b=0;b<8;b++)c=(c>>1)^(0xEDB88320u & (0u-(c&1u)));}return c;}
static uint16_t bytes(const ek_state*s){return (uint16_t)(((s->profile.width+7u)/8u)*s->profile.height);}
static void end(ek_state*s,uint8_t error){if(s->active)s->io.off(s->io.context);s->active=0;s->last_error=error;}
void ek_init(ek_state*s,const ek_profile*p,const ek_io*io){memset(s,0,sizeof(*s));s->profile=*p;s->io=*io;}
void ek_invalidate(ek_state*s){end(s,EK_STATE);s->known=0;s->last_commit=0;s->partial_count=0;}
void ek_poll(ek_state*s,uint32_t ms){if(s->active&&(uint32_t)(ms-s->last_ms)>=EINK_TIMEOUT_MS)end(s,EK_TIMEOUT);}
static size_t ack(ek_state*s,uint8_t*o,uint8_t cmd,uint8_t err){o[0]=cmd;o[1]=err;put16(o+2,s->txid);put16(o+4,s->next);o[6]=s->active;o[7]=s->last_error;return 8;}
size_t ek_handle(ek_state*s,const uint8_t*q,size_t n,uint8_t*o,uint32_t ms){
 uint8_t cmd,mode,count,i,stride;uint16_t id,off;uint32_t old,newc,red;
 if(!q||!n||!o)return 0;cmd=q[0];ek_poll(s,ms);
 if(cmd==EK_CAPS){if(n!=1)return ack(s,o,cmd,EK_LENGTH);memset(o,0,20);o[0]=cmd;o[2]=1;o[4]=s->profile.id;
  o[5]=(uint8_t)((s->profile.partial?1:0)|(s->profile.experimental?2:0)|(s->known?4:0)|(s->flash_available?8:0));put16(o+6,s->profile.width);put16(o+8,s->profile.height);
  o[10]=EINK_BLOCK;o[11]=EINK_MAX_PARTIAL;put32(o+12,s->revision);put32(o+16,s->bw_crc);return 20;}
 if(cmd==EK_STATUS){if(n!=1)return ack(s,o,cmd,EK_LENGTH);memset(o,0,20);o[0]=cmd;o[2]=s->active;o[3]=s->last_error;put32(o+4,s->revision);
  put32(o+8,s->red_crc);put16(o+12,s->next);put16(o+14,s->partial_count);put16(o+16,s->txid);put16(o+18,s->last_commit);return 20;}
 if(cmd==EK_BEGIN){
  if(n!=16)return ack(s,o,cmd,EK_LENGTH);mode=q[1];id=get16(q+2);if(mode>3||!id)return ack(s,o,cmd,EK_TRANSACTION);
  if(s->active){if(!memcmp(q,s->begin,16)){s->last_ms=ms;return ack(s,o,cmd,EK_OK);}return ack(s,o,cmd,EK_BUSY);}
  if(id==s->last_commit)return ack(s,o,cmd,EK_TRANSACTION);
  if(get32(q+4)!=s->revision)return ack(s,o,cmd,EK_REVISION);
  if((mode&EK_MODE_FLASH)&&!s->flash_available)return ack(s,o,cmd,EK_UNSUPPORTED);
  if(mode&EK_MODE_PARTIAL){if(!s->profile.partial)return ack(s,o,cmd,EK_UNSUPPORTED);if(!s->known)return ack(s,o,cmd,EK_STATE);
   if(get32(q+12)!=s->red_crc)return ack(s,o,cmd,EK_RED);}
  if(s->revision==0xFFFFFFFFu)return ack(s,o,cmd,EK_LIMIT);
  s->txid=id;s->mode=mode;s->next=0;s->last_count=0;s->last_ms=ms;s->want_bw=get32(q+8);s->want_red=get32(q+12);
  s->crc_old=s->crc_new=s->crc_red=0xFFFFFFFFu;s->last_error=0;
  memcpy(s->begin,q,16);
  if(s->io.prepare(s->io.context,mode)){s->io.off(s->io.context);s->last_error=EK_HARDWARE;return ack(s,o,cmd,EK_HARDWARE);}
  s->active=1;return ack(s,o,cmd,EK_OK);
 }
 if(cmd==EK_DATA){
  if(n<6)return ack(s,o,cmd,EK_LENGTH);id=get16(q+1);off=get16(q+3);count=q[5];
  if(!s->active)return ack(s,o,cmd,EK_STATE);if(id!=s->txid)return ack(s,o,cmd,EK_TRANSACTION);
  stride=(uint8_t)((s->mode&EK_MODE_PARTIAL)?3:2);if(!count||count>EINK_BLOCK||n!=6u+(size_t)stride*count)return ack(s,o,cmd,EK_LENGTH);
  if(s->last_count&&off==s->last_offset){if(count==s->last_count&&!memcmp(q,s->last_packet,n)){s->last_ms=ms;return ack(s,o,cmd,EK_OK);}return ack(s,o,cmd,EK_ORDER);}
  if(off!=s->next||off+count>bytes(s))return ack(s,o,cmd,EK_ORDER);
  if(s->mode&EK_MODE_PARTIAL){for(i=0;i<count;i++)if(((q[6+i]^q[6+count+i])&q[6+2*count+i])!=0){end(s,EK_RED);return ack(s,o,cmd,EK_RED);}
   old=ek_crc32(s->crc_old,q+6,count);newc=ek_crc32(s->crc_new,q+6+count,count);red=ek_crc32(s->crc_red,q+6+2*count,count);
   if(s->io.write(s->io.context,0x26,off,q+6,count)||s->io.write(s->io.context,0x24,off,q+6+count,count)){end(s,EK_HARDWARE);return ack(s,o,cmd,EK_HARDWARE);}
  }else{old=s->crc_old;newc=ek_crc32(s->crc_new,q+6,count);red=ek_crc32(s->crc_red,q+6+count,count);
   if(s->io.write(s->io.context,0x24,off,q+6,count)||s->io.write(s->io.context,0x26,off,q+6+count,count)){end(s,EK_HARDWARE);return ack(s,o,cmd,EK_HARDWARE);}}
  s->crc_old=old;s->crc_new=newc;s->crc_red=red;s->next=(uint16_t)(s->next+count);s->last_ms=ms;
  s->last_offset=off;s->last_count=count;memcpy(s->last_packet,q,n);return ack(s,o,cmd,EK_OK);
 }
 if(cmd==EK_COMMIT){
  if(n!=3)return ack(s,o,cmd,EK_LENGTH);id=get16(q+1);
  if(!s->active){if(id&&id==s->last_commit){o[0]=cmd;o[1]=0;put32(o+2,s->revision);return 6;}return ack(s,o,cmd,EK_STATE);}
  if(id!=s->txid)return ack(s,o,cmd,EK_TRANSACTION);
  if(s->next!=bytes(s))return ack(s,o,cmd,EK_ORDER);
  if((s->crc_new^0xFFFFFFFFu)!=s->want_bw||(s->crc_red^0xFFFFFFFFu)!=s->want_red||((s->mode&EK_MODE_PARTIAL)&&(s->crc_old^0xFFFFFFFFu)!=s->bw_crc)){
   end(s,EK_CRC);return ack(s,o,cmd,EK_CRC);}
  /* No visible refresh has happened before these checks. Once activated,
     failure leaves physical state uncertain, so require a new full frame. */
  if(s->io.refresh(s->io.context,s->mode)){s->known=0;end(s,EK_HARDWARE);return ack(s,o,cmd,EK_HARDWARE);}
  s->io.off(s->io.context);s->active=0;s->known=1;s->bw_crc=s->want_bw;s->red_crc=s->want_red;s->revision++;
  /* Observation only: saturate instead of wrapping, never enforce a quota. */
  if(!(s->mode&EK_MODE_PARTIAL))s->partial_count=0;else if(s->partial_count<0xFFFFu)s->partial_count++;
  s->last_commit=id;s->last_error=0;
  o[0]=cmd;o[1]=0;put32(o+2,s->revision);return 6;
 }
 if(cmd==EK_ABORT){if(n!=3)return ack(s,o,cmd,EK_LENGTH);if(s->active&&get16(q+1)!=s->txid)return ack(s,o,cmd,EK_TRANSACTION);end(s,0);return ack(s,o,cmd,0);}
 return ack(s,o,cmd,EK_UNSUPPORTED);
}
