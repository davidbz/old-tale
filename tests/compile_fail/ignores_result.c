#include "core/ot_err.h"

static OT_MUST_USE ot_err can_fail(void)
{
	return OT_OK;
}

int main(void)
{
	can_fail();
	return 0;
}
