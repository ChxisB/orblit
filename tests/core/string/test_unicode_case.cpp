/**************************************************************************/
/*  test_unicode_case.cpp                                                 */

#include "tests/test_macros.h"

TEST_FORCE_LINK(test_unicode_case)

#include "core/string/ucaps.h"

namespace TestUnicodeCase {

TEST_CASE("[UnicodeCase] ASCII letters change case and nothing else in ASCII does") {
	for (int c = 0; c < 0x80; c++) {
		const bool is_lower = c >= 'a' && c <= 'z';
		const bool is_upper = c >= 'A' && c <= 'Z';
		CHECK(unicode_to_upper_case(c) == (is_lower ? c - ('a' - 'A') : c));
		CHECK(unicode_to_lower_case(c) == (is_upper ? c + ('a' - 'A') : c));
	}
}

TEST_CASE("[UnicodeCase] Characters above ASCII are mapped through the table") {
	CHECK(unicode_to_upper_case(0x00E9) == 0x00C9); // Latin e with acute.
	CHECK(unicode_to_lower_case(0x00C9) == 0x00E9);
	CHECK(unicode_to_upper_case(0x03B1) == 0x0391); // Greek alpha.
	CHECK(unicode_to_lower_case(0x0416) == 0x0436); // Cyrillic zhe.
	CHECK(unicode_to_upper_case(0x00B5) == 0x039C); // Micro sign maps to Greek capital mu.
}

TEST_CASE("[UnicodeCase] A character without a mapping comes back unchanged") {
	CHECK(unicode_to_upper_case(0x4E2D) == 0x4E2D);
	CHECK(unicode_to_lower_case(0x4E2D) == 0x4E2D);
	CHECK(unicode_to_upper_case(-1) == -1);
	CHECK(unicode_to_lower_case(0x10FFFF) == 0x10FFFF);
}

template <int N>
static void check_rows_sorted_and_found(const int (&in_rows)[N][2], int (*in_map)(int)) {
	for (int i = 0; i < N; i++) {
		if (i > 0) {
			CHECK_MESSAGE(in_rows[i - 1][0] < in_rows[i][0], "Rows must be sorted for the binary search.");
		}
		CHECK(in_map(in_rows[i][0]) == in_rows[i][1]);
	}
}

TEST_CASE("[UnicodeCase] Every table row is sorted and found by its lookup") {
	check_rows_sorted_and_found(upper_case_rows, unicode_to_upper_case);
	check_rows_sorted_and_found(lower_case_rows, unicode_to_lower_case);
}

} // namespace TestUnicodeCase
