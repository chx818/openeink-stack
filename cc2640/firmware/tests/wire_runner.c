/* Native C protocol process for cross-language host/firmware compatibility. */
#include "eink.h"
#include <stdio.h>
#include <string.h>
#ifdef _WIN32
#include <io.h>
#include <fcntl.h>
#endif
static int prepare(void*c,uint8_t m){(void)c;(void)m;return 0;}
static int write_(void*c,uint8_t ram,uint16_t off,const uint8_t*d,uint8_t n){(void)c;(void)ram;(void)off;(void)d;(void)n;return 0;}
static int refresh(void*c,uint8_t m){(void)c;(void)m;return 0;}
static void off(void*c){(void)c;}
int main(int argc,char**argv){ek_state s;ek_io io={0,prepare,write_,refresh,off};uint8_t q[255],r[20];int n;size_t length;uint32_t ms=0;
 const ek_profile*p=argc>1&&!strcmp(argv[1],"m3")?&ek_m3:&ek_xl3n;
#ifdef _WIN32
 _setmode(_fileno(stdin),_O_BINARY);_setmode(_fileno(stdout),_O_BINARY);
#endif
 ek_init(&s,p,&io);
 while((n=getchar())!=EOF){if(!n||fread(q,1,(size_t)n,stdin)!=(size_t)n)return 2;length=ek_handle(&s,q,(size_t)n,r,ms++);putchar((int)length);if(fwrite(r,1,length,stdout)!=length)return 3;fflush(stdout);}
 return 0;
}
