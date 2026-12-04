/**************************************************************************/
/*  test_basis.cpp                                                        */
/**************************************************************************/

#include "tests/test_macros.h"

TEST_FORCE_LINK(test_basis)

#include "core/math/basis.h"

namespace TestBasis {

Vector3 to_radians(const Vector3 &in_degrees) {
	return Vector3(Math::deg_to_rad(in_degrees.x), Math::deg_to_rad(in_degrees.y), Math::deg_to_rad(in_degrees.z));
}

// Checks each column of the basis against the matching column of the identity.
void expect_identity(const Basis &in_basis, const String &in_context) {
	for (int column = 0; column < 3; column++) {
		Vector3 expected;
		expected[column] = 1;
		const Vector3 actual = in_basis.get_column(column);
		CHECK_MESSAGE((actual - expected).length() <= 0.001, vformat("%s: column %d is %s, expected %s.", in_context, column, String(actual), String(expected)));
	}
}

// One rotation has several valid euler triples, so the euler read back from a basis may differ from the one
// that built it. What must hold is that a basis rebuilt from the read back euler is the same rotation.
void expect_euler_round_trip(const Vector3 &in_degrees, EulerOrder in_order, const char *in_order_name) {
	const Basis original = Basis::from_euler(to_radians(in_degrees), in_order);
	const Basis rebuilt = Basis::from_euler(original.get_euler(in_order), in_order);
	const String context = vformat("order %s, rotation %s", in_order_name, String(in_degrees));
	expect_identity(original.inverse() * rebuilt, context);

	// Reading the same rotation back through the XYZ order must also describe it.
	const Basis through_xyz = Basis::from_euler(original.get_euler(EulerOrder::XYZ), EulerOrder::XYZ);
	expect_identity(original.inverse() * through_xyz, context + " read back as XYZ");
}

TEST_CASE("[Basis] Euler conversions survive a round trip") {
	struct Order {
		EulerOrder order;
		const char *name;
	};
	const Order orders[] = {
		{ EulerOrder::XYZ, "XYZ" },
		{ EulerOrder::XZY, "XZY" },
		{ EulerOrder::YZX, "YZX" },
		{ EulerOrder::YXZ, "YXZ" },
		{ EulerOrder::ZXY, "ZXY" },
		{ EulerOrder::ZYX, "ZYX" },
	};

	// Quarter turns and full turns hit the gimbal lock cases, and 89.9 degrees sits just before them.
	const Vector3 angles_in_degrees[] = {
		Vector3(0, 0, 0),
		Vector3(0.5, 0.5, 0.5),
		Vector3(-0.5, -0.5, -0.5),
		Vector3(40, 40, 40),
		Vector3(-40, -40, -40),
		Vector3(0, 0, -90),
		Vector3(0, -90, 0),
		Vector3(-90, 0, 0),
		Vector3(0, 0, 90),
		Vector3(0, 90, 0),
		Vector3(90, 0, 0),
		Vector3(0, 0, -30),
		Vector3(0, -30, 0),
		Vector3(-30, 0, 0),
		Vector3(0, 0, 30),
		Vector3(0, 30, 0),
		Vector3(30, 0, 0),
		Vector3(0.5, 50, 20),
		Vector3(-0.5, -50, -20),
		Vector3(0.5, 0, 90),
		Vector3(0.5, 0, -90),
		Vector3(360, 360, 360),
		Vector3(-360, -360, -360),
		Vector3(-90, 60, -90),
		Vector3(90, 60, -90),
		Vector3(90, -60, -90),
		Vector3(-90, -60, -90),
		Vector3(-90, 60, 90),
		Vector3(90, 60, 90),
		Vector3(90, -60, 90),
		Vector3(-90, -60, 90),
		Vector3(60, 90, -40),
		Vector3(60, -90, -40),
		Vector3(-60, -90, -40),
		Vector3(-60, 90, 40),
		Vector3(60, 90, 40),
		Vector3(60, -90, 40),
		Vector3(-60, -90, 40),
		Vector3(-90, 90, -90),
		Vector3(90, 90, -90),
		Vector3(90, -90, -90),
		Vector3(-90, -90, -90),
		Vector3(-90, 90, 90),
		Vector3(90, 90, 90),
		Vector3(90, -90, 90),
		Vector3(20, 150, 30),
		Vector3(20, -150, 30),
		Vector3(-120, -150, 30),
		Vector3(-120, -150, -130),
		Vector3(120, -150, -130),
		Vector3(120, 150, -130),
		Vector3(120, 150, 130),
		Vector3(89.9, 0, 0),
		Vector3(-89.9, 0, 0),
		Vector3(0, 89.9, 0),
		Vector3(0, -89.9, 0),
		Vector3(0, 0, 89.9),
		Vector3(0, 0, -89.9),
	};

	for (const Order &order : orders) {
		for (const Vector3 &angles : angles_in_degrees) {
			expect_euler_round_trip(angles, order.order, order.name);
		}
	}
}

TEST_CASE("[Basis] Axis and angle of a rotation") {
	Vector3 axis;
	real_t angle;
	const real_t pi = (real_t)Math::PI;

	// A rotation of zero has no axis, so only the angle can be checked.
	Basis(1, 0, 0, 0, 1, 0, 0, 0, 1).get_axis_angle(axis, angle);
	CHECK_MESSAGE(angle == 0, "The identity rotates by zero.");

	// Half a turn is a singularity where the axis cannot be read from the antisymmetric part.
	Basis(-1, 0, 0, 0, 1, 0, 0, 0, -1).get_axis_angle(axis, angle);
	CHECK_MESSAGE(angle == doctest::Approx(pi), "A half turn about Y rotates by pi.");

	struct Row {
		const char *label;
		Basis basis;
		real_t angle;
		Vector3 axis;
	};
	const real_t thirty_degrees = Math::deg_to_rad((real_t)30.0);
	const float cos30 = Math::cos(thirty_degrees);
	const Row rows[] = {
		{ "30 degrees about +Z", Basis(cos30, -0.5, 0, 0.5, cos30, 0, 0, 0, 1), thirty_degrees, Vector3(0, 0, 1) },
		// Turning the other way is the same angle about the reversed axis.
		{ "30 degrees about -Z", Basis(cos30, 0.5, 0, -0.5, cos30, 0, 0, 0, 1), thirty_degrees, Vector3(0, 0, -1) },
		{ "90 degrees about X", Basis(1, 0, 0, 0, 0, -1, 0, 1, 0), pi / 2, Vector3(1, 0, 0) },
		{ "90 degrees about Y", Basis(0, 0, 1, 0, 1, 0, -1, 0, 0), pi / 2, Vector3(0, 1, 0) },
		{ "90 degrees about Z", Basis(0, -1, 0, 1, 0, 0, 0, 0, 1), pi / 2, Vector3(0, 0, 1) },
	};
	for (const Row &row : rows) {
		row.basis.get_axis_angle(axis, angle);
		CHECK_MESSAGE(angle == doctest::Approx(row.angle), vformat("Angle of %s is %s.", row.label, rtos(angle)));
		CHECK_MESSAGE(axis == row.axis, vformat("Axis of %s is %s.", row.label, String(axis)));
	}
}

TEST_CASE("[Basis] Axis and angle of nearly degenerate rotations") {
	Vector3 axis;
	real_t angle;

	// A tiny rotation must report a small angle and not collapse to zero. With floats, about 0.001 rad is the smallest angle this basis can express.
	Basis(1, 0, 0, 0, 0.9999995, -0.001, 0, 1, 0.9999995).get_axis_angle(axis, angle);
	CHECK_MESSAGE(angle == doctest::Approx(0.001).epsilon(0.0001), "A tiny rotation keeps a small angle.");

	// Rounding can push the trace slightly past 3, which used to make the angle NaN.
	Basis(1.00000024, 0, 0.000100001693, 0, 1, 0, -0.000100009143, 0, 1.00000024).get_axis_angle(axis, angle);
	CHECK_MESSAGE(!Math::is_nan(angle), "A trace just above 3 must still give a number.");
}

TEST_CASE("[Basis] One infinite column makes the basis non finite") {
	constexpr Vector3 finite(0, 1, 2);
	constexpr Vector3 not_a_number(Math::NaN, Math::NaN, Math::NaN);

	// Each bit of the mask replaces one column with the bad vector. Only mask 0 keeps every column finite.
	for (int mask = 0; mask < 8; mask++) {
		const Basis basis(mask & 1 ? not_a_number : finite, mask & 2 ? not_a_number : finite, mask & 4 ? not_a_number : finite);
		CHECK_MESSAGE(basis.is_finite() == (mask == 0), vformat("Bad column mask %d.", mask));
	}
}

TEST_CASE("[Basis] Shape predicates") {
	struct Row {
		const char *name;
		Basis basis;
		bool conformal; // All axes scaled by the same amount and perpendicular to each other.
		bool orthogonal; // All axes perpendicular to each other.
		bool orthonormal; // Perpendicular axes of length 1.
		bool rotation; // Orthonormal and not mirrored.
	};

	const Row rows[] = {
		{ "identity", Basis(), true, true, true, true },
		{ "rotation only", Basis::from_euler(Vector3(1.2, 3.4, 5.6)), true, true, true, true },
		{ "flip only", Basis::from_scale(Vector3(-1, -1, -1)), true, true, true, false },
		{ "uniform scale", Basis::from_scale(Vector3(1.2, 1.2, 1.2)), true, true, false, false },
		{ "non uniform scale", Basis::from_scale(Vector3(1.2, 3.4, 5.6)), false, true, false, false },
		{ "squeeze", Basis(Vector3(2, 0, 0), Vector3(0, 0.5, 0), Vector3(0, 0, 1)), false, true, false, false },
		{ "flip, rotation and uniform scale", Basis(Vector3(3, 4, 0), Vector3(4, -3, 0), Vector3(0, 0, 5)), true, true, false, false },
		{ "X axis skewed 45 degrees", Basis(Vector3(Math::SQRT12, Math::SQRT12, 0), Vector3(0, 1, 0), Vector3(0, 0, 1)), false, false, false, false },
		// Zero vectors are perpendicular to everything and a scale of zero is uniform, but their length is not 1.
		{ "all zeroes", Basis(0, 0, 0, 0, 0, 0, 0, 0, 0), true, true, false, false },
	};

	for (const Row &row : rows) {
		CHECK_MESSAGE(row.basis.is_conformal() == row.conformal, vformat("is_conformal of %s should be %s.", row.name, row.conformal ? "true" : "false"));
		CHECK_MESSAGE(row.basis.is_orthogonal() == row.orthogonal, vformat("is_orthogonal of %s should be %s.", row.name, row.orthogonal ? "true" : "false"));
		CHECK_MESSAGE(row.basis.is_orthonormal() == row.orthonormal, vformat("is_orthonormal of %s should be %s.", row.name, row.orthonormal ? "true" : "false"));
		CHECK_MESSAGE(row.basis.is_rotation() == row.rotation, vformat("is_rotation of %s should be %s.", row.name, row.rotation ? "true" : "false"));
	}
}

} // namespace TestBasis
