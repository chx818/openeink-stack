/* TI SimpleLink 1.40 IAR/TI-RTOS adapter, called only from display task.
 * Physical wiring copied from the already validated ihopebleepd board driver.
 */
#include <stdint.h>
#include <stddef.h>
#include <ti/drivers/PIN.h>
#include <ti/drivers/SPI.h>
#include <ti/sysbios/knl/Task.h>
#include <ti/sysbios/knl/Clock.h>
#include <ti/sysbios/hal/Hwi.h>
#include "board.h"
#include "ti_epd_port.h"
#define PWR IOID_20
#define RST IOID_10
#define DC IOID_11
#define CS IOID_12
#define BUSY IOID_9
static PIN_Handle pins;
static PIN_State pin_state;
static SPI_Handle spi;
/* Debugger-readable observations, no extra BLE commands or panel writes.
 * [0] wait calls, [1] last wait ms, [2] observed BUSY-high polls,
 * [3] wait failures, [4] last timeout limit. */
volatile uint32_t ti_epd_diagnostics[5];
volatile uint32_t ti_epd_wait_records[48]; /* 16 x {duration_ms, high_polls, timeout_ms} */
static PIN_Config config[]={
 BUSY|PIN_GPIO_OUTPUT_DIS|PIN_INPUT_EN|PIN_PULLUP,
 PWR|PIN_GPIO_OUTPUT_EN|PIN_GPIO_HIGH|PIN_PUSHPULL|PIN_DRVSTR_MIN,
 RST|PIN_GPIO_OUTPUT_EN|PIN_GPIO_HIGH|PIN_PUSHPULL|PIN_DRVSTR_MIN,
 DC|PIN_GPIO_OUTPUT_EN|PIN_GPIO_HIGH|PIN_PUSHPULL|PIN_DRVSTR_MIN,
 CS|PIN_GPIO_OUTPUT_EN|PIN_GPIO_HIGH|PIN_PUSHPULL|PIN_DRVSTR_MIN,
 PIN_TERMINATE};
static uint32_t previous_ticks,milliseconds,fraction_us;
static uint32_t ticks_for(uint32_t ms){return (ms*1000u+Clock_tickPeriod-1u)/Clock_tickPeriod;}
uint32_t ti_epd_ms(void){uint32_t ticks=Clock_getTicks(),delta=ticks-previous_ticks;uint64_t us;
 previous_ticks=ticks;us=(uint64_t)delta*Clock_tickPeriod+fraction_us;
 milliseconds+=(uint32_t)(us/1000u);fraction_us=(uint32_t)(us%1000u);return milliseconds;
}
static void sleep_ms(uint32_t ms){uint32_t n=ticks_for(ms);Task_sleep(n?n:1);}
static int transfer(const uint8_t*d,size_t n){SPI_Transaction t;uint8_t discard;size_t i;
 for(i=0;i<n;i++){t.count=1;t.txBuf=(void*)(d+i);t.rxBuf=&discard;t.arg=0;if(!SPI_transfer(spi,&t))return -1;}return 0;
}
static int command(void*ctx,uint8_t cmd,const uint8_t*d,size_t n){int error;(void)ctx;
 if(!pins||!spi)return -1;PIN_setOutputValue(pins,DC,0);PIN_setOutputValue(pins,CS,0);error=transfer(&cmd,1);
 if(!error&&n){PIN_setOutputValue(pins,DC,1);error=transfer(d,n);}PIN_setOutputValue(pins,CS,1);return error;
}
static int data(void*ctx,const uint8_t*d,size_t n){int error;(void)ctx;if(!pins||!spi)return -1;
 PIN_setOutputValue(pins,DC,1);PIN_setOutputValue(pins,CS,0);error=transfer(d,n);PIN_setOutputValue(pins,CS,1);return error;
}
static int wait_busy(void*ctx,uint32_t timeout){uint32_t start=ti_epd_ms(),polls=0;(void)ctx;
 sleep_ms(2);while(PIN_getInputValue(BUSY)){polls++;if((uint32_t)(ti_epd_ms()-start)>=timeout){ti_epd_diagnostics[3]++;ti_epd_diagnostics[1]=ti_epd_ms()-start;return -1;}sleep_ms(5);}
 {uint32_t slot=(ti_epd_diagnostics[0]%16u)*3u;ti_epd_wait_records[slot]=ti_epd_ms()-start;ti_epd_wait_records[slot+1]=polls;ti_epd_wait_records[slot+2]=timeout;}
 ti_epd_diagnostics[0]++;ti_epd_diagnostics[1]=ti_epd_ms()-start;ti_epd_diagnostics[2]=polls;ti_epd_diagnostics[4]=timeout;return 0;
}
static int open_spi(void){SPI_Params params;SPI_Params_init(&params);params.bitRate=1000000;params.dataSize=8;params.frameFormat=SPI_POL0_PHA0;
 params.mode=SPI_MASTER;params.transferMode=SPI_MODE_BLOCKING;params.transferTimeout=ticks_for(100);
 spi=SPI_open(CC2640R2_LAUNCHXL_SPI0,&params);return spi?0:-1;}
static int power_reset(void*ctx){(void)ctx;if(!pins)return -1;
 if(spi){SPI_close(spi);spi=0;}
 PIN_setOutputValue(pins,RST,0);PIN_setOutputValue(pins,DC,0);PIN_setOutputValue(pins,CS,0);PIN_setOutputValue(pins,PWR,1);sleep_ms(200);
 PIN_setOutputValue(pins,PWR,0);sleep_ms(100);PIN_setOutputValue(pins,CS,1);PIN_setOutputValue(pins,RST,1);sleep_ms(20);
 PIN_setOutputValue(pins,RST,0);sleep_ms(20);PIN_setOutputValue(pins,RST,1);sleep_ms(200);
 if(open_spi())return -1;return wait_busy(0,2000);
}
static void power_off(void*ctx){(void)ctx;
 if(spi){SPI_close(spi);spi=0;}
 if(pins){PIN_setOutputValue(pins,RST,0);PIN_setOutputValue(pins,DC,0);PIN_setOutputValue(pins,CS,0);PIN_setOutputValue(pins,PWR,1);}
}
int ti_epd_open(void){previous_ticks=Clock_getTicks();pins=PIN_open(&pin_state,config);if(!pins)return -1;
 SPI_init();power_off(0);return 0;
}
ep_bus ti_epd_bus(void){ep_bus bus;bus.context=0;bus.command=command;bus.data=data;bus.reset_power=power_reset;bus.wait=wait_busy;bus.power_off=power_off;return bus;}
