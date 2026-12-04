/**************************************************************************/
/*  test_math_funcs.cpp                                                   */
/**************************************************************************/

#include "core/math/math_funcs_binary.h"
#include "tests/test_macros.h"

#include <limits>

TEST_FORCE_LINK(test_math_funcs)

namespace TestMathFuncs {

// A function of one value and the result it must give.
template <typename T>
struct Unary {
	T input;
	T expected;
};

// A function of two values and the result it must give.
template <typename T>
struct Binary {
	T first;
	T second;
	T expected;
};

constexpr int kAllRowsHold = -1;

// A static_assert cannot say which table row failed, so this returns its index for the compiler to print.
template <typename Row, size_t N, typename Holds>
constexpr int first_failing_row(const Row (&in_rows)[N], Holds in_holds) {
	for (size_t i = 0; i < N; i++) {
		if (!in_holds(in_rows[i])) {
			return (int)i;
		}
	}
	return kAllRowsHold;
}

template <typename Row, size_t N, typename Evaluate>
void expect_rows_approx(const char *in_name, const Row (&in_rows)[N], Evaluate in_evaluate) {
	for (size_t i = 0; i < N; i++) {
		const auto actual = in_evaluate(in_rows[i]);
		CHECK_MESSAGE(actual == doctest::Approx(in_rows[i].expected), vformat("%s, row %d: got %s, expected %s.", in_name, (int)i, String::num((double)actual), String::num((double)in_rows[i].expected)));
	}
}

template <typename Row, size_t N, typename Evaluate>
void expect_rows_equal(const char *in_name, const Row (&in_rows)[N], Evaluate in_evaluate) {
	for (size_t i = 0; i < N; i++) {
		const auto actual = in_evaluate(in_rows[i]);
		CHECK_MESSAGE(actual == in_rows[i].expected, vformat("%s, row %d: got %s, expected %s.", in_name, (int)i, String::num((double)actual), String::num((double)in_rows[i].expected)));
	}
}

TEST_CASE("[Math] C++ macros") {
	struct Pair {
		int a, b, smaller, larger;
	};
	constexpr Pair pairs[] = { { -2, 2, -2, 2 }, { 600, 2, 2, 600 } };
	static_assert(first_failing_row(pairs, [](const Pair &row) { return MIN(row.a, row.b) == row.smaller && MAX(row.a, row.b) == row.larger; }) == kAllRowsHold);

	struct Clamped {
		int value, low, high, expected;
	};
	constexpr Clamped clamps[] = {
		{ 600, -2, 2, 2 },
		{ 620, 600, 650, 620 },
		// The upper limit is below the lower one, and still wins.
		{ 620, 600, 50, 50 },
	};
	static_assert(first_failing_row(clamps, [](const Clamped &row) { return CLAMP(row.value, row.low, row.high) == row.expected; }) == kAllRowsHold);

	struct Signed {
		int value;
		double expected;
	};
	constexpr Signed signs[] = { { -5, -1.0 }, { 0, 0.0 }, { 5, 1.0 } };
	static_assert(first_failing_row(signs, [](const Signed &row) { return SIGN(row.value) == row.expected; }) == kAllRowsHold);

	// Some compilers reject a NaN in a static_assert, so this one is checked at run time.
	CHECK_MESSAGE(SIGN(Math::NaN) == 0.0, "The sign of NaN is zero.");
}

TEST_CASE("[Math] Power of two functions") {
	struct Row {
		uint32_t value;
		uint32_t next;
		uint32_t previous;
		uint32_t closest;
		int shift;
		uint32_t nearest_shift;
	};
	constexpr Row rows[] = {
		{ 0, 0, 0, 0, -1, 0 },
		{ 1, 1, 1, 1, 0, 1 },
		{ 16, 16, 16, 16, 4, 5 },
		{ 17, 32, 16, 16, -1, 5 },
		{ 65535, 65536, 32768, 65536, -1, 16 },
	};
	static_assert(first_failing_row(rows, [](const Row &row) {
		return Math::next_power_of_2(row.value) == row.next &&
				Math::previous_power_of_2(row.value) == row.previous &&
				Math::closest_power_of_2(row.value) == row.closest &&
				Math::get_shift_from_power_of_2(row.value) == row.shift &&
				Math::nearest_shift(row.value) == row.nearest_shift;
	}) == kAllRowsHold);
}

TEST_CASE_TEMPLATE("[Math] abs", T, int, float, double) {
	constexpr Unary<T> rows[] = { { (T)-5, (T)5 }, { (T)-1, (T)1 }, { (T)0, (T)0 }, { (T)1, (T)1 }, { (T)0.1, (T)0.1 } };
	static_assert(first_failing_row(rows, [](const Unary<T> &row) { return Math::abs(row.input) == row.expected; }) == kAllRowsHold);
}

TEST_CASE_TEMPLATE("[Math] round/floor/ceil", T, float, double) {
	const Unary<T> rounded[] = { { 1.5, 2.0 }, { 1.6, 2.0 }, { -1.5, -2.0 }, { -1.1, -1.0 } };
	expect_rows_equal("round", rounded, [](const Unary<T> &row) { return Math::round(row.input); });

	const Unary<T> floored[] = { { 1.5, 1.0 }, { -1.5, -2.0 } };
	expect_rows_equal("floor", floored, [](const Unary<T> &row) { return Math::floor(row.input); });

	const Unary<T> ceiled[] = { { 1.5, 2.0 }, { -1.9, -1.0 } };
	expect_rows_equal("ceil", ceiled, [](const Unary<T> &row) { return Math::ceil(row.input); });
}

TEST_CASE_TEMPLATE("[Math] integer division round up", T, uint32_t, uint64_t, int32_t, int64_t) {
	struct Row {
		T value;
		T divisor;
		T expected;
	};
	constexpr Row rows[] = {
		{ 0, 64, 0 },
		{ 1, 64, 1 },
		{ 63, 64, 1 },
		{ 64, 64, 1 },
		{ 65, 64, 2 },
		{ 65, 1, 65 },
	};
	static_assert(first_failing_row(rows, [](const Row &row) { return Math::division_round_up(row.value, row.divisor) == row.expected; }) == kAllRowsHold);
}

TEST_CASE_TEMPLATE("[Math] integer division round up with negative numbers", T, int32_t, int64_t) {
	struct Row {
		T value;
		T divisor;
		T expected;
	};
	constexpr Row rows[] = {
		{ -1, 64, 0 },
		{ -1, -1, 1 },
		{ -1, 1, -1 },
		{ -1, -2, 1 },
		{ -4, -2, 2 },
	};
	static_assert(first_failing_row(rows, [](const Row &row) { return Math::division_round_up(row.value, row.divisor) == row.expected; }) == kAllRowsHold);
}

TEST_CASE_TEMPLATE("[Math] sin/cos/tan", T, float, double) {
	const Unary<T> sines[] = { { -0.1, -0.0998334166 }, { 0.1, 0.0998334166 }, { 0.5, 0.4794255386 }, { 1.0, 0.8414709848 }, { 1.5, 0.9974949866 }, { 450.0, -0.683283725 } };
	expect_rows_approx("sin", sines, [](const Unary<T> &row) { return Math::sin(row.input); });

	const Unary<T> cosines[] = { { -0.1, 0.9950041653 }, { 0.1, 0.9950041653 }, { 0.5, 0.8775825619 }, { 1.0, 0.5403023059 }, { 1.5, 0.0707372017 }, { 450.0, -0.7301529642 } };
	expect_rows_approx("cos", cosines, [](const Unary<T> &row) { return Math::cos(row.input); });

	const Unary<T> tangents[] = { { -0.1, -0.1003346721 }, { 0.1, 0.1003346721 }, { 0.5, 0.5463024898 }, { 1.0, 1.5574077247 }, { 1.5, 14.1014199472 }, { 450.0, 0.9358090134 } };
	expect_rows_approx("tan", tangents, [](const Unary<T> &row) { return Math::tan(row.input); });
}

TEST_CASE_TEMPLATE("[Math] sinh/cosh/tanh", T, float, double) {
	const Unary<T> sinh_rows[] = { { -0.1, -0.10016675 }, { 0.1, 0.10016675 }, { 0.5, 0.5210953055 }, { 1.0, 1.1752011936 }, { 1.5, 2.1292794551 } };
	expect_rows_approx("sinh", sinh_rows, [](const Unary<T> &row) { return Math::sinh(row.input); });

	const Unary<T> cosh_rows[] = { { -0.1, 1.0050041681 }, { 0.1, 1.0050041681 }, { 0.5, 1.1276259652 }, { 1.0, 1.5430806348 }, { 1.5, 2.3524096152 } };
	expect_rows_approx("cosh", cosh_rows, [](const Unary<T> &row) { return Math::cosh(row.input); });

	const Unary<T> tanh_rows[] = { { -0.1, -0.0996679946 }, { 0.1, 0.0996679946 }, { 0.5, 0.4621171573 }, { 1.0, 0.761594156 }, { 1.5, 0.9051482536 }, { 450.0, 1.0 } };
	expect_rows_approx("tanh", tanh_rows, [](const Unary<T> &row) { return Math::tanh(row.input); });
}

TEST_CASE_TEMPLATE("[Math] asin/acos/atan", T, float, double) {
	// Arguments outside -1 to 1 are clamped.
	const Unary<T> asin_rows[] = { { -0.1, -0.1001674212 }, { 0.1, 0.1001674212 }, { 0.5, 0.5235987756 }, { 1.0, 1.5707963268 }, { 2.0, 1.5707963268 }, { -2.0, -1.5707963268 } };
	expect_rows_approx("asin", asin_rows, [](const Unary<T> &row) { return Math::asin(row.input); });

	const Unary<T> acos_rows[] = { { -0.1, 1.670963748 }, { 0.1, 1.4706289056 }, { 0.5, 1.0471975512 }, { 1.0, 0.0 }, { 2.0, 0.0 }, { -2.0, Math::PI } };
	expect_rows_approx("acos", acos_rows, [](const Unary<T> &row) { return Math::acos(row.input); });

	const Unary<T> atan_rows[] = { { -0.1, -0.0996686525 }, { 0.1, 0.0996686525 }, { 0.5, 0.463647609 }, { 1.0, 0.7853981634 }, { 1.5, 0.9827937232 }, { 450.0, 1.5685741082 } };
	expect_rows_approx("atan", atan_rows, [](const Unary<T> &row) { return Math::atan(row.input); });
}

TEST_CASE_TEMPLATE("[Math] asinh/acosh/atanh", T, float, double) {
	const Unary<T> asinh_rows[] = { { -2.0, -1.4436354751 }, { -0.1, -0.0998340788 }, { 0.1, 0.0998340788 }, { 0.5, 0.481211825 }, { 1.0, 0.881373587 }, { 2.0, 1.4436354751 } };
	expect_rows_approx("asinh", asinh_rows, [](const Unary<T> &row) { return Math::asinh(row.input); });

	// Below 1 the function has no real value, and it gives zero.
	const Unary<T> acosh_rows[] = { { -2.0, 0.0 }, { -0.1, 0.0 }, { 0.1, 0.0 }, { 0.5, 0.0 }, { 1.0, 0.0 }, { 2.0, 1.3169578969 }, { 450.0, 6.8023935287 } };
	expect_rows_approx("acosh", acosh_rows, [](const Unary<T> &row) { return Math::acosh(row.input); });

	const Unary<T> atanh_rows[] = { { -0.1, -0.1003353477 }, { 0.1, 0.1003353477 }, { 0.5, 0.5493061443 } };
	expect_rows_approx("atanh", atanh_rows, [](const Unary<T> &row) { return Math::atanh(row.input); });

	// From 1 upward the result is positive infinity, and from -1 downward it is negative infinity.
	struct Pole {
		T input;
		bool negative;
	};
	const Pole poles[] = { { -2.0, true }, { -1.0, true }, { 1.0, false }, { 1.5, false }, { 450.0, false } };
	for (const Pole &pole : poles) {
		const T result = Math::atanh(pole.input);
		CHECK_MESSAGE(Math::is_inf(result), vformat("atanh(%s) should be infinite.", String::num((double)pole.input)));
		CHECK_MESSAGE((result < (T)0.0) == pole.negative, vformat("atanh(%s) has the wrong sign.", String::num((double)pole.input)));
	}
}

TEST_CASE_TEMPLATE("[Math] sinc/sincn/atan2", T, float, double) {
	const Unary<T> sinc_rows[] = { { -0.1, 0.9983341665 }, { 0.1, 0.9983341665 }, { 0.5, 0.9588510772 }, { 1.0, 0.8414709848 }, { 1.5, 0.6649966577 }, { 450.0, -0.0015184083 } };
	expect_rows_approx("sinc", sinc_rows, [](const Unary<T> &row) { return Math::sinc(row.input); });

	const Unary<T> sincn_rows[] = { { -0.1, 0.9836316431 }, { 0.1, 0.9836316431 }, { 0.5, 0.6366197724 }, { 1.0, 0.0 }, { 1.5, -0.2122065908 }, { 450.0, 0.0 } };
	expect_rows_approx("sincn", sincn_rows, [](const Unary<T> &row) { return Math::sincn(row.input); });

	const Binary<T> atan2_rows[] = { { -0.1, 0.5, -0.1973955598 }, { 0.1, -0.5, 2.9441970937 }, { 0.5, 1.5, 0.3217505544 }, { 1.0, 2.5, 0.3805063771 }, { 1.5, 1.0, 0.9827937232 }, { 450.0, 1.0, 1.5685741082 } };
	expect_rows_approx("atan2", atan2_rows, [](const Binary<T> &row) { return Math::atan2(row.first, row.second); });
}

TEST_CASE_TEMPLATE("[Math] pow/log/log2/exp/sqrt", T, float, double) {
	const Binary<T> pow_rows[] = { { -0.1, 2.0, 0.01 }, { 0.1, 2.5, 0.0031622777 }, { 0.5, 0.5, 0.7071067812 }, { 1.0, 1.0, 1.0 }, { 1.5, -1.0, 0.6666666667 }, { 450.0, -2.0, 0.0000049383 }, { 450.0, 0.0, 1.0 } };
	expect_rows_approx("pow", pow_rows, [](const Binary<T> &row) { return Math::pow(row.first, row.second); });

	const Unary<T> log_rows[] = { { 0.1, -2.302585093 }, { 0.5, -0.6931471806 }, { 1.0, 0.0 }, { 1.5, 0.4054651081 }, { 450.0, 6.1092475828 } };
	expect_rows_approx("log", log_rows, [](const Unary<T> &row) { return Math::log(row.input); });

	const Unary<T> log2_rows[] = { { 0.1, -3.3219280949 }, { 0.5, -1.0 }, { 1.0, 0.0 }, { 1.5, 0.5849625007 }, { 450.0, 8.8137811912 } };
	expect_rows_approx("log2", log2_rows, [](const Unary<T> &row) { return Math::log2(row.input); });

	const Unary<T> exp_rows[] = { { -0.1, 0.904837418 }, { 0.1, 1.1051709181 }, { 0.5, 1.6487212707 }, { 1.0, 2.7182818285 }, { 1.5, 4.4816890703 } };
	expect_rows_approx("exp", exp_rows, [](const Unary<T> &row) { return Math::exp(row.input); });

	const Unary<T> sqrt_rows[] = { { 0.1, 0.316228 }, { 0.5, 0.707107 }, { 1.0, 1.0 }, { 1.5, 1.224745 } };
	expect_rows_approx("sqrt", sqrt_rows, [](const Unary<T> &row) { return Math::sqrt(row.input); });

	CHECK_MESSAGE(Math::is_nan(Math::log((T)-0.1)), "The logarithm of a negative number is not a number.");
	CHECK_MESSAGE(Math::is_nan(Math::log2((T)-0.1)), "The base 2 logarithm of a negative number is not a number.");
	CHECK_MESSAGE(Math::is_nan(Math::sqrt((T)-0.1)), "The square root of a negative number is not a number.");
}

TEST_CASE_TEMPLATE("[Math] is_nan/is_inf/is_finite", T, float, double) {
	struct Row {
		T value;
		bool nan;
		bool infinite;
		bool finite;
	};
	constexpr Row rows[] = {
		{ (T)0.0, false, false, true },
		{ (T)CMP_EPSILON, false, false, true },
		{ (T)Math::INF, false, true, false },
		{ (T)-Math::INF, false, true, false },
		{ (T)Math::NaN, true, false, false },
	};
	static_assert(first_failing_row(rows, [](const Row &row) {
		return Math::is_nan(row.value) == row.nan && Math::is_inf(row.value) == row.infinite && Math::is_finite(row.value) == row.finite;
	}) == kAllRowsHold);
}

TEST_CASE_TEMPLATE("[Math] linear_to_db", T, float, double) {
	const Unary<T> decibels[] = { { 1.0, 0.0 }, { 20.0, 26.0206 } };
	expect_rows_approx("linear_to_db", decibels, [](const Unary<T> &row) { return Math::linear_to_db(row.input); });

	CHECK_MESSAGE(Math::is_inf(Math::linear_to_db((T)0.0)), "Silence is infinitely quiet.");

	const T negative_input = Math::linear_to_db((T)-20.0);
	CHECK_MESSAGE(Math::is_inf(negative_input), "A negative amplitude is treated as silence.");
	CHECK_MESSAGE(negative_input < 0, "Silence is negative infinity.");

	CHECK_MESSAGE(Math::is_nan(Math::linear_to_db((T)Math::NaN)), "NaN stays NaN.");
}

TEST_CASE_TEMPLATE("[Math] db_to_linear", T, float, double) {
	const Unary<T> amplitudes[] = { { 0.0, 1.0 }, { 1.0, 1.122018 }, { 20.0, 10.0 }, { -20.0, 0.1 } };
	expect_rows_approx("db_to_linear", amplitudes, [](const Unary<T> &row) { return Math::db_to_linear(row.input); });
}

TEST_CASE_TEMPLATE("[Math] step_decimals", T, float, double) {
	struct Row {
		T step;
		int expected;
	};
	const Row rows[] = {
		{ -0.5, 1 },
		{ 0, 0 },
		{ 1, 0 },
		{ 0.1, 1 },
		{ 0.01, 2 },
		{ 0.001, 3 },
		{ 0.0001, 4 },
		{ 0.00001, 5 },
		{ 0.000001, 6 },
		{ 0.0000001, 7 },
		{ 0.00000001, 8 },
		{ 0.000000001, 9 },
		// Too many decimals to handle.
		{ 0.0000000001, 0 },
		// A step with more than one significant digit needs all of them.
		{ 0.25, 2 },
		{ 0.33, 2 },
		{ 0.125, 3 },
		{ -2.25, 2 },
		// A step that never ends keeps the size of its first digit.
		{ 0.3333333333333, 1 },
	};
	expect_rows_equal("step_decimals", rows, [](const Row &row) { return Math::step_decimals(row.step); });
}

TEST_CASE_TEMPLATE("[Math] range_step_decimals", T, float, double) {
	struct Row {
		T step;
		int expected;
	};
	const Row rows[] = {
		{ 0.000000001, 9 },
		// Too many decimals to handle.
		{ 0.0000000001, 0 },
		// Zero and negative steps are treated as no step for use by the editor.
		{ 0.0, 16 },
		{ -0.5, 16 },
	};
	expect_rows_equal("range_step_decimals", rows, [](const Row &row) { return Math::range_step_decimals(row.step); });
}

TEST_CASE_TEMPLATE("[Math] is_equal_approx", T, float, double) {
	struct Row {
		T first;
		T second;
		bool expected;
	};
	constexpr T epsilon = (T)CMP_EPSILON;
	constexpr Row rows[] = {
		{ (T)2.0, (T)2.0, true },
		{ (T)2.0, (T)2.0 + epsilon, true },
		{ (T)2.0, (T)2.0 + epsilon + epsilon, false },
		{ (T)-2.0, (T)-2.0, true },
		{ (T)-2.0, (T)-2.0 - epsilon, true },
		{ (T)-2.0, (T)-2.0 - epsilon - epsilon, false },
	};
	static_assert(first_failing_row(rows, [](const Row &row) { return Math::is_equal_approx(row.first, row.second) == row.expected; }) == kAllRowsHold);
}

TEST_CASE_TEMPLATE("[Math] is_zero_approx", T, float, double) {
	struct Row {
		T value;
		bool expected;
	};
	constexpr T epsilon = (T)CMP_EPSILON;
	constexpr Row rows[] = {
		{ (T)0.0, true },
		{ (T)0.0 + epsilon / 2, true },
		{ (T)0.0 + epsilon, false },
		{ (T)-0.0, true },
		{ (T)-0.0 - epsilon / 2, true },
		{ (T)-0.0 - -epsilon, false },
	};
	static_assert(first_failing_row(rows, [](const Row &row) { return Math::is_zero_approx(row.value) == row.expected; }) == kAllRowsHold);
}

TEST_CASE_TEMPLATE("[Math] lerp", T, float, double) {
	struct Row {
		T from;
		T to;
		T weight;
		T expected;
	};
	constexpr Row rows[] = {
		{ 2.0, 5.0, -0.1, 1.7 },
		{ 2.0, 5.0, 0.0, 2.0 },
		{ 2.0, 5.0, 0.1, 2.3 },
		{ 2.0, 5.0, 1.0, 5.0 },
		{ 2.0, 5.0, 2.0, 8.0 },
		{ -2.0, -5.0, -0.1, -1.7 },
		{ -2.0, -5.0, 0.0, -2.0 },
		{ -2.0, -5.0, 0.1, -2.3 },
		{ -2.0, -5.0, 1.0, -5.0 },
		{ -2.0, -5.0, 2.0, -8.0 },
	};
	static_assert(first_failing_row(rows, [](const Row &row) { return Math::is_equal_approx(Math::lerp(row.from, row.to, row.weight), row.expected); }) == kAllRowsHold);
}

TEST_CASE_TEMPLATE("[Math] inverse_lerp", T, float, double) {
	struct Row {
		T from;
		T to;
		T value;
		T expected;
	};
	constexpr Row rows[] = {
		{ 2.0, 5.0, 1.7, -0.1 },
		{ 2.0, 5.0, 2.0, 0.0 },
		{ 2.0, 5.0, 2.3, 0.1 },
		{ 2.0, 5.0, 5.0, 1.0 },
		{ 2.0, 5.0, 8.0, 2.0 },
		{ -2.0, -5.0, -1.7, -0.1 },
		{ -2.0, -5.0, -2.0, 0.0 },
		{ -2.0, -5.0, -2.3, 0.1 },
		{ -2.0, -5.0, -5.0, 1.0 },
		{ -2.0, -5.0, -8.0, 2.0 },
	};
	static_assert(first_failing_row(rows, [](const Row &row) { return Math::is_equal_approx(Math::inverse_lerp(row.from, row.to, row.value), row.expected); }) == kAllRowsHold);
}

TEST_CASE_TEMPLATE("[Math] remap", T, float, double) {
	struct Row {
		T value;
		T from_start;
		T from_end;
		T to_start;
		T to_end;
		T expected;
	};
	// The result is undefined when `from_start == from_end` and varies between compilers, so it is not tested.
	constexpr Row rows[] = {
		{ 50.0, 100.0, 200.0, 0.0, 1000.0, -500.0 },
		{ 100.0, 100.0, 200.0, 0.0, 1000.0, 0.0 },
		{ 200.0, 100.0, 200.0, 0.0, 1000.0, 1000.0 },
		{ 250.0, 100.0, 200.0, 0.0, 1000.0, 1500.0 },
		{ -50.0, -100.0, -200.0, 0.0, 1000.0, -500.0 },
		{ -100.0, -100.0, -200.0, 0.0, 1000.0, 0.0 },
		{ -200.0, -100.0, -200.0, 0.0, 1000.0, 1000.0 },
		{ -250.0, -100.0, -200.0, 0.0, 1000.0, 1500.0 },
		{ -50.0, -100.0, -200.0, 0.0, -1000.0, 500.0 },
		{ -100.0, -100.0, -200.0, 0.0, -1000.0, 0.0 },
		{ -200.0, -100.0, -200.0, 0.0, -1000.0, -1000.0 },
		{ -250.0, -100.0, -200.0, 0.0, -1000.0, -1500.0 },
	};
	static_assert(first_failing_row(rows, [](const Row &row) { return Math::is_equal_approx(Math::remap(row.value, row.from_start, row.from_end, row.to_start, row.to_end), row.expected); }) == kAllRowsHold);
}

TEST_CASE_TEMPLATE("[Math] angle_difference", T, float, double) {
	// The result is the shortest signed turn from the first angle to the second.
	const Binary<T> rows[] = {
		// Whole turns cancel out.
		{ 0.0, Math::TAU, 0.0 },
		{ Math::PI, -Math::PI, 0.0 },
		{ 0.0, 4 * Math::TAU, 0.0 },
		// At exactly half a turn the result is -PI or PI, depending on the start.
		{ 0.0, Math::PI, -Math::PI },
		{ 0.0, -Math::PI, Math::PI },
		{ Math::PI, 0.0, Math::PI },
		{ -Math::PI, 0.0, -Math::PI },
		{ 0.0, 3.0, 3.0 },
		{ 1.0, -2.0, -3.0 },
		{ -1.0, 2.0, 3.0 },
		{ -2.0, -4.5, -2.5 },
		{ 100.0, 102.5, 2.5 },
	};
	expect_rows_approx("angle_difference", rows, [](const Binary<T> &row) { return Math::angle_difference(row.first, row.second); });
}

TEST_CASE("[Math] lerp_angle") {
	struct Row {
		double from;
		double to;
		double weight;
		double expected;
	};
	const Row rows[] = {
		// The path turns whichever way is shorter.
		{ 0.24 * Math::TAU, 0.75 * Math::TAU, 0.5, -0.005 * Math::TAU },
		{ 0.25 * Math::TAU, 0.75 * Math::TAU, 0.5, 0.0 },
		{ 0.26 * Math::TAU, 0.75 * Math::TAU, 0.5, 0.505 * Math::TAU },
		{ -0.25 * Math::TAU, 1.25 * Math::TAU, 0.5, -0.5 * Math::TAU },
		{ 0.72 * Math::TAU, 1.44 * Math::TAU, 0.96, 0.4512 * Math::TAU },
		{ 0.72 * Math::TAU, 1.44 * Math::TAU, 1.04, 0.4288 * Math::TAU },
		// The two angles are the same direction, so the weight changes nothing.
		{ -4 * Math::TAU, 4 * Math::TAU, -1.0, -4.0 * Math::TAU },
		{ -4 * Math::TAU, 4 * Math::TAU, 0.0, -4.0 * Math::TAU },
		{ -4 * Math::TAU, 4 * Math::TAU, 0.5, -4.0 * Math::TAU },
		{ -4 * Math::TAU, 4 * Math::TAU, 1.0, -4.0 * Math::TAU },
		{ -4 * Math::TAU, 4 * Math::TAU, 500.0, -4.0 * Math::TAU },
	};
	expect_rows_approx("lerp_angle", rows, [](const Row &row) { return Math::lerp_angle(row.from, row.to, row.weight); });
}

TEST_CASE_TEMPLATE("[Math] move_toward", T, float, double) {
	struct Row {
		T from;
		T to;
		T delta;
		T expected;
	};
	// A negative delta moves away from the target.
	const Row rows[] = {
		{ 2.0, 5.0, -1.0, 1.0 },
		{ 2.0, 5.0, 2.5, 4.5 },
		{ 2.0, 5.0, 4.0, 5.0 },
		{ -2.0, -5.0, -1.0, -1.0 },
		{ -2.0, -5.0, 2.5, -4.5 },
		{ -2.0, -5.0, 4.0, -5.0 },
	};
	expect_rows_approx("move_toward", rows, [](const Row &row) { return Math::move_toward(row.from, row.to, row.delta); });
}

TEST_CASE_TEMPLATE("[Math] rotate_toward", T, float, double) {
	struct Row {
		T from;
		T to;
		T delta;
		T expected;
	};
	const Row rows[] = {
		// Rotating toward the target.
		{ 0.0, Math::PI * 0.75, 1.5, 1.5 },
		{ -2.0, 1.0, 2.5, 0.5 },
		{ -2.0, Math::PI, Math::PI, -Math::PI },
		{ 1.0, Math::PI, 20.0, Math::PI },
		// Rotating away from the target, by a negative delta.
		{ 0.0, 0.0, -1.5, -1.5 },
		{ 0.0, 0.0, -Math::PI, -Math::PI },
		{ 3.0, Math::PI, -Math::PI, 0.0 },
		{ 2.0, Math::PI, -1.5, 0.5 },
		{ 1.0, 2.0, -0.5, 0.5 },
		{ 2.5, 2.0, -0.5, 3.0 },
		{ -1.0, 1.0, -1.0, -2.0 },
	};
	expect_rows_approx("rotate_toward", rows, [](const Row &row) { return Math::rotate_toward(row.from, row.to, row.delta); });
}

TEST_CASE_TEMPLATE("[Math] smoothstep", T, float, double) {
	// The edges are 0 and 2, and a value outside them is clamped.
	const Unary<T> rows[] = { { -5.0, 0.0 }, { 0.5, 0.15625 }, { 1.0, 0.5 }, { 2.0, 1.0 } };
	expect_rows_approx("smoothstep", rows, [](const Unary<T> &row) { return Math::smoothstep((T)0.0, (T)2.0, row.input); });
}

TEST_CASE("[Math] ease") {
	// The second value is the curve.
	const Binary<double> rows[] = {
		{ 0.1, 1.0, 0.1 },
		{ 0.1, 2.0, 0.01 },
		{ 0.1, 0.5, 0.19 },
		{ 0.1, 0.0, 0.0 },
		{ 0.1, -0.5, 0.2236067977 },
		{ 0.1, -1.0, 0.1 },
		{ 0.1, -2.0, 0.02 },
		// A value below zero eases to zero on every curve.
		{ -1.0, 1.0, 0.0 },
		{ -1.0, 2.0, 0.0 },
		{ -1.0, 0.5, 0.0 },
		{ -1.0, 0.0, 0.0 },
		{ -1.0, -0.5, 0.0 },
		{ -1.0, -1.0, 0.0 },
		{ -1.0, -2.0, 0.0 },
	};
	expect_rows_approx("ease", rows, [](const Binary<double> &row) { return Math::ease(row.first, row.second); });
}

TEST_CASE("[Math] snapped") {
	// The second value is the step size.
	const Binary<double> rows[] = {
		{ 0.5, 0.04, 0.52 },
		{ -0.5, 0.04, -0.48 },
		{ 0.0, 0.04, 0.0 },
		{ 128'000.025, 0.04, 128'000.04 },
		{ 0.5, 400.0, 0.0 },
		{ -0.5, 400.0, 0.0 },
		{ 0.0, 400.0, 0.0 },
		{ 128'000.025, 400.0, 128'000.0 },
		// A step of zero leaves the value as it is.
		{ 0.5, 0.0, 0.5 },
		{ -0.5, 0.0, -0.5 },
		{ 0.0, 0.0, 0.0 },
		{ 128'000.025, 0.0, 128'000.0 },
		{ 0.5, -1.0, 0.0 },
		{ -0.5, -1.0, -1.0 },
		{ 0.0, -1.0, 0.0 },
		{ 128'000.025, -1.0, 128'000.0 },
	};
	expect_rows_approx("snapped", rows, [](const Binary<double> &row) { return Math::snapped(row.first, row.second); });
}

TEST_CASE("[Math] larger_prime") {
	const Unary<uint32_t> rows[] = {
		{ 0, 5 },
		{ 1, 5 },
		{ 2, 5 },
		{ 5, 13 },
		{ 500, 769 },
		{ 1'000'000, 1'572'869 },
		{ 1'000'000'000, 1'610'612'741 },
	};
	expect_rows_equal("larger_prime", rows, [](const Unary<uint32_t> &row) { return Math::larger_prime(row.input); });

	// The next prime is larger than `INT32_MAX` and is not in the built-in prime table.
	MUTE_ERROR_PRINTING;
	CHECK_MESSAGE(Math::larger_prime(2'000'000'000) == 0, "A prime beyond the table gives zero.");
	UNMUTE_ERROR_PRINTING;
}

TEST_CASE_TEMPLATE("[Math] fmod", T, float, double) {
	const Binary<T> rows[] = {
		{ -2.0, 0.3, -0.2 },
		{ 0.0, 0.3, 0.0 },
		{ 2.0, 0.3, 0.2 },
		{ -2.0, -0.3, -0.2 },
		{ 0.0, -0.3, 0.0 },
		{ 2.0, -0.3, 0.2 },
	};
	expect_rows_approx("fmod", rows, [](const Binary<T> &row) { return Math::fmod(row.first, row.second); });
}

TEST_CASE_TEMPLATE("[Math] fposmod", T, float, double) {
	const Binary<T> rows[] = {
		{ -2.0, 0.3, 0.1 },
		{ 0.0, 0.3, 0.0 },
		{ 2.0, 0.3, 0.2 },
		{ -2.0, -0.3, -0.2 },
		{ 0.0, -0.3, 0.0 },
		{ 2.0, -0.3, -0.1 },
	};
	expect_rows_approx("fposmod", rows, [](const Binary<T> &row) { return Math::fposmod(row.first, row.second); });
}

TEST_CASE_TEMPLATE("[Math] fposmodp", T, float, double) {
	const Binary<T> rows[] = {
		{ -2.0, 0.3, 0.1 },
		{ 0.0, 0.3, 0.0 },
		{ 2.0, 0.3, 0.2 },
		{ -2.0, -0.3, -0.5 },
		{ 0.0, -0.3, 0.0 },
		{ 2.0, -0.3, 0.2 },
	};
	expect_rows_approx("fposmodp", rows, [](const Binary<T> &row) { return Math::fposmodp(row.first, row.second); });
}

TEST_CASE("[Math] posmod") {
	const Binary<int> rows[] = {
		{ -20, 3, 1 },
		{ 0, 3, 0 },
		{ 20, 3, 2 },
		{ -20, -3, -2 },
		{ 0, -3, 0 },
		{ 20, -3, -1 },
	};
	expect_rows_equal("posmod", rows, [](const Binary<int> &row) { return Math::posmod(row.first, row.second); });
}

TEST_CASE("[Math] wrapi") {
	struct Row {
		int64_t value;
		int64_t low;
		int64_t high;
		int64_t expected;
	};
	constexpr Row rows[] = {
		{ -30, -20, 160, 150 },
		{ 30, -20, 160, 30 },
		{ 300, -20, 160, 120 },
		{ 300'000'000'000, -20, 160, 120 },
	};
	static_assert(first_failing_row(rows, [](const Row &row) { return Math::wrapi(row.value, row.low, row.high) == row.expected; }) == kAllRowsHold);
}

TEST_CASE_TEMPLATE("[Math] wrapf", T, float, double) {
	struct Row {
		T value;
		T low;
		T high;
		T expected;
	};
	const Row rows[] = {
		{ -30.0, -20.0, 160.0, 150.0 },
		{ 30.0, -2.0, 160.0, 30.0 },
		{ 300.0, -20.0, 160.0, 120.0 },
	};
	expect_rows_approx("wrapf", rows, [](const Row &row) { return Math::wrapf(row.value, row.low, row.high); });
}

TEST_CASE("[Math] wrapf with large values") {
	CHECK(Math::wrapf(300'000'000'000.0, -20.0, 160.0) == doctest::Approx(120.0));
	// A float has too little precision for 300'000'000'000.0, so the float call uses a value 20000 times smaller.
	CHECK(Math::wrapf((float)15'000'000.0, (float)-20.0, (float)160.0) == doctest::Approx(60.0));
}

TEST_CASE_TEMPLATE("[Math] fract", T, float, double) {
	const Unary<T> rows[] = { { 1.0, 0.0 }, { 77.8, 0.8 }, { -10.1, 0.9 } };
	expect_rows_approx("fract", rows, [](const Unary<T> &row) { return Math::fract(row.input); });
}

TEST_CASE_TEMPLATE("[Math] pingpong", T, float, double) {
	// The second value is the length of one way along the path.
	const Binary<T> rows[] = {
		{ 0.0, 0.0, 0.0 },
		{ 1.0, 1.0, 1.0 },
		{ 0.5, 2.0, 0.5 },
		{ 3.5, 2.0, 0.5 },
		{ 11.5, 2.0, 0.5 },
		{ -2.5, 2.0, 1.5 },
	};
	expect_rows_approx("pingpong", rows, [](const Binary<T> &row) { return Math::pingpong(row.first, row.second); });
}

TEST_CASE_TEMPLATE("[Math] deg_to_rad/rad_to_deg", T, float, double) {
	constexpr Unary<T> to_radians[] = { { 180.0, Math::PI }, { -27.0, -0.471239 } };
	static_assert(first_failing_row(to_radians, [](const Unary<T> &row) { return Math::is_equal_approx(Math::deg_to_rad(row.input), row.expected); }) == kAllRowsHold);

	constexpr Unary<T> to_degrees[] = { { Math::PI, 180.0 }, { -1.5, -85.94366927 } };
	static_assert(first_failing_row(to_degrees, [](const Unary<T> &row) { return Math::is_equal_approx(Math::rad_to_deg(row.input), row.expected); }) == kAllRowsHold);
}

TEST_CASE_TEMPLATE("[Math] cubic_interpolate", T, float, double) {
	struct Row {
		T from;
		T to;
		T pre;
		T post;
		T weight;
		T expected;
	};
	constexpr Row rows[] = {
		{ 0.2, 0.8, 0.0, 1.0, 0.0, 0.2 },
		{ 0.2, 0.8, 0.0, 1.0, 0.25, 0.33125 },
		{ 0.2, 0.8, 0.0, 1.0, 0.5, 0.5 },
		{ 0.2, 0.8, 0.0, 1.0, 0.75, 0.66875 },
		{ 0.2, 0.8, 0.0, 1.0, 1.0, 0.8 },
		// A weight outside 0 to 1 extends the curve.
		{ 20.2, 30.1, -100.0, 32.0, -50.0, -6662732.3 },
		{ 20.2, 30.1, -100.0, 32.0, -5.0, -9356.3 },
		{ 20.2, 30.1, -100.0, 32.0, 0.0, 20.2 },
		{ 20.2, 30.1, -100.0, 32.0, 1.0, 30.1 },
		{ 20.2, 30.1, -100.0, 32.0, 4.0, 1853.2 },
	};
	static_assert(first_failing_row(rows, [](const Row &row) { return Math::is_equal_approx(Math::cubic_interpolate(row.from, row.to, row.pre, row.post, row.weight), row.expected); }) == kAllRowsHold);
}

TEST_CASE_TEMPLATE("[Math] cubic_interpolate_angle", T, float, double) {
	const T from = (T)(Math::PI * (1.0 / 6.0));
	const T to = (T)(Math::PI * (5.0 / 6.0));
	const Unary<T> rows[] = {
		{ 0.0, Math::PI * (1.0 / 6.0) },
		{ 0.25, 0.973566 },
		{ 0.5, Math::PI / 2.0 },
		{ 0.75, 2.16803 },
		{ 1.0, Math::PI * (5.0 / 6.0) },
	};
	expect_rows_approx("cubic_interpolate_angle", rows, [&](const Unary<T> &row) { return Math::cubic_interpolate_angle(from, to, (T)0.0, (T)Math::PI, row.input); });
}

TEST_CASE_TEMPLATE("[Math] cubic_interpolate_in_time", T, float, double) {
	constexpr Unary<T> rows[] = {
		{ 0.0, 0.0 },
		{ 0.25, 0.1625 },
		{ 0.5, 0.4 },
		{ 0.75, 0.6375 },
		{ 1.0, 0.8 },
	};
	static_assert(first_failing_row(rows, [](const Unary<T> &row) {
		return Math::is_equal_approx(Math::cubic_interpolate_in_time((T)0.2, (T)0.8, (T)0.0, (T)1.0, row.input, (T)0.5, (T)0.0, (T)1.0), row.expected);
	}) == kAllRowsHold);
}

TEST_CASE_TEMPLATE("[Math] cubic_interpolate_angle_in_time", T, float, double) {
	const T from = (T)(Math::PI * (1.0 / 6.0));
	const T to = (T)(Math::PI * (5.0 / 6.0));
	const Unary<T> rows[] = {
		{ 0.0, 0.0 },
		{ 0.25, 0.494964 },
		{ 0.5, 1.27627 },
		{ 0.75, 2.07394 },
		{ 1.0, Math::PI * (5.0 / 6.0) },
	};
	expect_rows_approx("cubic_interpolate_angle_in_time", rows, [&](const Unary<T> &row) {
		return Math::cubic_interpolate_angle_in_time(from, to, (T)0.0, (T)Math::PI, row.input, (T)0.5, (T)0.0, (T)1.0);
	});
}

TEST_CASE_TEMPLATE("[Math] bezier_interpolate", T, float, double) {
	constexpr Unary<T> rows[] = {
		{ 0.0, 0.0 },
		{ 0.25, 0.2125 },
		{ 0.5, 0.5 },
		{ 0.75, 0.7875 },
		{ 1.0, 1.0 },
	};
	static_assert(first_failing_row(rows, [](const Unary<T> &row) {
		return Math::is_equal_approx(Math::bezier_interpolate((T)0.0, (T)0.2, (T)0.8, (T)1.0, row.input), row.expected);
	}) == kAllRowsHold);
}

TEST_CASE_TEMPLATE("[Math] division_no_overflow/modulo_no_overflow", T, int32_t, int64_t) {
	struct Row {
		T numerator;
		T denominator;
		T quotient;
		T remainder;
	};
	constexpr T lowest = std::numeric_limits<T>::min();
	// The lowest value divided by -1 overflows the quotient. That is undefined behavior, and on x86
	// it traps in the hardware rather than wrapping.
	constexpr Row rows[] = {
		{ lowest, -1, lowest, 0 },
		// Everything else must behave exactly like the built-in operators.
		{ 10, -1, -10, 0 },
		{ -10, -1, 10, 0 },
		{ 7, 2, 3, 1 },
		{ -7, 2, -3, -1 },
	};
	static_assert(first_failing_row(rows, [](const Row &row) {
		return Math::division_no_overflow(row.numerator, row.denominator) == row.quotient && Math::modulo_no_overflow(row.numerator, row.denominator) == row.remainder;
	}) == kAllRowsHold);

	// Operands that are not constants take the run time path rather than being folded.
	T numerator = lowest;
	T denominator = -1;
	CHECK(Math::division_no_overflow(numerator, denominator) == lowest);
	CHECK(Math::modulo_no_overflow(numerator, denominator) == 0);
}

} // namespace TestMathFuncs
