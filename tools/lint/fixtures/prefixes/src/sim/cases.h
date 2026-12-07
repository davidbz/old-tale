/* Fixture for tools/lint/prefixes.py, checked as src/sim/cases.h. Each name
 * marked BAD must appear in expected.txt; every other name must pass. */
#ifndef SIM_CASES_H
#define SIM_CASES_H

#include <stdint.h>

#include "../core/macros.h"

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

/* Names declared through, or right after, a macro from another header. */
CORE_EXTERN int32_t bad_after_macro;
extern int32_t bad_after_use;
CORE_DECLARE(sim_good);
CORE_DECLARE(bad_pasted);

/* Names declared through a macro from this file. */
#define SIM_EXTERN extern
SIM_EXTERN int32_t bad_same_file_macro;

#define BAD_FUNCTION_MACRO(x) ((x) + 1)

union bad_union {
	int32_t a;
	float b;
};
enum bad_enum_tag { SIM_ENUM_A };
static inline int32_t bad_inline(void)
{
	enum sim_local { LOCAL_CONSTANT_IN_BODY };
	return LOCAL_CONSTANT_IN_BODY;
}
extern _Thread_local int32_t bad_thread_local;
extern int32_t bad_array[4];
struct bad_forward;
typedef struct bad_same bad_same;
extern const int32_t *k_bad_pointer_to_const;
extern int32_t *const k_sim_const_pointer;

/* An outside interface's fixed name passes in any header. */
int LLVMFuzzerTestOneInput(const uint8_t *data, unsigned long size);

#endif
