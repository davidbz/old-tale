/* Fixture for tools/lint/prefixes.py, checked as src/sim/cases.h. Each name
 * marked BAD must appear in expected.txt; every other name must pass. */
#ifndef SIM_CASES_H
#define SIM_CASES_H

#include <stdint.h>

#define SIM_MAX(a, b) ((a) > (b) ? (a) : (b))
#define BAD_MACRO 1

typedef int32_t (*sim_callback)(void *data);
typedef void (*bad_callback)(int32_t value);

typedef struct {
	int32_t x;
} sim_vec;
typedef struct {
	int32_t y;
} bad_vec;

typedef struct bad_tag sim_alias;

typedef enum sim_mode {
	SIM_MODE_A,
	SIM_MODE_B = 2,
	BAD_MODE,
} sim_mode;

struct sim_outer {
	struct bad_inner {
		int32_t z;
	} inner;
	enum sim_kind { SIM_KIND_A, BAD_KIND } kind;
};

extern int32_t sim_count, bad_count;
extern void (*bad_hook)(void);
static const int32_t k_sim_table[2] = { 1, 2 };
static const int32_t k_bad_table[2] = { 3, 4 };
_Alignas(16) extern int32_t bad_aligned;
_Static_assert(SIM_MODE_A == 0, "zero");

int32_t sim_run(sim_callback cb, sim_vec *v);
int32_t bad_run(void);
static inline int32_t sim_one(void)
{
	return 1;
}

#endif
