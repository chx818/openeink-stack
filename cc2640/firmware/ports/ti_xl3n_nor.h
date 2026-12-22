#ifndef TI_XL3N_NOR_H
#define TI_XL3N_NOR_H
#include <stdint.h>
#include <stddef.h>

/* Two fixed 32 KiB slots in the last 64 KiB of the verified 512 KiB part. */
int xl3n_nor_probe(void);
int xl3n_nor_begin(void);
int xl3n_nor_read(unsigned plane, uint16_t offset, uint8_t *data, size_t size);
int xl3n_nor_write(unsigned plane, uint16_t offset, const uint8_t *data, size_t size);
void xl3n_nor_end(void);

/* Fixed album region only. Caller owns the bus until xl3n_nor_end(). */
int album_nor_open(void);
int album_nor_read(uint32_t address,uint8_t *data,unsigned n);
int album_nor_write(uint32_t address,const uint8_t *data,unsigned n);
int album_nor_clear(uint32_t address,unsigned n);
#endif
