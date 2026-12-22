#include "om.h"
#include "om_driver.h"
#include "evt.h"
#include "pm.h"
#include "nvds.h"
#include "ob_config.h"
#include "omble.h"

#include "board.h"
#include "panel.h"
#include "radio.h"

#include <string.h>
#include "eink.h"
extern int panel42_show(const uint8_t *native,uint8_t partial);
static uint8_t phase;
static uint8_t window_done;
static uint32_t sleeps;
static ek_state screen;
static uint8_t planes[30000];
#ifdef ZKC42_PARTIAL
extern void panel42_select(uint8_t);
static uint8_t selected=2;
static void select_profile(uint8_t id)
{
    selected=id;
    screen.profile.partial=id!=3;
    panel42_select(id);
}
#define PROFILE_KEY ((nvds_tag_id_t)142)
static int read_profile(void)
{
    uint8_t data[6];
    nvds_tag_len_t n=sizeof data;
    uint8_t rc=nvds_get(PROFILE_KEY,&n,data);
    if(rc==NVDS_TAG_NOT_DEFINED)return -1;
    if(rc!=NVDS_OK || n!=sizeof data || memcmp(data,"Z42P",4) ||
       data[4]>3 || (data[4]^data[5])!=255)return -2;
    return data[4];
}
static uint8_t set_profile(uint8_t id)
{
    if(id>3)return EK_UNSUPPORTED;
    if(screen.active || phase==1 || phase==2)return EK_BUSY;
    int previous=read_profile();
    if(previous==-2)return EK_HARDWARE;
    if(previous!=id && !(previous==-1 && id==2)){
        const uint8_t data[]={'Z','4','2','P',id,(uint8_t)~id};
        if(nvds_put(PROFILE_KEY,sizeof data,data)!=NVDS_OK || read_profile()!=id)return EK_HARDWARE;
    }
    select_profile(id);
    return EK_OK;
}
#endif
static int prepare(void *ctx,uint8_t mode) { return mode>EK_MODE_PARTIAL; }
static int stage(void *ctx,uint8_t ram,uint16_t off,const uint8_t *src,uint8_t len)
{
    if((ram!=0x24 && ram!=0x26) || off+len>15000)return -1;
    memcpy(planes+(ram==0x26?15000:0)+off,src,len);
    return 0;
}
static int refresh(void *ctx,uint8_t mode)
{
    phase=2;
    int rc=panel42_show(planes,mode);
    phase=rc?4:3;
    return rc;
}
// Only COMMIT powers up the panel. panel42_show powers it down on every exit.
static void off(void *ctx) {}
static uint32_t boot_result;
static uint32_t last_tick, elapsed;
static uint64_t fraction;
static uint32_t now_ms(void)
{
    uint32_t tick=drv_pmu_timer_cnt_get();
    fraction+=(uint64_t)(tick-last_tick)*1000u;
    elapsed+=fraction>>15;
    fraction&=32767;
    last_tick=tick;
    return elapsed;
}
// Follow the factory trim sequence after NVDS init, before BLE startup.
// This only adjusts the running oscillator. Never rewrite calibration data.
static uint8_t initial_trim, factory_trim=0xff;
static uint8_t current_trim(void)
{
    int value=0;
    drv_pmu_xtal32m_get_param(&value);
    return (uint8_t)value;
}
static void apply_factory_trim(uint8_t init_status)
{
    initial_trim=current_trim();
    uint8_t trim=0xff;
    nvds_tag_len_t n=sizeof trim;
    if(init_status!=NVDS_OK ||
       nvds_get(NVDS_TAG_XTAL32M_CTUNE,&n,&trim)!=NVDS_OK ||
       n!=sizeof trim || trim>63u)return;
    factory_trim=trim;
    if(trim!=initial_trim)drv_pmu_xtal32m_change_param(trim);
}
static uint8_t command(const uint8_t *q,uint8_t len,uint8_t *r,uint32_t arrival)
{
    if(!len)return 0;
    if(len==1 && q[0]==0x49){
        r[0]=0x49;
        r[1]=initial_trim;
        r[2]=factory_trim;
        r[3]=current_trim();
        return 4;
    }
    if(len==1 && q[0]==0x47){
        r[0]=0x47;
        r[1]=window_done;
        memcpy(r+2,&sleeps,4);
        return 6;
    }
#ifdef ZKC42_PARTIAL
    if(q[0]==0x48){
        r[0]=0x48;
        r[1]=len==1?EK_OK:len==2?set_profile(q[1]):EK_LENGTH;
        r[2]=selected;
        memcpy(r+3,"Z42P",4);
        return 7;
    }
#endif
    if(q[0]>=EK_CAPS && q[0]<=EK_ABORT){
        uint8_t n=(uint8_t)ek_handle(&screen,q,len,r,now_ms());
#ifdef ZKC42_PARTIAL
        if(q[0]==EK_CAPS && n==20)r[5]|=0x10;
#endif
        return n;
    }
    memset(r,0,20);
    r[0]=q[0];
    if(len==4 && !memcmp(q,"BWR1",4) && !phase && !screen.active)phase=1;
    else if(len!=1 || q[0]!=0x46)r[1]=1;
    r[2]=phase;
    r[3]=panel_last_status();
    uint16_t busy=panel_busy_ms();
    memcpy(r+4,&busy,2);
    memcpy(r+6,"ZKC42VM-NA",10);
    uint32_t ms=now_ms();
    memcpy(r+16,&ms,4);
    return 20;
}
int main(void)
{
    static const pin_config_t pins[]={
        {0,{PINMUX_JTAG_MODE_CFG},PMU_PIN_MODE_PU,PMU_PIN_DRIVER_CURRENT_NORMAL},
        {1,{PINMUX_JTAG_MODE_CFG},PMU_PIN_MODE_PU,PMU_PIN_DRIVER_CURRENT_NORMAL}
    };
    drv_pmu_jtag_enable(true);
    drv_pin_init(pins,2);
    pm_sleep_enable(false);
    drv_gpio_control(OM_GPIO0,GPIO_CONTROL_CLK_ENABLE,NULL);
    drv_pmu_select_32k(PMU_32K_SEL_RC);
#ifdef ZKC42_PARTIAL
    static const ek_profile profile={2,1,1,400,300};
#else
    static const ek_profile profile={2,0,0,400,300};
#endif
    static const ek_io io={NULL,prepare,stage,refresh,off};
    ek_init(&screen,&profile,&io);
    panel_init_pins();
    panel_bind_hooks(now_ms,evt_schedule);
    drv_sf_enable(OM_SF,0);
    last_tick=drv_pmu_timer_cnt_get();
    if(memcmp((const void*)0x4a7014,"ZKC42VM-NA",10) || *(volatile uint8_t*)0x4a7000!=0x33)
        for(;;)__WFI();
    struct ob_stack_param stack_param = {
        .max_connection       = OB_LE_HOST_CONNECTION_NB,
        .max_ext_adv_set      = OB_LE_HOST_ADV_SET_NUM,
        .max_att_mtu          = OB_LE_HOST_ATT_MTU,
        .max_gatt_serv_num    = OB_LE_HOST_MAX_GATT_SERV_NUM,
        .max_gatt_write_cache = OB_LE_HOST_ATT_WRITE_CACHE_SIZE,
        .smp_sc_support       = false,
        .max_user_event_num   = 1u,
    };


    drv_wdt_init(0);
    drv_rf_init();
    evt_init();
    evt_timer_init();
    apply_factory_trim(nvds_init(0));
#ifdef ZKC42_PARTIAL
    int saved=read_profile();
    select_profile(saved>=0?saved:2);
#endif
    boot_result=omble_init(&stack_param);
    __enable_irq();
    if(!boot_result)boot_result=radio_init(command,now_ms);
    for(;;){
        drv_wdt_keep_alive();
        evt_schedule();
        ek_poll(&screen,now_ms());
        if(screen.active && !radio_connected()){
            uint8_t abort_cmd[]={EK_ABORT,(uint8_t)screen.txid,(uint8_t)(screen.txid>>8)}, reply[20];
            ek_handle(&screen,abort_cmd,sizeof abort_cmd,reply,now_ms());
        }
        radio_poll();
        if(phase==1){
            phase=2;
            phase=panel42_show(NULL,0)?4:3;
        }
        OM_CRITICAL_BEGIN();
        if(!window_done && now_ms()>=330000u)window_done=1;
        if(!evt_get_all()){
            pm_status_t mode=pm_sleep_check();
            const int allow=window_done && !boot_result && !screen.active &&
                !radio_connected() && !(CoreDebug->DHCSR & CoreDebug_DHCSR_C_DEBUGEN_Msk);
            if(mode>PM_STATUS_IDLE)mode=allow?PM_STATUS_SLEEP:PM_STATUS_IDLE;
            if(!evt_get_all()){
                pm_sleep(mode);
                if(mode==PM_STATUS_SLEEP)++sleeps;
            }
        }
        OM_CRITICAL_END();
    }
}
