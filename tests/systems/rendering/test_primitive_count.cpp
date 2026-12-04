/**************************************************************************/
/*  test_primitive_count.cpp                                              */

#include "tests/test_macros.h"

TEST_FORCE_LINK(test_primitive_count)

#include "systems/rendering/primitive_count.h"

namespace TestPrimitiveCount {

TEST_CASE("[PrimitiveCount] Points and strips count their shared points once") {
	CHECK_EQ(indices_to_primitives(RenderingSystemEnums::PRIMITIVE_POINTS, 5), 5u);
	CHECK_EQ(indices_to_primitives(RenderingSystemEnums::PRIMITIVE_LINE_STRIP, 5), 4u);
	CHECK_EQ(indices_to_primitives(RenderingSystemEnums::PRIMITIVE_TRIANGLE_STRIP, 5), 3u);
}

TEST_CASE("[PrimitiveCount] Lines and triangles divide by their size") {
	CHECK_EQ(indices_to_primitives(RenderingSystemEnums::PRIMITIVE_LINES, 6), 3u);
	CHECK_EQ(indices_to_primitives(RenderingSystemEnums::PRIMITIVE_TRIANGLES, 9), 3u);
}

} // namespace TestPrimitiveCount
