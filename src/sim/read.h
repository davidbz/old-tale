#ifndef SIM_READ_H
#define SIM_READ_H

#include <stdint.h>

#include "core/ot_err.h"
#include "core/str.h"

/* Shared by the sim's file readers, and private to src/sim/: sim.h doesn't include it. */

/* An integer from min to max: OT_ERR_SIM_TABLE_RANGE outside them, and core_tbl_int's error when it isn't one. */
OT_MUST_USE ot_err sim_read_int(core_str value, int64_t min, int64_t max, int64_t *out);

#endif
