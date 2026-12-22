#include "eink_panel.h"
#include "eink_memory.h"
/* Waveform from HINK-E042A13-A0 mono example, GxEPD2 discussion 107,
   attachment 19524575/drive.zip LUTDefault_part_opm42. XL3N BWR RAM
   experiment passed white->black->white. Provenance retained, not original.
   No manufacturer qualification or M3 qualification is claimed.
   An explicit M3 experiment build may try this initial candidate using its
   own geometry. Normal M3 builds do not advertise or accept partial requests. */
static const uint8_t differential[70]={
 0,0,0,0,0,0,0, 0x82,0,0,0,0,0,0, 0x50,0,0,0,0,0,0,
 0,0,0,0,0,0,0, 0,0,0,0,0,0,0,
 8,8,0,8,1, 0,0,0,0,1, 0,0,0,0,0, 0,0,0,0,0, 0,0,0,0,0, 0,0,0,0,0, 0,0,0,0,0};
static int c(ep_panel*p,uint8_t cmd,const uint8_t*d,size_t n){return p->bus.command(p->bus.context,cmd,d,n);}
static int one(ep_panel*p,uint8_t cmd,uint8_t v){return c(p,cmd,&v,1);}
static int prepare(void*ctx,uint8_t mode){ep_panel*p=ctx;uint16_t y=(uint16_t)(p->profile.height-1);uint8_t driver[3]={(uint8_t)y,(uint8_t)(y>>8),0};
 uint8_t xs[2]={0,(uint8_t)((p->profile.width+7)/8-1)},ys[4]={(uint8_t)y,(uint8_t)(y>>8),0,0};
 if(mode&&(!p->profile.partial||(p->profile.id!=2&&!(p->profile.id==1&&p->profile.experimental))))return -1;
 if(p->bus.reset_power(p->bus.context))return -1;p->awake=1;
 if(c(p,0x12,0,0)||p->bus.wait(p->bus.context,2000)||one(p,0x74,0x54)||one(p,0x7E,0x3B)||c(p,0x01,driver,3)||one(p,0x11,1)||c(p,0x44,xs,2)||c(p,0x45,ys,4)||one(p,0x2C,0x5A))return -1;
 /* Match the validated RAM preparation: load panel OTP timing first, then
    override only the differential recipe's explicit settings. B1 loads LUT,
    it does not perform a display scan. */
 if(one(p,0x21,0)||one(p,0x3C,1)||one(p,0x18,0x80)||one(p,0x22,0xB1)||c(p,0x20,0,0)||p->bus.wait(p->bus.context,3000))return -1;
 if(mode){/* Preserve existing validated B/W timing, equal pixels no drive. */
  const uint8_t volts[3]={0x41,0xA8,0x32};
  if(one(p,0x21,0)||one(p,0x3C,0xC0)||one(p,0x03,0x15)||c(p,0x04,volts,3)||one(p,0x3A,0x30)||one(p,0x3B,0x0A)||c(p,0x32,differential,70))return -1;
 }
 return 0;
}
static int write_ram(void*ctx,uint8_t ram,uint16_t offset,const uint8_t*d,uint8_t n){ep_panel*p=ctx;uint16_t rb=(uint16_t)((p->profile.width+7)/8),y;uint8_t yc[2];
 if(!p->awake||(ram!=0x24&&ram!=0x26)||!n||(uint32_t)offset+n>(uint32_t)rb*p->profile.height)return -1;
 y=(uint16_t)(p->profile.height-1-offset/rb);yc[0]=(uint8_t)y;yc[1]=(uint8_t)(y>>8);
 if(one(p,0x4E,(uint8_t)(offset%rb))||c(p,0x4F,yc,2)||c(p,ram,0,0)||p->bus.data(p->bus.context,d,n))return -1;return 0;
}
static int refresh(void *ctx, uint8_t mode)
{
 ep_panel *p=ctx;
#ifdef M3_STANDALONE
 const uint32_t timeout_ms=mode ? (p->profile.id==1 ? 10000u : 30000u) : 60000u;
#else
 const uint32_t timeout_ms=(p->profile.id==2 && !mode) ? 60000u : 30000u;
#endif
 if(!p->awake||one(p,0x22,0xC7)||c(p,0x20,0,0))return -1;
 if(p->bus.wait(p->bus.context,timeout_ms)){
  /* BUSY may still be high. off() must cut power without sending
     additional SPI commands to the controller. */
  p->awake=0;
  return -1;
 }
 return 0;
}
static void off(void*ctx){ep_panel*p=ctx;/* Always cut panel power, even if bus operations failed. */
 if(p->awake){/* Match the previous working driver's analog-off sequence.
    * Even when the bus fails, physical power-off must still run. */
  if(!one(p,0x22,0xC3)&&!c(p,0x20,0,0)&&!p->bus.wait(p->bus.context,3000))
   (void)one(p,0x10,1);
  p->awake=0;
 }p->bus.power_off(p->bus.context);
}
void ep_panel_init(ep_panel*p,const ek_profile*profile,const ep_bus*bus){memset(p,0,sizeof(*p));p->profile=*profile;p->bus=*bus;}
ek_io ep_panel_io(ep_panel*p){ek_io io;io.context=p;io.prepare=prepare;io.write=write_ram;io.refresh=refresh;io.off=off;return io;}
