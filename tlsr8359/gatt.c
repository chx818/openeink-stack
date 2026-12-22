#include "tl_common.h"
#include "stack/ble/ble.h"
#include "board.h"
extern u8 device_name[13],notify_ccc[2];
extern int clock_receive(void *);
static const u16 primary=0x2800,characteristic=0x2803,ccc=0x2902;
static const u16 gap=0x1800,gatt=0x1801,dev=0x2a00,appearance=0x2a01,params=0x2a04,changed=0x2a05;
static const u16 appearance_value=0,intervals[]={20,40,0,600};
static u8 change_ccc[2],change[4],value[20];
static const u8 name_decl[]={2,3,0,0,0x2a},app_decl[]={2,5,0,1,0x2a},param_decl[]={2,7,0,4,0x2a};
static const u8 change_decl[]={32,10,0,5,0x2a};
static const u8 service[]={UUID_BYTES(0xf0)},cmd[]={UUID_BYTES(0xf1)};
static const u8 declaration[]={CHAR_PROP_WRITE_WITHOUT_RSP|CHAR_PROP_NOTIFY,CLOCK_VALUE,0,UUID_BYTES(0xf1)};
#define FIELD(n,perm,id,v,cb) {n,perm,sizeof(id),sizeof(v),(u8*)&(id),(u8*)&(v),cb}
#define RO(n,id,v) FIELD(n,ATT_PERMISSIONS_READ,id,v,0)
static const attribute_t attributes[]={
    {15,0,0,0,0,0},
    RO(7,primary,gap),RO(0,characteristic,name_decl),RO(0,dev,device_name),
    RO(0,characteristic,app_decl),RO(0,appearance,appearance_value),
    RO(0,characteristic,param_decl),RO(0,params,intervals),
    RO(4,primary,gatt),RO(0,characteristic,change_decl),RO(0,changed,change),
    FIELD(0,ATT_PERMISSIONS_RDWR,ccc,change_ccc,0),
    RO(4,primary,service),RO(0,characteristic,declaration),
    FIELD(0,ATT_PERMISSIONS_WRITE,cmd,value,clock_receive),
    FIELD(0,ATT_PERMISSIONS_RDWR,ccc,notify_ccc,0)
};
void my_att_init(void) { bls_att_setAttributeTable((u8*)attributes); }

