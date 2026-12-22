/* CC2640R2 BLE application lifecycle, replacing the UART demo application.
 * Uses TI SDK GAP role and service APIs. Display protocol/driver unchanged.
 * Response storage is bounded and static; no debug UART or retry busy loops.
 */
#include <stdint.h>
#include <stdbool.h>
#include <string.h>
#include <xdc/std.h>
#include <ti/sysbios/knl/Task.h>
#include <ti/sysbios/knl/Clock.h>
#include <ti/sysbios/knl/Event.h>
#include <ti/sysbios/hal/Hwi.h>
#include <icall.h>
#include <driverlib/sys_ctrl.h>
#include "icall_ble_api.h"
#include "peripheral.h"
#include "devinfoservice.h"
#include "uarttrans_service.h"
#include "task_epd.h"
#include "util.h"
#ifdef SIZE_4IN2
#include <ti/drivers/PIN.h>
#include "board.h"
#include "eink.h"
#define BLE_NAME "XL3N-EPD"
#define LED_COMMAND 0x37
#define LED_SECONDS 3
#define XL3N_BLUE_LED IOID_0
static PIN_State led_pins;
static PIN_Handle led_handle;
static PIN_Config led_config[]={
 XL3N_BLUE_LED|PIN_GPIO_OUTPUT_EN|PIN_GPIO_HIGH|PIN_PUSHPULL|PIN_DRVSTR_MIN,
 PIN_TERMINATE
};
static Clock_Struct led_timer;
#elif defined(M3_STANDALONE)
#include <ti/devices/cc26x0r2/inc/hw_fcfg1.h>
#include <ti/devices/cc26x0r2/inc/hw_memmap.h>
#define BLE_NAME "M3-CLK-000000"
#else
#define BLE_NAME "M3-EPD"
#endif
#ifdef USE_RCOSC
#include "rcosc_calibration.h"
#endif

#define STATE_EVENT Event_Id_00
#define TX_EVENT Event_Id_01
#define CONN_EVENT 1
#define TX_SLOTS 4
#define TX_BYTES 20
#define APP_STACK 1024
#define RECOVERY_GRACE_SECONDS 6
#define RECOVERY_REARM_SECONDS 60
#define ADV_RETRY_LIMIT 2
#define RECOVERY_DIAGNOSTICS_COMMAND 0x38
static ICall_EntityID entity;
static ICall_SyncHandle events;
static Task_Struct task;
static uint64_t task_stack[APP_STACK/8];
static volatile uint8_t pending_state,state_pending;
static volatile uint8_t role=GAPROLE_INIT;
static volatile uint8_t tx_head,tx_tail,tx_count;
static struct {uint8_t len,data[TX_BYTES];uint32_t tick;} tx[TX_SLOTS];
static gattMsgEvent_t* att_pending;
static uint32_t att_tick,last_maintenance,state_since,adv_attempt_tick;
static uint8_t adv_attempts;
static bool recovery_armed;
extern bool EPDTask_isIdle(void);
static uint8_t att_retries;
uint16 currentMTUSize=23;
/* Debugger-readable, also exposed as a compact 0x36 protocol query below.
 *0 magic;1 task loops;2 state;3 state transitions;4 adv restarts;5 connections;
 *6 disconnects;7 tx sent;8 tx dropped;9 stack errors;10 last API status;
 *11 heartbeat ticks;12 adv enabled;13 free heap;14 hardware error;15 name init. */
volatile uint32_t eink_ble_diagnostics[16]={0x424C4532};
/* Reset source, GAP start status, advertise toggle status, scan response
 * status and recovery reason. Protocol 0x38 exposes the current boot status. */
static volatile struct {
 uint8_t reset_source,start_status,disable_status,enable_status,scan_status;
 uint8_t recovery_reason;
} recovery_diag={0,0xff,0xff,0xff,0xff,0};
#ifdef M3_STANDALONE
/* The full unique name must fit in the first 31 bytes, even for passive
 * scanners. Put the 128-bit service UUID in the scan response. */
static uint8_t advertising[5+sizeof(BLE_NAME)-1]={
 2,GAP_ADTYPE_FLAGS,GAP_ADTYPE_FLAGS_GENERAL|GAP_ADTYPE_FLAGS_BREDR_NOT_SUPPORTED,
 sizeof(BLE_NAME),GAP_ADTYPE_LOCAL_NAME_COMPLETE
};
static uint8_t name[]=BLE_NAME;
static uint8_t scan_response[]={
 17,GAP_ADTYPE_128BIT_COMPLETE,
 0,0,0,0,0,0,0,0xB0,0,0x40,0x51,0x04,0xF0,0xFF,0,0xF0
};
#else
static uint8_t advertising[]={
 2,GAP_ADTYPE_FLAGS,GAP_ADTYPE_FLAGS_GENERAL|GAP_ADTYPE_FLAGS_BREDR_NOT_SUPPORTED,
 17,GAP_ADTYPE_128BIT_COMPLETE,
 0,0,0,0,0,0,0,0xB0,0,0x40,0x51,0x04,0xF0,0xFF,0,0xF0,
 sizeof(BLE_NAME),GAP_ADTYPE_LOCAL_NAME_COMPLETE
#ifdef SIZE_4IN2
 ,'X','L','3','N','-','E','P','D'
#else
 ,'M','3','-','E','P','D'
#endif
};
static const uint8_t name[]=BLE_NAME;
static uint8_t scan_response[sizeof(name)+8];
#endif
static void response(uint8_t event,uint8_t* data,uint8_t length);
static uint32_t seconds(uint32_t n){return (n*1000000u+Clock_tickPeriod-1u)/Clock_tickPeriod;}
static bool connected(void){return role==GAPROLE_CONNECTED||role==GAPROLE_CONNECTED_ADV;}
static void clear_tx(void){UInt key=Hwi_disable();tx_head=tx_tail=tx_count=0;Hwi_restore(key);}
static void free_att(uint8_t status){
 if(att_pending){
  HCI_EXT_ConnEventNoticeCmd(att_pending->connHandle,entity,0);
  if(status!=SUCCESS)GATT_bm_free(&att_pending->msg,att_pending->method);
  ICall_freeMsg(att_pending);att_pending=0;
 }att_retries=0;
}
static void send_att(void){uint8_t status;
 if(!att_pending)return;
 if(!connected()||(uint32_t)(Clock_getTicks()-att_tick)>seconds(5)||att_retries>=32){free_att(FAILURE);return;}
 att_retries++;status=GATT_SendRsp(att_pending->connHandle,att_pending->method,&att_pending->msg);
 if(status!=blePending&&status!=MSG_BUFFER_NOT_AVAIL)free_att(status);
}
static void role_callback(gaprole_States_t state){UInt key=Hwi_disable();pending_state=(uint8_t)state;state_pending=1;Hwi_restore(key);Event_post(events,STATE_EVENT);}
static gapRolesCBs_t callbacks={role_callback};
static bool waiting_to_advertise(void){
 return role==GAPROLE_STARTED||role==GAPROLE_WAITING||role==GAPROLE_WAITING_AFTER_TIMEOUT;
}
static void retry_advertising(uint8_t enabled){
 uint8_t value=FALSE;
 if(enabled){
  /* With WAITING_AFTER_TIMEOUT the SDK can still request EndDiscoverable.
   * Let its own restart settle and recover via reset if it stays there. */
  if(role==GAPROLE_WAITING_AFTER_TIMEOUT)return;
  recovery_diag.disable_status=GAPRole_SetParameter(GAPROLE_ADVERT_ENABLED,1,&value);
  if(recovery_diag.disable_status!=SUCCESS)return;
 }
 value=TRUE;
 recovery_diag.enable_status=GAPRole_SetParameter(GAPROLE_ADVERT_ENABLED,1,&value);
 eink_ble_diagnostics[10]=recovery_diag.enable_status;
 eink_ble_diagnostics[4]++;
}
static void apply_state(uint8_t next){bool was_connected=connected();
 role=next;state_since=Clock_getTicks();adv_attempt_tick=state_since;adv_attempts=0;
 eink_ble_diagnostics[2]=role;eink_ble_diagnostics[3]++;
 if(connected()&&!was_connected){eink_ble_diagnostics[5]++;clear_tx();currentMTUSize=23;}
 if(was_connected&&!connected()){eink_ble_diagnostics[6]++;free_att(bleNotConnected);clear_tx();}
 if(role==GAPROLE_ERROR)eink_ble_diagnostics[9]++;
}
static void drain_tx(void){uint8_t status;UInt key;uint32_t now=Clock_getTicks();
 if(!connected()){clear_tx();return;}
 if(!tx_count)return;
 /* Try once per task iteration. Memory pressure never creates a spin loop. */
 status=SerialPortService_SetParameter(SERIALPORTSERVICE_CHAR_DATA,tx[tx_head].len,tx[tx_head].data);
 eink_ble_diagnostics[10]=status;
 if(status==SUCCESS||(uint32_t)(now-tx[tx_head].tick)>seconds(3)){
  if(status==SUCCESS)eink_ble_diagnostics[7]++;else eink_ble_diagnostics[8]++;
  key=Hwi_disable();tx_head=(uint8_t)((tx_head+1)%TX_SLOTS);tx_count--;Hwi_restore(key);
 }
}
static void response(uint8_t event,uint8_t* data,uint8_t length){UInt key;uint8_t slot;(void)event;
 if(!data||!length||length>TX_BYTES)return;
 key=Hwi_disable();
 if(!connected()||tx_count==TX_SLOTS){eink_ble_diagnostics[8]++;Hwi_restore(key);return;}
 slot=tx_tail;memcpy(tx[slot].data,data,length);tx[slot].len=length;tx[slot].tick=Clock_getTicks();
 tx_tail=(uint8_t)((tx_tail+1)%TX_SLOTS);tx_count++;Hwi_restore(key);Event_post(events,TX_EVENT);
}
#ifdef SIZE_4IN2
static void led_expired(UArg arg){
 (void)arg;
 PIN_setOutputValue(led_handle,XL3N_BLUE_LED,1);
}
static void led_command(const uint8_t* data,uint8_t length){
 uint8_t reply[]={LED_COMMAND,EK_OK,0};
 if(length!=2)reply[1]=EK_LENGTH;
 else if(data[1]>1)reply[1]=EK_UNSUPPORTED;
 else if(!led_handle)reply[1]=EK_HARDWARE;
 else{
  /* The timer callback and GATT write must agree when a pulse is retriggered. */
  UInt key=Hwi_disable();
  Clock_stop(Clock_handle(&led_timer));
  if(PIN_setOutputValue(led_handle,XL3N_BLUE_LED,!data[1])!=PIN_SUCCESS){
   reply[1]=EK_HARDWARE;
  }else{
   reply[2]=data[1];
   if(data[1])Clock_start(Clock_handle(&led_timer));
  }
  Hwi_restore(key);
 }
 response(0,reply,sizeof(reply));
}
#endif
/* Called from GATT's write callback. Keep ICall APIs in the application task. */
void EinkBLE_receive(uint8_t*data,uint8_t length){
#ifdef SIZE_4IN2
 if(data&&length&&data[0]==LED_COMMAND){
  led_command(data,length);
  return;
 }
#endif
 if(data&&length==1&&data[0]==0x36){
  uint8_t reply[20]={0x36,0,2,0};uint32_t values[4];UInt key=Hwi_disable();
  reply[3]=role;values[0]=eink_ble_diagnostics[1];values[1]=eink_ble_diagnostics[4];
  values[2]=eink_ble_diagnostics[5];values[3]=eink_ble_diagnostics[8];Hwi_restore(key);
  memcpy(reply+4,values,sizeof(values));response(0,reply,20);
 }else if(data&&length==1&&data[0]==RECOVERY_DIAGNOSTICS_COMMAND){
  uint8_t reply[12]={RECOVERY_DIAGNOSTICS_COMMAND,0,1};
  reply[3]=role;
  reply[4]=recovery_diag.reset_source;reply[5]=recovery_diag.start_status;
  reply[6]=recovery_diag.disable_status;reply[7]=recovery_diag.enable_status;
  reply[8]=recovery_diag.scan_status;reply[9]=(uint8_t)eink_ble_diagnostics[12];
  reply[10]=adv_attempts;reply[11]=recovery_armed;
  response(0,reply,sizeof(reply));
 }else EPDTask_parseCommand(data,length);
}
static bool stack_message(ICall_Hdr*msg){
 if(msg->event==GATT_MSG_EVENT){gattMsgEvent_t*g=(gattMsgEvent_t*)msg;
  if(g->hdr.status==blePending){
   free_att(FAILURE);
   if(HCI_EXT_ConnEventNoticeCmd(g->connHandle,entity,CONN_EVENT)==SUCCESS){
    att_pending=g;att_tick=Clock_getTicks();return false;
   }
  }
  if(g->method==ATT_MTU_UPDATED_EVENT)currentMTUSize=g->msg.mtuEvt.MTU;
  GATT_bm_free(&g->msg,g->method);
 }else if(msg->event==HCI_GAP_EVENT_EVENT&&msg->status==HCI_BLE_HARDWARE_ERROR_EVENT_CODE){
  eink_ble_diagnostics[14]++;eink_ble_diagnostics[9]++;
 }
 return true;
}
#ifdef M3_STANDALONE
static void make_scan_name(void){
 static const char hex[]="0123456789ABCDEF";
 uint32_t mac=*(volatile const uint32_t *)(FCFG1_BASE+FCFG1_O_MAC_BLE_0);
 unsigned i;
 for(i=0;i<6;i++)name[sizeof(name)-2-i]=hex[(mac>>(i*4))&15];
 memcpy(advertising+5,name,sizeof(name)-1);
 recovery_diag.scan_status=GAPRole_SetParameter(GAPROLE_SCAN_RSP_DATA,sizeof(scan_response),scan_response);
 eink_ble_diagnostics[15]=(recovery_diag.scan_status==SUCCESS);
}
#else
static void make_scan_name(void){uint8_t address[6];uint8_t i;static const char hex[]="0123456789ABCDEF";
 const size_t name_len=sizeof(name)-1;
 if(GAPRole_GetParameter(GAPROLE_BD_ADDR,address)!=SUCCESS)return;
 scan_response[0]=sizeof(scan_response)-1;scan_response[1]=GAP_ADTYPE_LOCAL_NAME_COMPLETE;
 memcpy(scan_response+2,name,name_len);
 scan_response[2+name_len]='-';
 for(i=0;i<3;i++){scan_response[3+name_len+2*i]=hex[address[2-i]>>4];scan_response[4+name_len+2*i]=hex[address[2-i]&15];}
 /* Only the complete local-name record; avoid malformed trailing AD records. */
 recovery_diag.scan_status=GAPRole_SetParameter(GAPROLE_SCAN_RSP_DATA,sizeof(scan_response),scan_response);
 eink_ble_diagnostics[15]=1;
}
#endif
static bool initialize(void){uint8_t on=TRUE,off=FALSE,channels=7;uint16_t off_ms=1000,interval=160,timeout=600,min_conn=24,max_conn=80;
#ifdef M3_STANDALONE
 interval=640; /* 400 ms for classroom discovery */
#endif
 recovery_diag.reset_source=(uint8_t)SysCtrlResetSourceGet();
 recovery_armed=recovery_diag.reset_source!=RSTSRC_SYSRESET;
 if(ICall_registerApp(&entity,&events)!=ICALL_ERRNO_SUCCESS)return false;
#ifdef SIZE_4IN2
 led_handle=PIN_open(&led_pins,led_config);
 if(led_handle)Clock_construct(&led_timer,led_expired,seconds(LED_SECONDS),NULL);
#endif
#ifdef USE_RCOSC
 RCOSC_enableCalibration();
#endif
 /* General discovery without a timeout; all three advertising channels. */
 GAP_SetParamValue(TGAP_GEN_DISC_ADV_MIN,0);
 GAP_SetParamValue(TGAP_GEN_DISC_ADV_INT_MIN,interval);GAP_SetParamValue(TGAP_GEN_DISC_ADV_INT_MAX,interval);
 GAPRole_SetParameter(GAPROLE_ADVERT_OFF_TIME,2,&off_ms);
 GAPRole_SetParameter(GAPROLE_ADV_CHANNEL_MAP,1,&channels);
 GAPRole_SetParameter(GAPROLE_ADVERT_ENABLED,1,&on);
 GAPRole_SetParameter(GAPROLE_PARAM_UPDATE_ENABLE,1,&off);
 GAPRole_SetParameter(GAPROLE_MIN_CONN_INTERVAL,2,&min_conn);GAPRole_SetParameter(GAPROLE_MAX_CONN_INTERVAL,2,&max_conn);
 GAPRole_SetParameter(GAPROLE_TIMEOUT_MULTIPLIER,2,&timeout);
#ifdef M3_STANDALONE
 make_scan_name();
#endif
 GAPRole_SetParameter(GAPROLE_ADVERT_DATA,sizeof(advertising),advertising);
 GGS_SetParameter(GGS_DEVICE_NAME_ATT,sizeof(name)-1,(void*)name);
 GGS_AddService(GATT_ALL_SERVICES);GATTServApp_AddService(GATT_ALL_SERVICES);DevInfo_AddService();
 SerialPortService_AddService(SERIALPORTSERVICE_SERVICE);GATT_RegisterForMsgs(entity);
 EPDTask_RegisterResponseCallback(response);
 recovery_diag.start_status=GAPRole_StartDevice(&callbacks);
 eink_ble_diagnostics[10]=recovery_diag.start_status;
 return true;
}
static void recover_if_idle(uint8_t reason){
 UInt key;
 if(!recovery_armed)return;
 key=Task_disable();
#ifdef M3_STANDALONE
 /* A BLE recovery reset would discard a student's local time. */
 (void)reason;
 adv_attempts=0;
#else
 if(EPDTask_isIdle()){
  recovery_diag.recovery_reason=reason;
  SysCtrlSystemReset();
 }
#endif
 Task_restore(key);
}
static void maintain_advertising(void){
 uint32_t now;
 uint8_t state,enabled;
 if(GAPRole_GetParameter(GAPROLE_STATE,&state)!=SUCCESS||
    GAPRole_GetParameter(GAPROLE_ADVERT_ENABLED,&enabled)!=SUCCESS)return;
 eink_ble_diagnostics[12]=enabled;
 if(state!=role)apply_state(state);
 now=Clock_getTicks();
 if(role==GAPROLE_ADVERTISING){
  if(!eink_ble_diagnostics[15])make_scan_name();
  /* A software recovery boot gets one further attempt only after stable advertising. */
  if((uint32_t)(now-state_since)>=seconds(RECOVERY_REARM_SECONDS))recovery_armed=true;
  return;
 }
 if((uint32_t)(now-state_since)<seconds(RECOVERY_GRACE_SECONDS))return;
 if(role==GAPROLE_ERROR){recover_if_idle(1);return;}
 if(role==GAPROLE_INIT){recover_if_idle(2);return;}
 if(!waiting_to_advertise()||
    (uint32_t)(now-adv_attempt_tick)<seconds(RECOVERY_GRACE_SECONDS))return;
 if(adv_attempts>=ADV_RETRY_LIMIT){recover_if_idle(3);return;}
 adv_attempt_tick=now;
 adv_attempts++;
 retry_advertising(enabled);
}
static void run(UArg a0,UArg a1){uint32_t event,now;uint8_t state;UInt key;(void)a0;(void)a1;
 if(!initialize()){
  recover_if_idle(4);
  return;
 }
 state_since=last_maintenance=Clock_getTicks();
 for(;;){
  event=Event_pend(events,Event_Id_NONE,ICALL_MSG_EVENT_ID|STATE_EVENT|TX_EVENT,seconds(1)/10);
  eink_ble_diagnostics[1]++;now=Clock_getTicks();eink_ble_diagnostics[11]=now;
  if(event&ICALL_MSG_EVENT_ID){ICall_EntityID destination;ICall_ServiceEnum source;ICall_HciExtEvt*msg=0;
   if(ICall_fetchServiceMsg(&source,&destination,(void**)&msg)==ICALL_ERRNO_SUCCESS){bool release=true;
    if(source==ICALL_SERVICE_CLASS_BLE&&destination==entity&&msg){
     ICall_Stack_Event*e=(ICall_Stack_Event*)msg;
     if(e->signature==0xffff){if(e->event_flag&CONN_EVENT)send_att();}
     else release=stack_message((ICall_Hdr*)msg);
    }if(msg&&release)ICall_freeMsg(msg);
   }
  }
  key=Hwi_disable();state=state_pending?pending_state:role;state_pending=0;Hwi_restore(key);
  if(state!=role)apply_state(state);
   drain_tx();
  if((uint32_t)(now-last_maintenance)>=seconds(2)){
   last_maintenance=now;
   maintain_advertising();
   if(att_pending&&(uint32_t)(now-att_tick)>seconds(5))free_att(FAILURE);
  }
 }
}
void SPPBLEServer_createTask(void){Task_Params p;Task_Params_init(&p);p.stack=task_stack;p.stackSize=sizeof(task_stack);p.priority=1;Task_construct(&task,run,&p,0);}
