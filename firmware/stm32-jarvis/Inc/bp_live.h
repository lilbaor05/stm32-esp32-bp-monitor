#ifndef BP_LIVE_H
#define BP_LIVE_H
#include <stdint.h>
#include "bp_demo.h"
/* Bench research only. p10 is unshifted pressure in tenths of mmHg. */
void bp_live_reset(void);
void bp_live_add(uint32_t ms, int32_t p10);
bp_result bp_live_finish(void);
/* V8: one pressure and one measured oscillation amplitude per second. */
#define BP_SLOTS 30u
bp_result bp_live_finish30(const int32_t cuff[BP_SLOTS], const uint8_t valid[BP_SLOTS], unsigned count);
typedef struct { unsigned samples, peaks, errors, avg_ms, max_ms, code, pmax, pmin, drop, nd; } bp_debug;
bp_debug bp_live_debug(void);
void bp_live_error(void);
/* V9: lower/upper half means, not blood pressure. */
bp_result bp_cuff_stats30(const int32_t cuff[BP_SLOTS], const uint8_t valid[BP_SLOTS], unsigned count);
#endif
