/**************************************************************************/
/*  test_animation_optimization.cpp                                       */
/**************************************************************************/

#include "tests/test_macros.h"

TEST_FORCE_LINK(test_animation_optimization)

#include "scene/resources/animation.h"

#include <initializer_list>
#include <utility>

namespace TestAnimationOptimization {

Ref<Animation> make_animation() {
	Ref<Animation> anim;
	anim.instantiate();
	anim->set_length(100.0);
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
	in_anim->track_set_path(track, EntityPath("Lamp:energy"));
	in_anim->track_set_interpolation_type(track, in_interp);
	for (const auto &key : in_keys) {
		in_anim->track_insert_key(track, key.first, key.second);
	}
	return track;
}

TEST_CASE("[Animation][Optimize] A key on the straight line between its neighbors is dropped") {
	Ref<Animation> anim = make_animation();
	const int track = add_position_track(anim, Animation::INTERPOLATION_LINEAR, { { 0.0, Vector3(0, 0, 0) }, { 1.0, Vector3(1, 0, 0) }, { 2.0, Vector3(2, 0, 0) } });

	anim->optimize();
	REQUIRE(anim->track_get_key_count(track) == 2);
	CHECK(anim->track_get_key_time(track, 0) == doctest::Approx(0.0));
	CHECK(anim->track_get_key_time(track, 1) == doctest::Approx(2.0));
}

TEST_CASE("[Animation][Optimize] A corner is kept") {
	Ref<Animation> anim = make_animation();
	const int track = add_position_track(anim, Animation::INTERPOLATION_LINEAR, { { 0.0, Vector3(0, 0, 0) }, { 1.0, Vector3(1, 0, 0) }, { 2.0, Vector3(1, 1, 0) } });

	anim->optimize();
	CHECK(anim->track_get_key_count(track) == 3);
}

TEST_CASE("[Animation][Optimize] A change of speed is kept unless the velocity error allows it") {
	Ref<Animation> strict = make_animation();
	const int strict_track = add_position_track(strict, Animation::INTERPOLATION_LINEAR, { { 0.0, Vector3(0, 0, 0) }, { 1.0, Vector3(1, 0, 0) }, { 2.0, Vector3(5, 0, 0) } });
	strict->optimize();
	CHECK(strict->track_get_key_count(strict_track) == 3);

	Ref<Animation> loose = make_animation();
	const int loose_track = add_position_track(loose, Animation::INTERPOLATION_LINEAR, { { 0.0, Vector3(0, 0, 0) }, { 1.0, Vector3(1, 0, 0) }, { 2.0, Vector3(5, 0, 0) } });
	loose->optimize(0.8);
	CHECK(loose->track_get_key_count(loose_track) == 2);
}

TEST_CASE("[Animation][Optimize] A bend within the angular error is dropped") {
	const Vector3 bent(2, 0.05, 0);
	Ref<Animation> strict = make_animation();
	const int strict_track = add_position_track(strict, Animation::INTERPOLATION_LINEAR, { { 0.0, Vector3(0, 0, 0) }, { 1.0, Vector3(1, 0, 0) }, { 2.0, bent } });
	strict->optimize(0.01, 0.0001);
	CHECK(strict->track_get_key_count(strict_track) == 3);

	Ref<Animation> loose = make_animation();
	const int loose_track = add_position_track(loose, Animation::INTERPOLATION_LINEAR, { { 0.0, Vector3(0, 0, 0) }, { 1.0, Vector3(1, 0, 0) }, { 2.0, bent } });
	loose->optimize(0.1, 0.01);
	CHECK(loose->track_get_key_count(loose_track) == 2);
}

TEST_CASE("[Animation][Optimize] A long straight run keeps only its two ends") {
	Ref<Animation> anim = make_animation();
	anim->set_length(30000.0);
	const int track = anim->add_track(Animation::TYPE_POSITION_3D);
	for (int i = 0; i < 20000; i++) {
		anim->position_track_insert_key(track, i, Vector3(i * 0.5, i * 0.25, 0));
	}

	anim->optimize();
	REQUIRE(anim->track_get_key_count(track) == 2);
	CHECK(anim->track_get_key_time(track, 0) == doctest::Approx(0.0));
	CHECK(anim->track_get_key_time(track, 1) == doctest::Approx(19999.0));
}

TEST_CASE("[Animation][Optimize] Keys that never change collapse to one key") {
	Ref<Animation> anim = make_animation();
	const int track = add_position_track(anim, Animation::INTERPOLATION_LINEAR, { { 0.0, Vector3(1, 1, 1) }, { 1.0, Vector3(1, 1, 1) }, { 2.0, Vector3(1, 1, 1) } });

	anim->optimize();
	REQUIRE(anim->track_get_key_count(track) == 1);
	CHECK(anim->track_get_key_time(track, 0) == doctest::Approx(0.0));
}

TEST_CASE("[Animation][Optimize] A track of fewer than three keys is left alone unless both keys match") {
	Ref<Animation> anim = make_animation();
	const int single = add_position_track(anim, Animation::INTERPOLATION_LINEAR, { { 0.0, Vector3(1, 2, 3) } });
	const int apart = add_position_track(anim, Animation::INTERPOLATION_LINEAR, { { 0.0, Vector3(0, 0, 0) }, { 1.0, Vector3(5, 5, 5) } });
	const int equal = add_position_track(anim, Animation::INTERPOLATION_LINEAR, { { 0.0, Vector3(5, 5, 5) }, { 1.0, Vector3(5, 5, 5) } });

	anim->optimize();
	CHECK(anim->track_get_key_count(single) == 1);
	CHECK(anim->track_get_key_count(apart) == 2);
	CHECK(anim->track_get_key_count(equal) == 1);
}

TEST_CASE("[Animation][Optimize] The precision decides which differences count") {
	Ref<Animation> coarse = make_animation();
	const int coarse_track = add_value_track(coarse, Animation::INTERPOLATION_LINEAR, { { 0.0, 1.0 }, { 1.0, 1.0004 }, { 2.0, 1.0008 } });
	coarse->optimize(0.01, 0.01, 3);
	CHECK(coarse->track_get_key_count(coarse_track) == 1);

	Ref<Animation> fine = make_animation();
	const int fine_track = add_value_track(fine, Animation::INTERPOLATION_LINEAR, { { 0.0, 1.0 }, { 1.0, 1.0004 }, { 2.0, 1.0008 } });
	fine->optimize(0.01, 0.01, 5);
	CHECK(fine->track_get_key_count(fine_track) == 2);
}

TEST_CASE("[Animation][Optimize] A nearest track keeps the keys that change the value") {
	Ref<Animation> anim = make_animation();
	const int stepped = add_position_track(anim, Animation::INTERPOLATION_NEAREST, { { 0.0, Vector3(0, 0, 0) }, { 1.0, Vector3(1, 0, 0) }, { 2.0, Vector3(2, 0, 0) } });
	const int held = add_position_track(anim, Animation::INTERPOLATION_NEAREST, { { 0.0, Vector3(3, 3, 3) }, { 1.0, Vector3(3, 3, 3) }, { 2.0, Vector3(3, 3, 3) } });

	anim->optimize();
	CHECK(anim->track_get_key_count(stepped) == 3);
	CHECK(anim->track_get_key_count(held) == 1);
}

TEST_CASE("[Animation][Optimize] A curve cannot be rebuilt from its ends, so cubic and makima tracks are left alone") {
	const Animation::InterpolationType curved[] = { Animation::INTERPOLATION_CUBIC, Animation::INTERPOLATION_MAKIMA, Animation::INTERPOLATION_CUBIC_ANGLE, Animation::INTERPOLATION_MAKIMA_ANGLE };
	for (const Animation::InterpolationType kind : curved) {
		CAPTURE(int(kind));
		Ref<Animation> anim = make_animation();
		const int track = add_position_track(anim, kind, { { 0.0, Vector3(0, 0, 0) }, { 1.0, Vector3(1, 0, 0) }, { 2.0, Vector3(2, 0, 0) } });
		anim->optimize();
		CHECK(anim->track_get_key_count(track) == 3);
	}
}

TEST_CASE("[Animation][Optimize] Scale and blend shape tracks drop redundant keys too") {
	Ref<Animation> anim = make_animation();
	const int scale = anim->add_track(Animation::TYPE_SCALE_3D);
	const int blend = anim->add_track(Animation::TYPE_BLEND_SHAPE);
	for (int i = 0; i < 4; i++) {
		anim->scale_track_insert_key(scale, i, Vector3(1, 1, 1) * (1.0 + i));
		anim->blend_shape_track_insert_key(blend, i, 0.1f * i);
	}
	anim->blend_shape_track_insert_key(blend, 4.0, 0.0f);

	anim->optimize();
	CHECK(anim->track_get_key_count(scale) == 2);
	// The blend shape rises and then falls, so the peak stays.
	REQUIRE(anim->track_get_key_count(blend) == 3);
	CHECK(anim->track_get_key_time(blend, 1) == doctest::Approx(3.0));
}

TEST_CASE("[Animation][Optimize] A rotation at a steady speed loses its middle keys") {
	Ref<Animation> anim = make_animation();
	const int track = anim->add_track(Animation::TYPE_ROTATION_3D);
	for (int i = 0; i < 5; i++) {
		anim->rotation_track_insert_key(track, i, Quaternion(Vector3(0, 1, 0), 0.2 * i));
	}

	anim->optimize();
	REQUIRE(anim->track_get_key_count(track) == 2);
	CHECK(anim->track_get_key_time(track, 1) == doctest::Approx(4.0));
}

TEST_CASE("[Animation][Optimize] A rotation that changes axis keeps its middle key") {
	Ref<Animation> anim = make_animation();
	const int track = anim->add_track(Animation::TYPE_ROTATION_3D);
	anim->rotation_track_insert_key(track, 0.0, Quaternion());
	anim->rotation_track_insert_key(track, 1.0, Quaternion(Vector3(0, 1, 0), 0.5));
	anim->rotation_track_insert_key(track, 2.0, Quaternion(Vector3(1, 0, 0), 1.0));

	anim->optimize();
	CHECK(anim->track_get_key_count(track) == 3);
}

TEST_CASE("[Animation][Optimize] A rotation that speeds up keeps its middle key") {
	Ref<Animation> anim = make_animation();
	const int track = anim->add_track(Animation::TYPE_ROTATION_3D);
	anim->rotation_track_insert_key(track, 0.0, Quaternion());
	anim->rotation_track_insert_key(track, 1.0, Quaternion(Vector3(0, 1, 0), 0.1));
	anim->rotation_track_insert_key(track, 2.0, Quaternion(Vector3(0, 1, 0), 0.9));

	anim->optimize();
	CHECK(anim->track_get_key_count(track) == 3);
}

TEST_CASE("[Animation][Optimize] Value tracks follow the type of their first key") {
	Ref<Animation> anim = make_animation();
	const int number = add_value_track(anim, Animation::INTERPOLATION_LINEAR, { { 0.0, 0.0 }, { 1.0, 1.0 }, { 2.0, 2.0 } });
	const int turning = add_value_track(anim, Animation::INTERPOLATION_LINEAR, { { 0.0, 0.0 }, { 1.0, 1.0 }, { 2.0, 0.0 } });
	const int flat = add_value_track(anim, Animation::INTERPOLATION_LINEAR, { { 0.0, Vector2(0, 0) }, { 1.0, Vector2(1, 1) }, { 2.0, Vector2(2, 2) } });
	const int space = add_value_track(anim, Animation::INTERPOLATION_LINEAR, { { 0.0, Vector3(0, 0, 0) }, { 1.0, Vector3(0, 1, 0) }, { 2.0, Vector3(0, 2, 0) } });
	const int text = add_value_track(anim, Animation::INTERPOLATION_LINEAR, { { 0.0, "a" }, { 1.0, "b" }, { 2.0, "c" } });

	anim->optimize();
	CHECK(anim->track_get_key_count(number) == 2);
	CHECK(anim->track_get_key_count(turning) == 3);
	CHECK(anim->track_get_key_count(flat) == 2);
	CHECK(anim->track_get_key_count(space) == 2);
	// Values with no distance are never compared.
	CHECK(anim->track_get_key_count(text) == 3);
}

TEST_CASE("[Animation][Optimize] An angle track treats a full turn as no movement") {
	Ref<Animation> angle = make_animation();
	const int wrapped = add_value_track(angle, Animation::INTERPOLATION_LINEAR_ANGLE, { { 0.0, 0.0 }, { 1.0, float(Math::TAU) } });
	angle->optimize();
	CHECK(angle->track_get_key_count(wrapped) == 1);

	Ref<Animation> plain = make_animation();
	const int far_apart = add_value_track(plain, Animation::INTERPOLATION_LINEAR, { { 0.0, 0.0 }, { 1.0, float(Math::TAU) } });
	plain->optimize();
	CHECK(plain->track_get_key_count(far_apart) == 2);
}

TEST_CASE("[Animation][Optimize] An angle track drops keys that keep turning at one speed") {
	Ref<Animation> anim = make_animation();
	const int track = add_value_track(anim, Animation::INTERPOLATION_LINEAR_ANGLE, { { 0.0, 0.1 }, { 1.0, 0.2 }, { 2.0, 0.3 }, { 3.0, 0.4 } });

	anim->optimize();
	CHECK(anim->track_get_key_count(track) == 2);
}

TEST_CASE("[Animation][Optimize] Other track types keep every key") {
	Ref<Animation> anim = make_animation();
	const int method = anim->add_track(Animation::TYPE_METHOD);
	const int bezier = anim->add_track(Animation::TYPE_BEZIER);
	for (int i = 0; i < 3; i++) {
		Dictionary call;
		call["method"] = "ping";
		call["args"] = Array();
		anim->track_insert_key(method, i, call);
		anim->bezier_track_insert_key(bezier, i, i, Vector2(-0.1, 0), Vector2(0.1, 0));
	}

	anim->optimize();
	CHECK(anim->track_get_key_count(method) == 3);
	CHECK(anim->track_get_key_count(bezier) == 3);
}

TEST_CASE("[Animation][Optimize] A compressed track is skipped") {
	Ref<Animation> anim = make_animation();
	const int track = add_position_track(anim, Animation::INTERPOLATION_LINEAR, { { 0.0, Vector3(0, 0, 0) }, { 1.0, Vector3(1, 0, 0) }, { 2.0, Vector3(2, 0, 0) } });
	anim->compress(8192, 30, 4.0);
	REQUIRE(anim->track_is_compressed(track));
	const int before = anim->track_get_key_count(track);

	anim->optimize();
	CHECK(anim->track_get_key_count(track) == before);
}

TEST_CASE("[Animation][Optimize] The shape of the track survives") {
	Ref<Animation> anim = make_animation();
	const int track = anim->add_track(Animation::TYPE_POSITION_3D);
	anim->track_set_path(track, EntityPath("Body:position"));
	// Two straight runs with a corner at 4.
	for (int i = 0; i <= 8; i++) {
		const Vector3 position = i <= 4 ? Vector3(i, 0, 0) : Vector3(4, i - 4, 0);
		anim->position_track_insert_key(track, i, position);
	}
	Vector<Vector3> expected;
	for (double time = 0.0; time <= 8.0; time += 0.25) {
		expected.push_back(anim->position_track_interpolate(track, time));
	}

	anim->optimize();
	CHECK(anim->track_get_key_count(track) == 3);
	int index = 0;
	for (double time = 0.0; time <= 8.0; time += 0.25) {
		CAPTURE(time);
		CHECK(anim->position_track_interpolate(track, time).is_equal_approx(expected[index++]));
	}
}

} // namespace TestAnimationOptimization
