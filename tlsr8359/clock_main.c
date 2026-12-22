#include <stdint.h>
#include "tl_common.h"
#include "drivers.h"
#include "stack/ble/ble.h"
#include "vendor/common/blt_common.h"
#include "m3_clock.h"
#include "board.h"

extern void radio_init(void);
extern void radio_step(int);
extern int radio_process(m3_clock *);
extern ek_io panel_init(void);
extern int panel_blocks(int);
extern int panel_probe(void);
extern u8 panel_info[10];
extern void panel_select(u8,u8);
#include "drivers/8258/adc.h"
extern int panel_temperature(void);
/* PB7 is active-low panel power. Measure its HIGH level only between frames.
   Preload high before enabling output. Restore the released pull-up afterwards. */
static unsigned supply_mv(void) {
    gpio_write(PIN_PWR,1);
    adc_init();
    adc_vbat_init(PIN_PWR);
    adc_power_on_sar_adc(1);
    unsigned mv=adc_sample_and_get_result();
    adc_power_on_sar_adc(0);
    adc_enable_clk_24m_to_sar_adc(0);
    gpio_set_output_en(PIN_PWR,0);
    gpio_setup_up_down_resistor(PIN_PWR,PM_PIN_PULLUP_10K);
    return mv>=1500 && mv<=4000 ? mv : 0;
}
static m3_clock clock_state;
static u8 cards[2][CARD_RECORD_SIZE];
static u32 last_tick,elapsed_ms;
static const u8 owner[16]="M3CLK-8359-v1";

/* Claim only erased sectors. Mark before receiving the first data packet
   so an interrupted upload can be retried after power loss. */
static int prepare_sector(u32 base) {
    u8 buf[64],marker[16];
    u32 tail=base+CARD_SECTOR-sizeof marker;
    flash_read_page(tail,sizeof marker,marker);
    if(!memcmp(marker,owner,sizeof marker)) flash_erase_sector(base);
    for(unsigned pos=0;pos<CARD_SECTOR;pos+=sizeof buf) {
        flash_read_page(base+pos,sizeof buf,buf);
        for(unsigned j=0;j<sizeof buf;j++) if(buf[j]!=255) return -1;
    }
    memcpy(marker,owner,sizeof marker);
    flash_write_page(tail,sizeof marker,marker);
    flash_read_page(tail,sizeof marker,marker);
    return memcmp(marker,owner,sizeof marker) ? -1 : 0;
}

/* Each physical sector reserves its last 16 bytes for the owner marker. */
#define PHOTO_BASE (CARD_BASE+2*CARD_SECTOR)
#define PREVIOUS_BASE (CARD_BASE+4*CARD_SECTOR)
int previous_write(unsigned off,uint8_t *data){
    if(off>=4080 || (off&15) || (!data && off))return -1;
    if(!data)return prepare_sector(PREVIOUS_BASE);
    flash_write_page(PREVIOUS_BASE+off,16,data);
    return 0;
}
void previous_read(unsigned off,uint8_t *data,unsigned n){
    flash_read_page(PREVIOUS_BASE+off,n,data);
}
int image_write(unsigned offset,uint8_t *data){
    if(offset>=8160 || offset%16) return -1;
    if(!data) return offset==0 ? prepare_sector(PHOTO_BASE) :
        offset==4096 ? prepare_sector(PHOTO_BASE+CARD_SECTOR) : -1;
    u32 addr=PHOTO_BASE+offset+(offset>=4080?16:0);
    flash_write_page(addr,16,data);
    return 0;
}
void image_read(unsigned offset,uint8_t *data,unsigned n){
    if(offset<4080 && offset+n>4080){
        unsigned first=4080-offset;
        flash_read_page(PHOTO_BASE+offset,first,data);
        n-=first;data+=first;offset+=first;
    }
    flash_read_page(PHOTO_BASE+offset+(offset>=4080?16:0),n,data);
}
const uint8_t *card_sector(unsigned slot) { return cards[slot]; }
int card_store(unsigned slot,unsigned offset,uint8_t *data,unsigned length) {
    if(slot>1 || slot==clock_state.slot || offset>CARD_RECORD_SIZE-16u || offset%16 ||
       (data ? length!=16 : (offset||length))) return -1;
    u32 base=CARD_BASE+CARD_SECTOR*slot;
    if(!data) {
        if(prepare_sector(base)) return -1;
        flash_read_page(base,sizeof cards[slot],cards[slot]);
        for(unsigned i=0;i<sizeof cards[slot];i++) if(cards[slot][i]!=255) return -1;
    } else {
        flash_write_page(base+offset,16,data);
        flash_read_page(base+offset,16,cards[slot]+offset);
        if(memcmp(data,cards[slot]+offset,16)) return -1;
    }
    return 0;
}
static void advance(void) {
    u32 delta=(clock_time()-last_tick)/CLOCK_16M_SYS_TIMER_CLK_1MS;
    last_tick+=delta*CLOCK_16M_SYS_TIMER_CLK_1MS;
    elapsed_ms+=delta;
    clock_advance(&clock_state,elapsed_ms);
}
_attribute_ram_code_ void irq_handler(void) { irq_blt_sdk_handler(); }
_attribute_ram_code_ int main(void) {
    blc_pm_select_internal_32k_crystal();
    cpu_wakeup_init();
    rf_drv_init(RF_MODE_BLE_1M);
    gpio_init(1);
    clock_init(SYS_CLK_24M_Crystal);
    blc_app_loadCustomizedParameters();
    random_generator_init();
    for(unsigned i=0;i<2;i++) flash_read_page(CARD_BASE+i*CARD_SECTOR,sizeof cards[i],cards[i]);
    clock_init_state(&clock_state);
    ek_io io=panel_init();
    radio_init();
    last_tick=clock_time();
    irq_enable();
#ifdef M3_AUTO_CLOCK
    clock_state.temperature=panel_temperature;
    clock_state.voltage_mv=supply_mv;
    panel_select(100,8);
#else
    int automatic=0;
#endif
    for(;;) {
        radio_step(1);
        advance();
        int redraw=radio_process(&clock_state);
        advance();
#ifdef M3_AUTO_CLOCK
        /* Wait for time at cold start, leave a retained e-paper image alone.
           A failed partial invalidates the baseline. A later retry is full. */
        if(redraw || (clock_state.seconds!=CLOCK_UNSET && !clock_wait_ms(&clock_state))) {
            panel_info[8]=redraw ? redraw : 0x4b;
            panel_info[9]=clock_paint(&clock_state,&io)!=0;
            advance();
            if(clock_state.failed) clock_state.failed_ms=clock_state.updated_ms;
        }
#else
        if(redraw==0x47) {
            automatic=0;
            panel_info[9]=panel_probe()!=0;
            panel_info[8]=redraw;
        } else if(redraw==0x48 || redraw==0x49) {
            automatic=0;
            clock_state.known=0;
            panel_info[9]=panel_blocks(redraw==0x49)!=0;
            panel_info[8]=panel_info[9]?0:redraw;
            advance();
        } else if(redraw && redraw<0x46) {
            automatic=0;
            clock_state.known=0;
            clock_state.failed=0;
            panel_info[9]=clock_paint(&clock_state,&io)!=0;
            panel_info[8]=redraw;
            advance();
        } else if(redraw==0x4a || redraw==0x4b || (automatic && !clock_wait_ms(&clock_state))) {
            if(redraw) automatic=redraw==0x4b;
            panel_info[9]=clock_paint(&clock_state,&io)!=0;
            if(panel_info[9]) automatic=0;
            panel_info[8]=automatic?0x4b:0x4a;
            advance();
        }
#endif
    }
}
