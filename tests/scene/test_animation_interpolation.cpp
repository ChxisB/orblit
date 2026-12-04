/**************************************************************************/
/*  test_animation_interpolation.cpp                                      */
/**************************************************************************/

#include "tests/test_macros.h"

TEST_FORCE_LINK(test_animation_interpolation)

#include "scene/resources/animation.h"

#include <initializer_list>
#include <utility>

namespace TestAnimationInterpolation {

Ref<Animation> make_animation(double in_length, Animation::LoopMode in_loop = Animation::LOOP_NONE) {
	Ref<Animation> anim;
	anim.instantiate();
	anim->set_length(in_length);
	anim->set_loop_mode(in_loop);
	return anim;
}

int add_position_track(const Ref<Animation> &in_anim, Animation::InterpolationType in_interp, std::initializer_list<std::pair<double, Vector3>> in_keys) {
	const int track = in_anim->add_track(Animation::TYPE_POSITION_3D);
	in_anim->track_set_path(track, EntityPath("Body:position"));
	in_anim->track_set_interpolation_type(track, in_interp);
	for (const auto &key : in_keys) {
		in_anim->position_track_insert_key(track, key.first, key.second);
	}
	return track;
}

int add_value_track(const Ref<Animation> &in_anim, Animation::InterpolationType in_interp, std::initializer_list<std::pair<double, Variant>> in_keys) {
	const int track = in_anim->add_track(Animation::TYPE_VALUE);
	in_anim->track_set_path(track, EntityPath("Body:value"));
	in_anim->track_set_interpolation_type(track, in_interp);
	for (const auto &key : in_keys) {
		in_anim->track_insert_key(track, key.first, key.second);
	}
	return track;
}

int add_bezier_track(const Ref<Animation> &in_anim, std::initializer_list<std::pair<double, double>> in_keys) {
	const int track = in_anim->add_track(Animation::TYPE_BEZIER);
	in_anim->track_set_path(track, EntityPath("Body:bezier"));
	for (const auto &key : in_keys) {
		in_anim->bezier_track_insert_key(track, key.first, key.second, Vector2(-0.25, 0), Vector2(0.25, 0));
	}
	return track;
}

TEST_CASE("[Animation][Interpolation] Linear position blends between two keys") {
	Ref<Animation> anim = make_animation(1.0);
	const int track = add_position_track(anim, Animation::INTERPOLATION_LINEAR, { { 0.0, Vector3(0, 0, 0) }, { 1.0, Vector3(2, 4, 6) } });

	CHECK(anim->position_track_interpolate(track, 0.5).is_equal_approx(Vector3(1, 2, 3)));
	CHECK(anim->position_track_interpolate(track, 0.25).is_equal_approx(Vector3(0.5, 1, 1.5)));
	CHECK(anim->position_track_interpolate(track, -1.0).is_equal_approx(Vector3(0, 0, 0)));
	CHECK(anim->position_track_interpolate(track, 5.0).is_equal_approx(Vector3(2, 4, 6)));
}

TEST_CASE("[Animation][Interpolation] A track without usable keys reports unavailable") {
	Ref<Animation> anim = make_animation(3.0);
	const int empty_track = add_position_track(anim, Animation::INTERPOLATION_LINEAR, {});
	Vector3 result(9, 9, 9);
	CHECK(anim->try_position_track_interpolate(empty_track, 1.0, &result) == ERR_UNAVAILABLE);

	// Keys past the animation length do not count, so a track holding only those has no value either.
	const int late_track = add_position_track(anim, Animation::INTERPOLATION_LINEAR, { { 3.5, Vector3(1, 1, 1) }, { 4.0, Vector3(2, 2, 2) } });
	CHECK(anim->try_position_track_interpolate(late_track, 1.0, &result) == ERR_UNAVAILABLE);
}

TEST_CASE("[Animation][Interpolation] One usable key gives a constant value") {
	Ref<Animation> anim = make_animation(3.0);
	const int track = add_position_track(anim, Animation::INTERPOLATION_CUBIC, { { 0.5, Vector3(1, 2, 3) }, { 5.0, Vector3(9, 9, 9) } });

	CHECK(anim->position_track_interpolate(track, 0.0).is_equal_approx(Vector3(1, 2, 3)));
	CHECK(anim->position_track_interpolate(track, 2.0).is_equal_approx(Vector3(1, 2, 3)));
}

TEST_CASE("[Animation][Interpolation] Nearest holds the earlier key, or the later one when going backward") {
	Ref<Animation> anim = make_animation(2.0);
	const int track = add_position_track(anim, Animation::INTERPOLATION_NEAREST, { { 0.0, Vector3(1, 0, 0) }, { 1.0, Vector3(2, 0, 0) } });

	CHECK(anim->position_track_interpolate(track, 0.5).is_equal_approx(Vector3(1, 0, 0)));
	CHECK(anim->position_track_interpolate(track, 0.5, true).is_equal_approx(Vector3(2, 0, 0)));
}

TEST_CASE("[Animation][Interpolation] A key transition shapes the blend") {
	Ref<Animation> anim = make_animation(1.0);
	const int track = add_position_track(anim, Animation::INTERPOLATION_LINEAR, { { 0.0, Vector3(0, 0, 0) }, { 1.0, Vector3(8, 0, 0) } });

	anim->track_set_key_transition(track, 0, 2.0);
	const double eased = Math::ease(0.5, 2.0);
	CHECK(anim->position_track_interpolate(track, 0.5).x == doctest::Approx(8.0 * eased));

	// A transition of zero holds the first key until the second one starts.
	anim->track_set_key_transition(track, 0, 0.0);
	CHECK(anim->position_track_interpolate(track, 0.9).is_equal_approx(Vector3(0, 0, 0)));
}

TEST_CASE("[Animation][Interpolation] Cubic and makima pass through their keys and follow a straight line") {
	const Animation::InterpolationType kinds[] = { Animation::INTERPOLATION_CUBIC, Animation::INTERPOLATION_MAKIMA };
	for (const Animation::InterpolationType kind : kinds) {
		Ref<Animation> anim = make_animation(5.0);
		const int track = add_position_track(anim, kind, { { 0.0, Vector3(0, 0, 0) }, { 1.0, Vector3(2, 0, 0) }, { 2.0, Vector3(4, 0, 0) }, { 3.0, Vector3(6, 0, 0) }, { 4.0, Vector3(8, 0, 0) }, { 5.0, Vector3(10, 0, 0) } });

		for (int key = 0; key < 6; key++) {
			CHECK(anim->position_track_interpolate(track, key).x == doctest::Approx(key * 2.0).epsilon(1e-4));
		}
		CHECK(anim->position_track_interpolate(track, 2.5).x == doctest::Approx(5.0).epsilon(1e-4));
	}
}

TEST_CASE("[Animation][Interpolation] Blend shape tracks blend a float") {
	Ref<Animation> anim = make_animation(1.0);
	const int track = anim->add_track(Animation::TYPE_BLEND_SHAPE);
	anim->track_set_path(track, EntityPath("Body:blend_shapes/smile"));
	anim->blend_shape_track_insert_key(track, 0.0, 0.0f);
	anim->blend_shape_track_insert_key(track, 1.0, 1.0f);

	CHECK(anim->blend_shape_track_interpolate(track, 0.25) == doctest::Approx(0.25f));
}

TEST_CASE("[Animation][Interpolation] Linear angle blends the short way round") {
	Ref<Animation> anim = make_animation(1.0);
	const int track = add_value_track(anim, Animation::INTERPOLATION_LINEAR_ANGLE, { { 0.0, 0.1 }, { 1.0, Math::TAU - 0.1 } });

	const double halfway = anim->value_track_interpolate(track, 0.5);
	CHECK(Math::abs(Math::angle_difference(halfway, 0.0)) < 1e-5);
	// A result a hair below zero wraps to one turn, which a float cannot tell from the double.
	CHECK(halfway >= 0.0);
	CHECK(halfway < Math::TAU + 1e-5);
}

TEST_CASE("[Animation][Interpolation] Cubic and makima angles wrap and stay inside one turn") {
	const Animation::InterpolationType kinds[] = { Animation::INTERPOLATION_CUBIC_ANGLE, Animation::INTERPOLATION_MAKIMA_ANGLE };
	for (const Animation::InterpolationType kind : kinds) {
		Ref<Animation> anim = make_animation(4.0);
		const int track = add_value_track(anim, kind, { { 0.0, 0.5 }, { 1.0, 0.3 }, { 2.0, 0.1 }, { 3.0, Math::TAU - 0.1 }, { 4.0, Math::TAU - 0.3 } });

		const double near_zero = anim->value_track_interpolate(track, 2.5);
		CHECK(near_zero >= 0.0);
		CHECK(near_zero < Math::TAU + 1e-5);
		CHECK(Math::abs(Math::angle_difference(near_zero, 0.0)) < 1e-3);
	}
}

TEST_CASE("[Animation][Interpolation] Whole number keys do not use the angle blend") {
	Ref<Animation> anim = make_animation(1.0);
	const int track = add_value_track(anim, Animation::INTERPOLATION_LINEAR_ANGLE, { { 0.0, 0 }, { 1.0, 10 } });

	const Variant halfway = anim->value_track_interpolate(track, 0.5);
	CHECK(halfway.get_type() == Variant::INT);
	CHECK(int(halfway) == 5);
}

TEST_CASE("[Animation][Interpolation] Value tracks blend vectors and colors") {
	Ref<Animation> anim = make_animation(1.0);
	const int vector_track = add_value_track(anim, Animation::INTERPOLATION_LINEAR, { { 0.0, Vector2(0, 0) }, { 1.0, Vector2(4, 8) } });
	const int color_track = add_value_track(anim, Animation::INTERPOLATION_LINEAR, { { 0.0, Color(0, 0, 0, 1) }, { 1.0, Color(1, 0.5, 0, 1) } });

	CHECK(Vector2(anim->value_track_interpolate(vector_track, 0.5)).is_equal_approx(Vector2(2, 4)));
	CHECK(Color(anim->value_track_interpolate(color_track, 0.5)).is_equal_approx(Color(0.5, 0.25, 0, 1)));
}

TEST_CASE("[Animation][Interpolation] Looping tracks blend across the loop end") {
	Ref<Animation> anim = make_animation(2.0, Animation::LOOP_LINEAR);
	const int track = add_position_track(anim, Animation::INTERPOLATION_LINEAR, { { 0.0, Vector3(0, 0, 0) }, { 1.0, Vector3(10, 0, 0) } });

	anim->track_set_interpolation_loop_wrap(track, true);
	// Past the last key the value heads back to the first key over the rest of the loop.
	CHECK(anim->position_track_interpolate(track, 1.5).x == doctest::Approx(5.0));

	anim->track_set_interpolation_loop_wrap(track, false);
	CHECK(anim->position_track_interpolate(track, 1.5).x == doctest::Approx(10.0));
}

TEST_CASE("[Animation][Makima] Tangent weighs the calmer side more") {
	CHECK(Animation::makima_tangent(0, 0, 0, 0) == doctest::Approx(0.0));
	CHECK(Animation::makima_tangent(2, 2, 2, 2) == doctest::Approx(2.0));
	CHECK(Animation::akima_extrapolate(3.0, 1.0) == doctest::Approx(5.0));
}

TEST_CASE("[Animation][Makima] A straight line stays straight") {
	const double result = Animation::makima_interpolate_in_time(2, 3, 1, 4, 0, 5, 0.5, 1, -1, 2, -2, 3);
	CHECK(result == doctest::Approx(2.5));
	CHECK(Animation::makima_interpolate_in_time(2, 3, 1, 4, 0, 5, 0.0, 1, -1, 2, -2, 3) == doctest::Approx(2.0));
	CHECK(Animation::makima_interpolate_in_time(2, 3, 1, 4, 0, 5, 1.0, 1, -1, 2, -2, 3) == doctest::Approx(3.0));
}

TEST_CASE("[Animation][Makima] Keys at the same time never give a non-finite value") {
	// Every combination of coincident neighbors, with the five flags as bits.
	for (int mask = 0; mask < 32; mask++) {
		const double pre_t = (mask & 2) ? 0.0 : -1.0;
		const double to_t = (mask & 1) ? 0.0 : 1.0;
		const double post_t = (mask & 4) ? to_t : 2.0;
		const double pre_pre_t = (mask & 8) ? pre_t : -2.0;
		const double post_post_t = (mask & 16) ? post_t : 3.0;
		const double result = Animation::makima_interpolate_in_time(2, 3, 1, 4, 0, 5, 0.5, to_t, pre_t, post_t, pre_pre_t, post_post_t);
		CHECK_MESSAGE(Math::is_finite(result), "mask ", mask);
	}
}

TEST_CASE("[Animation][Makima] Vector blends match the number blend on each axis") {
	const Vector3 from(2, 20, -2);
	const Vector3 to(3, 25, -3);
	const Vector3 pre(1, 18, -1);
	const Vector3 post(4, 31, -5);
	const Vector3 pre_pre(0, 17, 0);
	const Vector3 post_post(5, 40, -9);
	const Vector3 blended = Animation::makima_interpolate_in_time(from, to, pre, post, pre_pre, post_post, 0.4, 1, -1, 2, -2, 3);
	for (int axis = 0; axis < 3; axis++) {
		const double expected = Animation::makima_interpolate_in_time(from[axis], to[axis], pre[axis], post[axis], pre_pre[axis], post_post[axis], 0.4, 1, -1, 2, -2, 3);
		CHECK(blended[axis] == doctest::Approx(expected));
	}

	const Vector2 blended2 = Animation::makima_interpolate_in_time(Vector2(from.x, from.y), Vector2(to.x, to.y), Vector2(pre.x, pre.y), Vector2(post.x, post.y), Vector2(pre_pre.x, pre_pre.y), Vector2(post_post.x, post_post.y), 0.4, 1, -1, 2, -2, 3);
	CHECK(blended2.x == doctest::Approx(blended.x));
	CHECK(blended2.y == doctest::Approx(blended.y));
}

TEST_CASE("[Animation][Makima] Rotation blends reach both keys and stay normalized") {
	const Quaternion first(Vector3(0, 1, 0), 0.2);
	const Quaternion second(Vector3(0, 1, 0), 0.6);
	const Quaternion before(Vector3(0, 1, 0), 0.0);
	const Quaternion after(Vector3(0, 1, 0), 0.9);
	const Quaternion pre_before(Vector3(0, 1, 0), -0.2);
	const Quaternion post_after(Vector3(0, 1, 0), 1.2);

	const Quaternion at_start = Animation::spherical_makima_interpolate_in_time(first, second, before, after, pre_before, post_after, 0.0, 1, -1, 2, -2, 3);
	const Quaternion at_end = Animation::spherical_makima_interpolate_in_time(first, second, before, after, pre_before, post_after, 1.0, 1, -1, 2, -2, 3);
	const Quaternion halfway = Animation::spherical_makima_interpolate_in_time(first, second, before, after, pre_before, post_after, 0.5, 1, -1, 2, -2, 3);

	CHECK(at_start.is_equal_approx(first));
	CHECK(at_end.is_equal_approx(second));
	CHECK(halfway.is_normalized());
	// The neighbors are not evenly spaced, so the middle is only somewhere between the keys.
	CHECK(halfway.get_angle() > 0.2);
	CHECK(halfway.get_angle() < 0.6);
}

TEST_CASE("[Animation][Makima] A neighbor stored with the opposite sign gives the same rotation") {
	const Quaternion first(Vector3(1, 0, 0), 0.3);
	const Quaternion second(Vector3(1, 0, 0), 0.7);
	const Quaternion before(Vector3(1, 0, 0), 0.1);
	const Quaternion after(Vector3(1, 0, 0), 0.9);
	const Quaternion plain = Animation::spherical_makima_interpolate_in_time(first, second, before, after, before, after, 0.5, 1, -1, 2, -1, 2);
	const Quaternion flipped = Animation::spherical_makima_interpolate_in_time(first, second, -before, -after, -before, -after, 0.5, 1, -1, 2, -1, 2);
	CHECK(plain.is_equal_approx(flipped));
}

TEST_CASE("[Animation][Bezier] Interpolation follows the curve and holds the end values") {
	Ref<Animation> anim = make_animation(1.0);
	const int track = add_bezier_track(anim, { { 0.0, 0.0 }, { 1.0, 1.0 } });

	CHECK(anim->bezier_track_interpolate(track, 0.0) == doctest::Approx(0.0));
	CHECK(anim->bezier_track_interpolate(track, 0.5) == doctest::Approx(0.5).epsilon(0.01));
	CHECK(anim->bezier_track_interpolate(track, 1.0) == doctest::Approx(1.0));
	CHECK(anim->bezier_track_interpolate(track, -3.0) == doctest::Approx(0.0));
	CHECK(anim->bezier_track_interpolate(track, 9.0) == doctest::Approx(1.0));

	real_t previous = -1.0;
	for (int step = 0; step <= 20; step++) {
		const real_t value = anim->bezier_track_interpolate(track, step / 20.0);
		CHECK(value >= previous);
		previous = value;
	}
}

TEST_CASE("[Animation][Bezier] A track with no keys or one key") {
	Ref<Animation> anim = make_animation(3.0);
	const int empty_track = add_bezier_track(anim, {});
	const int single_track = add_bezier_track(anim, { { 1.0, 4.5 } });
	const int late_track = add_bezier_track(anim, { { 5.0, 2.0 } });

	CHECK(anim->bezier_track_interpolate(empty_track, 1.0) == doctest::Approx(0.0));
	CHECK(anim->bezier_track_interpolate(single_track, 0.0) == doctest::Approx(4.5));
	CHECK(anim->bezier_track_interpolate(single_track, 2.5) == doctest::Approx(4.5));
	CHECK(anim->bezier_track_interpolate(late_track, 1.0) == doctest::Approx(0.0));
}

TEST_CASE("[Animation][Bezier] The default key has flat handles that fit a short animation") {
	Ref<Animation> long_anim = make_animation(3.0);
	const Array long_key = long_anim->make_default_bezier_key(1.5f);
	REQUIRE(long_key.size() == 5);
	CHECK(double(long_key[0]) == doctest::Approx(1.5));
	CHECK(double(long_key[1]) == doctest::Approx(-0.25));
	CHECK(double(long_key[2]) == doctest::Approx(0.0));
	CHECK(double(long_key[3]) == doctest::Approx(0.25));
	CHECK(double(long_key[4]) == doctest::Approx(0.0));

	Ref<Animation> short_anim = make_animation(0.2);
	const Array short_key = short_anim->make_default_bezier_key(0.0f);
	CHECK(double(short_key[1]) == doctest::Approx(-0.1));
	CHECK(double(short_key[3]) == doctest::Approx(0.1));
}

#ifdef TOOLS_ENABLED

struct BezierHandleCase {
	Animation::HandleMode mode;
	Animation::HandleSetMode set_mode;
	float time;
	float prev_time;
	float prev_value;
	float next_time;
	float next_value;
	Vector2 expected_in;
	Vector2 expected_out;
};

TEST_CASE("[Animation][Bezier] Calculated handles") {
	Ref<Animation> anim = make_animation(4.0);
	const Animation::HandleMode linear = Animation::HANDLE_MODE_LINEAR;
	const Animation::HandleMode balanced = Animation::HANDLE_MODE_BALANCED;
	const Animation::HandleMode mirrored = Animation::HANDLE_MODE_MIRRORED;
	const Animation::HandleSetMode reset = Animation::HANDLE_SET_MODE_RESET;
	const Animation::HandleSetMode automatic = Animation::HANDLE_SET_MODE_AUTO;

	const BezierHandleCase cases[] = {
		{ linear, reset, 1, 0, 0, 4, 1, Vector2(0, 0), Vector2(0, 0) },
		{ balanced, reset, 1, 0, 0, 4, 1, Vector2(-1.0 / 3.0, 0), Vector2(1, 0) },
		{ balanced, automatic, 1, 0, 0, 3, 6, Vector2(-1.0 / 6.0, -1.0 / 3.0), Vector2(1.0 / 3.0, 2.0 / 3.0) },
		{ mirrored, reset, 1, 0.5, 0, 3, 1, Vector2(-0.125, 0), Vector2(0.125, 0) },
		{ mirrored, reset, 0, 0, 0, 2, 1, Vector2(-0.5, 0), Vector2(0.5, 0) },
		{ mirrored, reset, 2, 0, 0, 2, 1, Vector2(-0.5, 0), Vector2(0.5, 0) },
		{ mirrored, automatic, 1, 0, 0, 3, 4, Vector2(-0.25, -1), Vector2(0.25, 1) },
	};
	for (const BezierHandleCase &c : cases) {
		Vector2 in_handle(7, 7);
		Vector2 out_handle(8, 8);
		CHECK(anim->bezier_track_calculate_handles(c.time, c.prev_time, c.prev_value, c.next_time, c.next_value, c.mode, c.set_mode, &in_handle, &out_handle));
		CHECK(in_handle.is_equal_approx(c.expected_in));
		CHECK(out_handle.is_equal_approx(c.expected_out));
	}
}

TEST_CASE("[Animation][Bezier] Free handles and unset modes are left alone") {
	Ref<Animation> anim = make_animation(4.0);
	Vector2 in_handle(7, 7);
	Vector2 out_handle(8, 8);

	MUTE_ERROR_PRINTING;
	CHECK_FALSE(anim->bezier_track_calculate_handles(1, 0, 0, 4, 1, Animation::HANDLE_MODE_FREE, Animation::HANDLE_SET_MODE_RESET, &in_handle, &out_handle));
	CHECK_FALSE(anim->bezier_track_calculate_handles(1, 0, 0, 4, 1, Animation::HANDLE_MODE_BALANCED, Animation::HANDLE_SET_MODE_NONE, &in_handle, &out_handle));
	UNMUTE_ERROR_PRINTING;
	CHECK(in_handle == Vector2(7, 7));
	CHECK(out_handle == Vector2(8, 8));

	// The outputs are optional.
	CHECK(anim->bezier_track_calculate_handles(1, 0, 0, 4, 1, Animation::HANDLE_MODE_BALANCED, Animation::HANDLE_SET_MODE_RESET, nullptr, nullptr));
}

TEST_CASE("[Animation][Bezier] Handles by key index reject a bad track or key") {
	Ref<Animation> anim = make_animation(4.0);
	const int track = add_bezier_track(anim, { { 0.5, 0.0 }, { 1.5, 2.0 }, { 2.5, 1.0 } });
	Vector2 in_handle;
	Vector2 out_handle;

	MUTE_ERROR_PRINTING;
	CHECK_FALSE(anim->bezier_track_calculate_handles(track, 3, Animation::HANDLE_MODE_BALANCED, Animation::HANDLE_SET_MODE_RESET, &in_handle, &out_handle));
	CHECK_FALSE(anim->bezier_track_calculate_handles(track, -1, Animation::HANDLE_MODE_BALANCED, Animation::HANDLE_SET_MODE_RESET, &in_handle, &out_handle));
	CHECK_FALSE(anim->bezier_track_calculate_handles(9, 0, Animation::HANDLE_MODE_BALANCED, Animation::HANDLE_SET_MODE_RESET, &in_handle, &out_handle));
	UNMUTE_ERROR_PRINTING;

	CHECK(anim->bezier_track_calculate_handles(track, 1, Animation::HANDLE_MODE_BALANCED, Animation::HANDLE_SET_MODE_RESET, &in_handle, &out_handle));
	CHECK(in_handle.is_equal_approx(Vector2(-1.0 / 3.0, 0)));
	CHECK(out_handle.is_equal_approx(Vector2(1.0 / 3.0, 0)));
}

#endif // TOOLS_ENABLED

TEST_CASE("[Animation][Find] Finding a key by time") {
	Ref<Animation> anim = make_animation(2.0);
	const int track = add_position_track(anim, Animation::INTERPOLATION_LINEAR, { { 0.0, Vector3() }, { 1.0, Vector3() }, { 2.0, Vector3() } });

	CHECK(anim->track_find_key(track, 1.4) == 1);
	CHECK(anim->track_find_key(track, 1.4, Animation::FIND_MODE_NEAREST, false, true) == 2);
	CHECK(anim->track_find_key(track, -0.5) == -1);
	CHECK(anim->track_find_key(track, 5.0) == 2);

	CHECK(anim->track_find_key(track, 1.0, Animation::FIND_MODE_EXACT) == 1);
	CHECK(anim->track_find_key(track, 1.4, Animation::FIND_MODE_EXACT) == -1);
	CHECK(anim->track_find_key(track, 1.0000001, Animation::FIND_MODE_APPROX) == 1);
	CHECK(anim->track_find_key(track, 1.4, Animation::FIND_MODE_APPROX) == -1);
}

TEST_CASE("[Animation][Find] A track without keys finds nothing") {
	Ref<Animation> anim = make_animation(2.0);
	const int track = add_position_track(anim, Animation::INTERPOLATION_LINEAR, {});
	CHECK(anim->track_find_key(track, 1.0) == -1);
	CHECK(anim->track_find_key(track, 1.0, Animation::FIND_MODE_EXACT, true) == -1);
}

TEST_CASE("[Animation][Find] The limit option rejects a near miss outside the animation") {
	Ref<Animation> anim = make_animation(2.0);
	const int track = add_position_track(anim, Animation::INTERPOLATION_LINEAR, { { 0.0, Vector3() }, { 1.0, Vector3() }, { 5.0, Vector3() } });

	CHECK(anim->track_find_key(track, 6.0) == 2);
	MUTE_ERROR_PRINTING;
	CHECK(anim->track_find_key(track, 6.0, Animation::FIND_MODE_NEAREST, true) == -1);
	UNMUTE_ERROR_PRINTING;
	CHECK(anim->track_find_key(track, 1.2, Animation::FIND_MODE_NEAREST, true) == 1);
	// A time that hits a key exactly is returned before the limit applies.
	CHECK(anim->track_find_key(track, 5.0, Animation::FIND_MODE_NEAREST, true) == 2);
}

TEST_CASE("[Animation][Markers] Markers stay sorted by time") {
	Ref<Animation> anim = make_animation(4.0);
	anim->add_marker("b", 2.0);
	anim->add_marker("a", 1.0);
	anim->add_marker("c", 3.0);

	const PackedStringArray names = anim->get_marker_names();
	REQUIRE(names.size() == 3);
	CHECK(names[0] == "a");
	CHECK(names[1] == "b");
	CHECK(names[2] == "c");
	CHECK(anim->get_marker_time("b") == doctest::Approx(2.0));
	CHECK(anim->get_marker_color("b") == Color(1, 1, 1));
	CHECK(anim->has_marker("c"));
	CHECK_FALSE(anim->has_marker("d"));
}

TEST_CASE("[Animation][Markers] Looking up markers around a time") {
	Ref<Animation> anim = make_animation(4.0);
	anim->add_marker("a", 1.0);
	anim->add_marker("b", 2.0);
	anim->add_marker("c", 3.0);

	CHECK(anim->get_marker_at_time(2.0) == StringName("b"));
	CHECK(anim->get_marker_at_time(2.0000001) == StringName("b"));
	CHECK(anim->get_marker_at_time(2.5) == StringName());

	CHECK(anim->get_next_marker(0.0) == StringName("a"));
	CHECK(anim->get_next_marker(1.0) == StringName("b"));
	CHECK(anim->get_next_marker(1.5) == StringName("b"));
	CHECK(anim->get_next_marker(3.0) == StringName());

	CHECK(anim->get_prev_marker(0.5) == StringName());
	CHECK(anim->get_prev_marker(1.0) == StringName("a"));
	CHECK(anim->get_prev_marker(2.5) == StringName("b"));
	CHECK(anim->get_prev_marker(9.0) == StringName("c"));
}

TEST_CASE("[Animation][Markers] A new marker at a used time replaces the old one") {
	Ref<Animation> anim = make_animation(4.0);
	anim->add_marker("old", 1.0);
	anim->set_marker_color("old", Color(1, 0, 0));
	anim->add_marker("new", 1.0);

	CHECK_FALSE(anim->has_marker("old"));
	CHECK(anim->has_marker("new"));
	CHECK(anim->get_marker_at_time(1.0) == StringName("new"));
	CHECK(anim->get_marker_names().size() == 1);
	CHECK(anim->get_marker_color("new") == Color(1, 1, 1));
}

TEST_CASE("[Animation][Markers] Removing markers") {
	Ref<Animation> anim = make_animation(4.0);
	anim->add_marker("a", 1.0);
	anim->add_marker("b", 2.0);

	MUTE_ERROR_PRINTING;
	anim->remove_marker("missing");
	UNMUTE_ERROR_PRINTING;
	CHECK(anim->get_marker_names().size() == 2);

	anim->remove_marker("a");
	CHECK_FALSE(anim->has_marker("a"));
	CHECK(anim->get_marker_names().size() == 1);
	CHECK(anim->get_next_marker(0.0) == StringName("b"));

	anim->remove_marker("b");
	CHECK(anim->get_marker_names().is_empty());
	CHECK(anim->get_next_marker(0.0) == StringName());
	CHECK(anim->get_prev_marker(5.0) == StringName());
	CHECK(anim->get_marker_at_time(1.0) == StringName());
}

TEST_CASE("[Animation][Capture] Capture tracks set the flag and clear resets it") {
	Ref<Animation> anim = make_animation(1.0);
	CHECK_FALSE(anim->is_capture_included());

	const int track = add_value_track(anim, Animation::INTERPOLATION_LINEAR, { { 0.0, 0.0 } });
	anim->value_track_set_update_mode(track, Animation::UPDATE_CAPTURE);
	CHECK(anim->is_capture_included());

	anim->value_track_set_update_mode(track, Animation::UPDATE_CONTINUOUS);
	CHECK_FALSE(anim->is_capture_included());

	anim->value_track_set_update_mode(track, Animation::UPDATE_CAPTURE);
	anim->clear();
	CHECK_FALSE(anim->is_capture_included());
	CHECK(anim->get_track_count() == 0);
}

TEST_CASE("[Animation][Capture] Removing the capture track resets the flag") {
	Ref<Animation> anim = make_animation(1.0);
	const int plain = add_value_track(anim, Animation::INTERPOLATION_LINEAR, { { 0.0, 0.0 } });
	const int capture = add_value_track(anim, Animation::INTERPOLATION_LINEAR, { { 0.0, 0.0 } });
	anim->value_track_set_update_mode(capture, Animation::UPDATE_CAPTURE);
	CHECK(anim->is_capture_included());

	anim->remove_track(plain);
	CHECK(anim->is_capture_included());
	anim->remove_track(0);
	CHECK_FALSE(anim->is_capture_included());
}

TEST_CASE("[Animation][Clear] Clear returns the animation to its defaults") {
	Ref<Animation> anim = make_animation(7.0, Animation::LOOP_PINGPONG);
	add_position_track(anim, Animation::INTERPOLATION_LINEAR, { { 0.0, Vector3() }, { 1.0, Vector3(1, 1, 1) } });

	anim->clear();
	CHECK(anim->get_track_count() == 0);
	CHECK(anim->get_length() == doctest::Approx(1.0));
	CHECK(anim->get_loop_mode() == Animation::LOOP_NONE);
}

} // namespace TestAnimationInterpolation
