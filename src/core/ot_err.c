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
	case OT_ERR_TBL_SYNTAX:
		return "OT_ERR_TBL_SYNTAX";
	case OT_ERR_TBL_NUL:
		return "OT_ERR_TBL_NUL";
	case OT_ERR_TBL_CR:
		return "OT_ERR_TBL_CR";
	case OT_ERR_TBL_NO_SECTION:
		return "OT_ERR_TBL_NO_SECTION";
	case OT_ERR_TBL_DUPLICATE_SECTION:
		return "OT_ERR_TBL_DUPLICATE_SECTION";
	case OT_ERR_TBL_DUPLICATE_KEY:
		return "OT_ERR_TBL_DUPLICATE_KEY";
	case OT_ERR_TBL_FULL:
		return "OT_ERR_TBL_FULL";
	case OT_ERR_TBL_VALUE:
		return "OT_ERR_TBL_VALUE";
	case OT_ERR_TBL_RANGE:
		return "OT_ERR_TBL_RANGE";
	case OT_ERR_MODEL_UNKNOWN_SECTION:
		return "OT_ERR_MODEL_UNKNOWN_SECTION";
	case OT_ERR_MODEL_SECTION_NAME:
		return "OT_ERR_MODEL_SECTION_NAME";
	case OT_ERR_MODEL_UNKNOWN_KEY:
		return "OT_ERR_MODEL_UNKNOWN_KEY";
	case OT_ERR_MODEL_MISSING_KEY:
		return "OT_ERR_MODEL_MISSING_KEY";
	case OT_ERR_MODEL_VERSION:
		return "OT_ERR_MODEL_VERSION";
	case OT_ERR_MODEL_NO_MODEL_SECTION:
		return "OT_ERR_MODEL_NO_MODEL_SECTION";
	case OT_ERR_MODEL_FULL:
		return "OT_ERR_MODEL_FULL";
	case OT_ERR_MODEL_UNKNOWN_POINT_KIND:
		return "OT_ERR_MODEL_UNKNOWN_POINT_KIND";
	}
	abort();
}
