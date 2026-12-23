/**************************************************************************/
/*  test_camera_planar.cpp                                                */

#include "tests/test_macros.h"

TEST_FORCE_LINK(test_camera_planar)

#include "scene/planar/camera_planar.h"
#include "scene/stage/stage.h"
#include "scene/stage/viewport.h"
#include "scene/stage/window.h"
#include "tests/test_tools.h"

namespace TestCamera2D {

constexpr float VIEW_WIDTH = 400.0f;
constexpr float VIEW_HEIGHT = 200.0f;

// The camera shows a window of this size, so the screen center of an unmoved camera
// sits at half of it from the window corner that an anchor or limit pins.
constexpr float HALF_VIEW_WIDTH = VIEW_WIDTH / 2.0f;
constexpr float HALF_VIEW_HEIGHT = VIEW_HEIGHT / 2.0f;

constexpr Side ALL_SIDES[] = { SIDE_LEFT, SIDE_TOP, SIDE_RIGHT, SIDE_BOTTOM };

// A camera works on the drawing area of the viewport it sits in, so the rig owns both.
// The destructor frees the camera first, as the tree would. Copying would free the nodes
// twice, so the copy operations are deleted. The move operations are deleted with them,
// because a moved-from rig would leave null nodes behind.
struct ViewRig {
	SubViewport *viewport = heap_new(SubViewport);
	Camera2D *camera = heap_new(Camera2D);

	ViewRig() {
		viewport->set_size(Vector2(VIEW_WIDTH, VIEW_HEIGHT));
		Stage::get_singleton()->get_root()->add_child(viewport);
		viewport->add_child(camera);
	}

	~ViewRig() {
		heap_delete(camera);
		heap_delete(viewport);
	}

	ViewRig(const ViewRig &) = delete;
	ViewRig &operator=(const ViewRig &) = delete;
	ViewRig(ViewRig &&) = delete;
	ViewRig &operator=(ViewRig &&) = delete;
};

// The transform a viewport applies to everything it draws so that the camera's view fills it.
Transform2D expected_drawing_transform(const Vector2 &in_x_axis, const Vector2 &in_y_axis) {
	return Transform2D(in_x_axis, in_y_axis, Vector2(HALF_VIEW_WIDTH, HALF_VIEW_HEIGHT));
}

// A yes or no setting reached through a setter and a getter.
struct FlagAccess {
	const char *name;
	void (Camera2D::*setter)(bool);
	bool (Camera2D::*getter)() const;
};

const FlagAccess FLAGS[] = {
	{ "enabled", &Camera2D::set_enabled, &Camera2D::is_enabled },
	{ "ignore rotation", &Camera2D::set_ignore_rotation, &Camera2D::is_ignoring_rotation },
	{ "limit enabled", &Camera2D::set_limit_enabled, &Camera2D::is_limit_enabled },
	{ "limit smoothing", &Camera2D::set_limit_smoothing_enabled, &Camera2D::is_limit_smoothing_enabled },
	{ "position smoothing", &Camera2D::set_position_smoothing_enabled, &Camera2D::is_position_smoothing_enabled },
	{ "rotation smoothing", &Camera2D::set_rotation_smoothing_enabled, &Camera2D::is_rotation_smoothing_enabled },
	{ "horizontal drag", &Camera2D::set_drag_horizontal_enabled, &Camera2D::is_drag_horizontal_enabled },
	{ "vertical drag", &Camera2D::set_drag_vertical_enabled, &Camera2D::is_drag_vertical_enabled },
	{ "margin drawing", &Camera2D::set_margin_drawing_enabled, &Camera2D::is_margin_drawing_enabled },
	{ "limit drawing", &Camera2D::set_limit_drawing_enabled, &Camera2D::is_limit_drawing_enabled },
	{ "screen drawing", &Camera2D::set_screen_drawing_enabled, &Camera2D::is_screen_drawing_enabled },
};

TEST_CASE("[Stage][Camera2D] A new camera has the default settings") {
	ViewRig rig;
	const Camera2D &camera = *rig.camera;
	CHECK(camera.get_anchor_mode() == Camera2D::ANCHOR_MODE_DRAG_CENTER);
	CHECK(camera.get_process_callback() == Camera2D::CAMERA2D_PROCESS_IDLE);
	CHECK(camera.get_zoom() == Vector2(1, 1));
	CHECK(camera.get_offset() == Vector2(0, 0));
	CHECK(camera.is_enabled());
	CHECK(camera.is_ignoring_rotation());
	CHECK(camera.is_limit_enabled());
	CHECK(camera.get_limit(SIDE_LEFT) == -10000000);
	CHECK(camera.get_limit(SIDE_TOP) == -10000000);
	CHECK(camera.get_limit(SIDE_RIGHT) == 10000000);
	CHECK(camera.get_limit(SIDE_BOTTOM) == 10000000);
	CHECK(Math::is_equal_approx(camera.get_position_smoothing_speed(), real_t(5.0)));
	CHECK(Math::is_equal_approx(camera.get_rotation_smoothing_speed(), real_t(5.0)));
	CHECK(camera.get_drag_horizontal_offset() == 0.0f);
	CHECK(camera.get_drag_vertical_offset() == 0.0f);
	for (const Side side : ALL_SIDES) {
		CHECK(Math::is_equal_approx(camera.get_drag_margin(side), real_t(0.2)));
	}
}

TEST_CASE("[Stage][Camera2D] The first camera in a viewport becomes current") {
	ViewRig rig;
	CHECK(rig.camera->is_current());
}

TEST_CASE("[Stage][Camera2D] Every yes or no setting can be switched both ways") {
	ViewRig rig;
	for (const FlagAccess &flag : FLAGS) {
		for (const bool value : { false, true, false }) {
			(rig.camera->*flag.setter)(value);
			CHECK_MESSAGE((rig.camera->*flag.getter)() == value, flag.name);
		}
	}
}

TEST_CASE("[Stage][Camera2D] Both anchor modes can be selected") {
	ViewRig rig;
	for (const Camera2D::AnchorMode mode : { Camera2D::ANCHOR_MODE_FIXED_TOP_LEFT, Camera2D::ANCHOR_MODE_DRAG_CENTER }) {
		rig.camera->set_anchor_mode(mode);
		CHECK(rig.camera->get_anchor_mode() == mode);
	}
}

TEST_CASE("[Stage][Camera2D] Both process callbacks can be selected") {
	ViewRig rig;
	for (const Camera2D::Camera2DProcessCallback callback : { Camera2D::CAMERA2D_PROCESS_PHYSICS, Camera2D::CAMERA2D_PROCESS_IDLE }) {
		rig.camera->set_process_callback(callback);
		CHECK(rig.camera->get_process_callback() == callback);
	}
}

TEST_CASE("[Stage][Camera2D] Each drag margin is stored for its own side") {
	ViewRig rig;
	const float margins[] = { 0.8f, 0.1f, 0.65f, 0.4f };
	for (int i = 0; i < 4; i++) {
		rig.camera->set_drag_margin(ALL_SIDES[i], margins[i]);
	}
	for (int i = 0; i < 4; i++) {
		CHECK(rig.camera->get_drag_margin(ALL_SIDES[i]) == margins[i]);
	}
}

TEST_CASE("[Stage][Camera2D] Each limit is stored for its own side") {
	ViewRig rig;
	const int limits[] = { -120, -45, 310, 205 };
	for (int i = 0; i < 4; i++) {
		rig.camera->set_limit(ALL_SIDES[i], limits[i]);
	}
	for (int i = 0; i < 4; i++) {
		CHECK(rig.camera->get_limit(ALL_SIDES[i]) == limits[i]);
	}
}

TEST_CASE("[Stage][Camera2D] Drag offsets are stored as given") {
	ViewRig rig;
	Camera2D &camera = *rig.camera;
	for (const float offset : { 0.5f, -0.5f }) {
		camera.set_drag_horizontal_offset(offset);
		camera.set_drag_vertical_offset(-offset);
		CHECK(camera.get_drag_horizontal_offset() == offset);
		CHECK(camera.get_drag_vertical_offset() == -offset);
	}
}

TEST_CASE("[Stage][Camera2D] Smoothing speeds are stored as given") {
	ViewRig rig;
	rig.camera->set_position_smoothing_speed(20.0f);
	rig.camera->set_rotation_smoothing_speed(12.5f);
	CHECK(rig.camera->get_position_smoothing_speed() == 20.0f);
	CHECK(rig.camera->get_rotation_smoothing_speed() == 12.5f);
}

TEST_CASE("[Stage][Camera2D] Zoom and offset are stored as given") {
	ViewRig rig;
	rig.camera->set_zoom(Vector2(4, 2.5f));
	rig.camera->set_offset(Vector2(-30, 100));
	CHECK(rig.camera->get_zoom() == Vector2(4, 2.5f));
	CHECK(rig.camera->get_offset() == Vector2(-30, 100));
}

TEST_CASE("[Stage][Camera2D] The anchor decides which point of the view sits at the camera") {
	ViewRig rig;
	Camera2D &camera = *rig.camera;

	camera.set_anchor_mode(Camera2D::ANCHOR_MODE_DRAG_CENTER);
	CHECK(camera.get_camera_screen_center().is_equal_approx(Vector2(0, 0)));
	CHECK(camera.get_camera_position().is_equal_approx(Vector2(0, 0)));

	camera.set_anchor_mode(Camera2D::ANCHOR_MODE_FIXED_TOP_LEFT);
	CHECK(camera.get_camera_screen_center().is_equal_approx(Vector2(HALF_VIEW_WIDTH, HALF_VIEW_HEIGHT)));
	CHECK(camera.get_camera_position().is_equal_approx(Vector2(0, 0)));
}

TEST_CASE("[Stage][Camera2D] The offset moves the screen center but not the camera position") {
	ViewRig rig;
	Camera2D &camera = *rig.camera;
	for (const Vector2 &offset : { Vector2(40, -70), Vector2(-100, 300), Vector2(0, 0) }) {
		camera.set_offset(offset);
		CHECK(camera.get_camera_screen_center().is_equal_approx(offset));
		CHECK(camera.get_camera_position().is_equal_approx(Vector2(0, 0)));
	}
}

TEST_CASE("[Stage][Camera2D] A limit keeps the view from crossing the edge it guards") {
	struct LimitCase {
		Side side;
		int limit;
		Vector2 center_of_view;
	};
	// The camera stays at the origin. A limit that the matching edge of the view would cross
	// pushes the view back, so the middle of the view sits half a view size inside the limit.
	// A limit that the view does not reach changes nothing.
	const LimitCase cases[] = {
		{ SIDE_LEFT, 100, Vector2(100 + HALF_VIEW_WIDTH, 0) },
		{ SIDE_LEFT, -300, Vector2(0, 0) },
		{ SIDE_TOP, 50, Vector2(0, 50 + HALF_VIEW_HEIGHT) },
		{ SIDE_RIGHT, 150, Vector2(150 - HALF_VIEW_WIDTH, 0) },
		{ SIDE_BOTTOM, 60, Vector2(0, 60 - HALF_VIEW_HEIGHT) },
		{ SIDE_RIGHT, 500, Vector2(0, 0) },
	};
	for (const LimitCase &entry : cases) {
		ViewRig rig;
		rig.camera->set_limit(entry.side, entry.limit);
		CHECK_MESSAGE(rig.camera->get_camera_screen_center().is_equal_approx(entry.center_of_view), vformat("side %d, limit %d", int(entry.side), entry.limit));
		CHECK_MESSAGE(rig.camera->get_camera_position().is_equal_approx(Vector2(0, 0)), vformat("side %d, limit %d", int(entry.side), entry.limit));
	}
}

TEST_CASE("[Stage][Camera2D] Horizontal drag lets the target move inside the margins") {
	struct DragCase {
		float target_x;
		float camera_x;
	};
	// The right margin is half of the half width, so the camera waits until the target is 100 away.
	// The left margin is a fifth of it, which makes 40.
	const DragCase cases[] = {
		{ 0, 0 },
		{ 100, 0 },
		{ 101, 1 },
		{ 160, 60 },
		{ -40, 0 },
		{ -41, -1 },
		{ -90, -50 },
	};
	for (const DragCase &entry : cases) {
		ViewRig rig;
		Camera2D &camera = *rig.camera;
		camera.set_drag_horizontal_enabled(true);
		camera.set_drag_margin(SIDE_RIGHT, 0.5f);
		camera.set_position(Vector2(entry.target_x, 70));
		camera.force_update_scroll();
		CHECK_MESSAGE(camera.get_camera_position().is_equal_approx(Vector2(entry.camera_x, 70)), vformat("target %s", entry.target_x));
		CHECK_MESSAGE(camera.get_camera_screen_center().is_equal_approx(Vector2(entry.camera_x, 70)), vformat("target %s", entry.target_x));
	}
}

TEST_CASE("[Stage][Camera2D] Vertical drag lets the target move inside the margins") {
	struct DragCase {
		float target_y;
		float camera_y;
	};
	// The top margin is a third of the half height, so the camera waits until the target is 30 away.
	// The bottom margin keeps its default of a fifth, which makes 20.
	const DragCase cases[] = {
		{ 0, 0 },
		{ -30, 0 },
		{ -55, -25 },
		{ 20, 0 },
		{ 50, 30 },
	};
	for (const DragCase &entry : cases) {
		ViewRig rig;
		Camera2D &camera = *rig.camera;
		camera.set_drag_vertical_enabled(true);
		camera.set_drag_margin(SIDE_TOP, 0.3f);
		camera.set_position(Vector2(-15, entry.target_y));
		camera.force_update_scroll();
		CHECK_MESSAGE(camera.get_camera_position().is_equal_approx(Vector2(-15, entry.camera_y)), vformat("target %s", entry.target_y));
		CHECK_MESSAGE(camera.get_camera_screen_center().is_equal_approx(Vector2(-15, entry.camera_y)), vformat("target %s", entry.target_y));
	}
}

TEST_CASE("[Stage][Camera2D] A dragged camera stays put while the target moves back inside the margins") {
	ViewRig rig;
	Camera2D &camera = *rig.camera;
	camera.set_drag_horizontal_enabled(true);
	camera.set_drag_margin(SIDE_RIGHT, 0.5f);

	camera.set_position(Vector2(160, 0));
	camera.force_update_scroll();
	CHECK(camera.get_camera_position().is_equal_approx(Vector2(60, 0)));

	// The camera is at 60 now, so the zone runs from 20 to 160.
	camera.set_position(Vector2(30, 0));
	camera.force_update_scroll();
	CHECK(camera.get_camera_position().is_equal_approx(Vector2(60, 0)));
}

TEST_CASE("[Stage][Camera2D] align puts the camera on its target") {
	ViewRig rig;
	Camera2D &camera = *rig.camera;
	camera.set_drag_horizontal_enabled(true);
	camera.set_drag_margin(SIDE_RIGHT, 0.5f);

	camera.set_position(Vector2(160, 0));
	camera.force_update_scroll();
	CHECK_FALSE(camera.get_camera_position().is_equal_approx(Vector2(160, 0)));

	camera.align();
	CHECK(camera.get_camera_position().is_equal_approx(Vector2(160, 0)));
	CHECK(camera.get_camera_screen_center().is_equal_approx(Vector2(160, 0)));
}

TEST_CASE("[Stage][Camera2D] An unmoved camera centers the drawing on the view") {
	ViewRig rig;
	CHECK(rig.viewport->get_canvas_transform().is_equal_approx(expected_drawing_transform(Vector2(1, 0), Vector2(0, 1))));
}

TEST_CASE("[Stage][Camera2D] Zoom scales the drawing around the middle of the view") {
	ViewRig rig;
	for (const Vector2 &zoom : { Vector2(0.25f, 4), Vector2(3, 3), Vector2(1, 1) }) {
		rig.camera->set_zoom(zoom);
		const Transform2D expected = expected_drawing_transform(Vector2(zoom.x, 0), Vector2(0, zoom.y));
		CHECK_MESSAGE(rig.viewport->get_canvas_transform().is_equal_approx(expected), vformat("zoom %s", zoom));
	}
}

TEST_CASE("[Stage][Camera2D] A camera that ignores rotation leaves the drawing unrotated") {
	ViewRig rig;
	rig.camera->set_rotation(Math::PI / 2);
	CHECK(rig.viewport->get_canvas_transform().is_equal_approx(expected_drawing_transform(Vector2(1, 0), Vector2(0, 1))));
}

TEST_CASE("[Stage][Camera2D] A camera that follows rotation turns the drawing the other way") {
	ViewRig rig;
	rig.camera->set_ignore_rotation(false);
	for (const float angle : { float(Math::PI / 2), float(-Math::PI), 0.3f, 0.0f }) {
		rig.camera->set_rotation(angle);
		rig.camera->force_update_scroll();
		const Transform2D expected(-angle, Vector2(HALF_VIEW_WIDTH, HALF_VIEW_HEIGHT));
		CHECK_MESSAGE(rig.viewport->get_canvas_transform().is_equal_approx(expected), vformat("angle %s", angle));
	}
}

TEST_CASE("[Stage][Camera2D] align places a drag offset where following does") {
	ViewRig rig;
	Camera2D &camera = *rig.camera;
	camera.set_drag_vertical_enabled(true);
	camera.set_drag_margin(SIDE_TOP, 0.5f);
	camera.set_drag_vertical_offset(-0.5f);
	const Vector2 followed = camera.get_camera_position();

	camera.align();
	CHECK(camera.get_camera_position().is_equal_approx(followed));
}

TEST_CASE("[Stage][Camera2D] A drag offset of one sits on the drag margin at any zoom") {
	ViewRig rig;
	Camera2D &camera = *rig.camera;
	camera.set_zoom(Vector2(2, 2));
	camera.set_drag_margin(SIDE_LEFT, 0.5f);
	camera.set_drag_horizontal_offset(1.0f);

	// Half the view covers 100 world units at this zoom. The margin is half of that.
	CHECK(camera.get_camera_position().is_equal_approx(Vector2(50, 0)));
}

TEST_CASE("[Stage][Camera2D] Resetting smoothing shows the destination at once") {
	ViewRig rig;
	Camera2D &camera = *rig.camera;
	camera.set_position_smoothing_enabled(true);
	camera.set_position(Vector2(100, 0));
	camera.reset_smoothing();

	CHECK(rig.viewport->get_canvas_transform().get_origin().is_equal_approx(Vector2(100, 100)));
}

TEST_CASE("[Stage][Camera2D] A view anchored at its corner stays inside the far limits") {
	ViewRig rig;
	rig.camera->set_anchor_mode(Camera2D::ANCHOR_MODE_FIXED_TOP_LEFT);
	rig.camera->set_limit(SIDE_RIGHT, 300);
	rig.camera->set_limit(SIDE_BOTTOM, 150);
	CHECK(rig.camera->get_camera_screen_center().is_equal_approx(Vector2(100, 50)));
}

TEST_CASE("[Stage][Camera2D] Limits hold a view that is turned or mirrored") {
	const Vector2 inside_the_limit(HALF_VIEW_WIDTH - 100, 0);
	{
		ViewRig rig;
		rig.camera->set_ignore_rotation(false);
		rig.camera->set_rotation(Math::PI);
		rig.camera->set_limit(SIDE_LEFT, -100);
		rig.camera->force_update_scroll();
		CHECK(rig.camera->get_camera_screen_center().is_equal_approx(inside_the_limit));
	}
	{
		ViewRig rig;
		rig.camera->set_zoom(Vector2(-1, 1));
		rig.camera->set_limit(SIDE_LEFT, -100);
		CHECK(rig.camera->get_camera_screen_center().is_equal_approx(inside_the_limit));
	}
}

TEST_CASE("[Stage][Camera2D] A mirrored zoom stays mirrored on the same axis when turned") {
	ViewRig rig;
	rig.camera->set_ignore_rotation(false);
	rig.camera->set_zoom(Vector2(-1, 1));
	rig.camera->set_rotation(Math::PI / 2);
	rig.camera->force_update_scroll();
	// The camera's right is down in the world, and the mirror puts it on the left.
	CHECK(rig.viewport->get_canvas_transform().xform(Vector2(0, 10)).is_equal_approx(Vector2(HALF_VIEW_WIDTH - 10, HALF_VIEW_HEIGHT)));
}

TEST_CASE("[Stage][Camera2D] A mirrored zoom does not push a dragged camera off its target") {
	ViewRig rig;
	rig.camera->set_drag_horizontal_enabled(true);
	rig.camera->set_zoom(Vector2(-1, 1));
	rig.camera->force_update_scroll();
	CHECK(rig.camera->get_camera_position().is_equal_approx(Vector2(0, 0)));
}

TEST_CASE("[Stage][Camera2D] A long tick arrives at the target without passing it") {
	ViewRig rig;
	Camera2D &camera = *rig.camera;
	camera.set_ignore_rotation(false);
	camera.set_position_smoothing_enabled(true);
	camera.set_position_smoothing_speed(100);
	camera.set_rotation_smoothing_enabled(true);
	camera.set_rotation_smoothing_speed(100);
	camera.set_position(Vector2(100, 0));
	camera.set_rotation(1);

	Stage::get_singleton()->process(0.05);
	CHECK(camera.get_camera_screen_center().is_equal_approx(Vector2(100, 0)));
	CHECK(Math::is_equal_approx(camera.get_screen_rotation(), real_t(1)));
}

TEST_CASE("[Stage][Camera2D] A turned camera starts at its own angle") {
	ViewRig rig;
	Camera2D *camera = rig.camera;
	rig.viewport->remove_child(camera);
	camera->set_ignore_rotation(false);
	camera->set_rotation_smoothing_enabled(true);
	camera->set_rotation(1);
	rig.viewport->add_child(camera);
	CHECK(Math::is_equal_approx(camera->get_screen_rotation(), real_t(1)));
}

TEST_CASE("[Stage][Camera2D] Changing a setting does not count as a smoothing tick") {
	ViewRig rig;
	Camera2D &camera = *rig.camera;
	camera.set_position_smoothing_enabled(true);
	Stage::get_singleton()->process(0.1);
	camera.set_position(Vector2(100, 0));

	camera.set_limit_enabled(false);
	camera.set_limit_smoothing_enabled(true);
	camera.set_anchor_mode(Camera2D::ANCHOR_MODE_FIXED_TOP_LEFT);
	camera.set_anchor_mode(Camera2D::ANCHOR_MODE_DRAG_CENTER);

	// A tick of no length shows where smoothing has got to.
	Stage::get_singleton()->process(0);
	CHECK(camera.get_camera_screen_center().is_equal_approx(Vector2(0, 0)));
}

TEST_CASE("[Stage][Camera2D] A null custom viewport means the camera's own") {
	ViewRig rig;
	ErrorDetector detector;
	rig.camera->set_custom_viewport(nullptr);
	CHECK_FALSE(detector.has_error);
	CHECK(rig.camera->is_current());
}

TEST_CASE("[Stage][Camera2D] A camera moved to another viewport lets go of the first") {
	ViewRig rig;
	SubViewport *other = heap_new(SubViewport);
	Stage::get_singleton()->get_root()->add_child(other);
	rig.camera->set_custom_viewport(other);
	CHECK(rig.viewport->get_camera_2d() == nullptr);

	rig.camera->set_custom_viewport(nullptr);
	heap_delete(other);
}

TEST_CASE("[Stage][Camera2D] A custom viewport outside the stage is let go of too") {
	ViewRig rig;
	SubViewport *outside = heap_new(SubViewport);
	ErrorDetector detector;
	rig.camera->set_custom_viewport(outside);
	rig.camera->make_current();
	CHECK_FALSE(detector.has_error);
	rig.camera->clear_current();
	CHECK(outside->get_camera_2d() == nullptr);

	rig.camera->set_custom_viewport(nullptr);
	heap_delete(outside);
}

TEST_CASE("[Stage][Camera2D] A freed custom viewport is forgotten") {
	ViewRig rig;
	SubViewport *other = heap_new(SubViewport);
	Stage::get_singleton()->get_root()->add_child(other);
	rig.camera->set_custom_viewport(other);
	heap_delete(other);

	CHECK(rig.camera->get_custom_viewport() == nullptr);
	CHECK_FALSE(rig.camera->is_current());
	rig.viewport->remove_child(rig.camera);
	rig.viewport->add_child(rig.camera);
	CHECK(rig.camera->is_current());
}

TEST_CASE("[Stage][Camera2D] Only the current camera processes under physics interpolation") {
	Stage::get_singleton()->set_physics_interpolation_enabled(true);
	{
		ViewRig rig;
		Camera2D *second = heap_new(Camera2D);
		rig.viewport->add_child(second);

		rig.camera->set_enabled(false);
		CHECK(second->is_current());
		CHECK(second->is_internal_step_enabled());

		rig.camera->set_enabled(true);
		rig.camera->make_current();
		CHECK_FALSE(second->is_internal_step_enabled());
		heap_delete(second);
	}
	Stage::get_singleton()->set_physics_interpolation_enabled(false);
}

TEST_CASE("[Stage][Camera2D] Interpolated rotation is smoothed once per physics tick") {
	Stage::get_singleton()->set_physics_interpolation_enabled(true);
	{
		ViewRig rig;
		rig.camera->set_ignore_rotation(false);
		rig.camera->set_rotation_smoothing_enabled(true);
		Stage::get_singleton()->process(0.5);
		rig.camera->set_rotation(1);
		Stage::get_singleton()->physics_process(0.02);
		CHECK(rig.camera->get_screen_rotation() < 0.5);
	}
	Stage::get_singleton()->set_physics_interpolation_enabled(false);
}

} // namespace TestCamera2D
