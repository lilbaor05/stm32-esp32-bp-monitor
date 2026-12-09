#ifndef AGR12_H
#define AGR12_H
#include <stdint.h>
void agr_init(void);
/* Datasheet AGR12 I2C: response is 3 bytes DATA0 DATA1 CRC (XOR).
   Returns zero only on complete, bus-successful receive. */
int agr_read3(uint8_t out[3]);
#endif
