/**************************************************************************/
/*  river_bake.h                                                          */

#pragma once

#include "water_system.h"

#include "core/containers/vector.h"
#include "core/io/image.h"
#include "core/math/vector3.h"
#include "scene/resources/curve.h"

// The shape of a river, read once from its curve. A bake holds the samples along the path and
// a flow map: the push toward a bank, the speed downstream and the foam, for each texel across
// and along the strip. The same curve, width and step always give the same bytes. Speeds are
// relative, so the speed of the river is not part of the bake.
class RiverBake final {
public:
	static constexpr int MAX_SAMPLES = 2048;
	static constexpr int ACROSS = 8;
	static constexpr float MIN_STEP = 0.1f;
	static constexpr float MIN_WIDTH = 0.1f;
	// The meters one tile of the surface pattern covers, along and across the strip.
	static constexpr float TILE = 4.0f;

	struct Sample {
		Vector3 position;
		// The unit direction of the river on the ground plane.
		Vector3 flow;
		// How fast the middle of the river runs, from 0 to 1.
		float speed = 1.0f;
		float turn = 0.0f;
	};

private:
	float width = MIN_WIDTH;
	Vector<Sample> samples;
	Vector<float> distances;
	Vector<uint8_t> map;

	void build_samples(const Curve3D &in_curve, float in_step_arg);
	void build_map();
	uint8_t texel_across(const Sample &in_sample, float in_side, int in_channel) const;

public:
	RiverBake() = default;
	RiverBake(const Curve3D &in_curve, float in_width_arg, float in_step_arg);

	float get_width() const { return width; }
	int get_sample_count() const { return samples.size(); }
	const Vector<Sample> &get_samples() const { return samples; }
	// The meters from the start of the river to the sample.
	float get_distance(int in_index) const { return distances[in_index]; }
	const Vector<uint8_t> &get_map_data() const { return map; }
	Ref<Image> make_flow_map() const;

	// The river at a point in the space of the curve. The flow is a unit vector scaled by the
	// relative speed, so the owner multiplies it by its own speed.
	WaterReading read(const Vector3 &in_local_point) const;
};
