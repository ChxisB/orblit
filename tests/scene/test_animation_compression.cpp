/**************************************************************************/
/*  test_animation_compression.cpp                                        */
/**************************************************************************/

#include "tests/test_macros.h"

TEST_FORCE_LINK(test_animation_compression)

#include "core/math/random_pcg.h"
#include "scene/resources/animation.h"

namespace TestAnimationCompression {

constexpr uint32_t FPS = 30;
constexpr int KEY_COUNT = 700;
// The last key of a page and the first key of the next page are the same
// instant, computed in two ways that can differ in the last bit.
constexpr double TIME_ROUNDING = 1e-9;

double frame_time(int in_frame) {
	return double(in_frame) / double(FPS);
}

Vector3 random_vector(RandomPCG &io_rng, double in_range) {
	return Vector3((io_rng.randd() - 0.5) * in_range, (io_rng.randd() - 0.5) * in_range, (io_rng.randd() - 0.5) * in_range);
}

// Mostly small steps with an occasional jump, so runs of every bit width appear.
double step_size(RandomPCG &io_rng) {
	return io_rng.rand(25) == 0 ? 20.0 : 0.05;
}

struct SourceKeys {
	LocalVector<double> times;
	LocalVector<Vector3> vectors;
	LocalVector<Quaternion> rotations;
	LocalVector<float> blends;
};

// One key on every frame, so every source key has a stored key with exactly its time.
Ref<Animation> build_animation(int in_seed, SourceKeys &out_position, SourceKeys &out_rotation, SourceKeys &out_scale, SourceKeys &out_blend) {
	RandomPCG rng(in_seed);
	Ref<Animation> animation = heap_new(Animation);
	animation->set_length(frame_time(KEY_COUNT));
	const int position = animation->add_track(Animation::TYPE_POSITION_3D);
	const int rotation = animation->add_track(Animation::TYPE_ROTATION_3D);
	const int scale = animation->add_track(Animation::TYPE_SCALE_3D);
	const int blend = animation->add_track(Animation::TYPE_BLEND_SHAPE);
	Vector3 position_value = random_vector(rng, 10.0);
	Vector3 scale_value(1, 1, 1);
	Quaternion rotation_value;
	float blend_value = 0.0f;
	for (int i = 0; i < KEY_COUNT; i++) {
		const double time = frame_time(i);
		position_value += random_vector(rng, step_size(rng));
		scale_value += random_vector(rng, step_size(rng) * 0.1);
		rotation_value = (rotation_value * Quaternion(random_vector(rng, 2.0).normalized(), rng.randd() * 0.1)).normalized();
		blend_value = CLAMP(blend_value + float((rng.randd() - 0.5) * step_size(rng)), -7.0f, 7.0f);
		animation->position_track_insert_key(position, time, position_value);
		animation->scale_track_insert_key(scale, time, scale_value);
		animation->rotation_track_insert_key(rotation, time, rotation_value);
		animation->blend_shape_track_insert_key(blend, time, blend_value);
		out_position.times.push_back(time);
		out_position.vectors.push_back(position_value);
		out_scale.vectors.push_back(scale_value);
		out_rotation.rotations.push_back(rotation_value);
		out_blend.blends.push_back(blend_value);
	}
	return animation;
}

bool times_move_forward(const Ref<Animation> &in_animation, int in_track) {
	double previous = -1.0;
	for (int i = 0; i < in_animation->track_get_key_count(in_track); i++) {
		const double time = in_animation->track_get_key_time(in_track, i);
		if (time < previous - TIME_ROUNDING) {
			return false;
		}
		previous = time;
	}
	return true;
}

int page_count(const Ref<Animation> &in_animation) {
	const Dictionary compression = in_animation->get("_compression");
	const Array pages = compression["pages"];
	return pages.size();
}

TEST_CASE("[Animation][Compression] Every key survives a round trip across pages") {
	SourceKeys position, rotation, scale, blend;
	Ref<Animation> animation = build_animation(11, position, rotation, scale, blend);
	animation->compress(1024, FPS, 4.0);
	REQUIRE(animation->track_is_compressed(0));
	CHECK(page_count(animation) > 2);

	for (int i = 0; i < KEY_COUNT; i++) {
		const double time = position.times[i];
		Vector3 moved;
		Vector3 scaled;
		Quaternion turned;
		float shaped = 0.0f;
		REQUIRE(animation->try_position_track_interpolate(0, time, &moved) == OK);
		REQUIRE(animation->try_rotation_track_interpolate(1, time, &turned) == OK);
		REQUIRE(animation->try_scale_track_interpolate(2, time, &scaled) == OK);
		REQUIRE(animation->try_blend_shape_track_interpolate(3, time, &shaped) == OK);
		CHECK(moved.distance_to(position.vectors[i]) < 0.01);
		CHECK(scaled.distance_to(scale.vectors[i]) < 0.01);
		CHECK(turned.angle_to(rotation.rotations[i]) < 0.01);
		CHECK(Math::abs(shaped - blend.blends[i]) < 0.001);
	}
}

TEST_CASE("[Animation][Compression] Interpolation matches the source keys") {
	SourceKeys position, rotation, scale, blend;
	Ref<Animation> animation = build_animation(12, position, rotation, scale, blend);
	animation->compress(2048, FPS, 4.0);
	REQUIRE(animation->track_is_compressed(0));

	for (int i = 1; i < KEY_COUNT - 1; i += 7) {
		const double halfway = (position.times[i] + position.times[i + 1]) * 0.5;
		Vector3 moved;
		CHECK(animation->try_position_track_interpolate(0, halfway, &moved) == OK);
		CHECK(moved.distance_to(position.vectors[i].lerp(position.vectors[i + 1], 0.5)) < 0.02);
		float shaped = 0.0f;
		CHECK(animation->try_blend_shape_track_interpolate(3, halfway, &shaped) == OK);
		CHECK(shaped == doctest::Approx(Math::lerp(blend.blends[i], blend.blends[i + 1], 0.5f)).epsilon(0.01).scale(1.0));
	}
}

TEST_CASE("[Animation][Compression] Key times only move forward and the count is consistent") {
	SourceKeys position, rotation, scale, blend;
	Ref<Animation> animation = build_animation(13, position, rotation, scale, blend);
	animation->compress(1024, FPS, 1.5);
	REQUIRE(animation->track_is_compressed(0));

	for (int track = 0; track < 4; track++) {
		CHECK(animation->track_get_key_count(track) >= KEY_COUNT);
		CHECK(times_move_forward(animation, track));
	}
}

TEST_CASE("[Animation][Compression] Two keys in one frame keep their order") {
	Ref<Animation> animation = heap_new(Animation);
	animation->set_length(2.0);
	const int track = animation->add_track(Animation::TYPE_POSITION_3D);
	animation->position_track_insert_key(track, 0.5, Vector3(0, 0, 0));
	animation->position_track_insert_key(track, 0.5005, Vector3(1, 0, 0));
	for (int i = 0; i < 10; i++) {
		animation->position_track_insert_key(track, 0.6 + double(i) * 0.1, Vector3(2.0f + float(i), 0, 0));
	}
	animation->compress(1024, FPS, 4.0);
	REQUIRE(animation->track_is_compressed(track));
	CHECK(animation->track_get_key_count(track) >= 12);

	double previous = -1.0;
	for (int i = 0; i < animation->track_get_key_count(track); i++) {
		const double time = animation->track_get_key_time(track, i);
		CHECK(time >= previous - TIME_ROUNDING);
		previous = time;
	}
	Vector3 end;
	CHECK(animation->try_position_track_interpolate(track, 1.5, &end) == OK);
	CHECK(end.distance_to(Vector3(11, 0, 0)) < 0.01);
}

TEST_CASE("[Animation][Compression] A page that cannot hold the tracks is refused") {
	SourceKeys position, rotation, scale, blend;
	Ref<Animation> animation = build_animation(14, position, rotation, scale, blend);
	MUTE_ERROR_PRINTING;
	animation->compress(16, FPS, 4.0);
	UNMUTE_ERROR_PRINTING;
	CHECK(!animation->track_is_compressed(0));
	CHECK(animation->track_get_key_count(0) == KEY_COUNT);
}

TEST_CASE("[Animation][Compression] Compressing twice is refused") {
	SourceKeys position, rotation, scale, blend;
	Ref<Animation> animation = build_animation(15, position, rotation, scale, blend);
	animation->compress(4096, FPS, 4.0);
	const Dictionary first = animation->get("_compression");
	MUTE_ERROR_PRINTING;
	animation->compress(1024, 60, 2.0);
	UNMUTE_ERROR_PRINTING;
	const Dictionary second = animation->get("_compression");
	CHECK(first.hash() == second.hash());
}

TEST_CASE("[Animation][Compression] Tracks without keys are left alone") {
	Ref<Animation> animation = heap_new(Animation);
	const int empty = animation->add_track(Animation::TYPE_POSITION_3D);
	const int filled = animation->add_track(Animation::TYPE_BLEND_SHAPE);
	animation->blend_shape_track_insert_key(filled, 0.0, 1.0f);
	animation->blend_shape_track_insert_key(filled, 0.5, -1.0f);
	animation->compress(1024, FPS, 4.0);
	CHECK(!animation->track_is_compressed(empty));
	CHECK(animation->track_is_compressed(filled));
	float value = 0.0f;
	CHECK(animation->try_blend_shape_track_interpolate(filled, 0.25, &value) == OK);
	CHECK(value == doctest::Approx(0.0f).epsilon(0.01).scale(1.0));
}

// Which page overflows, and by how much, depends on the data, so several sets are tried.
TEST_CASE("[Animation][Compression] A page that overflows leaves no key counted but not written") {
	for (int seed = 1; seed <= 24; seed++) {
		SourceKeys position, rotation, scale, blend;
		const Ref<Animation> animation = build_animation(seed, position, rotation, scale, blend);
		animation->compress(1024, FPS, 4.0);
		int wrong = 0;
		for (int i = 0; i < KEY_COUNT; i++) {
			Vector3 moved;
			REQUIRE(animation->try_position_track_interpolate(0, position.times[i], &moved) == OK);
			wrong += moved.distance_to(position.vectors[i]) < 0.01 ? 0 : 1;
		}
		INFO("Seed: ", seed);
		CHECK(wrong == 0);
		for (int track = 0; track < 4; track++) {
			CHECK(times_move_forward(animation, track));
		}
	}
}

TEST_CASE("[Animation][Compression] Keys closer together than a frame stay in time order") {
	for (int seed = 1; seed <= 4; seed++) {
		RandomPCG rng(seed);
		const Ref<Animation> animation = heap_new(Animation);
		const int track = animation->add_track(Animation::TYPE_POSITION_3D);
		animation->set_length(frame_time(KEY_COUNT) / 4.0);
		Vector3 value;
		for (int i = 0; i < KEY_COUNT; i++) {
			value += random_vector(rng, step_size(rng));
			animation->position_track_insert_key(track, frame_time(i) / 4.0, value);
		}
		animation->compress(1024, FPS, 4.0);
		INFO("Seed: ", seed);
		CHECK(times_move_forward(animation, track));
	}
}

} // namespace TestAnimationCompression
