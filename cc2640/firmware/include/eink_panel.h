#ifndef EINK_PANEL_H
#define EINK_PANEL_H
#include "eink.h"
typedef struct {
 void* context;
 int (*command)(void*,uint8_t,const uint8_t*,size_t);
 int (*data)(void*,const uint8_t*,size_t);
 int (*reset_power)(void*);
 int (*wait)(void*,uint32_t);
 void (*power_off)(void*);
} ep_bus;
typedef struct {ek_profile profile;ep_bus bus;uint8_t awake;} ep_panel;
void ep_panel_init(ep_panel*,const ek_profile*,const ep_bus*);
ek_io ep_panel_io(ep_panel*);
#endif
