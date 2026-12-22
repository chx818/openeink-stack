#include "m3_clock.h"
#include "clock_assets.h"
#include "eink_memory.h"

#ifdef OM26_PROFILES
#define POLICY_FLAGS 39u
#else
#define POLICY_FLAGS 7u
#endif
#define MAGIC 0x3143334du
#define END_2099 3155760000u
#define HEADER 16u
#define POLICY_MAGIC 0x3150334du
static const uint8_t default_policy[POLICY_SIZE]={1,5,1,60,0,59,0,23,7,60,10,45};


static uint32_t read32(const uint8_t *p)
{
    return p[0] | (uint32_t)p[1]<<8 | (uint32_t)p[2]<<16 | (uint32_t)p[3]<<24;
}

static uint32_t crc(const uint8_t *p, unsigned n)
{
    return ~ek_crc32(0xffffffffu,p,n);
}

static unsigned read16(const uint8_t *p){return p[0]+256u*p[1];}
static int valid_policy(const uint8_t *p){
    unsigned full=read16(p+3),partials=read16(p+5);
    return p[0]==1 && p[1]<=POLICY_FLAGS && p[2]>=1 && p[2]<=60 &&
        full>=1 && full<=1440 && partials<=1440 && p[7]<24 && p[8]<24 &&
        p[9]>=1 && p[9]<=60 && (int8_t)p[10]<=(int8_t)p[11];
}
static void load_policy(m3_clock *c){
    const uint8_t *p=card_sector(c->slot)+POLICY_OFFSET;
    memcpy(c->policy,default_policy,POLICY_SIZE);
    if(c->generation && read32(p)==POLICY_MAGIC && read32(p+4)==c->generation &&
       crc(p,24)==read32(p+24) && valid_policy(p+8)){
        memcpy(c->policy,p+8,POLICY_SIZE);
        c->policy_revision=(uint16_t)read16(p+20);
    }
}

static unsigned refresh_interval(const m3_clock *c){
    const uint8_t *p=c->policy;
    unsigned hour=c->seconds/3600%24;
    int night=p[7]<p[8] ? hour>=p[7] && hour<p[8] : p[7]>p[8] && (hour>=p[7] || hour<p[8]);
    return (p[1]&2) && night ? p[9] : p[2];
}

#define STYLED (MAGIC ^ 0x10000000u)
#define BIG (CARD_SIZE==1728u)
#if CARD_SIZE==1728u
static const uint8_t defaults[32]={0,0,0,128,9,22,164,20,9,77,9,73,232,2,8,2,244,2,0,33,78,111,67,11,20,5,28,47,5};
#else
static const uint8_t defaults[32]={0,0,0,128,7,19,144,16,6,67,6,62,200,2,6,2,211,1,0,28,67,95,58,10,16,4,24,40,4};
#endif
static int rate(const uint8_t *p){return (int16_t)(p[2]+256*p[3]);}
static const uint8_t *style(const m3_clock *c){
    const uint8_t *base=card_sector(c->slot);
    return c->generation && read32(base)==STYLED ? base+HEADER+CARD_SIZE : defaults;
}
static int valid_style(const uint8_t *p){
    int w=p[26],h=p[27],b=p[28],t=(int8_t)p[1],r=rate(p);
    int boxes[6][4]={
        {p[4],p[5],p[21]+w,h},{p[6],p[7],BIG?80:64,BIG?51:45},
        {p[8],p[9],BIG?232:200,BIG?42:36},{p[10],p[11],p[12],p[13]},
        {p[14],p[15],BIG?182:160,BIG?18:14},{p[16]-(BIG?50:45),p[17],BIG?50:45,BIG?18:15}
    };
    if(p[0]&128 || t< -15 || t>15 || (r!=-32768 && (r< -1500 || r>1500)) ||
       p[29]>3 || p[30] || p[31] || !b || w<=2*b || h<3*b+2 || !p[25] ||
       p[18]+w>p[19] || p[19]+w>p[22] || p[22]+p[25]>p[20] ||
       p[20]+w>p[21] || p[24]<p[25] || p[23]+p[24]+p[25]>h ||
       !p[12] || !p[13] || p[15]+(BIG?18:15)>(BIG?122:104)) return 0;
    for(int i=0;i<6;i++){
        int *a=boxes[i];
        if(a[0]<0 || a[0]+a[2]>(BIG?250:212) || a[1]+a[3]>(BIG?122:104)) return 0;
        for(int j=0;j<i;j++){
            int *d=boxes[j];
            if(a[0]<d[0]+d[2] && d[0]<a[0]+a[2] && a[1]<d[1]+d[3] && d[1]<a[1]+a[3]) return 0;
        }
    }
    return 1;
}

static uint32_t valid_generation(unsigned slot)
{
    const uint8_t *p = card_sector(slot);
    int custom=read32(p)==STYLED;
    if ((!custom && read32(p)!=MAGIC) || (custom && !valid_style(p+HEADER+CARD_SIZE)) || crc(p,12)!=read32(p+12) ||
        crc(p+HEADER,custom ? STORE_SIZE : CARD_SIZE)!=read32(p+8)) return 0;
    return read32(p+4);
}

#define PIXELS (BIG?8000u:5520u)
#define IMAGE_SIZE (PIXELS+144u)
#define PHOTO_MAGIC (MAGIC ^ 0x20000000u)
static int verify_image(uint32_t expected){
    uint8_t buf[64];
    uint32_t sum=~0u;
    for(unsigned off=0;off<IMAGE_SIZE;off+=64){
        unsigned n=IMAGE_SIZE-off<64?IMAGE_SIZE-off:64;
        image_read(16+off,buf,n);
        sum=ek_crc32(sum,buf,n);
    }
    if(~sum!=expected) return 0;
    for(unsigned off=0;off<(BIG?4000u:2756u);off+=32){
        unsigned len=BIG?4000u:2756u,n=len-off<32?len-off:32;
        image_read(16+off,buf,n);
        image_read(16+off+len,buf+32,n);
        for(unsigned i=0;i<n;i++) if(buf[i]&buf[32+i]) return 0;
    }
    return 1;
}
static int photo_valid(void){
    uint32_t h[4];
    image_read(0,(uint8_t*)h,16);
    return h[0]==PHOTO_MAGIC && h[1]==IMAGE_SIZE && h[3]==crc((uint8_t*)h,12) && verify_image(h[2]);
}
/* Eight bytes per field. A zero type is unused. All dimensions checked
   before any glyph is rendered. Only black fields may change within an hour. */
static int load_widgets(m3_clock *c){
    c->cadence=0;
    image_read(16+PIXELS,c->widgets,144);
    for(unsigned i=0;i<144;i+=8){
        uint8_t *a=c->widgets+i;
        unsigned op=a[0],scale=a[3],w=BIG?10:9,h=BIG?18:14;
        if(!op) continue;
        if(op>11 || !scale || scale>8 || a[4]>1 || a[7]) return 0;
        if(op==1 || op==3 || op==8 || op==11){
            if(a[4]) return 0;
            c->cadence=2;
        }else if(op==2) c->cadence=2;
        else if(!c->cadence) c->cadence=1;
        if(op==9){
            if(scale!=1 || a[5]<(BIG?20:18) || a[6]<(BIG?16:13)) return 0;
            w=a[5]*7;h=a[6]*6+(BIG?16:13);
        }else if(op==11){
            w=a[5];h=a[6];if(!w||!h||scale!=1) return 0;
        }else{
            if(op==7) w=BIG?16:14;
            else w*=op==1||op==8||op==10?5:op==4?4:2;
            w*=scale;h*=scale;
        }
        if(a[1]+w>(BIG?250u:212u) || a[2]+h>(BIG?122u:104u)) return 0;
    }
    return 1;
}
static unsigned view_mode(const m3_clock *c){
    unsigned mode=style(c)[29];
    return mode==2 && !c->image_ok ? 0 : mode;
}
void clock_init(m3_clock *c)
{
    uint32_t a=valid_generation(0), b=valid_generation(1);
    memset(c,0,sizeof(*c));
    c->seconds=CLOCK_UNSET;
    c->shown_temp=TEMP_UNKNOWN;
    c->image_ok=photo_valid() && load_widgets(c);
    c->slot=b>a;
    c->generation=c->slot ? b : a;
    load_policy(c);
    if(rate(style(c))!=-32768) c->rate_ppm=rate(style(c));
}

void clock_advance(m3_clock *c, uint32_t ms)
{
    uint32_t dt=ms-c->updated_ms;
    c->updated_ms=ms;
    if(c->receiving_image && ms-c->last_data_ms>=30000u) c->receiving_image=0;
    if (c->uploading && ms-c->last_data_ms>=30000u) c->uploading=0;
    if (c->seconds==CLOCK_UNSET) return;
    /* Correct only elapsed wall time, never BLE or refresh deadlines. */
    if (c->rate_ppm) {
        int32_t accum=c->rate_remainder+c->rate_ppm*(int32_t)(dt%1000000u);
        int32_t adjust=accum/1000000;
        c->rate_remainder=accum-adjust*1000000;
        dt+=(dt/1000000u)*c->rate_ppm+adjust;
    }
    c->fraction_ms+=dt%1000;
    c->seconds+=dt/1000+c->fraction_ms/1000;
    c->fraction_ms%=1000;
    if (c->seconds>=END_2099) c->seconds=CLOCK_UNSET;
}

static uint32_t minute(const m3_clock *c)
{
    return c->seconds==CLOCK_UNSET ? CLOCK_UNSET : c->seconds/60;
}

uint32_t clock_wait_ms(const m3_clock *c)
{
    uint32_t age=c->updated_ms-c->failed_ms;
    if ((c->failed || c->deferred) && age<c->retry_ms) return c->retry_ms-age;
    if(c->receiving_image) return 1000;
    if(!c->known) return 0;
    if(view_mode(c)==2 && !c->cadence) return 60000;
    if((view_mode(c)==1 || (view_mode(c)==2 && c->cadence==1)) && c->displayed_minute/1440==minute(c)/1440)
        return c->seconds==CLOCK_UNSET ? 60000 : (60-c->seconds%60)*1000-c->fraction_ms;
    if((c->policy[1]&1) && c->seconds!=CLOCK_UNSET &&
       (minute(c)<c->displayed_minute || minute(c)-c->displayed_minute>=refresh_interval(c))) return 0;
    if (c->seconds==CLOCK_UNSET) return 60000;
    return (60-c->seconds%60)*1000-c->fraction_ms;
}

/* Copy via aligned RAM. Never publish a header over an unverified payload. */
static int store_blocks(unsigned next,unsigned off,const uint8_t *src,unsigned size){
    uint32_t block[4];
    for(unsigned i=0;i<size;i+=16){
        memcpy(block,src+i,16);
        if(card_store(next,HEADER+off+i,(uint8_t*)block,16)) return -1;
    }
    return 0;
}
static uint8_t commit(m3_clock *c,const uint8_t *p,int copy,const uint8_t *policy,uint16_t revision){
    unsigned next=1-c->slot;
    const uint8_t *card=c->generation ? card_sector(c->slot)+HEADER : initial_card;
    uint32_t head[4],sum,record[8];
    if(copy && (card_store(next,0,0,0) || store_blocks(next,0,card,CARD_SIZE))) return EK_HARDWARE;
    if(store_blocks(next,CARD_SIZE,p,STYLE_SIZE)) return EK_HARDWARE;
    sum=copy ? ~crc(card,CARD_SIZE) : ~c->expected_crc;
    head[0]=STYLED; head[1]=c->generation+1;
    head[2]=~ek_crc32(sum,p,STYLE_SIZE);
    head[3]=crc((uint8_t*)head,12);
    memset(record,0,sizeof record);
    record[0]=POLICY_MAGIC;record[1]=head[1];
    memcpy((uint8_t*)record+8,policy,POLICY_SIZE);
    ((uint8_t*)record)[20]=(uint8_t)revision;((uint8_t*)record)[21]=(uint8_t)(revision>>8);
    record[6]=crc((uint8_t*)record,24);
    if(card_store(next,POLICY_OFFSET,(uint8_t*)record,16) ||
       card_store(next,POLICY_OFFSET+16,(uint8_t*)record+16,16) ||
       memcmp(card_sector(next)+POLICY_OFFSET,record,sizeof record)) return EK_HARDWARE;
    if(!head[1] || crc(card_sector(next)+HEADER,STORE_SIZE)!=head[2] ||
       card_store(next,0,(uint8_t*)head,16) || valid_generation(next)!=head[1]) return EK_HARDWARE;
    if(rate(p)!=rate(style(c))){
        c->rate_ppm=rate(p)==-32768 ? 0 : rate(p);
        c->anchored=0; c->rate_remainder=0;
    }
    c->slot=next; c->generation=head[1];
    memcpy(c->policy,policy,POLICY_SIZE);c->policy_revision=revision;
    c->previous=c->known=c->failed=c->deferred=0;
    return EK_OK;
}

/* 20-byte ATT packets. Commit header is programmed last. A broken transfer
   leaves the previous card available even if power fails during the write. */
static int save_canvas(const m3_clock *c);
static uint8_t command(m3_clock *c,const uint8_t *q,unsigned n,uint32_t lag)
{
    unsigned next=1-c->slot;
    uint32_t header[4], t;
    if (!n) return EK_LENGTH;
    switch (q[0]) {
    case 0x56: /* Read-only canvas digest. Never report a half-written image. */
        if(n!=1)return EK_LENGTH;
        if(c->receiving_image || c->uploading || c->staged)return EK_BUSY;
        if(view_mode(c)!=2 || !photo_valid())return EK_STATE;
        return EK_OK;
    case 0x53:
    case 0x55: return n==1 ? EK_OK : EK_LENGTH;
    case 0x54:
        if(n!=17 || !valid_policy(q+1)) return EK_LENGTH;
        if(crc(q+1,POLICY_SIZE)!=read32(q+13)) return EK_CRC;
        if(c->uploading || c->receiving_image || c->staged) return EK_BUSY;
        if(!memcmp(c->policy,q+1,POLICY_SIZE)) return EK_OK;
        {
            uint8_t known=c->known,failed=c->failed,deferred=c->deferred;
            uint16_t revision=c->policy_revision+1u;
            uint8_t result=commit(c,style(c),1,q+1,revision?revision:1);
            if(!result){c->known=known;c->failed=failed;c->deferred=deferred;}
            return result;
        }
    case 0x4c:
    case 0x40: return n==1 ? EK_OK : EK_LENGTH;
    case 0x50:
        if(n!=5 && !(n==6 && q[5]==1)) return EK_LENGTH;
        if(c->uploading) return EK_BUSY;
        c->staged_old=n==6 && c->known && view_mode(c)==2 && photo_valid() && save_canvas(c);
        c->previous=0;
        if(style(c)[29]==2) c->known=0;
        c->staged=c->receiving_image=c->image_ok=0;
        if(image_write(0,0) || image_write(4096,0)) return EK_HARDWARE;
        c->image_crc=read32(q+1);c->image_bytes=0;c->receiving_image=1;
        c->last_data_ms=c->updated_ms;
        return EK_OK;
    case 0x51:
        if(n!=19) return EK_LENGTH;
        if(c->receiving_image!=1 || c->image_bytes>=IMAGE_SIZE ||
           (unsigned)(q[1]+256*q[2])!=c->image_bytes/16u) return EK_ORDER;
        memcpy(header,q+3,16);
        if(image_write(16+c->image_bytes,(uint8_t*)header)) return EK_HARDWARE;
        c->image_bytes+=16;c->last_data_ms=c->updated_ms;
        return EK_OK;
    case 0x52:
        if(n!=1 || c->receiving_image!=1 || c->image_bytes!=IMAGE_SIZE) return EK_ORDER;
        c->receiving_image=0;
        if(!verify_image(c->image_crc)) return EK_CRC;
        if(!load_widgets(c)) return EK_LENGTH;
        header[0]=PHOTO_MAGIC;header[1]=IMAGE_SIZE;header[2]=c->image_crc;
        header[3]=crc((uint8_t*)header,12);
        if(image_write(0,(uint8_t*)header) || !photo_valid()) return EK_HARDWARE;
        c->image_ok=1;
        /* A following style commit selects the new canvas and repaints once.
           If disconnected, repaint it after the staging timeout. */
        if(style(c)[29]==2){c->receiving_image=2;c->last_data_ms=c->updated_ms;}
        return EK_OK;
    case 0x4d: return n==2 && q[1]<4 ? EK_OK : EK_LENGTH;
    case 0x4e:
        if(n!=18 || q[1]>1) return EK_LENGTH;
        if(c->receiving_image==1 || c->uploading || (q[1] && (c->staged!=1 || c->updated_ms-c->last_data_ms>=30000u))) return EK_ORDER;
        memcpy(c->pending_style+16*q[1],q+2,16);
        c->staged=q[1]+1; c->last_data_ms=c->updated_ms;
        return EK_OK;
    case 0x4f:
        if(n!=5) return EK_LENGTH;
        if(c->staged!=2 || c->updated_ms-c->last_data_ms>=30000u) return EK_ORDER;
        c->staged=0;
        if(crc(c->pending_style,STYLE_SIZE)!=read32(q+1)) return EK_CRC;
        if(!valid_style(c->pending_style)) return EK_LENGTH;
        if(c->pending_style[29]==2 && !c->image_ok) return EK_STATE;
        {
            int saved=c->receiving_image==2 && c->staged_old && c->pending_style[29]==2;
            c->receiving_image=c->staged_old=0;
            uint8_t err=commit(c,c->pending_style,1,c->policy,c->policy_revision);
            if(!err && saved)c->previous=3;
            return err;
        }
    case 0x42:
        if(c->receiving_image) return EK_BUSY;
        c->staged=0;
        if (n!=5) return EK_LENGTH;
        c->uploading=0;
        if (card_store(next,0,0,0)) return EK_HARDWARE;
        c->expected_crc=read32(q+1);
        c->received=0;
        c->uploading=1;
        c->last_data_ms=c->updated_ms;
        return EK_OK;
    case 0x43:
        if (n!=18) return EK_LENGTH;
        if (!c->uploading || c->received>=CARD_SIZE || q[1]!=c->received/16) return EK_ORDER;
        memcpy(header,q+2,16);
        if (card_store(next,HEADER+c->received,(uint8_t *)header,16)) {
            c->uploading=0;
            return EK_HARDWARE;
        }
        c->received+=16;
        c->last_data_ms=c->updated_ms;
        return EK_OK;
    case 0x41:
    case 0x44:
        if (n!=5 && !(q[0]==0x44 && n==6 && q[5]==1)) return EK_LENGTH;
        t=read32(q+1);
        if (t>=END_2099 || lag/1000>=END_2099-t) return EK_LENGTH;
        if (q[0]==0x44) {
            if (!c->uploading || c->received!=CARD_SIZE) return EK_ORDER;
            c->uploading=0;
            if (crc(card_sector(next)+HEADER,CARD_SIZE)!=c->expected_crc) return EK_CRC;
            {
                unsigned old=n==6 && c->known && style(c)[29]==0 ? (c->generation?2:1) : 0;
                uint8_t err=commit(c,style(c),0,c->policy,c->policy_revision);
                if(err) return err;
                c->previous=old;
            }
        }
        /* A whole-second clock sample needs a long baseline. Reject large
           jumps (timezone change, wrong host clock), and train per boot. */
        if(rate(style(c))==-32768){
            uint32_t reference=t+lag/1000;
            if(c->anchored && c->seconds!=CLOCK_UNSET && reference>c->sync_epoch){
                uint32_t span=reference-c->sync_epoch;
                int32_t error=(int32_t)(c->seconds-reference);
                if(span>=21600u && span<=2592000u && error>=-4000 && error<=4000){
                    int32_t ms=error*1000+(int32_t)c->fraction_ms-(int32_t)(lag%1000);
                    if(ms<=2000000 && ms>=-2000000){
                        int32_t next=c->rate_ppm-(ms*1000)/(int32_t)span;
                        if(next>=-1500 && next<=1500) c->rate_ppm=next;
                    }
                }
            }
            c->sync_epoch=reference;
            c->anchored=1;
            c->rate_remainder=0;
        }
        if(c->known && c->displayed_minute!=(t+lag/1000)/60) c->known=0;
        c->seconds=t+lag/1000;
        c->fraction_ms=lag%1000;
        c->failed=c->deferred=0;
        return EK_OK;
    case 0x45:
        if (n!=1) return EK_LENGTH;
        c->previous=c->staged_old=0;
        c->known=c->failed=c->deferred=0;
        return EK_OK;
    default: return EK_UNSUPPORTED;
    }
}

uint8_t clock_command(m3_clock *c,const uint8_t *q,unsigned n,uint8_t *r,uint32_t lag)
{
    r[0]=n?q[0]:0;
    r[1]=command(c,q,n,lag);
    r[2]=1;
    r[3]=c->known | (c->failed<<1) | (c->uploading<<2);
    /* M3C v1 status only. High nibble advertises the card layout.
       Old clients still use bits 0..2, old firmware reports layout zero. */
    if (n==1 && q[0]==0x40)
        r[3]|=CARD_SIZE==1264u ? 0x10u : 0x20u;
    memcpy(r+4,&c->seconds,4);
    memcpy(r+8,&c->generation,4);
    memcpy(r+12,&c->displayed_minute,4);
    r[16]=c->received/16;
    if (n==1 && q[0]==0x4c) {
        unsigned mv=c->voltage_mv ? c->voltage_mv() : 0;
        int temp=c->temperature ? c->temperature() : TEMP_UNKNOWN;
        uint32_t delay=(c->failed || c->deferred) ? clock_wait_ms(c) : 0;
        r[4]=(uint8_t)mv; r[5]=(uint8_t)(mv>>8);
        r[6]=(uint8_t)temp; r[7]=c->failures;
        memcpy(r+8,&delay,4);
        r[12]=c->deferred;
        r[13]=(uint8_t)c->shown_temp;
        r[14]=(uint8_t)c->rate_ppm; r[15]=(uint8_t)((uint32_t)c->rate_ppm>>8); r[16]=1;
    }
    if(n==1 && q[0]==0x4c) r[3]|=8|16|(c->image_ok?32:0)|64|128; /* bit 7: differential card and canvas commits */
    if(n==19 && q[0]==0x51) {r[4]=(uint8_t)(c->image_bytes/16);r[5]=(uint8_t)(c->image_bytes/4096);}
    if(n==1 && q[0]==0x56 && !r[1]){
        uint32_t head[4];
        image_read(0,(uint8_t*)head,16);
        memcpy(r+4,head+2,4); /* generation is already present at bytes 8..11 */
        memcpy(r+12,head+1,4);r[16]=1;
    }
    if(n==2 && q[0]==0x4d && !r[1]){
        r[3]|=8; /* Supports 0x56. Older clients ignore this reserved bit. */
        memcpy(r+4,style(c)+8*q[1],8);
        memcpy(r+12,&c->generation,4);
        r[16]=q[1];
    }
    if(n && (q[0]==0x53 || q[0]==0x54) && !r[1]){
#ifdef OM26_PROFILES
        r[3]|=0x88; /* OM profiles 0..4 in policy flags bits 3..5 */
#endif
        memcpy(r+4,c->policy,POLICY_SIZE);r[16]=1;
    }
    if(n==1 && q[0]==0x55 && !r[1]){
        uint32_t sum=crc(c->generation?card_sector(c->slot)+HEADER:initial_card,CARD_SIZE);
        r[4]=c->last_mode;r[5]=(uint8_t)c->partial_count;r[6]=(uint8_t)(c->partial_count>>8);
        memcpy(r+7,&c->refresh_count,4);memcpy(r+11,&sum,4);
        r[15]=(uint8_t)c->policy_revision;r[16]=(uint8_t)(c->policy_revision>>8);
    }
    r[17]='M'; r[18]='3'; r[19]='C';
    return 20;
}

/* Gateway compose() geometry. A landscape column is one 13-byte native row. */
typedef struct {
    const uint8_t *p;
    unsigned serial,month,day,first,days;
    int temperature;
    uint8_t glyph[14], count, hour, min;
} face;

static void layout(face *f, uint32_t m)
{
    static const uint8_t days[]={31,28,31,30,31,30,31,31,30,31,30,31};
    unsigned d=m/1440, dow=(d+6)%7, year=2000, month=1, span;
    uint8_t *p=f->glyph;
    f->count=0;
    if (m==CLOCK_UNSET) { f->hour=f->min=100; return; }
    f->hour=m/60%24;
    f->min=m%60;
    while (d>=(span=365+(year%4==0))) { d-=span; year++; }
    while (d>=(span=days[month-1]+(month==2 && year%4==0))) { d-=span; month++; }
    f->serial=m/1440;f->month=month;f->day=d+1;f->first=(dow+41-d)%7;f->days=span;
    d++;
    *p++=2; *p++=0; *p++=year/10%10; *p++=year%10; *p++=10;
    if (month>=10) *p++=1;
    *p++=month%10; *p++=11;
    if (d>=10) *p++=d/10;
    *p++=d%10; *p++=12;
    *p++=13; *p++=14; *p++=dow ? 14+dow : 12;
    f->count=(uint8_t)(p-f->glyph);
}

static void ink(uint8_t *row,unsigned y)
{
    row[y/8]|=0x80u>>(y%8);
}

/* Keep the temperature from the actual previous frame for differential RAM. */
static void temperature_column(uint8_t *row,unsigned x,int temp,const uint8_t *p)
{
    const unsigned w=CARD_SIZE==1264u ? 9 : 10;
    const unsigned end=p[16];
    unsigned pos=(end-1-x)/w, n=(unsigned)(temp<0 ? -temp : temp);
    unsigned glyph,shift;
    if (temp < -40 || temp > 85 || x>=end || pos>=5) return;
    if (!pos) glyph=23;
    else if (pos==1) glyph=22;
    else if (pos==2) glyph=n%10;
    else if (pos==3 && n>=10) glyph=n/10;
    else if (temp<0 && pos==(n>=10 ? 4u : 3u)) glyph=21;
    else return;
    shift=x-(end-(pos+1)*w);
    for(unsigned y=0;y<sizeof(date_bits[0])/sizeof(uint16_t);y++)
        if(date_bits[glyph][y]&((CARD_SIZE==1264u ? 8192u : 32768u)>>shift)) ink(row,y+p[17]);
}

static int prepare_clock(m3_clock *c,const ek_io *io,int partial,face *now,face *old)
{
    int rc=io->prepare(io->context,partial);
    if(rc) return rc;
    now->temperature=c->temperature ? c->temperature() : TEMP_UNKNOWN;
    if(partial && (c->policy[1]&4) && (now->temperature==TEMP_UNKNOWN ||
       now->temperature<(int8_t)c->policy[10] || now->temperature>(int8_t)c->policy[11])) return SKIP_PARTIAL;
    now->p=style(c);
    if(now->temperature!=TEMP_UNKNOWN) now->temperature+=(int8_t)now->p[1];
    if(now->temperature< -40 || now->temperature>85) now->temperature=TEMP_UNKNOWN;
    if(partial){old->temperature=c->shown_temp; old->p=now->p;}
    return 0;
}

static int paint_failure(m3_clock *c,const ek_io *io,int deferred)
{
    io->off(io->context);
    c->failed_ms=c->updated_ms;
    c->deferred=deferred;
    if(deferred) {
        /* No frame was activated. Keep the last baseline and recheck next minute. */
        c->retry_ms=(60-c->seconds%60)*1000-c->fraction_ms;
        return 0;
    }
    if(c->failures<255) c->failures++;
    c->retry_ms=c->failures==1 ? 300000u : c->failures==2 ? 900000u : 3600000u;
    c->known=0;
    c->failed=1;
    return -1;
}

static void digit(uint8_t *row,unsigned x,unsigned v,const uint8_t *p)
{
    static const uint8_t segments[]={63,6,91,79,102,109,125,7,127,111,64};
    unsigned w=p[26],h=p[27],b=p[28],mid=(h-b)/2,mask=segments[v];
    if(x>=w) return;
    for(unsigned y=0;y<h;y++){
        unsigned bit;
        if(x<b || x>=w-b){
            if(y<b || y>=h-b || (y>=mid && y<mid+b)) continue;
            bit=x<b ? (y<mid?32:16) : (y<mid?2:4);
        }else bit=y<b?1:y>=h-b?8:y>=mid && y<mid+b?64:0;
        if(mask&bit) ink(row,p[5]+y);
    }
}
static void column(uint8_t *row,unsigned x,const face *f,const uint8_t *card,int red)
{
    const uint8_t *p=f->p;
    unsigned flags=p[0],hour=f->hour,left=p[14],y,i;
    memset(row,0,BIG?16:13);
    if(red==!(flags&1)){
        if(f->count && (flags&8)) hour=(hour+11)%12+1;
        if(!(flags&16) || hour>=10) digit(row,x-p[4]-p[18],hour/10,p);
        digit(row,x-p[4]-p[19],f->count ? hour%10 : 10,p);
    }
    if(!(flags&64) && red==!(flags&32) && x-p[10]<p[12])
        for(y=0;y<p[13];y++) ink(row,p[11]+y);
    if(red) return;
    if(!(flags&4)) temperature_column(row,x,f->temperature,p);
    digit(row,x-p[4]-p[20],f->min/10,p);
    digit(row,x-p[4]-p[21],f->count ? f->min%10 : 10,p);
    if(x-p[4]-p[22]<p[25]) for(y=0;y<p[25];y++){
        ink(row,p[5]+p[23]+y);ink(row,p[5]+p[23]+p[24]+y);
    }
    if(!(flags&2)) for(i=0;i<f->count;i++){
        unsigned g=f->glyph[i],width=g<10?(BIG?10:9):(BIG?16:14);
        if(g==13) left+=BIG?6:4;
        if(x-left<width) for(y=0;y<(BIG?18u:14u);y++)
            if(date_bits[g][y]&((BIG?32768u:8192u)>>(x-left))) ink(row,p[15]+y);
        left+=width;
    }
    for(i=0;i<2;i++){
        unsigned dx=x-p[6+2*i],stride=i?(BIG?29:25):(BIG?10:8);
        unsigned height=i?(BIG?42:36):(BIG?51:45),base=i?(BIG?510:360):0;
        if(dx<stride*8) for(y=0;y<height;y++)
            if(card[base+y*stride+dx/8]&(128u>>(dx%8))) ink(row,p[7+2*i]+y);
    }
    for(i=0;i<(BIG?16u:13u);i++) row[i]^=255;
}

/* Monday-first grid. The left rail shows year, month and today's date. */
static void label(uint8_t *row,unsigned x,unsigned top,unsigned id,unsigned scale){
    unsigned w=id<10?(BIG?10:9):(BIG?16:14);
    if(x>=w*scale) return;
    for(unsigned y=0;y<(BIG?16u:13u);y++)
        if(date_bits[id][y]&((BIG?32768u:8192u)>>(x/scale)))
            for(unsigned k=0;k<scale;k++) ink(row,top+y*scale+k);
}
static void grid(uint8_t *row,unsigned x,unsigned y,const face *f,int red,unsigned step,unsigned pitch){
    if(x>=step*7) return;
    unsigned col=x/step,dx=x%step,w=BIG?10:9;
    if(red==(col>=5)) label(row,dx-(step-(BIG?16:14))/2,y,col==6?12:15+col,1);
    for(unsigned i=0;i<6;i++){
        unsigned day=i*7+col+1-f->first,top=y+(i+1)*pitch;
        if(!day || day>f->days) continue;
        int today=day==f->day;
        if(red!=today) continue;
        unsigned left=(step-(day>=10?2:1)*w)/2;
        if(day>=10) label(row,dx-left,top,day/10,1);
        label(row,dx-left-(day>=10?w:0),top,day%10,1);
        if(today && dx>0 && dx<step-1) ink(row,top+(BIG?15:12));
    }
}
static void number(uint8_t *row,unsigned x,unsigned top,unsigned val,unsigned len,unsigned scale){
    unsigned w=(BIG?10:9)*scale;
    while(len){len--;label(row,x-len*w,top,val%10,scale);val/=10;}
}
static void field(uint8_t *row,unsigned x,const face *f,int red,const uint8_t *a){
    unsigned op=a[0],y=a[2],s=a[3],w=(BIG?10:9)*s;
    if(!op || x<a[1]) return;
    x-=a[1];
    if(op==9){grid(row,x,y,f,red,a[5],a[6]);return;}
    if(red!=a[4]) return;
    switch(op){
    case 1:
        number(row,x,y,f->hour,2,s);number(row,x-3*w,y,f->min,2,s);
        if(x>=2*w+3*s && x<2*w+5*s)
            for(unsigned k=0;k<2*s;k++){ink(row,y+4*s+k);ink(row,y+(BIG?10:8)*s+k);}
        break;
    case 2:number(row,x,y,f->hour,2,s);break;
    case 3:number(row,x,y,f->min,2,s);break;
    case 4:number(row,x,y,2000+10*f->glyph[2]+f->glyph[3],4,s);break;
    case 5:number(row,x,y,f->month,2,s);break;
    case 6:number(row,x,y,f->day,2,s);break;
    case 7:label(row,x,y,f->glyph[f->count-1],s);break;
    case 8:
        if(f->temperature!=TEMP_UNKNOWN){
            int t=f->temperature;
            if(t<0) label(row,x,y,21,s);
            number(row,x-w,y,t<0?-t:t,2,s);
            label(row,x-3*w,y,22,s);label(row,x-4*w,y,23,s);
        }
        break;
    case 10:{
        unsigned target=a[5]+256*a[6];
        number(row,x,y,target>f->serial?target-f->serial:0,5,s);
        break;
    }
    case 11:
        if(x<((unsigned)f->hour*60+f->min)*a[5]/1440)
            for(unsigned k=0;k<a[6];k++) ink(row,y+k);
        break;
    }
}
static void calendar(uint8_t *row,unsigned x,const face *f,int red,int combined){
    unsigned rail=BIG?60:56,w=BIG?10:9,height=BIG?122:104;
    memset(row,0,BIG?16:13);
    if(x>=rail) grid(row,x-rail,0,f,red,BIG?27:22,BIG?17:15);
    else if(red){
        if(x==rail-3) for(unsigned y=2;y<height-2;y++) ink(row,y);
        number(row,x-8,combined?1:(BIG?30:24),combined?f->hour:f->month,2,2);
    }else if(combined){
        number(row,x-8,BIG?36:30,f->min,2,2);
        number(row,x-8,BIG?76:63,2000+f->glyph[2]*10+f->glyph[3],4,1);
        number(row,x-8,BIG?96:81,f->month,2,1);
        label(row,x-8-2*w,BIG?96:81,11,1);
    }else{
        for(unsigned i=0;i<4;i++) label(row,x-8-i*w,5,f->glyph[i],1);
        label(row,x-(BIG?20:19),BIG?65:53,11,1);
        number(row,x-6,BIG?94:80,f->day,2,1);
        label(row,x-6-2*w,BIG?94:80,12,1);
    }
    if(!red) for(unsigned i=0;i<(BIG?16u:13u);i++) row[i]^=255;
}
static void compose(uint8_t *row,unsigned x,const face *f,const m3_clock *c,int red){
    unsigned stride=BIG?16:13,len=BIG?4000:2756;
    uint8_t color[16];
    image_read(16+len+x*stride,color,stride);
    if(!red) image_read(16+x*stride,row,stride);
    if(f->count) for(unsigned k=0;k<144;k+=8){
        const uint8_t *a=c->widgets+k;
        if(a[0]){
            field(color,x,f,1,a);
            if(!red) field(row,x,f,0,a);
        }
    }
    if(BIG){color[15]&=0xc0;if(!red) row[15]&=0xc0;}
    for(unsigned i=0;i<stride;i++) row[i]=red?color[i]:(uint8_t)(~row[i]|color[i]);
}
/* The photo upload erases both image pages. Save physical RAM 0x24 first,
   including the last displayed widget time and temperature. No frame in SRAM. */
static int save_canvas(const m3_clock *c){
    uint32_t data[4],check[4];
    uint8_t row[16],*buf=(uint8_t*)data;
    unsigned used=0,off=0;
    face f;
    if(previous_write(0,0))return 0;
    layout(&f,c->displayed_minute);f.p=style(c);f.temperature=c->shown_temp;
    for(unsigned x=0;x<(BIG?250u:212u);x++){
        compose(row,x,&f,c,0);
        for(unsigned j=0;j<(BIG?16u:13u);j++){
            buf[used++]=row[j];
            if(used==16 || (off+used)==(BIG?4000u:2756u)){
                memset(buf+used,0,16-used);
                if(previous_write(off,buf))return 0;
                previous_read(off,(uint8_t*)check,16);
                if(memcmp(check,data,16))return 0;
                used=0;off+=16;
            }
        }
    }
    return 1;
}

/* Compare the composed red plane, not field names or the base bitmap alone. */
static int same_red(const m3_clock *c,face *now,const uint8_t *card){
    uint32_t sum=~0u;
    uint8_t row[16];
    now->p=style(c);
    now->temperature=TEMP_UNKNOWN; /* temperature widgets are black-only */
    for(unsigned x=0;x<(BIG?250u:212u);x++){
        if(c->previous==3)compose(row,x,now,c,1);
        else column(row,x,now,card,1);
        sum=ek_crc32(sum,row,BIG?16:13);
    }
    return sum==c->shown_red;
}

#ifdef OM26_PROFILES
/* For arbitrary layouts, remember only pixels that actually changed since
 * the last cleanup. Never assume a minute rectangle on a photo or forecast. */
static uint8_t om_dirty[250][16];
static void om_cleanup_column(unsigned x,const m3_clock *c,unsigned view,unsigned previous,
                              const face *old,const face *now,const uint8_t *card,
                              const uint8_t *next,uint8_t *middle)
{
    uint8_t before[16],red[16];
    if(previous==3) previous_read(x*16,before,16);
    else if(view==2) compose(before,x,old,c,0);
    else if(view) calendar(before,x,old,0,view==3);
    else column(before,x,old,previous==1 ? initial_card :
                previous==2 ? card_sector(1-c->slot)+HEADER : card,0);
    if(middle){
        if(view==2) compose(red,x,now,c,1);
        else if(view) calendar(red,x,now,1,view==3);
        else column(red,x,now,card,1);
    }
    for(unsigned i=0;i<16;i++){
        if(next) om_dirty[x][i]|=before[i]^next[i];
        if(middle) middle[i]=before[i]^(om_dirty[x][i]&~red[i]&(i==15?0xc0:0xff));
    }
}

/* Build the same intermediate frame for pass 1 new RAM and pass 2 old RAM.
 * Work in logical coordinates, before panel rotation and padding. */
static void inverse_minutes(uint8_t *row,unsigned x,const face *old,const uint8_t *card)
{
    const uint8_t *p=old->p;
    uint8_t red[16];
    column(row,x,old,card,0);
    if(x-p[4]-p[20]>=p[26] && x-p[4]-p[21]>=p[26])return;
    column(red,x,old,card,1);
    for(unsigned y=p[5]; y<p[5]+p[27] && y<122u; ++y){
        uint8_t mask=128u>>(y%8);
        if(!(red[y/8]&mask))row[y/8]^=mask;
    }
}
#endif

int clock_paint(m3_clock *c,const ek_io *io)
{
    uint32_t m=minute(c);
    const uint8_t *card=c->generation ? card_sector(c->slot)+HEADER : initial_card;
    unsigned view=view_mode(c);
    int partial=(view==0 || view==3 || (view==2 && c->cadence==2)) && c->known && m!=CLOCK_UNSET && c->displayed_minute/60==m/60;
    uint32_t red_sum=~0u;
    if(c->previous)partial=m!=CLOCK_UNSET && c->displayed_minute!=CLOCK_UNSET &&
        (c->previous==3 ? view==2 : view==0);
#ifdef OM26_PROFILES
    if((c->policy[1]&24u)==24u) partial=0;
#endif
    if(partial && (m<c->full_minute || m-c->full_minute>=read16(c->policy+3) ||
       (read16(c->policy+5) && c->partial_count>=read16(c->policy+5)))) partial=0;
    face now,old;
    uint8_t buf[BIG?64:52];
    unsigned x,j,plane;
    if (clock_wait_ms(c)) return 0;
    layout(&now,m);
    if((view==1 || view==3) && m==CLOCK_UNSET) view=0;
    if(partial && c->previous && !same_red(c,&now,card))partial=0;
    if (partial) layout(&old,c->displayed_minute);
    int rc=prepare_clock(c,io,partial,&now,&old);
    if(partial && c->previous && rc==SKIP_PARTIAL){
        io->off(io->context);
        partial=0;
        rc=prepare_clock(c,io,0,&now,&old);
    }
    unsigned previous=c->previous;
    c->previous=0;
    if(rc) return paint_failure(c,io,partial && rc==SKIP_PARTIAL);
#ifdef OM26_PROFILES
    unsigned limit=read16(c->policy+5);
    int track=partial && (c->policy[1]>>3)==4;
    int inverse=track &&
        c->partial_count%20==19 && (!limit || c->partial_count+1u<limit);
    for(int first=inverse; first>=0; --first){
        if(inverse && !first){
            io->off(io->context);
            if(io->prepare(io->context,1)) goto fail;
        }
#endif
    for (plane=0;plane<2;plane++) {
        const unsigned stride=BIG?16:13,width=BIG?250:212;
        for(x=0;x<width;x+=4){
            unsigned n=width-x<4?width-x:4;
            for(j=0;j<n;j++){
                const face *f=plane && partial?&old:&now;
                int red=plane && !partial;
#ifdef OM26_PROFILES
                if(inverse && (first ? !plane : plane)){
                    if(!view && !previous) inverse_minutes(buf+stride*j,x+j,&old,card);
                    else om_cleanup_column(x+j,c,view,previous,&old,&now,card,0,buf+stride*j);
                    continue;
                }
#endif
                if(plane && partial && previous==3)
                    previous_read((x+j)*stride,buf+stride*j,stride);
                else if(view==2) compose(buf+stride*j,x+j,f,c,red);
                else if(view) calendar(buf+stride*j,x+j,f,red,view==3);
                else {
                    const uint8_t *src=plane && partial && previous ?
                        (previous==1 ? initial_card : card_sector(1-c->slot)+HEADER) : card;
                    column(buf+stride*j,x+j,f,src,red);
                }
#ifdef OM26_PROFILES
                if(track && !inverse && !plane && (view || previous))
                    om_cleanup_column(x+j,c,view,previous,&old,&now,card,buf+stride*j,0);
#endif
            }
            if(plane && !partial)red_sum=ek_crc32(red_sum,buf,n*stride);
            if(io->write(io->context,plane?0x26:0x24,x*stride,buf,n*stride)) goto fail;
        }
    }
    if (io->refresh(io->context,partial)) goto fail;
#ifdef OM26_PROFILES
    }
    if(!track || inverse) memset(om_dirty,0,sizeof om_dirty);
    if(inverse && c->partial_count!=65535u)c->partial_count++;
#endif
    io->off(io->context);
    c->shown_temp=(int8_t)now.temperature;
    c->deferred=c->failures=0;
    c->known=1;
    c->failed=0;
    c->displayed_minute=m;
    c->last_mode=partial?2:1;
    if(c->refresh_count!=0xffffffffu) c->refresh_count++;
    if(partial){if(c->partial_count!=65535u)c->partial_count++;}
    else {c->partial_count=0;c->full_minute=m;c->shown_red=red_sum;}
    return 0;
fail:
    return paint_failure(c,io,0);
}
