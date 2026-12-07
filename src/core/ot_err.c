#include "core/ot_err.h"

#include <stddef.h>
#include <stdlib.h>

#define OT_ERR_NAME(name) [name] = #name,
static const char *const k_names[] = { OT_ERR_LIST(OT_ERR_NAME) };
#undef OT_ERR_NAME

const char *ot_err_str(ot_err err)
{
	const size_t index = (size_t)err;
	if (index >= sizeof(k_names) / sizeof(k_names[0])) {
		abort();
	}
	return k_names[index];
}
