/**************************************************************************/
/*  test_camera_spatial.cpp                                               */

#include "tests/test_macros.h"

TEST_FORCE_LINK(test_camera_spatial)

#ifndef SPATIAL_DISABLED

#include "scene/spatial/camera_spatial.h"
#include "scene/stage/stage.h"
#include "scene/stage/viewport.h"
#include "scene/stage/window.h"

namespace TestCamera3D {

// The view is twice as wide as it is tall, so every aspect ratio effect shows up.
constexpr float VIEW_WIDTH = 400.0f;
constexpr float VIEW_HEIGHT = 200.0f;

// Orthogonal cameras in the projection tests have size 5 and keep their height.
constexpr float ORTHOGONAL_SIZE = 5.0f;
constexpr float ORTHOGONAL_HALF_HEIGHT = ORTHOGONAL_SIZE / 2.0f;
constexpr float ORTHOGONAL_HALF_WIDTH = ORTHOGONAL_HALF_HEIGHT * VIEW_WIDTH / VIEW_HEIGHT;

// Perspective cameras in the projection tests have a vertical field of view of 120 degrees.
// The half height at depth d is d * tan(60 degrees), which is d * sqrt(3).
constexpr float PERSPECTIVE_FOV = 120.0f;

constexpr float NEAR_PLANE = 0.5f;
constexpr float FAR_PLANE = 1000.0f;

// Where the probe points of the grid tests sit, as fractions of the view and as depths.
constexpr float GRID_FRACTIONS[] = { 0.0f, 0.25f, 0.5f, 0.75f, 1.0f };
constexpr float PROBE_DEPTHS[] = { NEAR_PLANE, 1.0f, 100.0f, FAR_PLANE };

// A camera builds its frustum from the viewport it sits in, so the rig owns both.
// The destructor frees the camera first, as the tree would. Copying would free the nodes
// twice, so the copy operations are deleted. The move operations are deleted with them,
// because a moved-from rig would leave null nodes behind.
struct ViewRig {
	SubViewport *viewport = heap_new(SubViewport);
	Camera3D *camera = heap_new(Camera3D);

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

// Turns fractions of the view into pixels: (0, 0) is the top left corner,
// (0.5, 0.5) the middle and (1, 1) the bottom right corner.
Vector2 pixel_at(float in_across, float in_down) {
	return Vector2(in_across * VIEW_WIDTH, in_down * VIEW_HEIGHT);
}

// Places a point in camera space. Right and up are measured from the view axis and
// depth is the distance in front of the camera along that axis.
Vector3 point_ahead(const Camera3D &in_camera, float in_right, float in_up, float in_depth) {
	return in_camera.get_global_position() + in_camera.get_global_basis().xform(Vector3(in_right, in_up, -in_depth));
}

// The camera space point that an orthogonal camera shows at a place in the view.
Vector3 orthogonal_point_at(float in_across, float in_down, float in_depth) {
	return Vector3((2.0f * in_across - 1.0f) * ORTHOGONAL_HALF_WIDTH, (1.0f - 2.0f * in_down) * ORTHOGONAL_HALF_HEIGHT, -in_depth);
}

// The camera space point that a perspective camera shows at a place in the view and depth.
Vector3 perspective_point_at(float in_across, float in_down, float in_depth) {
	const float half_height = in_depth * Math::SQRT3;
	return Vector3((2.0f * in_across - 1.0f) * half_height * 2.0f, (1.0f - 2.0f * in_down) * half_height, -in_depth);
}

void use_orthogonal_view(Camera3D &in_camera) {
	in_camera.set_keep_aspect_mode(Camera3D::KEEP_HEIGHT);
	in_camera.set_orthogonal(ORTHOGONAL_SIZE, NEAR_PLANE, FAR_PLANE);
}

void use_perspective_view(Camera3D &in_camera) {
	in_camera.set_keep_aspect_mode(Camera3D::KEEP_HEIGHT);
	in_camera.set_perspective(PERSPECTIVE_FOV, NEAR_PLANE, FAR_PLANE);
}

template <typename Visitor>
void visit_probes(Visitor &&in_visitor) {
	for (const float across : GRID_FRACTIONS) {
		for (const float down : GRID_FRACTIONS) {
			for (const float depth : PROBE_DEPTHS) {
				in_visitor(across, down, depth);
			}
		}
	}
}

struct FrustumCase {
	float right;
	float up;
	float depth;
	bool inside;
};

void check_frustum_cases(const Camera3D &in_camera, const Vector<FrustumCase> &in_cases) {
	for (const FrustumCase &entry : in_cases) {
		const bool result = in_camera.is_position_in_frustum(point_ahead(in_camera, entry.right, entry.up, entry.depth));
		CHECK_MESSAGE(result == entry.inside, vformat("right %s, up %s, depth %s", entry.right, entry.up, entry.depth));
	}
}

struct BehindCase {
	float depth;
	bool behind;
};

// The sideways position of the probe must not matter, so it is far off the view axis.
void check_behind_cases(const Camera3D &in_camera, const Vector<BehindCase> &in_cases) {
	for (const BehindCase &entry : in_cases) {
		const bool result = in_camera.is_position_behind(point_ahead(in_camera, 7.0f, -3.0f, entry.depth));
		CHECK_MESSAGE(result == entry.behind, vformat("depth %s", entry.depth));
	}
}

TEST_CASE("[Stage][Camera3D] A new camera has the default settings") {
	ViewRig rig;
	const Camera3D &camera = *rig.camera;
	CHECK(camera.get_projection() == Camera3D::PROJECTION_PERSPECTIVE);
	CHECK(Math::is_equal_approx(camera.get_fov(), real_t(75.0)));
	CHECK(Math::is_equal_approx(camera.get_size(), real_t(1.0)));
	CHECK(Math::is_equal_approx(camera.get_near(), real_t(0.05)));
	CHECK(Math::is_equal_approx(camera.get_far(), real_t(4000.0)));
	CHECK(camera.get_h_offset() == 0.0f);
	CHECK(camera.get_v_offset() == 0.0f);
	CHECK(camera.get_cull_mask() == 0xfffffu);
	CHECK(camera.get_doppler_tracking() == Camera3D::DOPPLER_TRACKING_DISABLED);
	CHECK(camera.get_attributes().is_null());
}

TEST_CASE("[Stage][Camera3D] The first camera in a viewport becomes current") {
	ViewRig rig;
	CHECK(rig.camera->is_current());
}

TEST_CASE("[Stage][Camera3D] Cull mask layers are the bits of the mask") {
	ViewRig rig;
	Camera3D &camera = *rig.camera;
	camera.set_cull_mask(0);
	camera.set_cull_mask_value(1, true);
	CHECK(camera.get_cull_mask() == 0x1u);
	camera.set_cull_mask_value(20, true);
	CHECK(camera.get_cull_mask() == (0x1u | (1u << 19)));
	camera.set_cull_mask_value(1, false);
	CHECK(camera.get_cull_mask() == (1u << 19));
	CHECK(camera.get_cull_mask_value(20));
	CHECK_FALSE(camera.get_cull_mask_value(1));
}

TEST_CASE("[Stage][Camera3D] The cull mask keeps any bit pattern") {
	ViewRig rig;
	const uint32_t pattern = (1u << 2) | (1u << 11) | (1u << 30);
	rig.camera->set_cull_mask(pattern);
	CHECK(rig.camera->get_cull_mask() == pattern);
}

TEST_CASE("[Stage][Camera3D] Cull mask layers outside 1 to 20 are refused") {
	ViewRig rig;
	Camera3D &camera = *rig.camera;
	camera.set_cull_mask(0x5u);

	MUTE_ERROR_PRINTING;
	camera.set_cull_mask_value(0, true);
	camera.set_cull_mask_value(21, true);
	CHECK_FALSE(camera.get_cull_mask_value(0));
	CHECK_FALSE(camera.get_cull_mask_value(21));
	UNMUTE_ERROR_PRINTING;

	CHECK(camera.get_cull_mask() == 0x5u);
}

TEST_CASE("[Stage][Camera3D] Attributes can be set, replaced and cleared") {
	ViewRig rig;
	Camera3D &camera = *rig.camera;

	Ref<CameraAttributes> practical = heap_new(CameraAttributes);
	camera.set_attributes(practical);
	CHECK(camera.get_attributes() == practical);

	Ref<CameraAttributesPhysical> physical = heap_new(CameraAttributesPhysical);
	camera.set_attributes(physical);
	CHECK(camera.get_attributes() == physical);

	camera.set_attributes(Ref<CameraAttributes>());
	CHECK(camera.get_attributes().is_null());
}

TEST_CASE("[Stage][Camera3D] Clip planes are stored as given") {
	ViewRig rig;
	Camera3D &camera = *rig.camera;
	camera.set_near(0.2f);
	camera.set_far(995.0f);
	CHECK(camera.get_near() == 0.2f);
	CHECK(camera.get_far() == 995.0f);
}

TEST_CASE("[Stage][Camera3D] Field of view and size accept only usable values") {
	ViewRig rig;
	Camera3D &camera = *rig.camera;
	camera.set_fov(120.0f);
	camera.set_size(7.0f);
	CHECK(camera.get_fov() == 120.0f);
	CHECK(camera.get_size() == 7.0f);

	MUTE_ERROR_PRINTING;
	camera.set_fov(0.0f);
	camera.set_fov(180.0f);
	camera.set_size(0.0f);
	camera.set_size(-2.0f);
	UNMUTE_ERROR_PRINTING;

	CHECK(camera.get_fov() == 120.0f);
	CHECK(camera.get_size() == 7.0f);
}

TEST_CASE("[Stage][Camera3D] View offsets are stored as given") {
	ViewRig rig;
	Camera3D &camera = *rig.camera;
	const Vector2 frustum_offset(5.0f, 7.0f);
	camera.set_h_offset(1.1f);
	camera.set_v_offset(-1.6f);
	camera.set_frustum_offset(frustum_offset);
	CHECK(camera.get_h_offset() == 1.1f);
	CHECK(camera.get_v_offset() == -1.6f);
	CHECK(camera.get_frustum_offset() == frustum_offset);
}

TEST_CASE("[Stage][Camera3D] Both keep aspect modes can be selected") {
	ViewRig rig;
	for (const Camera3D::KeepAspect mode : { Camera3D::KEEP_WIDTH, Camera3D::KEEP_HEIGHT }) {
		rig.camera->set_keep_aspect_mode(mode);
		CHECK(rig.camera->get_keep_aspect_mode() == mode);
	}
}

TEST_CASE("[Stage][Camera3D] Both projection types can be selected") {
	ViewRig rig;
	for (const Camera3D::ProjectionType type : { Camera3D::PROJECTION_ORTHOGONAL, Camera3D::PROJECTION_PERSPECTIVE }) {
		rig.camera->set_projection(type);
		CHECK(rig.camera->get_projection() == type);
	}
}

TEST_CASE("[Stage][Camera3D] set_perspective changes the mode, field of view and clip planes") {
	ViewRig rig;
	Camera3D &camera = *rig.camera;
	camera.set_projection(Camera3D::PROJECTION_ORTHOGONAL);
	camera.set_perspective(90.0f, 0.1f, 1001.0f);
	CHECK(camera.get_projection() == Camera3D::PROJECTION_PERSPECTIVE);
	CHECK(camera.get_fov() == 90.0f);
	CHECK(camera.get_near() == 0.1f);
	CHECK(camera.get_far() == 1001.0f);
}

TEST_CASE("[Stage][Camera3D] set_orthogonal changes the mode, size and clip planes") {
	ViewRig rig;
	Camera3D &camera = *rig.camera;
	camera.set_projection(Camera3D::PROJECTION_PERSPECTIVE);
	camera.set_orthogonal(6.0f, 0.5f, 1005.0f);
	CHECK(camera.get_projection() == Camera3D::PROJECTION_ORTHOGONAL);
	CHECK(camera.get_size() == 6.0f);
	CHECK(camera.get_near() == 0.5f);
	CHECK(camera.get_far() == 1005.0f);
}

TEST_CASE("[Stage][Camera3D] Every doppler tracking mode can be selected") {
	ViewRig rig;
	const Camera3D::DopplerTracking modes[] = {
		Camera3D::DOPPLER_TRACKING_IDLE_STEP,
		Camera3D::DOPPLER_TRACKING_PHYSICS_STEP,
		Camera3D::DOPPLER_TRACKING_DISABLED,
	};
	for (const Camera3D::DopplerTracking mode : modes) {
		rig.camera->set_doppler_tracking(mode);
		CHECK(rig.camera->get_doppler_tracking() == mode);
	}
}

TEST_CASE("[Stage][Camera3D] An orthogonal frustum of a moved and turned camera") {
	ViewRig rig;
	Camera3D &camera = *rig.camera;
	camera.set_global_position(Vector3(3, -1, 2));
	camera.look_at(Vector3(5, 2, -4));
	// A width of 6 at an aspect ratio of 2 makes the frustum 6 wide and 3 high.
	camera.set_keep_aspect_mode(Camera3D::KEEP_WIDTH);
	camera.set_orthogonal(6.0f, NEAR_PLANE, FAR_PLANE);

	check_frustum_cases(camera, {
										{ 0.0f, 0.0f, 1.0f, true },
										{ 2.5f, 1.2f, 0.6f, true },
										{ -2.5f, -1.2f, 999.0f, true },
										{ 3.4f, 0.0f, 1.0f, false },
										{ -3.4f, 0.0f, 1.0f, false },
										{ 0.0f, 1.7f, 1.0f, false },
										{ 0.0f, -1.7f, 1.0f, false },
										{ 0.0f, 0.0f, 0.3f, false },
										{ 0.0f, 0.0f, 1000.5f, false },
										{ 0.0f, 0.0f, -1.0f, false },
								});
}

TEST_CASE("[Stage][Camera3D] A view offset moves the orthogonal frustum with the camera") {
	ViewRig rig;
	Camera3D &camera = *rig.camera;
	camera.set_keep_aspect_mode(Camera3D::KEEP_WIDTH);
	camera.set_orthogonal(6.0f, NEAR_PLANE, FAR_PLANE);
	camera.set_h_offset(2.0f);
	camera.set_v_offset(1.0f);

	// The frustum now spans -1 to 5 across and -0.5 to 2.5 up.
	check_frustum_cases(camera, {
										{ 4.0f, 2.2f, 1.0f, true },
										{ -0.5f, -0.2f, 1.0f, true },
										{ -2.5f, 0.0f, 1.0f, false },
										{ 0.0f, -1.0f, 1.0f, false },
								});
}

TEST_CASE("[Stage][Camera3D] Orthogonal is_position_behind compares the depth with the near plane") {
	ViewRig rig;
	Camera3D &camera = *rig.camera;
	camera.set_global_position(Vector3(3, -1, 2));
	camera.look_at(Vector3(5, 2, -4));
	camera.set_orthogonal(6.0f, NEAR_PLANE, FAR_PLANE);

	// View offsets move the frustum but not the plane that decides what is behind.
	const Vector2 offsets[] = { Vector2(0.0f, 0.0f), Vector2(-11.0f, 22.1f), Vector2(4.7f, -3.0f) };
	for (const Vector2 &offset : offsets) {
		camera.set_h_offset(offset.x);
		camera.set_v_offset(offset.y);
		check_behind_cases(camera, {
										   { 0.3f, true },
										   { 0.6f, false },
										   { 50.0f, false },
										   { -2.0f, true },
								   });
	}
}

TEST_CASE("[Stage][Camera3D] A perspective frustum widens with depth") {
	ViewRig rig;
	Camera3D &camera = *rig.camera;
	// Keeping the width makes 120 degrees the horizontal field of view. At depth 2 the frustum
	// is then 2 * sqrt(3) * 2 = 6.93 wide and 3.46 high.
	camera.set_keep_aspect_mode(Camera3D::KEEP_WIDTH);
	camera.set_perspective(120.0f, 1.0f, FAR_PLANE);

	check_frustum_cases(camera, {
										{ 0.0f, 0.0f, 2.0f, true },
										{ 3.0f, 0.0f, 2.0f, true },
										{ -3.0f, 0.0f, 2.0f, true },
										{ 3.6f, 0.0f, 2.0f, false },
										{ 0.0f, 1.6f, 2.0f, true },
										{ 0.0f, 1.8f, 2.0f, false },
										{ -2.9f, -1.5f, 2.0f, true },
										{ 10.0f, 0.0f, 6.0f, true },
										{ 11.0f, 0.0f, 6.0f, false },
										{ 0.0f, 0.0f, 0.8f, false },
										{ 0.0f, 0.0f, 1000.5f, false },
										{ 0.0f, 0.0f, -3.0f, false },
								});
}

TEST_CASE("[Stage][Camera3D] Perspective is_position_behind compares the depth with the near plane") {
	ViewRig rig;
	Camera3D &camera = *rig.camera;
	camera.set_perspective(120.0f, 1.0f, FAR_PLANE);

	check_behind_cases(camera, {
									   { 0.9f, true },
									   { 1.1f, false },
									   { 30.0f, false },
									   { -0.5f, true },
							   });
}

TEST_CASE("[Stage][Camera3D] project_position places an orthogonal point at the given depth") {
	ViewRig rig;
	use_orthogonal_view(*rig.camera);

	// Fixed corners and middle, written out in full.
	CHECK(rig.camera->project_position(pixel_at(0.5f, 0.5f), 0.5f).is_equal_approx(Vector3(0, 0, -0.5f)));
	CHECK(rig.camera->project_position(pixel_at(0.0f, 0.0f), 1.5f).is_equal_approx(Vector3(-5.0f, 2.5f, -1.5f)));
	CHECK(rig.camera->project_position(pixel_at(1.0f, 1.0f), 5.0f).is_equal_approx(Vector3(5.0f, -2.5f, -5.0f)));

	visit_probes([&](float in_across, float in_down, float in_depth) {
		const Vector3 projected = rig.camera->project_position(pixel_at(in_across, in_down), in_depth);
		CHECK_MESSAGE(projected.is_equal_approx(orthogonal_point_at(in_across, in_down, in_depth)), vformat("across %s, down %s, depth %s", in_across, in_down, in_depth));
	});
}

TEST_CASE("[Stage][Camera3D] project_position scales a perspective point with the depth") {
	ViewRig rig;
	use_perspective_view(*rig.camera);

	// Three quarters of the way from the bottom right to the top left corner, one unit deep.
	const Vector3 quarter_corner = rig.camera->project_position(pixel_at(0.25f, 0.25f), 1.0f);
	CHECK(quarter_corner.is_equal_approx(Vector3(-Math::SQRT3, Math::SQRT3 * 0.5f, -1.0f)));

	visit_probes([&](float in_across, float in_down, float in_depth) {
		const Vector3 projected = rig.camera->project_position(pixel_at(in_across, in_down), in_depth);
		CHECK_MESSAGE(projected.is_equal_approx(perspective_point_at(in_across, in_down, in_depth)), vformat("across %s, down %s, depth %s", in_across, in_down, in_depth));
	});
}

TEST_CASE("[Stage][Camera3D] unproject_position undoes project_position") {
	// Staying within a twentieth of a pixel is far below anything that can be seen.
	constexpr float MAX_PIXEL_ERROR = 0.05f;
	ViewRig rig;
	const Camera3D::ProjectionType types[] = { Camera3D::PROJECTION_ORTHOGONAL, Camera3D::PROJECTION_PERSPECTIVE };
	for (const Camera3D::ProjectionType type : types) {
		if (type == Camera3D::PROJECTION_ORTHOGONAL) {
			use_orthogonal_view(*rig.camera);
		} else {
			use_perspective_view(*rig.camera);
		}

		visit_probes([&](float in_across, float in_down, float in_depth) {
			const Vector2 pixel = pixel_at(in_across, in_down);
			const Vector2 round_trip = rig.camera->unproject_position(rig.camera->project_position(pixel, in_depth));
			CHECK_MESSAGE(round_trip.distance_to(pixel) < MAX_PIXEL_ERROR, vformat("projection %s, across %s, down %s, depth %s", int(type), in_across, in_down, in_depth));
		});
	}
}

TEST_CASE("[Stage][Camera3D] A perspective point on the focal plane lands very far from the middle") {
	ViewRig rig;
	use_perspective_view(*rig.camera);
	const Vector2 middle = pixel_at(0.5f, 0.5f);

	// The camera origin divides by zero and is mapped to the middle of the view.
	CHECK(rig.camera->unproject_position(Vector3(0, 0, 0)) == middle);

	// Up and right in 3D is right and up on screen, which is a negative y.
	for (const float sign : { 1.0f, -1.0f }) {
		const Vector2 offset = rig.camera->unproject_position(Vector3(0.1f * sign, 0.1f * sign, 0)) - middle;
		CHECK(offset.x * sign > 90000.0f);
		CHECK(-offset.y * sign > 90000.0f);
	}
}

TEST_CASE("[Stage][Camera3D] An orthogonal ray starts on the near plane and points along the view") {
	ViewRig rig;
	use_orthogonal_view(*rig.camera);

	visit_probes([&](float in_across, float in_down, float) {
		const Vector2 pixel = pixel_at(in_across, in_down);
		const Vector3 start = orthogonal_point_at(in_across, in_down, NEAR_PLANE);
		CHECK_MESSAGE(rig.camera->project_ray_origin(pixel).is_equal_approx(start), vformat("across %s, down %s", in_across, in_down));
		CHECK_MESSAGE(rig.camera->project_ray_normal(pixel).is_equal_approx(Vector3(0, 0, -1)), vformat("across %s, down %s", in_across, in_down));
	});
}

TEST_CASE("[Stage][Camera3D] A perspective ray starts at the camera and points through the pixel") {
	ViewRig rig;
	use_perspective_view(*rig.camera);

	visit_probes([&](float in_across, float in_down, float) {
		const Vector2 pixel = pixel_at(in_across, in_down);
		const Vector3 direction = perspective_point_at(in_across, in_down, 1.0f).normalized();
		CHECK_MESSAGE(rig.camera->project_ray_origin(pixel).is_equal_approx(Vector3()), vformat("across %s, down %s", in_across, in_down));
		CHECK_MESSAGE(rig.camera->project_ray_normal(pixel).is_equal_approx(direction), vformat("across %s, down %s", in_across, in_down));
	});
}

TEST_CASE("[Stage][Camera3D] A moved and turned camera moves its rays") {
	ViewRig rig;
	Camera3D &camera = *rig.camera;
	camera.set_global_position(Vector3(1, 2, 3));
	camera.set_rotation_degrees(Vector3(60, 60, 60));
	const Basis basis = camera.get_global_basis();

	use_perspective_view(camera);
	visit_probes([&](float in_across, float in_down, float) {
		const Vector2 pixel = pixel_at(in_across, in_down);
		const Vector3 local_normal = camera.project_local_ray_normal(pixel);
		CHECK_MESSAGE(local_normal.is_equal_approx(perspective_point_at(in_across, in_down, 1.0f).normalized()), vformat("across %s, down %s", in_across, in_down));
		CHECK_MESSAGE(camera.project_ray_normal(pixel).is_equal_approx(basis.xform(local_normal)), vformat("across %s, down %s", in_across, in_down));
		CHECK_MESSAGE(camera.project_ray_origin(pixel).is_equal_approx(Vector3(1, 2, 3)), vformat("across %s, down %s", in_across, in_down));
	});

	use_orthogonal_view(camera);
	visit_probes([&](float in_across, float in_down, float) {
		const Vector2 pixel = pixel_at(in_across, in_down);
		const Vector3 start = camera.get_global_transform().xform(orthogonal_point_at(in_across, in_down, NEAR_PLANE));
		CHECK_MESSAGE(camera.project_local_ray_normal(pixel).is_equal_approx(Vector3(0, 0, -1)), vformat("across %s, down %s", in_across, in_down));
		CHECK_MESSAGE(camera.project_ray_origin(pixel).is_equal_approx(start), vformat("across %s, down %s", in_across, in_down));
	});
}

} // namespace TestCamera3D

#endif // SPATIAL_DISABLED
