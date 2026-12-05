/**************************************************************************/
/*  river_bake.cpp                                                        */

#include "river_bake.h"

#include "core/math/math_funcs.h"

namespace {
// A bend of this many radians a meter, times the width, pushes the water fully to a bank.
constexpr float BEND_PUSH = 1.5f;
// The same bend slows the river by this much and whitens it by this much.
constexpr float BEND_DRAG = 1.0f;
constexpr float BEND_FOAM = 1.5f;
// The banks run this share slower than the middle, and foam gathers on them.
constexpr float BANK_DRAG = 0.6f;
constexpr float EDGE_FOAM = 0.5f;
constexpr float EDGE_START = 0.6f;

enum Channel {
	CHANNEL_PUSH,
	CHANNEL_SPEED,
	CHANNEL_FOAM,
	CHANNELS,
};

uint8_t to_byte(float in_unit) {
	return uint8_t(Math::round(CLAMP(in_unit, 0.0f, 1.0f) * 255.0f));
}

float bank_speed(float in_side) {
	return 1.0f - BANK_DRAG * in_side * in_side;
}
} //namespace

void RiverBake::build_samples(const Curve3D &in_curve, float in_step_arg) {
	const float length = in_curve.get_baked_length();
	if (in_curve.get_point_count() < 2 || length <= CMP_EPSILON) {
		return;
	}
	const int count = CLAMP(int(Math::ceil(length / MAX(in_step_arg, MIN_STEP))) + 1, 2, MAX_SAMPLES);
	const float spacing = length / (count - 1);
	samples.resize(count);
	distances.resize(count);
	for (int i = 0; i < count; i++) {
		samples.write[i].position = in_curve.sample_baked(i * spacing, true);
		distances.write[i] = i * spacing;
	}
	Vector3 previous = Vector3(0, 0, -1);
	for (int i = 0; i < count; i++) {
		Vector3 ahead = samples[MIN(i + 1, count - 1)].position - samples[MAX(i - 1, 0)].position;
		ahead.y = 0.0f;
		previous = ahead.length_squared() > CMP_EPSILON ? ahead.normalized() : previous;
		samples.write[i].flow = previous;
	}
	for (int i = 0; i < count; i++) {
		const Vector3 &before = samples[MAX(i - 1, 0)].flow;
		const Vector3 &after = samples[MIN(i + 1, count - 1)].flow;
		const float turn = Math::atan2(before.cross(after).y, before.dot(after)) / (2.0f * spacing);
		samples.write[i].turn = turn;
		samples.write[i].speed = 1.0f / (1.0f + Math::abs(turn) * width * BEND_DRAG);
	}
}

uint8_t RiverBake::texel_across(const Sample &in_sample, float in_side, int in_channel) const {
	const float bend = in_sample.turn * width;
	switch (in_channel) {
		case CHANNEL_PUSH:
			return to_byte(CLAMP(bend * BEND_PUSH, -1.0f, 1.0f) * 0.5f + 0.5f);
		case CHANNEL_SPEED:
			return to_byte(in_sample.speed * bank_speed(in_side));
		default: {
			const float edge = Math::smoothstep(EDGE_START, 1.0f, Math::abs(in_side)) * EDGE_FOAM;
			return to_byte(edge + Math::abs(bend) * BEND_FOAM * (0.5f + 0.5f * Math::abs(in_side)));
		}
	}
}

void RiverBake::build_map() {
	map.resize(samples.size() * ACROSS * CHANNELS);
	uint8_t *out = map.ptrw();
	for (const Sample &sample : samples) {
		for (int across = 0; across < ACROSS; across++) {
			const float side = (across + 0.5f) / ACROSS * 2.0f - 1.0f;
			for (int channel = 0; channel < CHANNELS; channel++) {
				*out++ = texel_across(sample, side, channel);
			}
		}
	}
}

RiverBake::RiverBake(const Curve3D &in_curve, float in_width_arg, float in_step_arg) :
		width(MAX(in_width_arg, MIN_WIDTH)) {
	build_samples(in_curve, in_step_arg);
	build_map();
}

Ref<Image> RiverBake::make_flow_map() const {
	if (samples.is_empty()) {
		return Ref<Image>();
	}
	return Image::create_from_data(ACROSS, samples.size(), false, Image::FORMAT_RGB8, map);
}

WaterReading RiverBake::read(const Vector3 &in_local_point) const {
	WaterReading nothing;
	float best = Math::INF;
	int best_index = -1;
	float best_t = 0.0f;
	for (int i = 0; i + 1 < samples.size(); i++) {
		const Vector3 from = samples[i].position;
		Vector2 along = Vector2(samples[i + 1].position.x - from.x, samples[i + 1].position.z - from.z);
		const Vector2 offset = Vector2(in_local_point.x - from.x, in_local_point.z - from.z);
		const float t = along.length_squared() > CMP_EPSILON ? CLAMP(offset.dot(along) / along.length_squared(), 0.0f, 1.0f) : 0.0f;
		const float distance = offset.distance_squared_to(along * t);
		if (distance < best) {
			best = distance;
			best_index = i;
			best_t = t;
		}
	}
	const float half = width * 0.5f;
	if (best_index < 0 || best > half * half) {
		return nothing;
	}
	const Sample &a = samples[best_index];
	const Sample &b = samples[best_index + 1];
	const Vector3 flow = a.flow.lerp(b.flow, best_t).normalized();
	const Vector3 center = a.position.lerp(b.position, best_t);
	const Vector3 across = Vector3(0, 1, 0).cross(flow);
	const float side = CLAMP((in_local_point - center).dot(across) / half, -1.0f, 1.0f);
	WaterReading reading;
	reading.over_water = true;
	reading.height = center.y;
	reading.flow = flow * (Math::lerp(a.speed, b.speed, best_t) * bank_speed(side));
	return reading;
}
