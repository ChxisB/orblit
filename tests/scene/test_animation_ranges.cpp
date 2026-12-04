/**************************************************************************/
/*  test_animation_ranges.cpp                                             */
/**************************************************************************/

#include "tests/test_macros.h"

TEST_FORCE_LINK(test_animation_ranges)

#include "scene/resources/animation.h"

namespace TestAnimationRanges {

// A track with a key at every whole second from 0 to 4 on an animation four seconds long.
Ref<Animation> make_whole_second_track(Animation::LoopMode in_loop) {
	Ref<Animation> anim;
	anim.instantiate();
	anim->set_length(4.0);
	anim->set_loop_mode(in_loop);
	const int track = anim->add_track(Animation::TYPE_POSITION_3D);
	anim->track_set_path(track, EntityPath("Body:position"));
	for (int second = 0; second <= 4; second++) {
		anim->position_track_insert_key(track, second, Vector3(second, 0, 0));
	}
	return anim;
}

// The key indices a window reads, as a space separated list, so a failed check prints them.
String keys_in_range(const Ref<Animation> &in_anim, double in_time, double in_delta, Animation::LoopedFlag in_flag = Animation::LOOPED_FLAG_NONE) {
	LocalVector<int> found;
	in_anim->track_get_key_indices_in_range(0, in_time, in_delta, 0.0, in_anim->get_length(), &found, in_flag);
	String result;
	for (const int index : found) {
		result += result.is_empty() ? itos(index) : " " + itos(index);
	}
	return result;
}

TEST_CASE("[Animation][Range] A forward window leaves out its start and includes its end") {
	Ref<Animation> anim = make_whole_second_track(Animation::LOOP_NONE);

	CHECK(keys_in_range(anim, 2.0, 1.5) == "1 2");
	CHECK(keys_in_range(anim, 2.0, 1.0) == "2");
	CHECK(keys_in_range(anim, 2.5, 1.0) == "2");
	CHECK(keys_in_range(anim, 2.5, 0.25) == "");
}

TEST_CASE("[Animation][Range] A backward window includes its start and leaves out its end") {
	Ref<Animation> anim = make_whole_second_track(Animation::LOOP_NONE);

	CHECK(keys_in_range(anim, 1.0, -1.5) == "2 1");
	CHECK(keys_in_range(anim, 2.0, -1.0) == "2");
	CHECK(keys_in_range(anim, 2.5, -0.25) == "");
}

TEST_CASE("[Animation][Range] A zero step reads nothing") {
	Ref<Animation> anim = make_whole_second_track(Animation::LOOP_NONE);

	CHECK(keys_in_range(anim, 2.0, 0.0) == "");
}

TEST_CASE("[Animation][Range] A bad track index reads nothing") {
	Ref<Animation> anim = make_whole_second_track(Animation::LOOP_NONE);
	LocalVector<int> found;

	MUTE_ERROR_PRINTING;
	anim->track_get_key_indices_in_range(5, 2.0, 1.0, 0.0, 4.0, &found);
	UNMUTE_ERROR_PRINTING;
	CHECK(found.is_empty());
}

TEST_CASE("[Animation][Range] Without a loop the window stops at both ends of the animation") {
	Ref<Animation> anim = make_whole_second_track(Animation::LOOP_NONE);

	CHECK(keys_in_range(anim, 10.0, 8.0) == "3 4");
	// The key on the very start is never read by a window that ends after it.
	CHECK(keys_in_range(anim, 1.0, 3.0) == "1");
	CHECK(keys_in_range(anim, 10.0, 1.0) == "");
}

TEST_CASE("[Animation][Range] A window past the loop point reads the end and then the start") {
	Ref<Animation> anim = make_whole_second_track(Animation::LOOP_LINEAR);

	CHECK(keys_in_range(anim, 0.5, 1.0) == "4 0");
	// A backward window reads the start before the end, and leaves out the end key itself.
	CHECK(keys_in_range(anim, 2.5, -2.0) == "0 3");
	CHECK(keys_in_range(anim, 3.5, -1.0) == "0");
}

TEST_CASE("[Animation][Range] A window inside a linear loop works like one without a loop") {
	Ref<Animation> anim = make_whole_second_track(Animation::LOOP_LINEAR);

	CHECK(keys_in_range(anim, 2.5, 1.5) == "2");
	CHECK(keys_in_range(anim, 3.0, 2.0) == "2 3");
}

TEST_CASE("[Animation][Range] The key on the loop edge is added right after a restart") {
	Ref<Animation> anim = make_whole_second_track(Animation::LOOP_LINEAR);

	CHECK(keys_in_range(anim, 1.0, 1.0) == "1");
	CHECK(keys_in_range(anim, 1.0, 1.0, Animation::LOOPED_FLAG_START) == "0 1");
	CHECK(keys_in_range(anim, 1.0, 1.0, Animation::LOOPED_FLAG_END) == "0 1");
}

TEST_CASE("[Animation][Range] A ping pong window that turned at the end reads up and then down") {
	Ref<Animation> anim = make_whole_second_track(Animation::LOOP_PINGPONG);

	CHECK(keys_in_range(anim, 5.0, 2.0, Animation::LOOPED_FLAG_END) == "4 3");
}

TEST_CASE("[Animation][Range] A ping pong window that turned at the start reads down and then up") {
	Ref<Animation> anim = make_whole_second_track(Animation::LOOP_PINGPONG);

	CHECK(keys_in_range(anim, -1.0, 2.0, Animation::LOOPED_FLAG_START) == "2 1 0 1");
}

TEST_CASE("[Animation][Range] A ping pong window that stops on the start edge leaves out the edge key") {
	Ref<Animation> anim = make_whole_second_track(Animation::LOOP_PINGPONG);

	CHECK(keys_in_range(anim, 0.0, -1.0) == "");
	CHECK(keys_in_range(anim, 3.0, 1.0) == "3");
}

TEST_CASE("[Animation][Range] Every track type answers the same window") {
	Ref<Animation> anim;
	anim.instantiate();
	anim->set_length(4.0);

	const int rotation = anim->add_track(Animation::TYPE_ROTATION_3D);
	const int scale = anim->add_track(Animation::TYPE_SCALE_3D);
	const int blend = anim->add_track(Animation::TYPE_BLEND_SHAPE);
	const int value = anim->add_track(Animation::TYPE_VALUE);
	const int method = anim->add_track(Animation::TYPE_METHOD);
	const int bezier = anim->add_track(Animation::TYPE_BEZIER);
	const int audio = anim->add_track(Animation::TYPE_AUDIO);
	const int nested = anim->add_track(Animation::TYPE_ANIMATION);
	Ref<Resource> stream;
	stream.instantiate();
	for (int second = 0; second <= 4; second++) {
		anim->rotation_track_insert_key(rotation, second, Quaternion());
		anim->scale_track_insert_key(scale, second, Vector3(1, 1, 1));
		anim->blend_shape_track_insert_key(blend, second, 0.5f);
		anim->track_insert_key(value, second, second);
		Dictionary call;
		call["method"] = "ping";
		call["args"] = Array();
		anim->track_insert_key(method, second, call);
		anim->bezier_track_insert_key(bezier, second, second, Vector2(-0.1, 0), Vector2(0.1, 0));
		anim->audio_track_insert_key(audio, second, stream);
		anim->animation_track_insert_key(nested, second, "idle");
	}

	for (int track = 0; track < anim->get_track_count(); track++) {
		CAPTURE(track);
		LocalVector<int> found;
		anim->track_get_key_indices_in_range(track, 3.5, 1.75, 0.0, 4.0, &found);
		REQUIRE(found.size() == 2);
		CHECK(found[0] == 2);
		CHECK(found[1] == 3);
	}
}

TEST_CASE("[Animation][Range] Keys closer together than the comparison tolerance count as one edge") {
	Ref<Animation> anim;
	anim.instantiate();
	anim->set_length(4.0);
	const int track = anim->add_track(Animation::TYPE_POSITION_3D);
	anim->position_track_insert_key(track, 1.0, Vector3());
	anim->position_track_insert_key(track, 2.0, Vector3());

	// A key a hair after the window end still sits on the end.
	LocalVector<int> found;
	anim->track_get_key_indices_in_range(track, 2.0 - 1e-9, 1.0, 0.0, 4.0, &found);
	REQUIRE(found.size() == 1);
	CHECK(found[0] == 1);
}

TEST_CASE("[Animation][Range] A compressed track reads the same keys as the plain track") {
	Ref<Animation> plain;
	plain.instantiate();
	plain->set_length(4.0);
	const int plain_track = plain->add_track(Animation::TYPE_POSITION_3D);
	plain->track_set_path(plain_track, EntityPath("Body:position"));
	for (int i = 0; i <= 16; i++) {
		plain->position_track_insert_key(plain_track, i * 0.25, Vector3(i, Math::sin(i * 0.7), -i));
	}
	Ref<Animation> packed = plain->duplicate();
	packed->compress(8192, 120, 4.0);
	REQUIRE(packed->track_is_compressed(0));

	const double windows[][2] = { { 1.1, 0.6 }, { 2.6, 1.9 }, { 3.9, 3.5 }, { 0.9, 0.7 } };
	for (const auto &window : windows) {
		CAPTURE(window[0]);
		CAPTURE(window[1]);
		LocalVector<int> expected;
		LocalVector<int> actual;
		plain->track_get_key_indices_in_range(0, window[0], window[1], 0.0, 4.0, &expected);
		packed->track_get_key_indices_in_range(0, window[0], window[1], 0.0, 4.0, &actual);
		REQUIRE(actual.size() == expected.size());
		for (uint32_t i = 0; i < expected.size(); i++) {
			CHECK(actual[i] == expected[i]);
		}
	}
}

TEST_CASE("[Animation][Range] A long track answers a window without scanning every key") {
	Ref<Animation> anim;
	anim.instantiate();
	anim->set_length(100000.0);
	const int track = anim->add_track(Animation::TYPE_POSITION_3D);
	for (int i = 0; i < 100000; i++) {
		anim->position_track_insert_key(track, i, Vector3());
	}

	LocalVector<int> found;
	// The comparison tolerance grows with the time, so keep the window edges away from whole seconds.
	anim->track_get_key_indices_in_range(track, 50000.4, 3.0, 0.0, 100000.0, &found);
	REQUIRE(found.size() == 3);
	CHECK(found[0] == 49998);
	CHECK(found[2] == 50000);
}

} // namespace TestAnimationRanges
