/**************************************************************************/
/*  test_quaternion.cpp                                                   */
/**************************************************************************/

#include "tests/test_macros.h"

TEST_FORCE_LINK(test_quaternion)

#include "core/math/math_defs.h"
#include "core/math/math_funcs.h"
#include "core/math/quaternion.h"
#include "core/math/vector3.h"

namespace TestQuaternion {

// Compares the four components one by one so a failure names the component and prints both numbers.
void expect_components(const Quaternion &in_actual, const Quaternion &in_expected, const char *in_label) {
	for (int i = 0; i < 4; i++) {
		CHECK_MESSAGE(in_actual[i] == doctest::Approx(in_expected[i]), vformat("%s, component %d: got %s, expected %s.", in_label, i, in_actual[i], in_expected[i]));
	}
}

Vector3 degrees_to_radians(const Vector3 &in_degrees) {
	return Vector3(Math::deg_to_rad(in_degrees.x), Math::deg_to_rad(in_degrees.y), Math::deg_to_rad(in_degrees.z));
}

// Builds the YXZ rotation from three single axis rotations. Roll applies first, then pitch, then yaw.
Quaternion compose_yxz(const Vector3 &in_euler) {
	const Quaternion yaw = Quaternion::from_euler(Vector3(0, in_euler.y, 0));
	const Quaternion pitch = Quaternion::from_euler(Vector3(in_euler.x, 0, 0));
	const Quaternion roll = Quaternion::from_euler(Vector3(0, 0, in_euler.z));
	return yaw * pitch * roll;
}

TEST_CASE("[Quaternion] The default quaternion is the identity") {
	constexpr Quaternion q{};

	for (int i = 0; i < 4; i++) {
		CHECK_MESSAGE(q[i] == (i == 3 ? 1.0 : 0.0), vformat("Component %d of the identity.", i));
	}
}

TEST_CASE("[Quaternion] Built from x, y, z and w") {
	// These values come from real use elsewhere. They are valid up to rounding.
	constexpr Quaternion q(0.2391, 0.099, 0.3696, 0.8924);

	expect_components(q, Quaternion(0.2391, 0.099, 0.3696, 0.8924), "x, y, z, w");
}

TEST_CASE("[Quaternion] Built from an axis and an angle") {
	struct Row {
		Vector3 axis;
		double degrees;
		Quaternion expected;
		const char *label;
	};

	// The vector part is axis * sin(angle / 2) and w is cos(angle / 2).
	const Row rows[] = {
		{ Vector3(1, 0, 0), 120, Quaternion(0.866025, 0, 0, 0.5), "120 degrees about X" },
		{ Vector3(0, 1, 0), 30, Quaternion(0, 0.258819, 0, 0.965926), "30 degrees about Y" },
		{ Vector3(0, 0, 1), 60, Quaternion(0, 0, 0.5, 0.866025), "60 degrees about Z" },
		// The tilted axis is hard to picture, so its numbers come from an online calculator.
		{ Vector3(1, 2, 0.5).normalized(), 35, Quaternion(0.131239, 0.262478, 0.0656194, 0.953717), "35 degrees about a tilted axis" },
	};
	for (const Row &row : rows) {
		expect_components(Quaternion(row.axis, Math::deg_to_rad(row.degrees)), row.expected, row.label);
	}
}

TEST_CASE("[Quaternion] Copy keeps every component") {
	const Quaternion source(Vector3(1, 2, 0.5).normalized(), Math::deg_to_rad(35.0));
	const Quaternion copy(source);

	expect_components(copy, Quaternion(0.131239, 0.262478, 0.0656194, 0.953717), "copy");
}

TEST_CASE("[Quaternion] Euler angles about a single axis") {
	struct Row {
		Vector3 euler_degrees;
		Quaternion expected;
		const char *label;
	};

	const Row rows[] = {
		{ Vector3(0, 45, 0), Quaternion(0, 0.382684, 0, 0.923879), "yaw of 45 degrees" },
		{ Vector3(30, 0, 0), Quaternion(0.258819, 0, 0, 0.965926), "pitch of 30 degrees" },
		{ Vector3(0, 0, 10), Quaternion(0, 0, 0.0871558, 0.996195), "roll of 10 degrees" },
	};
	for (const Row &row : rows) {
		expect_components(Quaternion::from_euler(degrees_to_radians(row.euler_degrees)), row.expected, row.label);
	}
}

TEST_CASE("[Quaternion] Euler angles apply as roll, then pitch, then yaw") {
	const Vector3 euler = degrees_to_radians(Vector3(30, 45, 10));
	const Quaternion composed = compose_yxz(euler);
	const Quaternion built = Quaternion::from_euler(euler);

	expect_components(built, composed, "from_euler against the single axis product");
	CHECK(built.is_equal_approx(composed));
	CHECK(built.get_euler().is_equal_approx(euler));
	CHECK(composed.get_euler().is_equal_approx(euler));
}

TEST_CASE("[Quaternion] A basis built from Euler angles gives the same quaternion") {
	const Vector3 euler = degrees_to_radians(Vector3(30, 45, 10));

	CHECK(Quaternion(Basis::from_euler(euler)).is_equal_approx(Quaternion::from_euler(euler)));
}

TEST_CASE("[Quaternion] Built from a rotation matrix") {
	const Vector3 euler = degrees_to_radians(Vector3(31.41, -49.16, 12.34));
	// The matrix columns and the quaternion come from an online rotation calculator.
	constexpr Vector3 column_x(0.554579, 0.182395, 0.811896);
	constexpr Vector3 column_y(-0.524925, 0.833742, 0.171256);
	constexpr Vector3 column_z(-0.645675, -0.521159, 0.558119);
	constexpr Quaternion reference(0.201691, -0.424572, 0.206033, 0.85826);

	const Quaternion composed = compose_yxz(euler);
	const Quaternion from_euler = Quaternion::from_euler(euler);
	CHECK(reference.is_equal_approx(composed));
	CHECK(composed.is_equal_approx(from_euler));

	// Basis has no constructor from three columns, so the matrix is made from the same Euler angles.
	const Basis basis = Basis::from_euler(euler);
	const Quaternion q(basis);
	CHECK(basis.get_column(0).is_equal_approx(column_x));
	CHECK(basis.get_column(1).is_equal_approx(column_y));
	CHECK(basis.get_column(2).is_equal_approx(column_z));

	CHECK(q.is_equal_approx(reference));
	CHECK_FALSE(q.inverse().is_equal_approx(reference));
	CHECK(q.is_equal_approx(composed));
	CHECK(q.is_equal_approx(from_euler));
	expect_components(q, reference, "from the matrix");
}

TEST_CASE("[Quaternion] The shortest arc between opposite directions turns one into the other") {
	struct Pair {
		Vector3 from;
		Vector3 to;
		const char *label;
	};

	const Vector3 left(-1, 0, 0);
	const Vector3 right(1, 0, 0);
	const Pair pairs[] = {
		{ left, right, "left to right" },
		{ right, left, "right to left" },
		{ Vector3(0, 1, 0), Vector3(0, -1, 0), "up to down" },
		{ Vector3(0, -1, 0), Vector3(0, 1, 0), "down to up" },
		{ Vector3(0, 0, -1), Vector3(0, 0, 1), "forward to back" },
		{ Vector3(0, 0, 1), Vector3(0, 0, -1), "back to forward" },
	};
	for (const Pair &pair : pairs) {
		CHECK_MESSAGE(Quaternion(pair.from, pair.to).xform(pair.from).is_equal_approx(pair.to), vformat("Arc from %s.", pair.label));
	}

	// Opposite vectors that do not lie on an axis.
	const Vector3 diagonal = Vector3(1.2, 2.3, 4.5).normalized();
	const Quaternion tilted(diagonal, -diagonal);
	CHECK(tilted.xform(-diagonal).is_equal_approx(diagonal));
	CHECK(tilted.xform(diagonal).is_equal_approx(-diagonal));

	// Swapping the ends must reverse the turn, so the two arcs are inverses.
	CHECK(Quaternion(left, right).is_equal_approx(Quaternion(right, left).inverse()));

	CHECK_MESSAGE(Quaternion(diagonal, diagonal).is_equal_approx(Quaternion()), "Equal vectors need no rotation.");
}

TEST_CASE("[Quaternion] Euler angles survive a round trip in every order") {
	const Vector3 euler = degrees_to_radians(Vector3(30, 45, 10));

	for (int i = 0; i < 6; i++) {
		const EulerOrder order = (EulerOrder)i;
		const Basis basis = Basis::from_euler(euler, order);
		const Vector3 from_quaternion = Quaternion(basis).get_euler(order);
		CHECK_MESSAGE(from_quaternion.is_equal_approx(euler), vformat("Order %d should return the original angles.", i));
		CHECK_MESSAGE(from_quaternion.is_equal_approx(basis.get_euler(order)), vformat("Order %d should match Basis::get_euler.", i));
	}
}

TEST_CASE("[Quaternion] Product from a textbook") {
	// The example is on page 108 of "Quaternions and Rotation Sequences" by Jack Kuipers.
	constexpr Quaternion p(1.0, -2.0, 1.0, 3.0);
	constexpr Quaternion q(-1.0, 2.0, 3.0, 2.0);
	constexpr Quaternion product = p * q;

	expect_components(product, Quaternion(-9, -2, 11, 8), "p * q");
}

TEST_CASE("[Quaternion] Product of rotations about different axes") {
	const Quaternion yaw = Quaternion::from_euler(Vector3(0, Math::deg_to_rad(45.0), 0));
	const Quaternion pitch = Quaternion::from_euler(Vector3(Math::deg_to_rad(30.0), 0, 0));
	const Quaternion roll = Quaternion::from_euler(Vector3(0, 0, Math::deg_to_rad(10.0)));

	// Reference data for the ZYX dynamic axes order exists online. The engine itself uses YXZ.
	const Quaternion yaw_pitch = yaw * pitch;
	expect_components(yaw_pitch, Quaternion(0.239118, 0.369644, -0.099046, 0.892399), "yaw * pitch");
	expect_components(roll * yaw_pitch, Quaternion(0.205991, 0.389078, -0.0208912, 0.897636), "roll * yaw * pitch");
}

TEST_CASE("[Quaternion] Rotating the unit vectors") {
	struct Row {
		Vector3 axis;
		double degrees;
		Vector3 images[3];
		const char *label;
	};

	const Vector3 unit_axes[3] = { Vector3(1, 0, 0), Vector3(0, 1, 0), Vector3(0, 0, 1) };
	const Row rows[] = {
		{ Vector3(1, 0, 0), 120, { Vector3(1, 0, 0), Vector3(0, -0.5, 0.866025), Vector3(0, -0.866025, -0.5) }, "120 degrees about X" },
		{ Vector3(0, 1, 0), 30, { Vector3(0.866025, 0, -0.5), Vector3(0, 1, 0), Vector3(0.5, 0, 0.866025) }, "30 degrees about Y" },
		{ Vector3(0, 0, 1), 60, { Vector3(0.5, 0.866025, 0), Vector3(-0.866025, 0.5, 0), Vector3(0, 0, 1) }, "60 degrees about Z" },
	};
	for (const Row &row : rows) {
		const Quaternion q(row.axis, Math::deg_to_rad(row.degrees));
		for (int i = 0; i < 3; i++) {
			const Vector3 moved = q.xform(unit_axes[i]);
			CHECK_MESSAGE(moved.is_equal_approx(row.images[i]), vformat("%s, unit vector %d: got %s.", row.label, i, String(moved)));
			CHECK_MESSAGE(moved.length_squared() == doctest::Approx(1.0), vformat("%s, unit vector %d keeps its length.", row.label, i));
		}
	}
}

TEST_CASE("[Quaternion] Rotating an arbitrary vector matches the basis") {
	const Basis basis = Basis::from_euler(degrees_to_radians(Vector3(31.41, -49.16, 12.34)));
	const Quaternion q(basis);
	constexpr Vector3 point(3, 4, 5);
	const Vector3 rotated = q.xform(point);

	CHECK(rotated.length_squared() == doctest::Approx(point.length_squared()));
	CHECK(rotated.is_equal_approx(basis.xform(point)));
}

TEST_CASE("[Quaternion] A quaternion is finite only when every component is") {
	// Bit i of the code turns component i into NaN, so only code 0 stays finite.
	for (int code = 0; code < 16; code++) {
		real_t components[4];
		for (int i = 0; i < 4; i++) {
			components[i] = ((code >> i) & 1) ? Math::NaN : (real_t)i;
		}
		const Quaternion q(components[0], components[1], components[2], components[3]);
		CHECK_MESSAGE(q.is_finite() == (code == 0), vformat("NaN mask %d.", code));
	}
}

} // namespace TestQuaternion
