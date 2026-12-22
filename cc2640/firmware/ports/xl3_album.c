/* XL3N local gallery. All NOR operations are serialized by the EPD task.
 * The 9th physical slot is copy-on-write scratch, never a user slot. */
#include "xl3_album.h"
#include "ti_xl3n_nor.h"
#include "eink_memory.h"

#define SLOT(i) (0x10000u+32768u*(i))
#define DIR(i) (0x58000u+4096u*(i))
#define PLANE 15000u
#define NONE 255u
#define OWNER 0x31475045u
#define META 0x31445045u
#define SEAL 0x314b4f45u
typedef struct {
 uint32_t magic,generation;
 uint8_t map[8];
 uint16_t minutes,reserved;
 uint32_t crc;
} Album;
typedef struct {uint32_t owner,bw,red,seal;} Header;
static Album album;
static uint8_t ready,page,current=NONE,upload=NONE,logical;
static uint16_t cursor;
static uint32_t next_at,activity,expected[2];
static uint8_t row[64];
static uint32_t u32(const uint8_t *p){
 return (uint32_t)p[0]|(uint32_t)p[1]<<8|(uint32_t)p[2]<<16|(uint32_t)p[3]<<24;
}
static void put(uint8_t *p,uint32_t v){memcpy(p,&v,4);}
static uint32_t sum(const void *p,unsigned n){return ~ek_crc32(~0u,(const uint8_t*)p,n);}
static int valid(const Album *d){
 unsigned seen=0;
 if(d->magic!=META || !d->generation || d->minutes>1440 ||
    d->crc!=sum(d,sizeof(*d)-4))return 0;
 for(unsigned i=0;i<8;i++){
  unsigned n=d->map[i];
  if(n==NONE)continue;
  if(n>8 || (seen&(1u<<n)))return 0;
  seen|=1u<<n;
 }
 return 1;
}
static int blank(uint32_t addr,unsigned size){
 for(unsigned i=0;i<size;i+=64){
  if(album_nor_read(addr+i,row,64))return 0;
  for(unsigned j=0;j<64;j++)if(row[j]!=255)return 0;
 }
 return 1;
}
static int owned(uint32_t addr,uint32_t magic,unsigned bytes){
 uint32_t id=0;
 if(album_nor_read(addr,(uint8_t*)&id,4))return 0;
 return id==magic || (id==0xffffffffu && blank(addr,bytes));
}
static int save(Album *d){
 uint32_t addr=DIR(page^1);
 d->magic=META;d->generation=album.generation+1;
 d->crc=sum(d,sizeof(*d)-4);
 if(!valid(d)||!owned(addr,META,4096)||album_nor_clear(addr,4096)||
    album_nor_write(addr,(const uint8_t*)d,sizeof *d)||
    album_nor_read(addr,row,sizeof *d)||memcmp(row,d,sizeof *d))return EK_HARDWARE;
 page^=1;album=*d;
 return EK_OK;
}
static unsigned mask(void){
 unsigned m=0;
 for(unsigned i=0;i<8;i++)if(album.map[i]!=NONE)m|=1u<<i;
 return m;
}
void album_boot(uint32_t now){
 Album d;page=1;current=upload=NONE;ready=0;
 memset(&album,0,sizeof album);memset(album.map,NONE,8);
 if(album_nor_open())goto end;
 for(unsigned i=0;i<2;i++){
  if(album_nor_read(DIR(i),(uint8_t*)&d,sizeof d))goto end;
  if(valid(&d)&&d.generation>album.generation){page=i;album=d;}
 }
 /* Never claim a region containing unrelated data, even after a blank prefix. */
 for(unsigned n=0;n<2;n++)if(!owned(DIR(n),META,4096))goto end;
 for(unsigned n=0;n<9;n++)if(!owned(SLOT(n),OWNER,32768))goto end;
 ready=1;next_at=now+5000u;
end:xl3n_nor_end();
}
int album_available(void){return ready;}
int album_running(void){return ready && album.minutes!=0;}
int album_uploading(void){return upload!=NONE;}
static int plane_matches(unsigned slot,unsigned plane,uint32_t expected_crc){
 uint32_t crc=~0u;
 for(unsigned i=0;i<PLANE;i+=64){
  unsigned n=PLANE-i<64?PLANE-i:64;
  if(album_nor_read(SLOT(slot)+256+plane*PLANE+i,row,n))return 0;
  crc=ek_crc32(crc,row,n);
 }
 return ~crc==expected_crc;
}
static int checked(unsigned slot,Header *h){
 if(slot>8 || album_nor_read(SLOT(slot),(uint8_t*)h,sizeof *h) ||
    h->owner!=OWNER || h->seal!=SEAL)return 0;
 return plane_matches(slot,0,h->bw) && plane_matches(slot,1,h->red);
}
static int display(ek_state *s,const ek_io *io,unsigned index){
 Header h,old;
 unsigned slot=album.map[index],prev=current==NONE?NONE:album.map[current];
 if(!checked(slot,&h))return EK_CRC;
 if(s->known && s->bw_crc==h.bw && s->red_crc==h.red){current=index;return 0;}
 int partial=s->known && s->partial_count<20 && s->red_crc==h.red &&
    checked(prev,&old) && old.red==s->red_crc && old.bw==s->bw_crc;
 if(io->prepare(io->context,partial))goto fail;
 for(unsigned plane=0;plane<2;plane++){
  /* 0x26 holds the reference BLACK plane on a partial, red only on a full. */
  uint32_t a=(partial && plane==1)?SLOT(prev)+256:SLOT(slot)+256+plane*PLANE;
  for(unsigned i=0;i<PLANE;i+=64){
   unsigned n=PLANE-i<64?PLANE-i:64;
   if(album_nor_read(a+i,row,n)||io->write(io->context,plane?0x26:0x24,i,row,n))goto fail;
  }
 }
 if(io->refresh(io->context,partial))goto fail;
 io->off(io->context);
 current=index;s->known=1;s->revision++;s->last_commit=0;s->last_error=0;
 s->partial_count=partial?s->partial_count+1:0;
 s->bw_crc=h.bw;s->red_crc=h.red;
 return 0;
fail:
 io->off(io->context);s->known=0;current=NONE;return EK_HARDWARE;
}
static void cancel(void){upload=NONE;cursor=0;xl3n_nor_end();}
void album_tick(ek_state *s,const ek_io *io,uint32_t now){
 if(upload!=NONE && now-activity>=30000u)cancel();
 if(!album_running() || upload!=NONE || s->active || (int32_t)(now-next_at)<0)return;
 next_at=now+60000u*album.minutes;
 if(album_nor_open()){xl3n_nor_end();return;}
 unsigned start=current==NONE?0:current+1;
 for(unsigned i=0;i<8;i++){
  unsigned n=(start+i)%8;
  if(album.map[n]==NONE)continue;
  s->last_error=display(s,io,n);
  if(s->last_error!=EK_CRC)break;
 }
 xl3n_nor_end();
}
static int begin(const uint8_t *q){
 unsigned used=0;
 if(q[1]>=8 || album.minutes)return EK_STATE;
 if(album_nor_open()){cancel();return EK_HARDWARE;}
 for(unsigned i=0;i<8;i++)if(album.map[i]!=NONE)used|=1u<<album.map[i];
 for(unsigned i=0;i<9;i++)if(!(used&(1u<<i))&&owned(SLOT(i),OWNER,32768)){
  uint32_t mark=OWNER;
  if(album_nor_clear(SLOT(i),32768)||album_nor_write(SLOT(i),(uint8_t*)&mark,4))break;
  upload=i;cursor=0;logical=q[1];expected[0]=u32(q+2);expected[1]=u32(q+6);return 0;
 }
 cancel();return EK_HARDWARE;
}
static int finish(void){
 Header h={OWNER,expected[0],expected[1],SEAL};
 if(cursor!=2*PLANE)return EK_ORDER;
 if(!plane_matches(upload,0,h.bw)||!plane_matches(upload,1,h.red))return EK_CRC;
 if(album_nor_write(SLOT(upload)+4,((uint8_t*)&h)+4,12))return EK_HARDWARE;
 Album d=album;d.map[logical]=upload;
 int rc=save(&d);
 if(!rc && current==logical)current=NONE;
 return rc;
}
static int control(ek_state *s,const ek_io *io,const uint8_t *q,uint32_t now){
 unsigned op=q[1],arg=q[2]+256u*q[3];
 Album d=album;
 if(op==1){
  if(!arg||arg>1440||!mask()||!(mask()&(mask()-1)))return EK_LENGTH;
  d.minutes=arg;
 }else if(op==0)d.minutes=0;
 else if(op==2){
  if(arg>=8 || album.minutes)return EK_STATE;
  d.map[arg]=NONE;
 }else if(op==3){
  if(arg>=8 || album.minutes)return EK_STATE;
  return display(s,io,arg);
 }else return EK_UNSUPPORTED;
 if(!memcmp(&d,&album,sizeof d))return 0;
 int rc=save(&d);
 if(!rc){
  if(op==2 && current==arg)current=NONE;
  if(op==1)next_at=now+2000u;
 }
 return rc;
}
size_t album_command(ek_state *s,const ek_io *io,const uint8_t *q,size_t n,uint8_t *r,uint32_t now){
 uint8_t op=q[0];int rc=EK_LENGTH;
 if(!ready)rc=EK_UNSUPPORTED;
 else if(s->active)rc=EK_BUSY;
 else if(op==0x60 && n==1)rc=0;
 else if(op==0x64 && n==1){cancel();rc=0;}
 else if(op==0x61 && n==10 && upload==NONE){rc=begin(q);activity=now;}
 else if(op==0x62 && n>3 && n<=67 && upload!=NONE){
  unsigned off=q[1]+256u*q[2],count=n-3;
  activity=now;
  if(off+count>2*PLANE)rc=EK_LENGTH;
  else if(off+count==cursor){
   rc=album_nor_read(SLOT(upload)+256+off,row,count)||memcmp(row,q+3,count)?EK_ORDER:0;
  }else if(off!=cursor)rc=EK_ORDER;
  else {
   unsigned start=off<PLANE?PLANE-off:0;
   rc=0;
   if(start<count){
    if(album_nor_read(SLOT(upload)+256+off+start-PLANE,row,count-start))rc=EK_HARDWARE;
    else for(unsigned i=start;i<count;i++)if(q[3+i]&~row[i-start])rc=EK_RED;
   }
   if(!rc && album_nor_write(SLOT(upload)+256+off,q+3,count))rc=EK_HARDWARE;
   if(!rc)cursor+=count;
  }
 }else if(op==0x63 && n==1 && upload!=NONE){rc=finish();cancel();}
 else if(op==0x65 && n==4 && upload==NONE){
  if(album_nor_open())rc=EK_HARDWARE;
  else rc=control(s,io,q,now);
  xl3n_nor_end();
 }
 memset(r,0,16);r[0]=op;r[1]=rc;r[2]=1;r[3]=ready?8:0;r[4]=mask();r[5]=current;
 r[6]=album.minutes;r[7]=album.minutes>>8;r[8]=cursor;r[9]=cursor>>8;
 r[10]=s->last_error;r[11]=upload!=NONE;
 put(r+12,album.generation);
 return 16;
}
