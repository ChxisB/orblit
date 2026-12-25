/**************************************************************************/
/*  water_ripples.cpp                                                     */

#include "water_ripples.h"

#include "core/math/math_funcs.h"
#include "core/math/rect2i.h"

namespace {
// Meters a second that a ripple runs.
constexpr float SPEED = 3.0f;
// A larger share of the neighbors' pull than this would grow without end.
constexpr float MAX_PULL = 0.45f;
constexpr float MIN_AREA = 4.0f;
// The share of its speed that open water keeps a step, and the pull back to its level, which
// stops a lasting push from leaving the water raised.
constexpr float DRAG = 0.992f;
constexpr float REST = 0.001f;
// The soaking edge of the grid, in cells, and the least speed a cell at the edge keeps.
constexpr int SOAK_CELLS = 12;
constexpr float SOAK_KEEP = 0.9f;
// The grid moves once the focus is this many cells off its middle.
constexpr int SLACK = 8;
// Steps a frame at most. A slow frame loses time rather than stall the next one.
constexpr int MAX_STEPS = 4;
constexpr float FOAM_FADE = 0.99f;
// Foam for each meter of push.
constexpr float FOAM_PER_METER = 8.0f;
// The least radius of a push in cells. A smaller patch of foam shows as a square.
constexpr float MIN_PUSH_CELLS = 2.5f;
// Below these the water is calm. It sleeps after half a second of that, because pushes too
// small to count on their own build up.
constexpr float CALM_HEIGHT = 0.002f;
constexpr float CALM_FOAM = 0.02f;
constexpr int CALM_STEPS = 30;

void zero(LocalVector<float> &out_values, int in_count) {
	out_values.clear();
	out_values.resize_initialized(in_count);
}
} //namespace

WaterRipples::WaterRipples() {
	reset(32.0f, Rect2());
}

void WaterRipples::reset(float in_area, const Rect2 &in_water) {
	sleep();
	focused = false;
	water = in_water;
	cell = MAX(in_area, MIN_AREA) / CELLS;
	const float courant = float(SPEED * STEP) / cell;
	pull = MIN(courant * courant, MAX_PULL);
	for (int i = 0; i < CELLS; i++) {
		const float from_edge = MIN(1.0f, float(MIN(i, CELLS - 1 - i)) / SOAK_CELLS);
		keep[i] = Math::lerp(SOAK_KEEP, 1.0f, from_edge * from_edge);
	}
}

void WaterRipples::wake(const Vector2 &in_point) {
	for (LocalVector<float> &heights : field) {
		zero(heights, STRIDE * STRIDE);
	}
	zero(foam, STRIDE * STRIDE);
	corner = Vector2i((in_point / cell).floor()) - Vector2i(CELLS / 2, CELLS / 2);
	spare = 0.0;
	awake = true;
}

void WaterRipples::sleep() {
	awake = false;
	for (LocalVector<float> &heights : field) {
		heights.reset();
	}
	foam.reset();
}

WaterRipples::WetCells WaterRipples::wet() const {
	WetCells span{ Vector2i(), Vector2i(CELLS, CELLS) };
	if (water.size == Vector2()) {
		return span;
	}
	// The cells whose middle is over the water.
	const Vector2i first = Vector2i((water.position / cell - Vector2(0.5f, 0.5f)).ceil()) - corner;
	const Vector2i last = Vector2i((water.get_end() / cell - Vector2(0.5f, 0.5f)).floor()) - corner;
	span.from = first.clamp(Vector2i(), span.to);
	span.to = (last + Vector2i(1, 1)).clamp(span.from, span.to);
	return span;
}

void WaterRipples::push(const Vector2 &in_point, float in_radius, float in_depth) {
	if (water.size != Vector2() && !water.has_point(in_point)) {
		return;
	}
	if (!awake) {
		// Round what is looked at, so a push out of sight does not take the grid from one in sight.
		const Vector2 middle = focused ? focus : in_point;
		const Vector2 off = (in_point - middle).abs();
		if (MAX(off.x, off.y) > get_span() * 0.5f) {
			return;
		}
		wake(middle);
	}
	calm_steps = 0;
	const float radius = CLAMP(in_radius, cell * MIN_PUSH_CELLS, get_span());
	const WetCells span = wet();
	const Vector2i middle = Vector2i((in_point / cell).floor()) - corner;
	const int reach = int(Math::ceil(radius / cell)) + 1;
	const Vector2i from = (middle - Vector2i(reach, reach)).max(span.from);
	const Vector2i to = (middle + Vector2i(reach + 1, reach + 1)).min(span.to);
	const float foamed = MIN(Math::abs(in_depth) * FOAM_PER_METER, 1.0f);
	float *heights = field[now].ptr();
	float *before = field[now ^ 1].ptr();
	for (int y = from.y; y < to.y; y++) {
		for (int x = from.x; x < to.x; x++) {
			const Vector2 at = (Vector2(corner + Vector2i(x, y)) + Vector2(0.5f, 0.5f)) * cell;
			const float share = at.distance_to(in_point) / radius;
			if (share >= 1.0f) {
				continue;
			}
			const float bump = 0.5f + 0.5f * Math::cos(share * float(Math::PI));
			const int index = index_of(x, y);
			// Both times move, so the water starts from rest there. Moving one of them would throw
			// it, and the dip would grow to several times the depth.
			heights[index] -= in_depth * bump;
			before[index] -= in_depth * bump;
			foam[index] = MAX(foam[index], foamed * bump);
		}
	}
}

void WaterRipples::follow(const Vector2 &in_focus) {
	focus = in_focus;
	focused = true;
	if (!awake) {
		return;
	}
	const Vector2i wanted = Vector2i((in_focus / cell).floor()) - Vector2i(CELLS / 2, CELLS / 2);
	const Vector2i move = wanted - corner;
	if (Math::abs(move.x) <= SLACK && Math::abs(move.y) <= SLACK) {
		return;
	}
	const Rect2i inside(Vector2i(), Vector2i(CELLS, CELLS));
	LocalVector<float> *all[] = { &field[0], &field[1], &foam };
	for (LocalVector<float> *values : all) {
		LocalVector<float> moved;
		zero(moved, STRIDE * STRIDE);
		for (int y = 0; y < CELLS; y++) {
			for (int x = 0; x < CELLS; x++) {
				const Vector2i was = Vector2i(x, y) + move;
				if (inside.has_point(was)) {
					moved[index_of(x, y)] = (*values)[index_of(was.x, was.y)];
				}
			}
		}
		*values = std::move(moved);
	}
	corner = wanted;
}

// Gives the cells past a shore the height of the water next to them, which turns a wave back.
// An open edge of the grid has the padding, which stays level.
void WaterRipples::close_shore(const WetCells &in_wet) {
	float *heights = field[now].ptr();
	for (int y = in_wet.from.y; y < in_wet.to.y; y++) {
		if (in_wet.from.x > 0) {
			heights[index_of(in_wet.from.x - 1, y)] = heights[index_of(in_wet.from.x, y)];
		}
		if (in_wet.to.x < CELLS) {
			heights[index_of(in_wet.to.x, y)] = heights[index_of(in_wet.to.x - 1, y)];
		}
	}
	for (int x = in_wet.from.x; x < in_wet.to.x; x++) {
		if (in_wet.from.y > 0) {
			heights[index_of(x, in_wet.from.y - 1)] = heights[index_of(x, in_wet.from.y)];
		}
		if (in_wet.to.y < CELLS) {
			heights[index_of(x, in_wet.to.y)] = heights[index_of(x, in_wet.to.y - 1)];
		}
	}
}

void WaterRipples::step() {
	const WetCells span = wet();
	close_shore(span);
	const float *heights = field[now].ptr();
	float *next = field[now ^ 1].ptr();
	float *froth = foam.ptr();
	float tallest = 0.0f;
	float thickest = 0.0f;
	for (int y = span.from.y; y < span.to.y; y++) {
		const float keep_row = DRAG * keep[y];
		for (int x = span.from.x; x < span.to.x; x++) {
			const int i = index_of(x, y);
			const float here = heights[i];
			const float around = heights[i - 1] + heights[i + 1] + heights[i - STRIDE] + heights[i + STRIDE];
			const float value = here + (here - next[i]) * keep_row * keep[x] + pull * (around - 4.0f * here) - REST * here;
			next[i] = value;
			froth[i] *= FOAM_FADE;
			tallest = MAX(tallest, MAX(Math::abs(value), Math::abs(value - here)));
			thickest = MAX(thickest, froth[i]);
		}
	}
	now ^= 1;
	calm_steps = tallest < CALM_HEIGHT && thickest < CALM_FOAM ? calm_steps + 1 : 0;
	if (calm_steps >= CALM_STEPS) {
		sleep();
	}
}

bool WaterRipples::advance(double in_seconds) {
	if (!awake) {
		return false;
	}
	spare += in_seconds;
	const int due = int(spare / STEP);
	const int steps = MIN(due, MAX_STEPS);
	spare = due > MAX_STEPS ? 0.0 : spare - steps * STEP;
	for (int i = 0; i < steps && awake; i++) {
		step();
	}
	return steps > 0;
}

float WaterRipples::height_at(const Vector2 &in_point) const {
	if (!awake) {
		return 0.0f;
	}
	// In cells from the middle of the first one.
	const Vector2 at = in_point / cell - Vector2(corner) - Vector2(0.5f, 0.5f);
	const Vector2i low = Vector2i(at.floor());
	if (low.x < -1 || low.y < -1 || low.x >= CELLS || low.y >= CELLS) {
		return 0.0f;
	}
	const float *heights = field[now].ptr() + index_of(low.x, low.y);
	const Vector2 part = at - Vector2(low);
	const float across = float(part.x);
	const float near_row = Math::lerp(heights[0], heights[1], across);
	const float far_row = Math::lerp(heights[STRIDE], heights[STRIDE + 1], across);
	return Math::lerp(near_row, far_row, float(part.y));
}

Vector<uint8_t> WaterRipples::texels() const {
	Vector<uint8_t> data;
	data.resize_initialized(CELLS * CELLS * 4 * sizeof(uint16_t));
	if (!awake) {
		return data;
	}
	uint16_t *out = reinterpret_cast<uint16_t *>(data.ptrw());
	const float *heights = field[now].ptr();
	const float per_meter = 0.5f / cell;
	for (int y = 0; y < CELLS; y++) {
		for (int x = 0; x < CELLS; x++) {
			const int i = index_of(x, y);
			*out++ = Math::make_half_float(heights[i]);
			*out++ = Math::make_half_float((heights[i + 1] - heights[i - 1]) * per_meter);
			*out++ = Math::make_half_float((heights[i + STRIDE] - heights[i - STRIDE]) * per_meter);
			*out++ = Math::make_half_float(foam[i]);
		}
	}
	return data;
}
