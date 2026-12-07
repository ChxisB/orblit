/**************************************************************************/
/*  test_rts_camera.h                                                     */

#pragma once

#include "../rts_camera_math.h"

#include "tests/test_macros.h"

namespace TestRtsCamera {

static bool is_same_place(const Vector3 &in_a_arg, const Vector3 &in_b_arg) {
	return (in_a_arg - in_b_arg).length() < 0.001f;
}

TEST_CASE("[RtsCamera] Edge scroll is zero inside the margin and full at the edge") {
	CHECK(RtsCameraMath::get_edge_scroll(Vector2(0.5f, 0.5f), 0.1f) == Vector2());
	CHECK(RtsCameraMath::get_edge_scroll(Vector2(0.1f, 0.9f), 0.1f) == Vector2());
	CHECK(RtsCameraMath::get_edge_scroll(Vector2(0.0f, 0.5f), 0.1f) == Vector2(-1, 0));
	CHECK(RtsCameraMath::get_edge_scroll(Vector2(1.0f, 0.5f), 0.1f) == Vector2(1, 0));
	// The top edge is forward.
	CHECK(RtsCameraMath::get_edge_scroll(Vector2(0.5f, 0.0f), 0.1f) == Vector2(0, 1));
	CHECK(RtsCameraMath::get_edge_scroll(Vector2(0.5f, 1.0f), 0.1f) == Vector2(0, -1));
	const Vector2 corner = RtsCameraMath::get_edge_scroll(Vector2(1.0f, 0.0f), 0.1f);
	CHECK(corner == Vector2(1, 1));
}

TEST_CASE("[RtsCamera] Edge scroll grows through the margin and stays full past the edge") {
	const Vector2 half = RtsCameraMath::get_edge_scroll(Vector2(0.05f, 0.5f), 0.1f);
	CHECK(Math::is_equal_approx(half.x, real_t(-0.5)));
	CHECK(RtsCameraMath::get_edge_scroll(Vector2(-0.4f, 1.7f), 0.1f) == Vector2(-1, -1));
	CHECK(RtsCameraMath::get_edge_scroll(Vector2(0.0f, 0.0f), 0.0f) == Vector2());
	CHECK(RtsCameraMath::get_edge_scroll(Vector2(Math::NaN, 0.0f), 0.1f) == Vector2());
}

TEST_CASE("[RtsCamera] Pan follows the rotation") {
	RtsCameraSettings settings;
	settings.pan_rate = 1.0f;
	RtsCameraPose pose;
	pose.zoom = 0.0f;
	const float speed = settings.min_height;
	CHECK(is_same_place(RtsCameraMath::get_pan_motion(settings, pose, Vector2(0, 1), 1.0f), Vector3(0, 0, -speed)));
	CHECK(is_same_place(RtsCameraMath::get_pan_motion(settings, pose, Vector2(1, 0), 1.0f), Vector3(speed, 0, 0)));
	pose.yaw = Math::PI * 0.5f;
	CHECK(is_same_place(RtsCameraMath::get_pan_motion(settings, pose, Vector2(0, 1), 1.0f), Vector3(-speed, 0, 0)));
}

TEST_CASE("[RtsCamera] A diagonal pan is no faster than a straight one and a far camera pans faster") {
	RtsCameraSettings settings;
	RtsCameraPose near_pose;
	near_pose.zoom = 0.0f;
	const float straight = RtsCameraMath::get_pan_motion(settings, near_pose, Vector2(1, 0), 0.5f).length();
	const float diagonal = RtsCameraMath::get_pan_motion(settings, near_pose, Vector2(1, 1), 0.5f).length();
	CHECK(Math::is_equal_approx(straight, diagonal));
	RtsCameraPose far_pose;
	far_pose.zoom = 1.0f;
	CHECK(RtsCameraMath::get_pan_motion(settings, far_pose, Vector2(1, 0), 0.5f).length() > straight);
}

TEST_CASE("[RtsCamera] Bounds hold the focus on the ground and leave its height") {
	const Rect2 bounds(Vector2(-10, -20), Vector2(30, 40));
	CHECK(is_same_place(RtsCameraMath::clamp_focus(bounds, Vector3(100, 7, 100)), Vector3(20, 7, 20)));
	CHECK(is_same_place(RtsCameraMath::clamp_focus(bounds, Vector3(-100, 7, -100)), Vector3(-10, 7, -20)));
	CHECK(is_same_place(RtsCameraMath::clamp_focus(bounds, Vector3(1, 2, 3)), Vector3(1, 2, 3)));
	CHECK(is_same_place(RtsCameraMath::clamp_focus(Rect2(), Vector3(500, 0, 500)), Vector3(500, 0, 500)));
}

TEST_CASE("[RtsCamera] Zoom gives height and pitch on one curve") {
	const RtsCameraSettings settings{};
	CHECK(Math::is_equal_approx(RtsCameraMath::get_height(settings, 0.0f), settings.min_height));
	CHECK(Math::is_equal_approx(RtsCameraMath::get_height(settings, 1.0f), settings.max_height));
	CHECK(Math::is_equal_approx(RtsCameraMath::get_pitch(settings, 0.0f), settings.near_pitch));
	CHECK(Math::is_equal_approx(RtsCameraMath::get_pitch(settings, 1.0f), settings.far_pitch));
	const float half_height = RtsCameraMath::get_height(settings, 0.5f);
	CHECK(Math::is_equal_approx(half_height, (settings.min_height + settings.max_height) * 0.5f));
	CHECK(Math::is_equal_approx(RtsCameraMath::get_height(settings, 9.0f), settings.max_height));
}

TEST_CASE("[RtsCamera] The wheel zooms in and stops at both ends") {
	const RtsCameraSettings settings{};
	CHECK(Math::is_equal_approx(RtsCameraMath::get_zoom_after(settings, 0.5f, 1.0f), 0.4f));
	CHECK(Math::is_equal_approx(RtsCameraMath::get_zoom_after(settings, 0.5f, -2.0f), 0.7f));
	CHECK(RtsCameraMath::get_zoom_after(settings, 0.05f, 5.0f) == 0.0f);
	CHECK(RtsCameraMath::get_zoom_after(settings, 0.95f, -5.0f) == 1.0f);
}

TEST_CASE("[RtsCamera] The pitch stays off the ends so the distance stays finite") {
	RtsCameraSettings settings;
	settings.near_pitch = 0.0f;
	settings.far_pitch = 3.0f;
	CHECK(RtsCameraMath::get_pitch(settings, 0.0f) == RtsCameraMath::MIN_PITCH);
	CHECK(RtsCameraMath::get_pitch(settings, 1.0f) == RtsCameraMath::MAX_PITCH);
}

TEST_CASE("[RtsCamera] The camera sits at the zoom height and looks at the focus") {
	const RtsCameraSettings settings{};
	RtsCameraPose pose;
	pose.focus = Vector3(4, 1, -6);
	pose.yaw = 0.7f;
	pose.zoom = 0.3f;
	const Transform3D transform = RtsCameraMath::get_transform(settings, pose);
	CHECK(Math::is_equal_approx(transform.origin.y - pose.focus.y, real_t(RtsCameraMath::get_height(settings, pose.zoom))));
	const Vector3 forward = -transform.basis.get_column(2);
	const Vector3 to_focus = (pose.focus - transform.origin).normalized();
	CHECK(is_same_place(forward, to_focus));
}

TEST_CASE("[RtsCamera] Smoothing does not depend on the frame rate") {
	RtsCameraPose goal;
	goal.focus = Vector3(10, 0, 0);
	goal.yaw = 1.0f;
	goal.zoom = 1.0f;
	RtsCameraPose slow;
	slow.zoom = 0.0f;
	RtsCameraPose fast = slow;
	slow = RtsCameraMath::get_smoothed(slow, goal, 6.0f, 0.1f);
	for (int i = 0; i < 10; i++) {
		fast = RtsCameraMath::get_smoothed(fast, goal, 6.0f, 0.01f);
	}
	CHECK(is_same_place(slow.focus, fast.focus));
	CHECK(Math::is_equal_approx(slow.yaw, fast.yaw));
	CHECK(Math::is_equal_approx(slow.zoom, fast.zoom));
	CHECK(slow.focus.x > 0.0f);
	CHECK(slow.focus.x < 10.0f);
}

TEST_CASE("[RtsCamera] A smooth speed of zero snaps to the goal") {
	RtsCameraPose goal;
	goal.focus = Vector3(3, 0, 3);
	const RtsCameraPose pose = RtsCameraMath::get_smoothed(RtsCameraPose(), goal, 0.0f, 0.016f);
	CHECK(is_same_place(pose.focus, goal.focus));
}

TEST_CASE("[RtsCamera] A ray down the view meets the ground at the focus") {
	RtsCameraSettings settings;
	RtsCameraPose pose;
	pose.focus = Vector3(4, 0, -6);
	pose.yaw = 0.7f;
	const Transform3D view = RtsCameraMath::get_transform(settings, pose);
	Vector3 hit;
	CHECK(RtsCameraMath::get_ground_hit(view.origin, -view.basis.get_column(2), 0.0f, hit));
	CHECK(is_same_place(hit, pose.focus));
}

TEST_CASE("[RtsCamera] A ray that runs level or skyward hits no ground") {
	Vector3 hit;
	CHECK_FALSE(RtsCameraMath::get_ground_hit(Vector3(0, 5, 0), Vector3(1, 0, 0), 0.0f, hit));
	CHECK_FALSE(RtsCameraMath::get_ground_hit(Vector3(0, 5, 0), Vector3(0, 1, 0), 0.0f, hit));
	CHECK_FALSE(RtsCameraMath::get_ground_hit(Vector3(0, 5, 0), Vector3(Math::NaN, -1, 0), 0.0f, hit));
}

TEST_CASE("[RtsCamera] The ground can sit above zero") {
	Vector3 hit;
	CHECK(RtsCameraMath::get_ground_hit(Vector3(0, 10, 0), Vector3(0, -1, 1).normalized(), 4.0f, hit));
	CHECK(Math::is_equal_approx(hit.y, real_t(4)));
	CHECK(Math::is_equal_approx(hit.z, real_t(6)));
}

} // namespace TestRtsCamera
