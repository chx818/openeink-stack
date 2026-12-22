#ifndef EINK_MEMORY_H
#define EINK_MEMORY_H
#include <stddef.h>
static inline void* ek_copy(void*dst,const void*src,size_t n){unsigned char*d=dst;const unsigned char*s=src;size_t i;for(i=0;i<n;i++)d[i]=s[i];return dst;}
static inline void* ek_fill(void*dst,int value,size_t n){unsigned char*d=dst;size_t i;for(i=0;i<n;i++)d[i]=(unsigned char)value;return dst;}
static inline int ek_compare(const void*a,const void*b,size_t n){const unsigned char*x=a,*y=b;size_t i;for(i=0;i<n;i++)if(x[i]!=y[i])return x[i]<y[i]?-1:1;return 0;}
#define memcpy ek_copy
#define memset ek_fill
#define memcmp ek_compare
#endif
