#include "ti_xl3n_nor.h"
#include <string.h>
#include <ti/drivers/PIN.h>
#include <ti/sysbios/knl/Clock.h>
#include <ti/sysbios/knl/Task.h>
#include <inc/hw_memmap.h>
#include <inc/hw_gpio.h>
#include <inc/hw_types.h>

#define NOR_MOSI (1u<<24)
#define NOR_CLK (1u<<25)
#define NOR_MISO (1u<<26)
#define NOR_CS (1u<<27)
#define GPIO_SET HWREG(GPIO_BASE+GPIO_O_DOUTSET31_0)
#define GPIO_CLR HWREG(GPIO_BASE+GPIO_O_DOUTCLR31_0)
#define GPIO_IN HWREG(GPIO_BASE+GPIO_O_DIN31_0)
#define SLOT_BASE 0x70000u
#define SLOT_SIZE 0x8000u
#define PAGE_SIZE 256u
#define PLANE_SIZE 15000u

static PIN_State pins;
static PIN_Handle handle;
static const uint8_t marker[]={'X','L','3','N','S','T','G',1};
static uint8_t slots, next_slot;
static uint8_t awake;
static uint32_t stage;
static PIN_Config config[]={
 24|PIN_GPIO_OUTPUT_EN|PIN_GPIO_LOW|PIN_PUSHPULL|PIN_DRVSTR_MIN,
 25|PIN_GPIO_OUTPUT_EN|PIN_GPIO_LOW|PIN_PUSHPULL|PIN_DRVSTR_MIN,
 26|PIN_GPIO_OUTPUT_DIS|PIN_INPUT_EN,
 27|PIN_GPIO_OUTPUT_EN|PIN_GPIO_HIGH|PIN_PUSHPULL|PIN_DRVSTR_MIN,
 PIN_TERMINATE
};

static uint8_t spi_byte(uint8_t out)
{
 uint8_t in=0;
 for(unsigned bit=0;bit<8;bit++){
  if(out&0x80)GPIO_SET=NOR_MOSI;
  else GPIO_CLR=NOR_MOSI;
  GPIO_SET=NOR_CLK;
  in=(uint8_t)((in<<1)|((GPIO_IN&NOR_MISO)!=0));
  GPIO_CLR=NOR_CLK;
  out<<=1;
 }
 return in;
}

static void opcode(uint8_t cmd)
{
 GPIO_CLR=NOR_CS;
 spi_byte(cmd);
 GPIO_SET=NOR_CS;
}

static void address_command(uint8_t cmd, uint32_t address)
{
 GPIO_CLR=NOR_CS;
 spi_byte(cmd);
 spi_byte((uint8_t)(address>>16));
 spi_byte((uint8_t)(address>>8));
 spi_byte((uint8_t)address);
}

static uint8_t status(void)
{
 GPIO_CLR=NOR_CS;
 spi_byte(0x05);
 uint8_t value=spi_byte(0);
 GPIO_SET=NOR_CS;
 return value;
}

static int wait_ready(uint32_t timeout_ms)
{
 uint32_t start=Clock_getTicks();
 uint32_t deadline=(timeout_ms*1000u+Clock_tickPeriod-1u)/Clock_tickPeriod;
 uint32_t poll=(1000u+Clock_tickPeriod-1u)/Clock_tickPeriod;
 do{
  uint8_t value=status();
  if(value==0xff)return -1;
  if(!(value&1))return (value&2)?-1:0;
  Task_sleep(poll);
 }while((uint32_t)(Clock_getTicks()-start)<deadline);
 return -1;
}

static int write_enable(void)
{
 opcode(0x06);
 return (status()&3)==2?0:-1;
}

static void read_bytes(uint32_t address, uint8_t *data, size_t size)
{
 address_command(0x03,address);
 for(size_t i=0;i<size;i++)data[i]=spi_byte(0);
 GPIO_SET=NOR_CS;
}

static int erased_slot(uint32_t address)
{
 /* Claim a region only if we can read its entire contents as erased. */
 address_command(0x03,address);
 for(uint32_t i=0;i<SLOT_SIZE;i++){
  if(spi_byte(0)!=0xff){GPIO_SET=NOR_CS;return 0;}
  if(i%4096==4095)Task_sleep(1);
 }
 GPIO_SET=NOR_CS;
 return 1;
}

static int check_slot(uint32_t address)
{
 uint8_t prefix[sizeof(marker)];
 read_bytes(address,prefix,sizeof(prefix));
 return !memcmp(prefix,marker,sizeof(marker)) || erased_slot(address);
}

static int wake(void)
{
 if(!handle)return -1;
 opcode(0xab);
 Task_sleep((1000u+Clock_tickPeriod-1u)/Clock_tickPeriod);
 GPIO_CLR=NOR_CS;
 spi_byte(0x9f);
 uint8_t brand=spi_byte(0), family=spi_byte(0), density=spi_byte(0);
 GPIO_SET=NOR_CS;
 /* Only qualified 512 KiB parts. Other IDs retain panel RAM streaming. */
 awake=density==0x13 && ((brand==0x85 && family==0x60) ||
                          (brand==0xc8 && family==0x42));
 return awake?0:-1;
}

int xl3n_nor_probe(void)
{
 handle=PIN_open(&pins,config);
 if(!handle)return -1;
 if(wake()){
  /* A cold board can still be powering up on the first JEDEC read. */
  Task_sleep((10000u+Clock_tickPeriod-1u)/Clock_tickPeriod);
  if(wake())return -1;
 }
 for(unsigned slot=0;slot<2;slot++)
  if(check_slot(SLOT_BASE+slot*SLOT_SIZE))slots|=(uint8_t)(1u<<slot);
 xl3n_nor_end();
 return slots?0:-1;
}

static int program(uint32_t address, const uint8_t *data, size_t size)
{
 while(size){
  size_t count=PAGE_SIZE-(address&(PAGE_SIZE-1));
  if(count>size)count=size;
  if(write_enable())return -1;
  address_command(0x02,address);
  for(size_t i=0;i<count;i++)spi_byte(data[i]);
  GPIO_SET=NOR_CS;
  if(wait_ready(25))return -1;
  address_command(0x03,address);
  int equal=1;
  for(size_t i=0;i<count;i++)if(spi_byte(0)!=data[i])equal=0;
  GPIO_SET=NOR_CS;
  if(!equal)return -1;
  data+=count;address+=(uint32_t)count;size-=count;
 }
 return 0;
}

int xl3n_nor_begin(void)
{
 if(!slots||wake()||wait_ready(400))return -1;
 if(!(slots&(1u<<next_slot)))next_slot^=1;
 stage=SLOT_BASE+next_slot*SLOT_SIZE;
 next_slot^=1;
 if(write_enable())return -1;
 address_command(0x52,stage);
 GPIO_SET=NOR_CS;
 /* GD25VQ40C lists a 700 ms maximum for a 32 KiB block erase. */
 if(wait_ready(1000)||!erased_slot(stage)||program(stage,marker,sizeof(marker)))return -1;
 return 0;
}

int xl3n_nor_read(unsigned plane, uint16_t offset, uint8_t *data, size_t size)
{
 if(!stage||plane>1||offset>PLANE_SIZE||size>PLANE_SIZE-offset)return -1;
 read_bytes(stage+PAGE_SIZE+plane*PLANE_SIZE+offset,data,size);
 return 0;
}

int xl3n_nor_write(unsigned plane, uint16_t offset, const uint8_t *data, size_t size)
{
 if(!stage||plane>1||offset>PLANE_SIZE||size>PLANE_SIZE-offset)return -1;
 return program(stage+PAGE_SIZE+plane*PLANE_SIZE+offset,data,size);
}

void xl3n_nor_end(void)
{
 if(awake)opcode(0xb9);
 awake=0;
 stage=0;
}

int album_nor_open(void)
{
 return !slots || stage || wake() || wait_ready(400) ? -1 : 0;
}
static int album_range(uint32_t a,unsigned n)
{
 return awake && !stage && a>=0x10000u && a<0x5a000u && n && n<=0x5a000u-a;
}
int album_nor_read(uint32_t a,uint8_t *data,unsigned n)
{
 if(!album_range(a,n))return -1;
 read_bytes(a,data,n);
 return 0;
}
int album_nor_write(uint32_t a,const uint8_t *data,unsigned n)
{
 return album_range(a,n)?program(a,data,n):-1;
}
int album_nor_clear(uint32_t a,unsigned n)
{
 if(!album_range(a,n) || (n!=4096 && n!=SLOT_SIZE) || a%n ||
    (a<0x58000u)!=(n==SLOT_SIZE) || write_enable())return -1;
 address_command(n==4096?0x20:0x52,a);
 GPIO_SET=NOR_CS;
 if(wait_ready(1000))return -1;
 uint8_t bytes[64];
 for(unsigned i=0;i<n;i+=sizeof bytes){
  read_bytes(a+i,bytes,sizeof bytes);
  for(unsigned j=0;j<sizeof bytes;j++)if(bytes[j]!=255)return -1;
  if(i%4096==0)Task_sleep(1);
 }
 return 0;
}
