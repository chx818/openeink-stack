#include <assert.h>
#include <stdio.h>
#include <string.h>
#include "m3_clock.h"

static uint8_t sectors[2][4096], bw[2756], red[2756], old[2756], previous[2756];
static uint8_t photo[8192], scratch[4096];
int previous_write(unsigned off,uint8_t *data){
    assert(off+16<=4096 && !(off%16));
    if(data)memcpy(scratch+off,data,16);else memset(scratch,255,4096);
    return 0;
}
void previous_read(unsigned off,uint8_t *data,unsigned n){
    assert(off+n<=4096);memcpy(data,scratch+off,n);
}
int image_write(unsigned off,uint8_t *data){
    assert(off+(data?16:4096)<=8192);
    if(data) memcpy(photo+off,data,16);else memset(photo+off,255,4096);
    return 0;
}
void image_read(unsigned off,uint8_t *data,unsigned n){
    assert(off+n<=8192);memcpy(data,photo+off,n);
}
static int mode, paints, failure, off_count;
static m3_clock c;
static int temp=17,skip;
static int sensor(void){return temp;}
static unsigned voltage(void){return 2980;}
static uint8_t reply[20];
static int store_calls, fail_store=-1;

const uint8_t *card_sector(unsigned slot) { assert(slot<2); return sectors[slot]; }
int card_store(unsigned slot,unsigned off,uint8_t *p,unsigned n)
{
    assert(slot<2 && off+n<=4096 && slot!=c.slot);
    store_calls++;
    if(fail_store==store_calls) return -1;
    if (!p) memset(sectors[slot],255,4096);
    else memcpy(sectors[slot]+off,p,n);
    return 0;
}

static int prepare(void *ctx,uint8_t partial)
{
    (void)ctx;
    mode=partial;
    if(skip && partial) return SKIP_PARTIAL;
    memcpy(previous,bw,sizeof(bw));
    return 0;
}

static int write_row(void *ctx,uint8_t ram,uint16_t off,const uint8_t *p,uint8_t n)
{
    (void)ctx;
    assert(off+n<=2756);
    memcpy((ram==0x24 ? bw : mode ? old : red)+off,p,n);
    return 0;
}

static int refresh(void *ctx,uint8_t partial)
{
    (void)ctx;
    paints++;
    if (partial) assert(!memcmp(previous,old,sizeof(old)));
    for (int i=0;i<2756;i++) assert(!(red[i]&~bw[i]));
    return failure;
}

static void power_down(void *ctx) { (void)ctx; off_count++; }
static ek_io io={NULL,prepare,write_row,refresh,power_down};

static int cmd(int op,uint32_t arg)
{
    uint8_t q[5]={(uint8_t)op};
    memcpy(q+1,&arg,4);
    clock_command(&c,q,op==0x4c || op==0x40 || op==0x45 ? 1 : 5,reply,0);
    return reply[1];
}

static void upload(uint8_t *card,int blocks)
{
    uint8_t q[18]={0x43};
    assert(!cmd(0x42,~ek_crc32(~0u,card,CARD_SIZE)));
    for (int i=0;i<blocks;i++) {
        q[1]=i;
        memcpy(q+2,card+16*i,16);
        clock_command(&c,q,18,reply,0);
        assert(!reply[1] && reply[16]==i+1);
    }
}

static void dump(const char *name)
{
    FILE *f=fopen(name,"wb");
    assert(f);
    fwrite(bw,1,2756,f);
    fwrite(red,1,2756,f);
    fclose(f);
}

static int policy_command(uint8_t *policy){
    uint8_t q[17]={0x54};
    uint32_t sum=~ek_crc32(~0u,policy,POLICY_SIZE);
    memcpy(q+1,policy,POLICY_SIZE);memcpy(q+13,&sum,4);
    clock_command(&c,q,sizeof q,reply,0);
    return reply[1];
}

static void policy_tests(void){
    static uint8_t saved[2][4096];
    uint8_t p[POLICY_SIZE],bad[POLICY_SIZE],query,card[CARD_SIZE]={0};
    uint32_t count,sum;
    int before,writes,steps;
    memset(sectors,255,sizeof sectors);memset(photo,255,sizeof photo);
    clock_init(&c);c.temperature=sensor;temp=20;
    query=0x53;clock_command(&c,&query,1,reply,0);
    assert(!reply[1] && reply[16]==1 && !memcmp(reply+17,"M3C",3));
    memcpy(p,reply+4,POLICY_SIZE);
    assert(p[0]==1 && p[1]==5 && p[2]==1 && p[3]==60 && p[5]==59 && p[9]==60);
    writes=store_calls;
    assert(!policy_command(p) && store_calls==writes);
    for(unsigned i=0;i<POLICY_SIZE;i++){
        memcpy(bad,p,sizeof bad);
        switch(i){
        case 0:bad[i]=2;break;
        case 1:bad[i]=8;break;
        case 2:case 9:bad[i]=0;break;
        case 3:bad[3]=bad[4]=0;break;
        case 4:case 6:bad[i]=255;break;
        case 5:bad[5]=161;bad[6]=5;break;
        case 7:case 8:bad[i]=24;break;
        case 10:bad[i]=46;break;
        case 11:bad[i]=9;break;
        }
        assert(policy_command(bad)==EK_LENGTH && store_calls==writes);
    }
    {uint8_t q[17]={0x54};memcpy(q+1,p,sizeof p);clock_command(&c,q,17,reply,0);assert(reply[1]==EK_CRC);}
    p[2]=3;p[3]=8;p[5]=2;
    assert(!policy_command(p) && c.policy_revision==1 && c.generation==1);
    steps=store_calls-writes;
    memcpy(saved,sectors,sizeof saved);
    clock_init(&c);c.temperature=sensor;
    assert(!memcmp(c.policy,p,sizeof p) && c.policy_revision==1);
    assert(!cmd(0x41,12*3600) && !clock_paint(&c,&io) && c.last_mode==1 && c.refresh_count==1);
    before=paints;
    assert(!cmd(0x41,12*3600+1) && !clock_paint(&c,&io) && paints==before);
    clock_advance(&c,179000);assert(!clock_paint(&c,&io) && paints==before+1 && c.last_mode==2 && c.partial_count==1);
    clock_advance(&c,359000);assert(!clock_paint(&c,&io) && c.partial_count==2);
    clock_advance(&c,539000);assert(!clock_paint(&c,&io) && c.last_mode==1 && !c.partial_count);
    p[5]=0;p[3]=4;
    assert(!policy_command(p));
    clock_advance(&c,719000);assert(!clock_paint(&c,&io) && c.last_mode==2);
    clock_advance(&c,899000);assert(!clock_paint(&c,&io) && c.last_mode==1);
    p[1]=7;p[2]=1;p[3]=60;p[9]=10;
    assert(!policy_command(p));assert(!cmd(0x41,23*3600) && !clock_paint(&c,&io));
    before=paints;clock_advance(&c,c.updated_ms+9*60000);assert(!clock_paint(&c,&io) && paints==before);
    clock_advance(&c,c.updated_ms+60000);assert(!clock_paint(&c,&io) && paints==before+1);
    assert(!cmd(0x41,7*3600) && !clock_paint(&c,&io));
    before=paints;clock_advance(&c,c.updated_ms+60000);assert(!clock_paint(&c,&io) && paints==before+1);
    p[7]=7;p[8]=17;
    assert(!policy_command(p));before=paints;
    clock_advance(&c,c.updated_ms+60000);assert(!clock_paint(&c,&io) && paints==before);
    p[1]=4;assert(!policy_command(p));
    before=paints;clock_advance(&c,c.updated_ms+3600000);assert(!clock_paint(&c,&io) && paints==before);
    p[1]=5;p[10]=21;
    assert(!policy_command(p));clock_advance(&c,c.updated_ms+60000);
    assert(!clock_paint(&c,&io) && c.last_mode==1);
    before=paints;count=c.refresh_count;
    clock_advance(&c,c.updated_ms+60000);assert(!clock_paint(&c,&io) && c.deferred && paints==before && c.refresh_count==count);
    temp=22;clock_advance(&c,c.updated_ms+60000);assert(!clock_paint(&c,&io) && c.last_mode==2);
    count=c.refresh_count;failure=1;assert(!cmd(0x45,0));assert(clock_paint(&c,&io)<0 && c.refresh_count==count);failure=0;
    writes=store_calls;
    for(query=0x53;query<=0x55;query+=2) clock_command(&c,&query,1,reply,0);
    assert(store_calls==writes && reply[4]==c.last_mode && reply[5]==c.partial_count);
    memcpy(&count,reply+7,4);assert(count==c.refresh_count);
    memcpy(&sum,reply+11,4);assert(sum==~ek_crc32(~0u,card_sector(c.slot)+16,CARD_SIZE));
    count=c.refresh_count;
    upload(card,CARD_SIZE/16);assert(!cmd(0x44,12*3600));
    query=0x55;clock_command(&c,&query,1,reply,0);
    assert(!(reply[3]&3) && c.refresh_count==count);
    memcpy(&sum,reply+11,4);assert(sum==~ek_crc32(~0u,card,CARD_SIZE));
    assert(!clock_paint(&c,&io) && c.refresh_count==count+1);
    clock_command(&c,&query,1,reply,0);assert((reply[3]&3)==1);
    {
        uint8_t cfg[STYLE_SIZE],q[18]={0x4d};
        for(int i=0;i<4;i++){
            q[1]=i;clock_command(&c,q,2,reply,0);memcpy(cfg+8*i,reply+4,8);
        }
        q[0]=0x4e;
        for(int i=0;i<2;i++){
            q[1]=i;memcpy(q+2,cfg+16*i,16);clock_command(&c,q,18,reply,0);assert(!reply[1]);
        }
        assert(!cmd(0x4f,~ek_crc32(~0u,cfg,STYLE_SIZE)));
    }
    clock_init(&c);assert(!memcmp(c.policy,p,sizeof p) && c.policy_revision==6 && !c.refresh_count && !c.last_mode);
    /* Every failing flash operation must retain the complete previous record. */
    memcpy(p,saved[1]+POLICY_OFFSET+8,sizeof p);
    for(int step=1;step<=steps;step++){
        memcpy(sectors,saved,sizeof saved);clock_init(&c);
        memcpy(bad,p,sizeof bad);bad[2]=4;
        fail_store=store_calls+step;
        assert(policy_command(bad)==EK_HARDWARE);
        fail_store=-1;clock_init(&c);
        assert(c.generation==1 && c.policy_revision==1 && !memcmp(c.policy,p,sizeof p));
    }
    writes=store_calls;
    assert(!policy_command(p) && store_calls==writes);
    puts("M3 policy: validation, atomic interrupted writes, reboot/content persistence, scheduling, temperature and telemetry passed");
}

int main(int argc,char **argv)
{
    uint8_t card[CARD_SIZE]={0};
    uint32_t t=32*86400u+27*86400u+86399;
    clock_init(&c);
    c.temperature=sensor; c.voltage_mv=voltage;
    assert(!clock_paint(&c,&io) && !mode && c.seconds==CLOCK_UNSET);
    dump("boot.raw");
    if (argc>=2) {
        FILE *packets=fopen(argv[1],"rb");
        int n;
        uint8_t q[20];
        assert(packets);
        while ((n=fgetc(packets))!=EOF) {
            assert(n>0 && n<=20 && fread(q,1,n,packets)==(size_t)n);
            clock_command(&c,q,n,reply,0);
            assert(!reply[1] && !clock_paint(&c,&io));
        }
        fclose(packets);
        if(argc==4){
            int scene=argv[3][0]-'0';
            int count=paints;
            assert(c.seconds==850638900u);
            dump("browser.raw");
            clock_advance(&c,61000);
            assert(!clock_paint(&c,&io));
            if(scene==0 || scene==3) assert(paints==count);
            else assert(mode && paints==count+1);
            clock_init(&c);c.temperature=sensor;
            assert((scene>=2)==c.image_ok);
            for(unsigned day=0;day<1461;day++){
                assert(!cmd(0x41,(day+1)*86400u));
                assert(!clock_paint(&c,&io));
            }
            if(scene==0 || scene==1){
                /* Dec 31, 2026 to Jan 1, 2027; March 2026 uses six rows. */
                assert(!cmd(0x41,852076799u));assert(!clock_paint(&c,&io));
                clock_advance(&c,c.updated_ms+2000);
                assert(!clock_paint(&c,&io) && !mode && c.displayed_minute==852076800u/60);
            }
            if(scene==3){
                uint8_t begin[5]={0x50},bad[19]={0x51,1};
                clock_command(&c,begin,5,reply,0);assert(!reply[1]);
                clock_command(&c,bad,19,reply,0);assert(reply[1]==EK_ORDER);
                clock_init(&c);assert(!c.image_ok && c.generation);
            }
            return 0;
        }
        assert(c.generation==(argc==3?2u:1u) && c.seconds==850638900u);
        if(argc==3) {
            assert(c.rate_ppm==-394 && c.shown_temp==19);
            clock_advance(&c,61000);assert(!clock_paint(&c,&io) && mode);
            assert(!cmd(0x41,850638900u) && !clock_paint(&c,&io));
        }
        dump("browser.raw");
        return 0;
    }
    assert(!cmd(0x40,0) && !memcmp(reply+17,"M3C",3));
    assert(reply[3]==(CARD_SIZE==1264u ? 0x11 : 0x21));
    assert(cmd(0x41,3155760000u)==EK_LENGTH);
    clock_advance(&c,0xffffff00);
    assert(!cmd(0x41,t) && !clock_paint(&c,&io) && !mode);
    dump("leap.raw");
    clock_advance(&c,744);
    assert(c.seconds==t+1 && !clock_paint(&c,&io) && !mode);
    dump("march.raw");
    clock_advance(&c,60743);
    assert(clock_wait_ms(&c)==1);
    clock_advance(&c,60744);
    assert(!clock_paint(&c,&io) && mode);
    int before=paints;
    /* Exercise renderer temperatures independently of the optional guard. */
    c.policy[1]&=(uint8_t)~4u;
    for (int i=1;i<=1440;i++) {
        temp=(i%60)-30;
        clock_advance(&c,60744u+i*60000u);
        assert(!clock_paint(&c,&io) && mode==((i+1)%60!=0));
    }
    assert(paints==before+1440);
    c.policy[1]|=4u;
    temp=17;
    assert(!cmd(0x41,850640400u));
    assert(!clock_paint(&c,&io));
    dump("sample.raw");
    assert(!cmd(0x41,850640401u) && clock_wait_ms(&c)==59000);
    upload(card,3);
    assert(!cmd(0x40,0) && (reply[3]&7)==5 && reply[16]==3);
    assert(cmd(0x44,t)==EK_ORDER);
    clock_advance(&c,c.updated_ms+30001);
    assert(!c.uploading);
    upload(card,79);
    sectors[1][16]^=1;
    assert(cmd(0x44,t)==EK_CRC && !c.generation);
    card[0]=card[360]=128;
    upload(card,79);
    assert(!cmd(0x44,t) && c.generation==1 && c.seconds==t);
    assert(!clock_paint(&c,&io) && !mode);
    assert(!(bw[144*13+2]&128) && !(bw[6*13+8]&16));
    upload(card,7);
    clock_init(&c);
    c.temperature=sensor; c.voltage_mv=voltage;
    assert(c.generation==1 && c.slot==1 && c.seconds==CLOCK_UNSET);
    upload(card,79);
    assert(!cmd(0x44,t) && c.generation==2);
    sectors[0][16]^=1;
    clock_init(&c);
    c.temperature=sensor; c.voltage_mv=voltage;
    assert(c.generation==1);
    failure=1;
    assert(clock_paint(&c,&io)<0 && !c.known && clock_wait_ms(&c)==300000);
    assert(!cmd(0x4c,0) && reply[4]==164 && reply[5]==11 && reply[6]==17 && reply[7]==1);
    before=paints;
    clock_advance(&c,60000);
    assert(!clock_paint(&c,&io) && paints==before);
    clock_advance(&c,300000);
    assert(clock_paint(&c,&io)<0 && clock_wait_ms(&c)==900000);
    clock_advance(&c,1200000);
    assert(clock_paint(&c,&io)<0 && clock_wait_ms(&c)==3600000);
    failure=0;
    clock_advance(&c,4800000);
    assert(!clock_paint(&c,&io) && !mode && c.known);
    assert(paints==off_count && !c.failures);
    assert(!cmd(0x41,850640400u) && !clock_paint(&c,&io));
    skip=1; before=paints;
    for(int i=0;i<5;i++){
        clock_advance(&c,c.updated_ms+60000);
        assert(!clock_paint(&c,&io) && c.deferred && c.known && !c.failed && paints==before);
    }
    skip=0;
    clock_advance(&c,c.updated_ms+60000);
    assert(!clock_paint(&c,&io) && mode && !c.deferred);
    clock_init(&c);
    assert(!cmd(0x41,100000u));
    clock_advance(&c,72029000u);
    assert(!cmd(0x41,172000u));
    {
        assert(c.rate_ppm==-402);
        for(unsigned i=1;i<=72029;i++) clock_advance(&c,72029000u+1000u*i);
        assert(c.seconds==244000 && c.fraction_ms<100);
        assert(!cmd(0x41,247600u) && c.rate_ppm==-402);
        clock_init(&c);
        assert(!cmd(0x41,100000u));
        clock_advance(&c,71971000u);
        assert(!cmd(0x41,172000u) && c.rate_ppm==402);
        clock_init(&c);
        assert(!cmd(0x41,100000u));
        clock_advance(&c,21609000u);
        assert(!cmd(0x41,121599u) && c.rate_ppm==0);
        clock_advance(&c,43219000u);
        assert(!cmd(0x41,143199u) && c.rate_ppm==-462);
        clock_advance(&c,64919000u);
        assert(!cmd(0x41,164799u) && c.rate_ppm==-462);
        assert(!cmd(0x4c,0) && (reply[3]&64) && reply[14]==0x32 && reply[15]==0xfe);
        /* Beyond 30 days, discard the sample and re-anchor. */
        clock_init(&c);
        clock_advance(&c,0xff000000u);
        assert(!cmd(0x41,100000u));
        clock_advance(&c,c.updated_ms+2592011000u);
        assert(!cmd(0x41,2692001u) && c.rate_ppm==0);
        clock_advance(&c,c.updated_ms+2592010000u);
        assert(!cmd(0x41,5284001u) && c.rate_ppm==-3);
        clock_init(&c);
        assert(c.rate_ppm==0 && !c.anchored);
    }
    {
        uint8_t cfg[32],q[18]={0x4d};
        clock_init(&c);
        for(int i=0;i<4;i++){
            q[1]=i;clock_command(&c,q,2,reply,0);
            assert(!reply[1] && reply[16]==i);memcpy(cfg+8*i,reply+4,8);
        }
        cfg[0]=57;cfg[1]=2;cfg[2]=0x70;cfg[3]=0xfe;
        q[0]=0x4e;
        for(int k=0;k<4;k++){
            uint8_t x=cfg[4];
            if(k==2) cfg[4]=255;
            for(int i=0;i<2;i++){
                q[1]=i; memcpy(q+2,cfg+16*i,16);clock_command(&c,q,18,reply,0);
                assert(!reply[1]);
                if(!i) assert(cmd(0x4f,0)==EK_ORDER);
            }
            if(!k) clock_advance(&c,c.updated_ms+30000);
            assert(cmd(0x4f,k==1?0:~ek_crc32(~0u,cfg,32))==
                (k==0?EK_ORDER:k==1?EK_CRC:k==2?EK_LENGTH:EK_OK));
            cfg[4]=x;
            assert(c.generation==(k==3?2u:1u));
        }
        clock_init(&c); c.temperature=sensor;
        assert(c.rate_ppm==-400 && !memcmp(card_sector(c.slot)+16,card,CARD_SIZE));
        assert(!cmd(0x41,3600) && !clock_paint(&c,&io) && !mode && c.shown_temp==19);
        clock_advance(&c,61000);assert(!clock_paint(&c,&io) && mode);
        clock_advance(&c,72029000u);
        assert(!cmd(0x41,75600) && c.rate_ppm==-400 && !c.anchored);
        upload(card,CARD_SIZE/16); assert(!cmd(0x44,7200));
        clock_init(&c);assert(c.rate_ppm==-400 && c.generation==3);
        sectors[c.slot][16+CARD_SIZE]^=1;
        clock_init(&c);assert(c.rate_ppm==-400 && c.generation==2);
    }
    /* Old image with a 16-byte header and no style suffix. */
    {
        uint32_t h[4]={CARD_SIZE==1728u?0x3243334du:0x3143334du,42,0,0};
        h[2]=~ek_crc32(~0u,card,CARD_SIZE);
        h[3]=~ek_crc32(~0u,(uint8_t*)h,12);
        memcpy(sectors[0],h,16);memcpy(sectors[0]+16,card,CARD_SIZE);
        clock_init(&c);
        assert(!c.slot && c.generation==42 && c.rate_ppm==0);
        upload(card,CARD_SIZE/16);
        assert(!cmd(0x44,t));clock_init(&c);assert(c.generation==43 && c.slot==1);
    }
    puts("M3 clock: wrap, leap day, 1440 minutes, planes, storage rollback and retry passed");
    policy_tests();
}
