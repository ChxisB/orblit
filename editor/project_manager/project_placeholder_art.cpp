/**************************************************************************/
/*  project_placeholder_art.cpp                                           */

#include "editor/project_manager/project_placeholder_art.h"

#include "core/math/random_pcg.h"
#include "scene/ui/control.h"

namespace ProjectPlaceholderArt {

static constexpr int SHAPE_COUNT = 5;
// Stands for a circle in the number of sides.
static constexpr int CIRCLE_SIDES = 2;

struct PlaceholderShape {
	Color color;
	Point2 center;
	real_t radius = 0;
	int sides = CIRCLE_SIDES;
	float turn = 0;
};

// The order of the random draws fixes the look of every project, so keep it.
static PlaceholderShape roll_placeholder_shape(RandomPCG &r_rng, float in_hue, const Size2 &in_size) {
	PlaceholderShape shape;
	shape.color = Color::from_hsv(Math::fposmod(in_hue + r_rng.random(-0.12f, 0.12f), 1.0f), r_rng.random(0.45f, 0.8f), r_rng.random(0.4f, 0.95f));
	shape.center = in_size * Vector2(r_rng.randf(), r_rng.randf());
	shape.radius = in_size.y * r_rng.random(0.12f, 0.38f);
	shape.sides = r_rng.random(2, 4);
	shape.turn = float(r_rng.randf() * Math::TAU);
	return shape;
}

static void draw_placeholder_shape(Control *in_canvas, const PlaceholderShape &in_shape) {
	if (in_shape.sides == CIRCLE_SIDES) {
		in_canvas->draw_circle(in_shape.center, in_shape.radius, in_shape.color, true, -1, true);
		return;
	}
	Vector<Point2> points;
	for (int corner = 0; corner < in_shape.sides; corner++) {
		points.push_back(in_shape.center + Vector2(in_shape.radius, 0).rotated(real_t(in_shape.turn + Math::TAU * corner / in_shape.sides)));
	}
	in_canvas->draw_colored_polygon(points, in_shape.color);
	// A filled polygon has hard edges. An outline in the same color smooths them.
	points.push_back(points[0]);
	in_canvas->draw_polyline(points, in_shape.color, 1.0, true);
}

void draw(Control *in_canvas, uint32_t in_seed) {
	RandomPCG rng(in_seed);
	const Size2 size = in_canvas->get_size();
	const float hue = rng.randf();
	in_canvas->draw_rect(Rect2(Point2(), size), Color::from_hsv(hue, 0.45, 0.18));
	for (int i = 0; i < SHAPE_COUNT; i++) {
		draw_placeholder_shape(in_canvas, roll_placeholder_shape(rng, hue, size));
	}
}

} // namespace ProjectPlaceholderArt
