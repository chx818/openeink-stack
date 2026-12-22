/* ZKC42VM-NA driver 0x33. Stream native rows from RAM or logical rows from XIP in 50-byte rows. */
#include "pattern42.h"
#ifdef ZKC42_PARTIAL
static uint8_t selected42=2;
void panel42_select(uint8_t profile){selected42=profile;}
#endif
void panel_init_pins(void)
{
    static const pin_config_t en = {PIN_EPD_EN,{PINMUX_PAD7_GPIO_MODE_CFG},PMU_PIN_MODE_PP,PMU_PIN_DRIVER_CURRENT_NORMAL};
    drv_pin_init(&en,1);
    spi_bus_release_low();
}
int panel42_show(const uint8_t *native,uint8_t partial)
{
    static const uint8_t mux[]={0x2b,1,0}, x[]={0,49}, y[]={0x2b,1,0,0};
    static const uint8_t one=1, temperature=0x80;
    const uint8_t trigger=partial?0xcf:0xf7;
    uint8_t line[50];
    int rc=-1;
    panel_status=0;
    refresh_duration=0;
    panel_powered=1;
    spi_bus_acquire();
    if(!spi_active)goto out;
    drv_gpio_write(OM_GPIO0,PIN_MASK(PIN_EPD_EN),GPIO_LEVEL_HIGH);
    panel_delay_ms(10);
    drv_gpio_write(OM_GPIO0,PIN_MASK(PIN_EPD_RST),GPIO_LEVEL_LOW);
    panel_delay_ms(10);
    drv_gpio_write(OM_GPIO0,PIN_MASK(PIN_EPD_RST),GPIO_LEVEL_HIGH);
    panel_delay_ms(10);
    if(wait_busy_level(0,1500))goto out;
    epd_cmd(0x12);
    panel_delay_ms(100);
    if(wait_busy_level(0,1500))goto out;
    epd_cmd_data(1,mux,3);
    epd_cmd_data(0x11,&one,1);
    epd_cmd_data(0x44,x,2);
    epd_cmd_data(0x45,y,4);
    epd_cmd_data(0x3c,&one,1);
#ifndef ZKC42_PARTIAL
    if(partial)goto out;
#else
    if(partial){
        /* SSD1683 Rev 1.0 tables 6-5/6-6, Fig 6-7. First load the known
         * color OTP supply settings without scanning. Replace timing only.
         * 0x26 old / 0x24 new. WW and BB stay at zero differential. */
        static const uint8_t load=0xb1, floating=0xc0;
        /* SSD1683 Fig 6-7. Same timing on all lanes. Alternate polarity
         * only on changed pixels, then settle toward the new color. */
        if(selected42>=3)goto out;
        uint8_t lut[227]={0};
        for(unsigned lane=0;lane<5;lane++){
            uint8_t *v=lut+42*lane;
            const uint8_t final=lane==2?0x40:lane==3?0x80:0;
            const uint8_t reverse=final?(final^0xc0):0;
            if(selected42){
                for(unsigned group=0;group<2;group++,v+=7){
                    const uint8_t n=group==0?2:selected42==1?6:4;
                    v[0]=(group==1 && selected42==1)?1:2;
                    v[1]=reverse|n;
                    v[2]=final|n;
                    v[5]=1;
                }
            }
            v[0]=v[5]=1;
            v[1]=final|(selected42==2?50:selected42==1?40:16);
        }
        lut[224]=2;
        epd_cmd_data(0x18,&temperature,1);
        epd_cmd_data(0x22,&load,1);
        epd_cmd(0x20);
        if(panel_status || wait_busy_cycle(3000))goto out;
        epd_cmd_data(0x3c,&floating,1);
        epd_cmd_data(0x32,lut,sizeof lut);
        if(panel_status || wait_busy_level(0,1000))goto out;
    }
#endif
    for(unsigned p=0;p<2;p++){
        epd_cmd_data(0x4e,y+2,2);
        epd_cmd_data(0x4f,y,2);
        epd_cmd(p?0x26:0x24);
        for(unsigned row=0;row<300;row++){
            memcpy(line, native ? native+p*15000+row*50 : pattern+p*15000+(299u-row)*50,50);
            epd_tx(1,line,50);
            if(panel_status)goto out;
            drv_wdt_keep_alive();
            if(idle_pump_fn)idle_pump_fn();
        }
    }
    if(!partial)epd_cmd_data(0x18,&temperature,1);
    epd_cmd_data(0x22,&trigger,1);
    epd_cmd(0x20);
    uint32_t start=now_ms();
    rc=panel_status ? -1 : wait_busy_cycle(BUSY_WAIT_DONE_MS);
    refresh_duration=(uint16_t)(now_ms()-start);
out:
    panel_powered=0;
    spi_bus_release_low();
    return rc;
}
