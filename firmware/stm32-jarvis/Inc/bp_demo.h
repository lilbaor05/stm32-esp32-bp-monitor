#ifndef BP_DEMO_H
#define BP_DEMO_H
#include <stdint.h>
typedef struct { int sys,dia,map,pulse,valid; } bp_result;
bp_result bp_demo_run(void);
#endif
