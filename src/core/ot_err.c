#include "core/ot_err.h"

#include <stdlib.h>

const char *ot_err_str(ot_err err)
{
	switch (err) {
	case OT_OK:
		return "OT_OK";
	case OT_ERR_ARGS:
		return "OT_ERR_ARGS";
	case OT_ERR_PLATFORM:
		return "OT_ERR_PLATFORM";
	}
	/* Only a value outside the enum gets here: a programmer error. */
	abort();
}
