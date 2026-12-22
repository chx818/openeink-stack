#pragma once
#include "eink.h"

/* Center the existing 212 x 104 content at native resolution. The controller
   increments X bytes and decrements Y. Six low bits are outside the glass. */
static int canvas_write(const ek_io *out,int partial,uint8_t ram,uint16_t offset,
                        const uint8_t *src,uint8_t n) {
    if((ram!=0x24 && ram!=0x26) || !n || n%13 || offset%13 || offset+n>2756) return -1;
    const uint8_t white=(partial || ram==0x24) ? 255 : 0;
    uint8_t row[16];
    unsigned x=offset/13;
    unsigned end=x+n/13;
    for(unsigned col=x ? x+19 : 0; col<(end==212 ? 250 : end+19); ++col) {
        for(unsigned i=0;i<16;i++) row[i]=white;
        if(col>=19 && col<231) {
            const uint8_t *p=src+(col-19-x)*13;
            for(unsigned i=0;i<13;i++) {
                row[i+1]=(row[i+1]&128)|(p[i]>>1);
                row[i+2]=(uint8_t)((p[i]<<7)|(white&127));
            }
        }
        if(out->write(out->context,ram,col*16,row,16)) return -1;
    }
    return 0;
}
