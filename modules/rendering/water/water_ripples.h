/**************************************************************************/
/*  water_ripples.h                                                       */

#pragma once

#include "core/containers/local_vector.h"
#include "core/containers/vector.h"
#include "core/math/rect2.h"
#include "core/math/vector2.h"
#include "core/math/vector2i.h"

// A square of small waves round the action, stepped by a damped wave equation on the CPU, so
// every renderer draws it and a lookup reads the drawn heights without waiting for the GPU.
// Points are meters on the water's XZ plane. A calm grid sleeps and holds no water.
class WaterRipples final {
public:
	static constexpr int CELLS = 128;
	// Seconds that one step covers.
	static constexpr double STEP = 1.0 / 60.0;

private:
	// The grid has a ring of padding, so a step needs no test at its edges.
	static constexpr int STRIDE = CELLS + 2;

	// The cells of the grid that hold water, from `from` up to `to`.
	struct WetCells {
		Vector2i from;
		Vector2i to;
	};

	// The heights now and one step ago. The one a step writes is the other.
	LocalVector<float> field[2];
	LocalVector<float> foam;
	// How much of its speed a cell keeps, which falls near the edge so waves do not turn back.
	float keep[CELLS] = {};
	int now = 0;
	// Where the first cell lies, in cells of the water's plane.
	Vector2i corner;
	Rect2 water;
	float cell = 0.25f;
	// The share of the pull of the neighbors that a step applies, which sets the wave speed.
	float pull = 0.0f;
	// What is looked at, once something has said.
	Vector2 focus;
	bool focused = false;
	double spare = 0.0;
	int calm_steps = 0;
	bool awake = false;

	static int index_of(int in_x, int in_y) { return (in_y + 1) * STRIDE + in_x + 1; }
	WetCells wet() const;
	void wake(const Vector2 &in_point);
	void sleep();
	void close_shore(const WetCells &in_wet);
	void step();

public:
	// `in_area` is the side of the grid in meters. `in_water` is where the water is, and empty
	// means everywhere. Both drop the ripples.
	void reset(float in_area, const Rect2 &in_water);

	// Pushes the surface down by `in_depth` meters in a round patch, which leaves foam.
	void push(const Vector2 &in_point, float in_radius, float in_depth);
	// Moves the grid so that `in_focus` stays near its middle, and wakes it there from sleep.
	void follow(const Vector2 &in_focus);
	// Runs the steps that fit in the time. Returns whether the heights changed.
	bool advance(double in_seconds);

	bool is_awake() const { return awake; }
	// The height over the water's level, filtered the way the shader filters the texture.
	float height_at(const Vector2 &in_point) const;
	Vector2 get_origin() const { return Vector2(corner) * cell; }
	float get_span() const { return cell * CELLS; }
	// Height, slope along x, slope along z and foam of every cell, as half floats.
	Vector<uint8_t> texels() const;

	WaterRipples();
};
