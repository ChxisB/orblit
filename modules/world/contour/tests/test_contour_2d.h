/**************************************************************************/
/*  test_contour_2d.h                                                     */

#pragma once

#include "../contour_2d.h"

#include "core/object/message_queue.h"
#include "scene/planar/physics/collision_polygon_planar.h"
#include "scene/resources/image_texture.h"
#include "scene/stage/stage.h"
#include "scene/stage/window.h"
#include "tests/signal_watcher.h"
#include "tests/test_macros.h"

namespace TestContour2D {

// One empty argument list for each emission, as the signal watcher records them.
static Array emitted_once() {
	Array entries;
	entries.push_back(Array());
	return entries;
}

static Ref<ContourStyle> make_filled_style() {
	Ref<ContourStyle> style;
	style.instantiate();
	style->set_fill_texture(ImageTexture::create_from_image(Image::create_empty(16, 8, false, Image::FORMAT_RGBA8)));
	return style;
}

static Ref<ContourPoints> make_triangle() {
	Ref<ContourPoints> points;
	points.instantiate();
	points->add_point(Vector2(0, 0));
	points->add_point(Vector2(32, 0));
	points->add_point(Vector2(32, 32));
	points->set_closed(true);
	return points;
}

TEST_CASE("[Stage][Contour2D] A shape with no points or no style has no surfaces") {
	Contour2D *shape = heap_new(Contour2D);
	CHECK(shape->get_surfaces().is_empty());

	shape->set_points(make_triangle());
	CHECK(shape->get_surfaces().is_empty());

	shape->set_style(make_filled_style());
	CHECK(shape->get_surfaces().size() == 1);

	shape->set_points(Ref<ContourPoints>());
	CHECK(shape->get_surfaces().is_empty());
	heap_delete(shape);
}

TEST_CASE("[Stage][Contour2D] A change to the points or the style rebuilds the surfaces") {
	const Ref<ContourPoints> points = make_triangle();
	const Ref<ContourStyle> style = make_filled_style();
	Contour2D *shape = heap_new(Contour2D);
	shape->set_points(points);
	shape->set_style(style);
	CHECK(shape->get_surfaces()[0].vertices.size() == 3);

	points->add_point(Vector2(0, 32));
	CHECK(shape->get_surfaces()[0].vertices.size() == 4);

	style->set_fill_texture(Ref<Texture2D>());
	CHECK(shape->get_surfaces().is_empty());
	heap_delete(shape);
}

TEST_CASE("[Stage][Contour2D] A change to the points or the style draws the shape again") {
	const Ref<ContourPoints> points = make_triangle();
	const Ref<ContourStyle> style = make_filled_style();
	Contour2D *shape = heap_new(Contour2D);
	Stage::get_singleton()->get_root()->add_child(shape);
	shape->set_points(points);
	shape->set_style(style);
	MessageQueue::get_singleton()->flush();

	SIGNAL_WATCH(shape, "draw");
	points->add_point(Vector2(0, 32));
	MessageQueue::get_singleton()->flush();
	SIGNAL_CHECK("draw", emitted_once());

	style->set_corner_degrees(60.0f);
	MessageQueue::get_singleton()->flush();
	SIGNAL_CHECK("draw", emitted_once());
	SIGNAL_UNWATCH(shape, "draw");

	// A resource that was swapped out no longer redraws the shape.
	shape->set_points(Ref<ContourPoints>());
	MessageQueue::get_singleton()->flush();
	SIGNAL_WATCH(shape, "draw");
	points->add_point(Vector2(0, 64));
	MessageQueue::get_singleton()->flush();
	SIGNAL_CHECK_FALSE("draw");
	SIGNAL_UNWATCH(shape, "draw");
	heap_delete(shape);
}

static CollisionPolygon2D *add_collision_polygon(Contour2D *in_shape) {
	CollisionPolygon2D *polygon = heap_new(CollisionPolygon2D);
	polygon->set_name("Collision");
	in_shape->add_child(polygon);
	return polygon;
}

TEST_CASE("[Stage][Contour2D] A closed shape gives its collision polygon the outline as solids") {
	Contour2D *shape = heap_new(Contour2D);
	Stage::get_singleton()->get_root()->add_child(shape);
	CollisionPolygon2D *polygon = add_collision_polygon(shape);
	shape->set_points(make_triangle());
	shape->set_collision_path(EntityPath("Collision"));
	MessageQueue::get_singleton()->flush();

	// The closing vertex is not repeated.
	REQUIRE(polygon->get_polygon().size() == 3);
	CHECK(polygon->get_polygon()[2] == Vector2(32, 32));
	CHECK(polygon->get_build_mode() == CollisionPolygon2D::BUILD_SOLIDS);
	heap_delete(shape);
}

TEST_CASE("[Stage][Contour2D] An open shape gives its collision polygon the outline as segments") {
	const Ref<ContourPoints> points = make_triangle();
	points->set_closed(false);
	Contour2D *shape = heap_new(Contour2D);
	Stage::get_singleton()->get_root()->add_child(shape);
	CollisionPolygon2D *polygon = add_collision_polygon(shape);
	shape->set_points(points);
	shape->set_collision_path(EntityPath("Collision"));
	MessageQueue::get_singleton()->flush();

	CHECK(polygon->get_polygon().size() == 3);
	CHECK(polygon->get_build_mode() == CollisionPolygon2D::BUILD_SEGMENTS);
	heap_delete(shape);
}

TEST_CASE("[Stage][Contour2D] A change to the points waits for the frame before it updates the collision polygon") {
	const Ref<ContourPoints> points = make_triangle();
	Contour2D *shape = heap_new(Contour2D);
	Stage::get_singleton()->get_root()->add_child(shape);
	CollisionPolygon2D *polygon = add_collision_polygon(shape);
	shape->set_points(points);
	shape->set_collision_path(EntityPath("Collision"));
	MessageQueue::get_singleton()->flush();

	points->add_point(Vector2(0, 32));
	points->add_point(Vector2(0, 16));
	CHECK(polygon->get_polygon().size() == 3);
	MessageQueue::get_singleton()->flush();
	CHECK(polygon->get_polygon().size() == 5);

	// With the path cleared the polygon stays as it was.
	shape->set_collision_path(EntityPath());
	points->add_point(Vector2(0, 8));
	MessageQueue::get_singleton()->flush();
	CHECK(polygon->get_polygon().size() == 5);
	heap_delete(shape);
}

TEST_CASE("[Stage][Contour2D] Clearing the points empties the collision polygon") {
	Contour2D *shape = heap_new(Contour2D);
	Stage::get_singleton()->get_root()->add_child(shape);
	CollisionPolygon2D *polygon = add_collision_polygon(shape);
	shape->set_points(make_triangle());
	shape->set_collision_path(EntityPath("Collision"));
	MessageQueue::get_singleton()->flush();
	REQUIRE(polygon->get_polygon().size() == 3);

	shape->set_points(Ref<ContourPoints>());
	MessageQueue::get_singleton()->flush();
	CHECK(polygon->get_polygon().is_empty());
	heap_delete(shape);
}

TEST_CASE("[Stage][Contour2D] A collision path that finds nothing, or the wrong entity, is ignored") {
	Contour2D *shape = heap_new(Contour2D);
	Stage::get_singleton()->get_root()->add_child(shape);
	Entity2D *other = heap_new(Entity2D);
	other->set_name("Other");
	shape->add_child(other);
	shape->set_points(make_triangle());

	shape->set_collision_path(EntityPath("Missing"));
	MessageQueue::get_singleton()->flush();
	shape->set_collision_path(EntityPath("Other"));
	MessageQueue::get_singleton()->flush();
	CHECK(shape->get_collision_path() == EntityPath("Other"));
	heap_delete(shape);
}

} // namespace TestContour2D
