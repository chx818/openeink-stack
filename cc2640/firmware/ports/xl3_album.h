#ifndef XL3_ALBUM_H
#define XL3_ALBUM_H
#include "eink.h"
void album_boot(uint32_t now);
int album_available(void);
int album_running(void);
int album_uploading(void);
void album_tick(ek_state *screen,const ek_io *panel,uint32_t now);
size_t album_command(ek_state *screen,const ek_io *panel,const uint8_t *q,size_t len,uint8_t *r,uint32_t now);
#endif
