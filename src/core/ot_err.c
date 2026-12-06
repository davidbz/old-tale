#include "ot_err.h"

#include <assert.h>
#include <stddef.h>

static const char *const k_names[] = {
	[OT_OK] = "OT_OK",
};

_Static_assert(sizeof(k_names) / sizeof(k_names[0]) == OT_ERR_COUNT,
	"every ot_err value needs a name in k_names");

const char *ot_err_str(ot_err err)
{
	assert(err >= OT_OK && err < OT_ERR_COUNT);
	return k_names[err];
}
