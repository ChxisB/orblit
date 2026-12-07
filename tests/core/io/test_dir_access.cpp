/**************************************************************************/
/*  test_dir_access.cpp                                                   */

#include "tests/test_macros.h"

TEST_FORCE_LINK(test_dir_access)

// Git writes its objects read-only, and a test run clears its folder on the next start.
// Elsewhere the attribute means immutable, which no delete may pass, so only Windows has this case.
#ifdef WINDOWS_ENABLED
#include "core/io/dir_access.h"
#include "core/io/file_access.h"
#include "tests/test_utils.h"
#endif

namespace TestDirAccess {

#ifdef WINDOWS_ENABLED
TEST_CASE("[DirAccess] A read-only file can be removed") {
	const String path = TestUtils::get_temp_path("dir_access_read_only.txt");
	{
		Ref<FileAccess> file = FileAccess::open(path, FileAccess::WRITE);
		REQUIRE(file.is_valid());
		file->store_string("object");
	}
	REQUIRE(FileAccess::set_read_only_attribute(path, true) == OK);

	CHECK(DirAccess::remove_absolute(path) == OK);
	CHECK_FALSE(FileAccess::exists(path));
}
#endif // WINDOWS_ENABLED

} // namespace TestDirAccess
