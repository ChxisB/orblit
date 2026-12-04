/**************************************************************************/
/*  test_zip.cpp                                                          */

#include "test_zip.h"

namespace TestZip {

void check_file_size(const String &in_path, int in_expected_size) {
	Ref<FileAccess> f = FileAccess::open(in_path, FileAccess::READ);
	CHECK(f.is_valid());
	CHECK(f->get_length() == in_expected_size);
}

} // namespace TestZip
