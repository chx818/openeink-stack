/* SRAM-only readout of the XL3N's independent SPI NOR bus. */
#include <stdint.h>
#define REG(a) (*(volatile uint32_t *)(a))
#define GPIO 0x40022000u
#define IOC 0x40081000u
#define SET 0x90u
#define CLR 0xa0u
#define OE 0xd0u
#define TX (1u<<24)
#define CLK (1u<<25)
#define RX (1u<<26)
#define CS (1u<<27)
#define MASK (TX|CLK|RX|CS)
#define CYCLE REG(0xe0001004u)
static volatile struct {
 uint32_t ready, op, offset, length, checksum, error;
 uint8_t data[1024];
} *const mb=(void *)0x20002000u;

static uint8_t transfer(uint8_t value)
{
 uint8_t received=0;
 for(unsigned bit=0;bit<8;bit++){
  REG(GPIO+((value&0x80)?SET:CLR))=TX;
  REG(GPIO+SET)=CLK;
  received=(uint8_t)((received<<1)|((REG(GPIO+0xc0u)&RX)!=0));
  REG(GPIO+CLR)=CLK;
  value<<=1;
 }
 return received;
}

__attribute__((section(".entry"),used,noreturn)) void entry(void)
{
 REG(0xe000edfcu)|=1u<<24;
 REG(0xe0001000u)|=1;
 REG(GPIO+SET)=CS;
 REG(GPIO+CLR)=TX|CLK;
 for(unsigned dio=24;dio<=27;dio++)REG(IOC+4*dio)=dio==26?0x20006000u:0x6000u;
 REG(GPIO+OE)=(REG(GPIO+OE)&~MASK)|TX|CLK|CS;
 REG(0x4009400cu)=1;
 REG(GPIO+CLR)=CS;
 transfer(0xab);
 REG(GPIO+SET)=CS;
 uint32_t start=CYCLE;
 while((uint32_t)(CYCLE-start)<4800u){}
 mb->op=0;
 mb->ready=0x584c5350;
 for(;;){
  uint32_t op=mb->op;
  if(!op)continue;
  uint32_t offset=mb->offset, length=mb->length, hash=2166136261u;
  if(length>sizeof(mb->data)||(op!=0x9f&&op!=0x03&&op!=0x5a)){
   mb->error=1;mb->op=0;continue;
  }
  REG(GPIO+CLR)=CS;
  transfer((uint8_t)op);
  if(op!=0x9f){transfer(offset>>16);transfer(offset>>8);transfer(offset);}
  if(op==0x5a)transfer(0);
  unsigned erased=1;
  for(uint32_t i=0;i<length;i++){
   uint8_t value=transfer(0);
   mb->data[i]=value;
   hash=(hash^value)*16777619u;
   if(value!=0xff)erased=0;
  }
  REG(GPIO+SET)=CS;
  mb->checksum=hash;
  mb->error=erased?2:0;
  mb->op=0;
 }
}
