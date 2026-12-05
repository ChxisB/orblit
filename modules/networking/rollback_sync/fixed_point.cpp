/**************************************************************************/
/*  fixed_point.cpp                                                       */

#include "fixed_point.h"

#include "core/math/math_funcs.h"
#include "core/object/class_registry.h"

int64_t FixedPoint::saturate(int64_t in_value) {
	return CLAMP(in_value, -LIMIT, LIMIT);
}

int64_t FixedPoint::from_int(int64_t in_value) {
	return saturate(saturate(in_value) * ONE);
}

int64_t FixedPoint::from_float(double in_value) {
	if (!Math::is_finite(in_value)) {
		return 0;
	}
	// Times a power of two is exact, so the cut is the same everywhere.
	return int64_t(CLAMP(in_value * double(ONE), -double(LIMIT), double(LIMIT)));
}

double FixedPoint::to_float(int64_t in_value) {
	return double(in_value) / double(ONE);
}

int64_t FixedPoint::to_int(int64_t in_value) {
	return in_value / ONE;
}

int64_t FixedPoint::mul(int64_t in_a_arg, int64_t in_b_arg) {
	// Both are under 2^31, so the product is under 2^62.
	return saturate((saturate(in_a_arg) * saturate(in_b_arg)) / ONE);
}

int64_t FixedPoint::div(int64_t in_a_arg, int64_t in_b_arg) {
	if (in_b_arg == 0) {
		return in_a_arg > 0 ? LIMIT : (in_a_arg < 0 ? -LIMIT : 0);
	}
	return saturate((saturate(in_a_arg) * ONE) / saturate(in_b_arg));
}

int64_t FixedPoint::sqrt(int64_t in_value) {
	if (in_value <= 0) {
		return 0;
	}
	// The root of `value * ONE`, found a bit pair at a time.
	uint64_t rest = uint64_t(saturate(in_value)) << FRACTION_BITS;
	uint64_t root = 0;
	uint64_t bit = uint64_t(1) << 62;
	while (bit > rest) {
		bit >>= 2;
	}
	while (bit != 0) {
		if (rest >= root + bit) {
			rest -= root + bit;
			root = (root >> 1) + bit;
		} else {
			root >>= 1;
		}
		bit >>= 2;
	}
	return int64_t(root);
}

void FixedPoint::register_members() {
	ClassRegistry::bind_static_method(get_static_class_name(), D_METHOD("saturate", "value"), &FixedPoint::saturate);
	ClassRegistry::bind_static_method(get_static_class_name(), D_METHOD("from_int", "value"), &FixedPoint::from_int);
	ClassRegistry::bind_static_method(get_static_class_name(), D_METHOD("from_float", "value"), &FixedPoint::from_float);
	ClassRegistry::bind_static_method(get_static_class_name(), D_METHOD("to_float", "value"), &FixedPoint::to_float);
	ClassRegistry::bind_static_method(get_static_class_name(), D_METHOD("to_int", "value"), &FixedPoint::to_int);
	ClassRegistry::bind_static_method(get_static_class_name(), D_METHOD("mul", "a", "b"), &FixedPoint::mul);
	ClassRegistry::bind_static_method(get_static_class_name(), D_METHOD("div", "a", "b"), &FixedPoint::div);
	ClassRegistry::bind_static_method(get_static_class_name(), D_METHOD("sqrt", "value"), &FixedPoint::sqrt);

	BIND_CONSTANT(FRACTION_BITS);
	BIND_CONSTANT(ONE);
	BIND_CONSTANT(LIMIT);
}
