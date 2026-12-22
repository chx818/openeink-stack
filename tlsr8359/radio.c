#include <stdint.h>
#include "tl_common.h"
#include "drivers.h"
#include "stack/ble/ble.h"
#include "vendor/common/blt_common.h"
#include "board.h"
#include "m3_clock.h"

u8 blt_rxfifo_b[64*8], blt_txfifo_b[40*16];
my_fifo_t blt_rxfifo={64,8,0,0,blt_rxfifo_b};
my_fifo_t blt_txfifo={40,16,0,0,blt_txfifo_b};
u8 device_name[13]="M3-CLK-000000";
u8 notify_ccc[2];
static u8 adv[18]={2,1,6,14,9};
static u8 scan[18]={17,7,UUID_BYTES(0xf0)};
static u8 mac[6], connected;
static u8 request[20],response[20],length,pending;
static u32 received;
extern void my_att_init(void);

static int uniform(const u8 *p,int n) {
    for(int i=1;i<n;i++) if(p[i]!=p[0]) return 0;
    return 1;
}

static int address(void) {
    u8 uid[16];
    unsigned mid;
    flash_read_page(CFG_ADR_MAC,6,mac);
    if(!uniform(mac,6) && !(mac[5]&1)) return OWN_ADDRESS_PUBLIC;
    /* No valid provisioned MAC. Derive a static random address from the
       individual Flash chip without writing Telink's provisioning sector. */
    if(!flash_read_mid_uid_with_check(&mid,uid) || uniform(uid,16)) return -1;
    u32 a=ek_crc32(~0u,uid,16);
    u32 b=ek_crc32(a,uid,16);
    for(int i=0;i<4;i++) mac[i]=(u8)(a>>(8*i));
    mac[4]=b;
    mac[5]=(b>>8)|0xc0;
    if(uniform(mac,5) && (mac[0]==0 || mac[0]==255)) mac[4]=0x57;
    return OWN_ADDRESS_RANDOM;
}

static void rf_power(u8 e,u8 *p,int n) { rf_set_power_level_index(RF_POWER_P3p01dBm); }
static void link_up(u8 e,u8 *p,int n) { connected=1; }
static void link_down(u8 e,u8 *p,int n) {
    connected=length=pending=notify_ccc[0]=notify_ccc[1]=0;
}
int clock_receive(void *packet) {
    rf_packet_att_data_t *r=packet;
    if(length || pending || !(notify_ccc[0]&1) || r->l2cap<4 || r->l2cap>23) return 0;
    received=clock_time();
    memcpy(request,r->dat,r->l2cap-3);
    length=r->l2cap-3;
    return 0;
}

void radio_init(void) {
    static const char hex[]="0123456789ABCDEF";
    int type=address();
    for(int i=0;i<3;i++){
        device_name[7+i*2]=hex[mac[2-i]>>4];
        device_name[8+i*2]=hex[mac[2-i]&15];
    }
    memcpy(adv+5,device_name,13);
    blc_ll_initBasicMCU();
    blc_ll_initStandby_module(mac);
    blc_ll_initAdvertising_module(mac);
    blc_ll_initConnection_module();
    blc_ll_initSlaveRole_module();
    blc_ll_initPowerManagement_module();
    blc_gap_peripheral_init();
    my_att_init();
    blc_l2cap_register_handler(blc_l2cap_packet_receive);
    blc_smp_setSecurityLevel(No_Security);
    blc_att_setRxMtuSize(23);
    bls_app_registerEventCallback(BLT_EV_FLAG_SUSPEND_EXIT,rf_power);
    bls_app_registerEventCallback(BLT_EV_FLAG_CONNECT,link_up);
    bls_app_registerEventCallback(BLT_EV_FLAG_TERMINATE,link_down);
    rf_power(0,0,0);
    if(type<0) return; /* Never broadcast a common placeholder address. */
    if(type==OWN_ADDRESS_RANDOM && blc_ll_setRandomAddr(mac)) return;
    bls_ll_setAdvData(adv,sizeof adv);
    bls_ll_setScanRspData(scan,sizeof scan);
    bls_ll_setAdvParam(640,690,ADV_TYPE_CONNECTABLE_UNDIRECTED,type,0,NULL,BLT_ENABLE_ADV_ALL,ADV_FP_NONE);
    bls_ll_setAdvEnable(1);
}

/* Do not mutate the clock or card while streaming a frame. The receive
   callback may queue one command meanwhile. */
void radio_step(int allow_suspend) {
    bls_pm_setSuspendMask(allow_suspend && !pending && !length ?
        SUSPEND_ADV | SUSPEND_CONN : SUSPEND_DISABLE);
    blt_sdk_main_loop();
    if(pending && connected && bls_att_pushNotifyData(CLOCK_VALUE,response,20)==0) pending=0;
}
extern u8 panel_info[10];
extern void panel_select(u8 width,u8 frames);
int radio_process(m3_clock *c) {
    if(!length || pending) return 0;
    int redraw=0;
    u8 op=request[0];
    if(op==0x46
#ifndef M3_AUTO_CLOCK
       || (op>=0x47 && op<=0x4b)
#endif
       ) {
        u8 query=0x40;
        clock_command(c,&query,1,response,0);
        response[0]=op;
        memcpy(response+4,panel_info,10);
        if(op==0x46 && length==1) { /* status */ }
#ifdef M3_AUTO_CLOCK
        else response[1]=EK_LENGTH;
#else
        else if(length!=5 || request[1]!=0x4d || request[2]!=0x33) response[1]=EK_LENGTH;
        else if(c->uploading) response[1]=EK_BUSY;
        else if(op==0x47 || op==0x48) redraw=op;
        else if(op<0x49 || (request[3]!=100 && request[3]!=153) ||
                request[4]<3 || request[4]>16) response[1]=EK_LENGTH;
        else if(op==0x49 ? panel_info[8]!=0x48 :
                (!c->known || c->seconds==CLOCK_UNSET ||
                c->displayed_minute/60!=c->seconds/3600)) response[1]=EK_STATE;
        else {
            panel_select(request[3],request[4]);
            redraw=op;
        }
#endif
    } else {
        clock_command(c,request,length,response,(clock_time()-received)/CLOCK_16M_SYS_TIMER_CLK_1MS);
        if(!response[1] && (op==0x41 || op==0x44 || op==0x45 || op==0x4f)) redraw=op;
    }
    length=0;
    pending=1;
    radio_step(0);
    return redraw;
}


