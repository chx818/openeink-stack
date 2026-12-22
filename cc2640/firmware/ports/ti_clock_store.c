#include <string.h>
#include <stdint.h>
#include <stdbool.h>
#include <ti/sysbios/hal/Hwi.h>
#include <ti/devices/cc26x0r2/inc/hw_memmap.h>
#include <ti/devices/cc26x0r2/driverlib/flash.h>
#include <ti/devices/cc26x0r2/driverlib/vims.h>
#include "m3_clock.h"

/* Reserved by the standalone linker script, below BLE NV and CCFG. */
const uint8_t *card_sector(unsigned slot)
{
    return (const uint8_t *)(0x1c000u + slot * 4096u);
}

static int program_block(uint32_t base,uint8_t *data)
{
    uint32_t status, mode;
    UInt key;
    key = Hwi_disable();
    /* Same cache and interrupt discipline as the SDK NVSCC26XX driver. */
    mode = VIMSModeGet(VIMS_BASE);
    VIMSLineBufDisable(VIMS_BASE);
    if (mode != VIMS_MODE_DISABLED) {
        VIMSModeSet(VIMS_BASE, VIMS_MODE_DISABLED);
        while (VIMSModeGet(VIMS_BASE) != VIMS_MODE_DISABLED) {}
    }
    status = data ? FlashProgram(data, base, 16) : FlashSectorErase(base);
    if (mode != VIMS_MODE_DISABLED) {
        VIMSModeSet(VIMS_BASE, VIMS_MODE_ENABLED);
        while (VIMSModeGet(VIMS_BASE) != VIMS_MODE_ENABLED) {}
    }
    VIMSLineBufEnable(VIMS_BASE);
    Hwi_restore(key);
    return status == FAPI_STATUS_SUCCESS ? 0 : -1;
}

int card_store(unsigned slot, unsigned offset, uint8_t *data, unsigned length)
{
    if(slot>1 || offset>CARD_RECORD_SIZE-16u || (offset&15) ||
       (data ? length!=16 : (offset||length))) return -1;
    return program_block((uint32_t)card_sector(slot)+offset,data);
}
int image_write(unsigned offset,uint8_t *data){
    if(offset>=8192 || (offset&15) || (!data && (offset&4095))) return -1;
    return program_block(0x1a000u+offset,data);
}
void image_read(unsigned offset,uint8_t *data,unsigned n){
    memcpy(data,(const void *)(0x1a000u+offset),n);
}

int previous_write(unsigned off,uint8_t *data){
    if(off>=4096 || (off&15) || (!data && off)) return -1;
    return program_block(0x19000u+off,data);
}
void previous_read(unsigned off,uint8_t *data,unsigned n){
    memcpy(data,(const void *)(0x19000u+off),n);
}
