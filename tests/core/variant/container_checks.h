/**************************************************************************/
/*  container_checks.h                                                    */

#pragma once

#include "tests/test_macros.h"

// Checks that the Array and Dictionary tests run on both container types.
namespace ContainerChecks {

// A container equals itself and an equivalent copy, and differs from one with other content.
// Both operators are tried, since each is written by hand.
template <class T>
void check_equality(const T &in_container, const T &in_equivalent, const T &in_different) {
	CHECK_EQ(in_container, in_container);
	CHECK_FALSE(in_container != in_container);
	CHECK_EQ(in_container, in_equivalent);
	CHECK_FALSE(in_container != in_equivalent);
	CHECK_NE(in_container, in_different);
	CHECK_FALSE(in_container == in_different);
}

// Two containers that hold themselves compare by recursing until the depth limit, which prints an error.
template <class T>
void check_cycle_comparison(const T &in_left, const T &in_right, bool in_expect_equal) {
	MUTE_ERROR_PRINTING;
	CHECK_EQ(in_left == in_right, in_expect_equal);
	CHECK_EQ(in_left != in_right, !in_expect_equal);
	UNMUTE_ERROR_PRINTING;
}

} // namespace ContainerChecks
