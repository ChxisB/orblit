/**************************************************************************/
/*  fixed_point.h                                                         */

#pragma once

#include "core/object/object.h"

// Numbers with 16 fraction bits, held in an int64. Integer math gives the
// same result on every platform, and float math does not promise that. A
// game that rolls back keeps its positions and speeds in this form. Adding and
// subtracting are plain integer math. Every value that `mul`, `div` and
// `sqrt` take or give is held within `+/- LIMIT`, so none of them overflows.
class FixedPoint : public Object {
	ORBLIT_CLASS(FixedPoint, Object);

protected:
	static void register_members();

public:
	static constexpr int FRACTION_BITS = 16;
	static constexpr int64_t ONE = int64_t(1) << FRACTION_BITS;
	static constexpr int64_t LIMIT = (int64_t(1) << 31) - 1;

	// A value outside `+/- LIMIT` is cut to it.
	static int64_t saturate(int64_t in_value);

	static int64_t from_int(int64_t in_value);
	// Not a number and infinity give 0. Use it to set up, not in a rolled back step.
	static int64_t from_float(double in_value);
	static double to_float(int64_t in_value);
	// Toward zero.
	static int64_t to_int(int64_t in_value);
	static int64_t mul(int64_t in_a_arg, int64_t in_b_arg);
	// A division by zero gives `+/- LIMIT` by the sign of `in_a_arg`, or 0 for 0.
	static int64_t div(int64_t in_a_arg, int64_t in_b_arg);
	// A negative value gives 0.
	static int64_t sqrt(int64_t in_value);
};
