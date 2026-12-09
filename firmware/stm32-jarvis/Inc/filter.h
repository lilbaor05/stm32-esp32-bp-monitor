#ifndef FILTER_H
#define FILTER_H
#include <stdint.h>
/* Input/output in tenths of mmHg. Display smoothing only. */
void filter_reset(void);
int32_t filter_update(int32_t sample);
#endif
