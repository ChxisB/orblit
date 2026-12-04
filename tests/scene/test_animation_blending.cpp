/**************************************************************************/
/*  test_animation_blending.cpp                                           */
/**************************************************************************/

#include "tests/test_macros.h"

TEST_FORCE_LINK(test_animation_blending)

#include "scene/resources/animation.h"

namespace TestAnimationBlending {

double as_double(const Variant &in_value) {
	return in_value.operator double();
}

Array floats(std::initializer_list<double> in_values) {
	Array result;
	for (const double value : in_values) {
		result.push_back(value);
	}
	return result;
}

TEST_CASE("[Animation][Blending] Add and subtract numbers and shapes") {
	CHECK(as_double(Animation::add_variant(1.5, 2.0)) == doctest::Approx(3.5));
	CHECK(as_double(Animation::subtract_variant(3.5, 2.0)) == doctest::Approx(1.5));

	const Variant sum = Animation::add_variant(3, 4);
	CHECK(sum.get_type() == Variant::INT);
	CHECK(int(sum) == 7);

	CHECK(Animation::add_variant(Vector2(1, 2), Vector2(3, 4)).operator Vector2() == Vector2(4, 6));
	CHECK(Animation::add_variant(Rect2(1, 2, 3, 4), Rect2(1, 1, 1, 1)).operator Rect2() == Rect2(2, 3, 4, 5));
	CHECK(Animation::subtract_variant(Rect2(2, 3, 4, 5), Rect2(1, 1, 1, 1)).operator Rect2() == Rect2(1, 2, 3, 4));

	const Quaternion turn(Vector3(0, 1, 0), Math::PI / 3);
	CHECK(Animation::subtract_variant(turn, turn).operator Quaternion().is_equal_approx(Quaternion()));
}

TEST_CASE("[Animation][Blending] Mixed int and float keys blend as floats") {
	const Variant sum = Animation::add_variant(1, 2.5);
	CHECK(sum.get_type() == Variant::FLOAT);
	CHECK(as_double(sum) == doctest::Approx(3.5));
	CHECK(as_double(Animation::subtract_variant(5, 1.5)) == doctest::Approx(3.5));

	// Other mixed types cannot blend, so the first key wins.
	CHECK(Animation::add_variant(Vector2(1, 1), 3).operator Vector2() == Vector2(1, 1));
}

TEST_CASE("[Animation][Blending] Bool and string keys in add and subtract") {
	CHECK(Animation::add_variant(false, true).operator bool());
	CHECK(!Animation::subtract_variant(false, true).operator bool());
	CHECK(Animation::add_variant(String("a"), String("b")).operator String() == "b");
	CHECK(Animation::subtract_variant(String("a"), String("b")).operator String() == "a");
}

TEST_CASE("[Animation][Blending] Blend adds a weighted delta") {
	CHECK(as_double(Animation::blend_variant(1.0, 4.0, 0.5f)) == doctest::Approx(3.0));

	const Variant ints = Animation::blend_variant(10, 4, 0.5f);
	CHECK(ints.get_type() == Variant::INT);
	CHECK(int(ints) == 12);

	CHECK(Animation::blend_variant(Vector2(1, 1), Vector2(2, 4), 0.5f).operator Vector2() == Vector2(2, 3));
	CHECK(Animation::blend_variant(Rect2(0, 0, 2, 2), Rect2(2, 2, 2, 2), 0.5f).operator Rect2() == Rect2(1, 1, 3, 3));

	CHECK(Animation::blend_variant(false, true, 1.0f).operator bool());
	CHECK(!Animation::blend_variant(false, true, 0.25f).operator bool());
}

TEST_CASE("[Animation][Blending] Interpolate numbers and shapes") {
	CHECK(as_double(Animation::interpolate_variant(10.0, 20.0, 0.25f)) == doctest::Approx(12.5));

	const Variant rounded = Animation::interpolate_variant(0, 10, 0.26f);
	CHECK(rounded.get_type() == Variant::INT);
	CHECK(int(rounded) == 3);

	CHECK(Animation::interpolate_variant(Vector2i(0, 0), Vector2i(10, 20), 0.5f).operator Vector2i() == Vector2i(5, 10));
	CHECK(Animation::interpolate_variant(false, true, 0.6f).operator bool());
	CHECK(Animation::interpolate_variant(Color(0, 0, 0, 1), Color(1, 1, 1, 1), 0.5f).operator Color().is_equal_approx(Color(0.5, 0.5, 0.5, 1)));

	const Quaternion quarter_turn(Vector3(0, 1, 0), Math::PI / 2);
	const Quaternion half_way = Animation::interpolate_variant(Quaternion(), quarter_turn, 0.5f);
	CHECK(half_way.is_equal_approx(Quaternion(Vector3(0, 1, 0), Math::PI / 4)));

	const Plane plane = Animation::interpolate_variant(Plane(Vector3(0, 1, 0), 2), Plane(Vector3(0, 1, 0), 4), 0.5f);
	CHECK(plane.d == doctest::Approx(3.0));
}

TEST_CASE("[Animation][Blending] Types without a blend snap to the nearest key") {
	PackedByteArray first;
	first.push_back(1);
	PackedByteArray second;
	second.push_back(2);
	CHECK(Animation::interpolate_variant(first, second, 0.4f).operator PackedByteArray()[0] == 1);
	CHECK(Animation::interpolate_variant(first, second, 0.6f).operator PackedByteArray()[0] == 2);
}

TEST_CASE("[Animation][Blending] Arrays of different length use the last element of the shorter one") {
	const Array longer_first = floats({ 1, 2, 3 });
	const Array shorter = floats({ 10, 20 });

	Array result = Animation::interpolate_variant(longer_first, shorter, 0.5f);
	REQUIRE(result.size() == 3);
	CHECK(as_double(result[0]) == doctest::Approx(5.5));
	CHECK(as_double(result[1]) == doctest::Approx(11.0));
	CHECK(as_double(result[2]) == doctest::Approx(11.5));

	// A weight of one leaves only the elements the target has.
	CHECK(Array(Animation::interpolate_variant(longer_first, shorter, 1.0f)).size() == 2);

	// Snapping keeps the extra element of the longer array unchanged.
	result = Animation::interpolate_variant(longer_first, shorter, 0.5f, true);
	REQUIRE(result.size() == 3);
	CHECK(as_double(result[2]) == doctest::Approx(3.0));

	const Array longer_second = floats({ 10, 20, 30 });
	const Array shorter_first = floats({ 1, 2 });
	CHECK(Array(Animation::interpolate_variant(shorter_first, longer_second, 0.0f)).size() == 2);
	result = Animation::interpolate_variant(shorter_first, longer_second, 0.5f);
	REQUIRE(result.size() == 3);
	CHECK(as_double(result[2]) == doctest::Approx(16.0));
}

TEST_CASE("[Animation][Blending] An empty array blends against zero") {
	const Array result = Animation::interpolate_variant(Array(), floats({ 4, 6 }), 0.5f);
	REQUIRE(result.size() == 2);
	CHECK(as_double(result[0]) == doctest::Approx(2.0));
	CHECK(as_double(result[1]) == doctest::Approx(3.0));

	CHECK(Array(Animation::add_variant(Array(), Array())).is_empty());
}

TEST_CASE("[Animation][Blending] Add and subtract arrays element by element") {
	const Array sum = Animation::add_variant(floats({ 1, 2, 3 }), floats({ 10, 20 }));
	REQUIRE(sum.size() == 3);
	CHECK(as_double(sum[0]) == doctest::Approx(11.0));
	CHECK(as_double(sum[1]) == doctest::Approx(22.0));
	CHECK(as_double(sum[2]) == doctest::Approx(23.0));

	const Array difference = Animation::subtract_variant(floats({ 10, 20 }), floats({ 1, 2, 3 }));
	REQUIRE(difference.size() == 3);
	CHECK(as_double(difference[2]) == doctest::Approx(17.0));
}

TEST_CASE("[Animation][Blending] Strings blend as character codes") {
	CHECK(Animation::interpolate_variant(String("aaaa"), String("cccc"), 0.5f).operator String() == "bbbb");
	CHECK(Animation::interpolate_variant(String("ab"), String("abcd"), 0.5f).operator String() == "abc");

	const Variant name = Animation::interpolate_variant(StringName("aa"), StringName("cc"), 0.5f);
	CHECK(name.get_type() == Variant::STRING_NAME);
	CHECK(name.operator String() == "bb");
}

TEST_CASE("[Animation][Blending] Cubic and makima follow a straight line through straight keys") {
	CHECK(as_double(Animation::cubic_interpolate_in_time_variant(0.0, 1.0, 2.0, 3.0, 0.5f, -1, 1, 2)) == doctest::Approx(1.5));
	CHECK(as_double(Animation::cubic_interpolate_in_time_variant(0.0, 1.0, 2.0, 3.0, 0.0f, -1, 1, 2)) == doctest::Approx(1.0));
	CHECK(as_double(Animation::makima_interpolate_in_time_variant(0.0, 1.0, 2.0, 3.0, 4.0, 5.0, 0.5f, -2, -1, 1, 2, 3)) == doctest::Approx(2.5));

	const Variant ints = Animation::cubic_interpolate_in_time_variant(0, 10, 20, 30, 0.5f, -1, 1, 2);
	CHECK(ints.get_type() == Variant::INT);
	CHECK(int(ints) == 15);

	const Vector3 point = Animation::cubic_interpolate_in_time_variant(Vector3(), Vector3(1, 2, 3), Vector3(2, 4, 6), Vector3(3, 6, 9), 0.5f, -1, 1, 2).operator Vector3();
	CHECK(point.is_equal_approx(Vector3(1.5, 3, 4.5)));

	CHECK(Animation::cubic_interpolate_in_time_variant(String("a"), String("aaaa"), String("cccc"), String("c"), 0.5f, -1, 1, 2).operator String() == "bbbb");
}

TEST_CASE("[Animation][Blending] Cubic arrays pad their neighbors with the last element") {
	const Array result = Animation::cubic_interpolate_in_time_variant(floats({ 0, 0 }), floats({ 1, 1 }), floats({ 2, 2, 2 }), floats({ 3, 3 }), 0.5f, -1, 1, 2);
	REQUIRE(result.size() == 3);
	for (int i = 0; i < 3; i++) {
		CHECK(as_double(result[i]) == doctest::Approx(1.5));
	}
}

TEST_CASE("[Animation][Blending] Casting between whole numbers and floats") {
	CHECK(Animation::cast_to_blendwise(Vector2i(1, 2)).operator Vector2() == Vector2(1, 2));
	CHECK(Animation::cast_to_blendwise(true).get_type() == Variant::FLOAT);
	CHECK(Animation::cast_from_blendwise(Vector2(1.4, 2.6), Variant::VECTOR2I).operator Vector2i() == Vector2i(1, 3));
	CHECK(Animation::cast_from_blendwise(0.5, Variant::BOOL).operator bool());

	PackedFloat32Array decimals;
	decimals.push_back(1.4f);
	decimals.push_back(2.6f);
	decimals.push_back(-0.6f);
	const PackedInt32Array rounded = Animation::cast_from_blendwise(decimals, Variant::PACKED_INT32_ARRAY).operator PackedInt32Array();
	REQUIRE(rounded.size() == 3);
	CHECK(rounded[0] == 1);
	CHECK(rounded[1] == 3);
	CHECK(rounded[2] == -1);
}

TEST_CASE("[Animation][Blending] Strings convert to character codes and back") {
	const PackedFloat32Array codes = Animation::string_to_array(String("Hi")).operator PackedFloat32Array();
	REQUIRE(codes.size() == 2);
	CHECK(codes[0] == 72.0f);
	CHECK(codes[1] == 105.0f);
	CHECK(Animation::array_to_string(codes).operator String() == "Hi");

	// Codes that are not characters turn into spaces.
	PackedFloat32Array invalid;
	invalid.push_back(0.0f);
	invalid.push_back(55296.0f);
	invalid.push_back(1114112.0f);
	CHECK(Animation::array_to_string(invalid).operator String() == "   ");

	CHECK(Animation::string_to_array(5).get_type() == Variant::INT);
	CHECK(Animation::array_to_string(5).get_type() == Variant::INT);
}

TEST_CASE("[Animation][Blending] Type checks for tracks") {
	CHECK(Animation::needs_type_cast(1, 2.0));
	CHECK(Animation::needs_type_cast(1.0, 2));
	CHECK(!Animation::needs_type_cast(1, 2));
	CHECK(!Animation::needs_type_cast(1, String("x")));

	CHECK(Animation::is_variant_interpolatable(1));
	CHECK(Animation::is_variant_interpolatable(String("x")));
	CHECK(Animation::is_variant_interpolatable(PackedFloat32Array()));
	CHECK(!Animation::is_variant_interpolatable(Variant()));
	CHECK(!Animation::is_variant_interpolatable(PackedByteArray()));

	Variant end = 3;
	CHECK(Animation::validate_type_match(1.0, end));
	CHECK(end.get_type() == Variant::FLOAT);
	end = 2.0;
	CHECK(Animation::validate_type_match(1, end));
	CHECK(end.get_type() == Variant::INT);
	end = String("x");
	MUTE_ERROR_PRINTING;
	CHECK(!Animation::validate_type_match(1.0, end));
	UNMUTE_ERROR_PRINTING;
}

TEST_CASE("[Animation][Blending] Rotation relative to a rest angle") {
	CHECK(Animation::interpolate_via_rest(0.0, Math::PI / 2, 0.5, 0.0) == doctest::Approx(Math::PI / 4));

	// Crossing the zero angle keeps the short way round.
	CHECK(Animation::interpolate_via_rest(Math::deg_to_rad(350.0), Math::deg_to_rad(10.0), 0.5, 0.0) == doctest::Approx(Math::deg_to_rad(355.0)));
	CHECK(Animation::interpolate_via_rest(Math::deg_to_rad(350.0), Math::deg_to_rad(10.0), 0.0, 0.0) == doctest::Approx(Math::deg_to_rad(350.0)));

	const Quaternion quarter_turn(Vector3(0, 1, 0), Math::PI / 2);
	const Quaternion half_way = Animation::interpolate_via_rest(Quaternion(), quarter_turn, 0.5, Quaternion());
	CHECK(half_way.is_equal_approx(Quaternion(Vector3(0, 1, 0), Math::PI / 4)));
}

} // namespace TestAnimationBlending
