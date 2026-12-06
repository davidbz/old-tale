/* Must not compile: it ignores an OT_MUST_USE result.
 * tests/CMakeLists.txt checks that the build fails with the unused-result
 * error, so a typo here can't make the test pass. */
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
