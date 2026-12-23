/**************************************************************************/
/*  test_animation_cleanup.cpp                                            */

#include "tests/test_macros.h"

TEST_FORCE_LINK(test_animation_cleanup)

#ifdef TOOLS_ENABLED

#include "editor/animation/animation_cleanup.h"

namespace TestAnimationCleanup {

using namespace AnimationCleanup;

Ref<Animation> make_value_animation(double in_length, std::initializer_list<double> in_times) {
	Ref<Animation> anim;
	anim.instantiate();
	anim->set_length(in_length);
	const int track = anim->add_track(Animation::TYPE_VALUE);
	for (const double time : in_times) {
		anim->track_insert_key(track, time, 1.0);
	}
	return anim;
}

TEST_CASE("[Editor] Trimming the start removes keys before zero") {
	Ref<Animation> anim = make_value_animation(2, { -1, -0.5, 0, 1 });
	trim_before_start(*anim.ptr(), 0);

	REQUIRE(anim->track_get_key_count(0) == 2);
	CHECK(anim->track_get_key_time(0, 0) == doctest::Approx(0));
	CHECK(anim->track_get_key_time(0, 1) == doctest::Approx(1));
}

TEST_CASE("[Editor] Trimming the end removes keys past the length") {
	Ref<Animation> anim = make_value_animation(2, { 0, 2, 2.5, 3 });
	trim_past_end(*anim.ptr(), 0);

	REQUIRE(anim->track_get_key_count(0) == 2);
	CHECK(anim->track_get_key_time(0, 1) == doctest::Approx(2));
}

TEST_CASE("[Editor] Trimming leaves a clean track as it is") {
	Ref<Animation> anim = make_value_animation(2, { 0, 1, 2 });
	trim_before_start(*anim.ptr(), 0);
	trim_past_end(*anim.ptr(), 0);
	CHECK(anim->track_get_key_count(0) == 3);
}

TEST_CASE("[Editor] Keys that cannot be converted to the property type are removed") {
	Ref<Animation> anim;
	anim.instantiate();
	const int track = anim->add_track(Animation::TYPE_VALUE);
	anim->track_insert_key(track, 0.0, 1.5);
	anim->track_insert_key(track, 1.0, Vector3(1, 2, 3));
	anim->track_insert_key(track, 2.0, 3);

	remove_unconvertible_keys(*anim.ptr(), track, Variant::FLOAT);

	REQUIRE(anim->track_get_key_count(track) == 2);
	CHECK(anim->track_get_key_time(track, 0) == doctest::Approx(0));
	CHECK(anim->track_get_key_time(track, 1) == doctest::Approx(2));
}

TEST_CASE("[Editor] An audio key without a stream survives trimming") {
	Ref<Animation> anim;
	anim.instantiate();
	anim->set_length(2);
	const int track = anim->add_track(Animation::TYPE_AUDIO);
	anim->audio_track_insert_key(track, -1.0, Ref<Resource>());
	anim->audio_track_insert_key(track, 1.0, Ref<Resource>());

	trim_before_start(*anim.ptr(), track);
	trim_past_end(*anim.ptr(), track);

	CHECK(anim->track_get_key_count(track) == 2);
}

} //namespace TestAnimationCleanup

#endif
