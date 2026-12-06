#include "core/ot_err.h"

#include <stdlib.h>

const char *ot_err_str(ot_err err)
{
	switch (err) {
	case OT_OK:
		return "OT_OK";
	}
	/* Only a value outside the enum gets here: a programmer error. */
	abort();
}
