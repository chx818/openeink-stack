#ifndef TI_EPD_PORT_H
#define TI_EPD_PORT_H
#include "../include/eink_panel.h"
int ti_epd_open(void);
ep_bus ti_epd_bus(void);
uint32_t ti_epd_ms(void);
#endif
