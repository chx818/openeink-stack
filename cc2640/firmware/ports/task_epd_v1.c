/* Replacement for ihopebleepd task_epd.c. BLE wire path calls parseCommand.
 * Source integration version: protocol v1 only. Legacy opcodes 00..06 rejected
 * so an old client cannot silently change the physical baseline.
 */
#include <stdint.h>
#include <stdbool.h>
#include <string.h>
#include <xdc/std.h>
#include <ti/sysbios/BIOS.h>
#include <ti/sysbios/knl/Task.h>
#include <ti/sysbios/knl/Event.h>
#include <ti/sysbios/knl/Clock.h>
#include <ti/sysbios/hal/Hwi.h>
#include "../../task_epd.h"
#include "../include/eink.h"
#include "ti_epd_port.h"
#ifdef SIZE_4IN2
#include "ti_xl3n_nor.h"
#include "xl3_album.h"
static volatile bool drawing;
#endif
#define RX_EVENT Event_Id_00
#define STACK_SIZE 1400
static Task_Struct task;
static Char stack[STACK_SIZE];
static Event_Struct event_storage;
static Event_Handle event;
static volatile bool occupied,ready;
static uint8_t request[
#ifdef M3_STANDALONE
 20
#else
 251
#endif
],length;
static EpdResponseCallback callback;
#ifdef M3_STANDALONE
#include "m3_clock.h"
#include <ti/devices/cc26x0r2/driverlib/aon_batmon.h>
static int chip_temp(void){
 int t=AONBatMonTemperatureGetDegC();
 return t>=-40 && t<=85 ? t : TEMP_UNKNOWN;
}
static unsigned supply_mv(void){
 return (AONBatMonBatteryVoltageGet()*1000u+128u)>>8;
}
static m3_clock local_clock;
static uint32_t arrival;
#else
static ek_state state;
#endif
static ep_panel panel;
#ifdef SIZE_4IN2
static ek_io panel_io;
static int prepare_frame(void *context, uint8_t mode)
{
 if(mode&EK_MODE_FLASH)return xl3n_nor_begin();
 return panel_io.prepare(context,mode);
}

static int write_frame(void *context, uint8_t ram, uint16_t offset, const uint8_t *data, uint8_t count)
{
 if(state.mode&EK_MODE_FLASH)return xl3n_nor_write(ram==0x26,offset,data,count);
 return panel_io.write(context,ram,offset,data,count);
}

static int refresh_frame(void *context, uint8_t mode)
{
 uint8_t panel_mode=mode&EK_MODE_PARTIAL;
 if(mode&EK_MODE_FLASH){
  uint8_t data[EINK_BLOCK];
  /* Check the two stored planes before raising panel power. The streaming
     core already checked the red mask and old baseline on partial updates. */
  for(unsigned plane=0;plane<2;plane++){
   uint32_t crc=0xffffffffu;
   for(uint16_t offset=0;offset<15000;offset+=sizeof(data)){
    uint8_t count=(15000-offset)<sizeof(data)?(uint8_t)(15000-offset):sizeof(data);
    if(xl3n_nor_read(plane,offset,data,count))return -1;
    crc=ek_crc32(crc,data,count);
   }
   if(crc!=(plane==0?state.crc_new:panel_mode?state.crc_old:state.crc_red))return -1;
  }
  if(panel_io.prepare(context,panel_mode))return -1;
  for(unsigned plane=0;plane<2;plane++){
   for(uint16_t offset=0;offset<15000;offset+=sizeof(data)){
    uint8_t count=(15000-offset)<sizeof(data)?(uint8_t)(15000-offset):sizeof(data);
    if(xl3n_nor_read(plane,offset,data,count)||
       panel_io.write(context,plane?0x26:0x24,offset,data,count))return -1;
   }
  }
  xl3n_nor_end();
 }
 return panel_io.refresh(context,panel_mode);
}

static void power_down_frame(void *context)
{
 if(state.mode&EK_MODE_FLASH)xl3n_nor_end();
 panel_io.off(context);
}
#endif
uint8_t VERSION_MAJOR=1,VERSION_MINOR=0;
void EPDTask_RegisterResponseCallback(EpdResponseCallback cb){UInt key=Hwi_disable();callback=cb;Hwi_restore(key);}
static void respond(uint8_t*data,uint8_t n){EpdResponseCallback cb;UInt key=Hwi_disable();cb=callback;Hwi_restore(key);if(cb)cb(0x10,data,n);}
static void run(UArg a0,UArg a1){Event_Params ep;ep_bus bus;ek_io io;uint8_t reply[20];UInt key;(void)a0;(void)a1;
 Event_Params_init(&ep);Event_construct(&event_storage,&ep);event=Event_handle(&event_storage);
 if(ti_epd_open())return;
 bus=ti_epd_bus();
#ifdef M3_STANDALONE
 ep_panel_init(&panel,&ek_m3_experimental,&bus);
 io=ep_panel_io(&panel);
 clock_init(&local_clock);
 local_clock.temperature=chip_temp;local_clock.voltage_mv=supply_mv;
#elif defined(SIZE_4IN2)
 ep_panel_init(&panel,&ek_xl3n,&bus);
 panel_io=ep_panel_io(&panel);
 io=panel_io;
 io.prepare=prepare_frame;io.write=write_frame;io.refresh=refresh_frame;io.off=power_down_frame;
 ek_init(&state,&ek_xl3n,&io);
 state.flash_available=xl3n_nor_probe()==0;
 if(state.flash_available)album_boot(ti_epd_ms());
#elif defined(EINK_M3_PARTIAL_EXPERIMENT)
 ep_panel_init(&panel,&ek_m3_experimental,&bus);io=ep_panel_io(&panel);ek_init(&state,&ek_m3_experimental,&io);
#else
 ep_panel_init(&panel,&ek_m3,&bus);io=ep_panel_io(&panel);ek_init(&state,&ek_m3,&io);
#endif
 key=Hwi_disable();ready=true;Hwi_restore(key);
#ifdef M3_STANDALONE
 for(;;){
  uint32_t wait;
  clock_advance(&local_clock,ti_epd_ms());
  wait=clock_wait_ms(&local_clock);
  if(Event_pend(event,Event_Id_NONE,RX_EVENT,(wait*1000u+Clock_tickPeriod-1)/Clock_tickPeriod)&RX_EVENT){
   uint32_t lag=(uint32_t)(((uint64_t)(Clock_getTicks()-arrival)*Clock_tickPeriod)/1000);
   clock_advance(&local_clock,ti_epd_ms());
   clock_command(&local_clock,request,length,reply,lag);
   key=Hwi_disable();occupied=false;Hwi_restore(key);
   respond(reply,20);
  }
  clock_advance(&local_clock,ti_epd_ms());
  if(clock_paint(&local_clock,&io)<0){
   clock_advance(&local_clock,ti_epd_ms());
   local_clock.failed_ms=local_clock.updated_ms;
  }
 }
#else
 for(;;){UInt timeout=(100000u+Clock_tickPeriod-1u)/Clock_tickPeriod;
  if(Event_pend(event,Event_Id_NONE,RX_EVENT,timeout?timeout:1)&RX_EVENT){
   size_t n;
#ifdef SIZE_4IN2
   if(request[0]>=0x60 && request[0]<=0x65)
    n=album_command(&state,&panel_io,request,length,reply,ti_epd_ms());
   else if(request[0]==EK_BEGIN && (album_running()||album_uploading())){
    reply[0]=EK_BEGIN;reply[1]=EK_BUSY;n=2;
   }else
#endif
   {
    n=ek_handle(&state,request,length,reply,ti_epd_ms());
#ifdef SIZE_4IN2
    if(request[0]==EK_CAPS && n==20 && album_available())reply[5]|=16;
#endif
   }
   if(n)respond(reply,(uint8_t)n);
   key=Hwi_disable();occupied=false;Hwi_restore(key);
  }else ek_poll(&state,ti_epd_ms());
#ifdef SIZE_4IN2
  drawing=true;
  album_tick(&state,&panel_io,ti_epd_ms());
  drawing=false;
#endif
 }
#endif
}
void TaskEPD_createTask(void){Task_Params p;Task_Params_init(&p);p.stack=stack;p.stackSize=sizeof(stack);p.priority=2;Task_construct(&task,run,&p,0);}
/* While the BLE task holds the scheduler lock, busy covers the driver and
 * active covers an open frame, including its cleanup on timeout. */
bool EPDTask_isIdle(void){
#ifdef M3_STANDALONE
 return ready&&!occupied&&local_clock.known;
#else
#ifdef SIZE_4IN2
 return ready&&!occupied&&!drawing&&!state.active&&!album_uploading();
#else
 return ready&&!occupied&&!state.active;
#endif
#endif
}
void EPDTask_parseCommand(uint8_t*data,uint8_t n){UInt key;uint8_t reply[2];uint8_t error=0;
 if(!data||!n)return;
 key=Hwi_disable();if(!ready)error=EK_STATE;else if(occupied)error=EK_BUSY;else if(n>sizeof(request))error=EK_LENGTH;
 else{
#ifdef M3_STANDALONE
 arrival=Clock_getTicks();
#endif
 memcpy(request,data,n);length=n;occupied=true;}Hwi_restore(key);
 if(error){reply[0]=data[0];reply[1]=error;respond(reply,2);return;}Event_post(event,RX_EVENT);
}
