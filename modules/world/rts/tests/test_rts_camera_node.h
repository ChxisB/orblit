/**************************************************************************/
/*  test_rts_camera_node.h                                                */

#pragma once

#include "../rts_camera_3d.h"

#include "scene/stage/stage.h"
#include "scene/stage/window.h"
#include "tests/test_macros.h"

namespace TestRtsCameraNode {

struct Rig {
	RtsCamera3D *rig = heap_new(RtsCamera3D);
	Camera3D *camera = heap_new(Camera3D);

	Rig() {
		rig->add_child(camera);
		Stage::get_singleton()->get_root()->add_child(rig);
	}

	~Rig() { heap_delete(rig); }
};

TEST_CASE("[Stage][RtsCamera] The first update lands on the goal, then the view eases") {
	Rig fixture;
	fixture.rig->focus_on(Vector3(20, 0, 0));
	fixture.rig->update_view(0.016f);
	const Vector3 landed = fixture.rig->get_global_position();
	fixture.rig->focus_on(Vector3(-20, 0, 0));
	fixture.rig->update_view(0.016f);
	const Vector3 eased = fixture.rig->get_global_position();
	CHECK(eased.x < landed.x);
	CHECK(eased.x > landed.x - 40.0f);
}

TEST_CASE("[Stage][RtsCamera] The camera looks at the focus") {
	Rig fixture;
	fixture.rig->focus_on(Vector3(5, 0, -7));
	fixture.rig->set_yaw(0.8f);
	fixture.rig->update_view(0.016f);
	const Vector2 center = Vector2(Stage::get_singleton()->get_root()->get_size()) * 0.5f;
	const Vector3 hit = fixture.rig->get_ground_point(center);
	CHECK(hit.distance_to(Vector3(5, 0, -7)) < 0.05f);
	// A corner of the screen is a different ground point, so the center match is not the fallback.
	CHECK(fixture.rig->get_ground_point(Vector2(0, Stage::get_singleton()->get_root()->get_size().y)).distance_to(Vector3(5, 0, -7)) > 1.0f);
}

TEST_CASE("[Stage][RtsCamera] A ground point with no camera child is the focus") {
	RtsCamera3D *rig = heap_new(RtsCamera3D);
	Stage::get_singleton()->get_root()->add_child(rig);
	rig->focus_on(Vector3(2, 0, 3));
	CHECK(rig->get_ground_point(Vector2(10, 10)) == Vector3(2, 0, 3));
	heap_delete(rig);
}

TEST_CASE("[Stage][RtsCamera] Pan stays inside the bounds") {
	Rig fixture;
	fixture.rig->set_bounds(Rect2(-10, -10, 20, 20));
	fixture.rig->pan(Vector2(1, 0), 100.0f);
	CHECK(fixture.rig->get_focus().x == 10.0f);
	fixture.rig->focus_on(Vector3(500, 0, -500));
	CHECK(fixture.rig->get_focus() == Vector3(10, 0, -10));
	fixture.rig->set_bounds(Rect2(-1, -1, 2, 2));
	CHECK(fixture.rig->get_focus() == Vector3(1, 0, -1));
}

TEST_CASE("[Stage][RtsCamera] Zoom stays between zero and one and a positive step zooms in") {
	Rig fixture;
	fixture.rig->set_zoom(0.5f);
	fixture.rig->zoom_by(1.0f);
	CHECK(fixture.rig->get_zoom() < 0.5f);
	fixture.rig->zoom_by(1000.0f);
	CHECK(fixture.rig->get_zoom() == 0.0f);
	fixture.rig->zoom_by(-1000.0f);
	CHECK(fixture.rig->get_zoom() == 1.0f);
}

TEST_CASE("[Stage][RtsCamera] Input that is not a number changes nothing") {
	Rig fixture;
	fixture.rig->focus_on(Vector3(1, 0, 1));
	fixture.rig->pan(Vector2(Math::NaN, 0), 0.1f);
	fixture.rig->pan(Vector2(1, 0), -1.0f);
	fixture.rig->focus_on(Vector3(Math::INF, 0, 0));
	fixture.rig->zoom_by(Math::NaN);
	fixture.rig->rotate_view(Math::INF);
	CHECK(fixture.rig->get_focus() == Vector3(1, 0, 1));
	CHECK(fixture.rig->get_zoom() == 0.5f);
	CHECK(fixture.rig->get_yaw() == 0.0f);
}

TEST_CASE("[Stage][RtsCamera] The height range keeps its order") {
	Rig fixture;
	fixture.rig->set_min_height(30.0f);
	CHECK(fixture.rig->get_max_height() >= 30.0f);
	fixture.rig->set_max_height(1.0f);
	CHECK(fixture.rig->get_max_height() == 30.0f);
	fixture.rig->set_min_height(-5.0f);
	CHECK(fixture.rig->get_min_height() > 0.0f);
}

TEST_CASE("[Stage][RtsCamera] The edge intent comes from the mouse spot and the margin") {
	Rig fixture;
	fixture.rig->set_edge_margin(0.1f);
	CHECK(fixture.rig->get_edge_intent(Vector2(500, 300), Size2(1000, 600)) == Vector2());
	CHECK(fixture.rig->get_edge_intent(Vector2(1000, 300), Size2(1000, 600)) == Vector2(1, 0));
	CHECK(fixture.rig->get_edge_intent(Vector2(500, 0), Size2(1000, 600)) == Vector2(0, 1));
	CHECK(fixture.rig->get_edge_intent(Vector2(0, 0), Size2()) == Vector2());
}

} // namespace TestRtsCameraNode
