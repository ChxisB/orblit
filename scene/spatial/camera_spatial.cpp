/**************************************************************************/
/*  camera_spatial.cpp                                                         */

#include "camera_spatial.h"

#include "core/config/engine.h"
#include "core/math/projection.h"
#include "core/math/transform_interpolator.h"
#include "core/object/callable_mp.h"
#include "core/object/class_registry.h"
#include "scene/stage/viewport.h"
#include "systems/rendering/rendering_system.h"

#ifndef PHYSICS_SPATIAL_DISABLED
#include "systems/physics_spatial/physics_system_spatial.h"
#endif // PHYSICS_SPATIAL_DISABLED

void Camera3D::_update_audio_listener_state() {
}

void Camera3D::_request_camera_update() {
	_update_camera();
}

void Camera3D::fti_pump_property() {
	switch (mode) {
		default:
			break;
		case PROJECTION_PERSPECTIVE: {
			fov.pump();
		} break;
		case PROJECTION_ORTHOGONAL: {
			size.pump();
		} break;
		case PROJECTION_FRUSTUM: {
			size.pump();
			frustum_offset.pump();
		} break;
	}
	_near.pump();
	_far.pump();

	Entity3D::fti_pump_property();
}

void Camera3D::fti_update_systems_property() {
	if (camera.is_valid()) {
		float f = Engine::get_singleton()->get_physics_interpolation_fraction();

		bool update_fov = fov.interpolate(f);
		bool update_near = _near.interpolate(f);
		bool update_far = _far.interpolate(f);
		bool update_size = size.interpolate(f);
		bool update_frustum_offset = frustum_offset.interpolate(f);

		// If there have been changes due to interpolated values, OR we are forcing an update, update the servers.
		switch (mode) {
			default:
				break;
			case PROJECTION_PERSPECTIVE: {
				if (update_fov || update_near || update_far) {
					RS::get_singleton()->camera_set_perspective(camera, fov.interpolated(), _near.interpolated(), _far.interpolated());
				}
			} break;
			case PROJECTION_ORTHOGONAL: {
				if (update_size || update_near || update_far) {
					RS::get_singleton()->camera_set_orthogonal(camera, size.interpolated(), _near.interpolated(), _far.interpolated());
				}
			} break;
			case PROJECTION_FRUSTUM: {
				if (update_size || update_frustum_offset || update_near || update_far) {
					RS::get_singleton()->camera_set_frustum(camera, size.interpolated(), frustum_offset.interpolated(), _near.interpolated(), _far.interpolated());
				}
			} break;
		}
	}

	Entity3D::fti_update_systems_property();
}

void Camera3D::fti_update_systems_xform() {
	if (camera.is_valid()) {
		Transform3D tr = _get_adjusted_camera_transform(_get_cached_global_transform_interpolated());
		RS::get_singleton()->camera_set_transform(camera, tr);
	}
	Entity3D::fti_update_systems_xform();
}

void Camera3D::_update_camera_mode() {
	force_change = true;
	switch (mode) {
		case PROJECTION_PERSPECTIVE: {
			set_perspective(fov, _near, _far);

		} break;
		case PROJECTION_ORTHOGONAL: {
			set_orthogonal(size, _near, _far);
		} break;
		case PROJECTION_FRUSTUM: {
			set_frustum(size, frustum_offset, _near, _far);
		} break;
	}
	fti_notify_node_changed(false);
}

void Camera3D::_validate_property(PropertyInfo &in_property) const {
	if (Engine::get_singleton()->is_editor_hint()) {
		if (in_property.name == "fov") {
			if (mode != PROJECTION_PERSPECTIVE) {
				in_property.usage = PROPERTY_USAGE_NO_EDITOR;
			}
			return;
		} else if (in_property.name == "size") {
			if (mode != PROJECTION_ORTHOGONAL && mode != PROJECTION_FRUSTUM) {
				in_property.usage = PROPERTY_USAGE_NO_EDITOR;
			}
			return;
		} else if (in_property.name == "frustum_offset") {
			if (mode != PROJECTION_FRUSTUM) {
				in_property.usage = PROPERTY_USAGE_NO_EDITOR;
			}
			return;
		}
	}

	if (attributes.is_valid()) {
		const CameraAttributesPhysical *physical_attributes = Object::cast_to<CameraAttributesPhysical>(attributes.ptr());
		if (physical_attributes) {
			if (in_property.name == "near" || in_property.name == "far" || in_property.name == "fov" || in_property.name == "keep_aspect") {
				in_property.usage = PROPERTY_USAGE_READ_ONLY | PROPERTY_USAGE_INTERNAL | PROPERTY_USAGE_EDITOR;
			}
		}
	}
}

void Camera3D::_update_camera() {
	if (!is_inside_stage()) {
		return;
	}

	if (!is_physics_interpolated_and_enabled()) {
		RenderingSystem::get_singleton()->camera_set_transform(camera, get_camera_transform());
	} else {
		// Force a refresh next frame.
		fti_notify_node_changed();
	}

	if (is_part_of_edited_scene() || !is_current()) {
		return;
	}

	get_viewport()->_camera_3d_transform_changed_notify();
}

void Camera3D::_physics_interpolated_changed() {
	_update_process_mode();
}

void Camera3D::set_desired_process_modes(bool in_process_internal, bool in_physics_process_internal) {
	_desired_process_internal = in_process_internal;
	_desired_physics_process_internal = in_physics_process_internal;
	_update_process_mode();
}

void Camera3D::_update_process_mode() {
	set_internal_frame_enabled(_desired_process_internal);
	set_internal_step_enabled(_desired_physics_process_internal);
}

void Camera3D::_notification(int in_what) {
	switch (in_what) {
		case NOTIFICATION_ENTER_WORLD: {
			// Needs to track the Viewport because it's needed on NOTIFICATION_EXIT_WORLD
			// and Spatial will handle it first, including clearing its reference to the Viewport,
			// therefore making it impossible to subclasses to access it
			viewport = get_viewport();
			RETURN_IF_NULL(viewport);

			bool first_camera = viewport->_camera_3d_add(this);
			if (current || first_camera) {
				viewport->_camera_3d_set(this);
			}

#ifdef TOOLS_ENABLED
			if (Engine::get_singleton()->is_editor_hint()) {
				viewport->connect(CACHED_NAME("size_changed"), member_callable((Entity3D *)this, &Camera3D::update_gizmos));
			}
#endif
		} break;

		case NOTIFICATION_TRANSFORM_CHANGED: {
#if defined(DEBUG_ENABLED) && defined(TOOLS_ENABLED)
			if (is_physics_interpolated_and_enabled()) {
				if (!Engine::get_singleton()->is_in_physics_frame()) {
					PHYSICS_INTERPOLATION_NODE_WARNING(get_instance_id(), "Interpolated Camera3D triggered from outside physics process");
				}
			}
#endif
			_request_camera_update();
			if (doppler_tracking != DOPPLER_TRACKING_DISABLED) {
				velocity_tracker->update_position(get_global_transform().origin);
			}
		} break;

		case NOTIFICATION_EXIT_WORLD: {
			if (!is_part_of_edited_scene()) {
				if (is_current()) {
					clear_current();
					current = true; //keep it true

				} else {
					current = false;
				}
			}

			if (viewport) {
#ifdef TOOLS_ENABLED
				if (Engine::get_singleton()->is_editor_hint()) {
					viewport->disconnect(CACHED_NAME("size_changed"), member_callable((Entity3D *)this, &Camera3D::update_gizmos));
				}
#endif
				viewport->_camera_3d_remove(this);
				viewport = nullptr;
			}
		} break;

		case NOTIFICATION_BECAME_CURRENT: {
			if (viewport) {
				viewport->find_world_3d()->_register_camera(this);
			}
			_update_process_mode();
		} break;

		case NOTIFICATION_LOST_CURRENT: {
			if (viewport) {
				viewport->find_world_3d()->_remove_camera(this);
			}
			_update_process_mode();
		} break;
	}
}

Transform3D Camera3D::_get_adjusted_camera_transform(const Transform3D &in_xform) const {
	Transform3D tr = in_xform.orthonormalized();
	tr.origin += tr.basis.get_column(1) * v_offset;
	tr.origin += tr.basis.get_column(0) * h_offset;
	return tr;
}

Transform3D Camera3D::get_camera_transform() const {
	if (is_physics_interpolated_and_enabled() && !Engine::get_singleton()->is_in_physics_frame()) {
		return _get_adjusted_camera_transform(_get_cached_global_transform_interpolated());
	}

	return _get_adjusted_camera_transform(get_global_transform());
}

Projection Camera3D::_get_camera_projection(real_t in_near) const {
	Size2 viewport_size = get_viewport()->get_visible_rect().size;
	Projection cm;

	switch (mode) {
		case PROJECTION_PERSPECTIVE: {
			cm.set_perspective(fov, viewport_size.aspect(), in_near, _far, keep_aspect == KEEP_WIDTH);
		} break;
		case PROJECTION_ORTHOGONAL: {
			cm.set_orthogonal(size, viewport_size.aspect(), in_near, _far, keep_aspect == KEEP_WIDTH);
		} break;
		case PROJECTION_FRUSTUM: {
			cm.set_frustum(size, viewport_size.aspect(), frustum_offset, in_near, _far);
		} break;
	}

	return cm;
}

Projection Camera3D::get_camera_projection() const {
	RETURN_VALUE_IF_MSG(!is_inside_stage(), Projection(), "Camera is not inside the scene tree.");
	return _get_camera_projection(_near);
}

void Camera3D::set_perspective(real_t in_fovy_degrees, real_t in_z_near, real_t in_z_far) {
	if (!force_change && fov == in_fovy_degrees && in_z_near == _near && in_z_far == _far && mode == PROJECTION_PERSPECTIVE) {
		return;
	}

	fov = in_fovy_degrees;
	_near = in_z_near;
	_far = in_z_far;
	mode = PROJECTION_PERSPECTIVE;

	RenderingSystem::get_singleton()->camera_set_perspective(camera, fov, _near, _far);
	update_gizmos();
	force_change = false;
}

void Camera3D::set_orthogonal(real_t in_size_arg, real_t in_z_near, real_t in_z_far) {
	if (!force_change && size == in_size_arg && in_z_near == _near && in_z_far == _far && mode == PROJECTION_ORTHOGONAL) {
		return;
	}

	size = in_size_arg;

	_near = in_z_near;
	_far = in_z_far;
	mode = PROJECTION_ORTHOGONAL;
	force_change = false;

	RenderingSystem::get_singleton()->camera_set_orthogonal(camera, size, _near, _far);
	update_gizmos();
}

void Camera3D::set_frustum(real_t in_size_arg, Vector2 in_offset_arg, real_t in_z_near, real_t in_z_far) {
	if (!force_change && size == in_size_arg && frustum_offset == in_offset_arg && in_z_near == _near && in_z_far == _far && mode == PROJECTION_FRUSTUM) {
		return;
	}

	size = in_size_arg;
	frustum_offset = in_offset_arg;

	_near = in_z_near;
	_far = in_z_far;
	mode = PROJECTION_FRUSTUM;
	force_change = false;

	RenderingSystem::get_singleton()->camera_set_frustum(camera, size, frustum_offset, _near, _far);
	update_gizmos();
}

void Camera3D::set_projection(ProjectionType in_mode) {
	if (in_mode == PROJECTION_PERSPECTIVE || in_mode == PROJECTION_ORTHOGONAL || in_mode == PROJECTION_FRUSTUM) {
		mode = in_mode;
		_update_camera_mode();
		notify_property_list_changed();
	}
}

RID Camera3D::get_camera() const {
	return camera;
}

void Camera3D::make_current() {
	current = true;

	if (!is_inside_stage()) {
		return;
	}

	get_viewport()->_camera_3d_set(this);
}

void Camera3D::clear_current(bool in_enable_next) {
	current = false;
	if (!is_inside_stage()) {
		return;
	}

	if (get_viewport()->get_camera_3d() == this) {
		get_viewport()->_camera_3d_set(nullptr);

		if (in_enable_next && !Engine::get_singleton()->is_editor_hint()) {
			get_viewport()->_camera_3d_make_next_current(this);
		}
	}
}

void Camera3D::set_current(bool in_enabled) {
	if (in_enabled) {
		make_current();
	} else {
		clear_current();
	}
}

bool Camera3D::is_current() const {
	if (is_inside_stage() && !is_part_of_edited_scene()) {
		return get_viewport()->get_camera_3d() == this;
	} else {
		return current;
	}
}

Vector3 Camera3D::project_ray_normal(const Point2 &in_pos_arg) const {
	Vector3 ray = project_local_ray_normal(in_pos_arg);
	return get_camera_transform().basis.xform(ray).normalized();
}

Vector3 Camera3D::project_local_ray_normal(const Point2 &in_pos_arg) const {
	RETURN_VALUE_IF_MSG(!is_inside_stage(), Vector3(), "Camera is not inside scene.");

	Size2 viewport_size = get_viewport()->get_camera_rect_size();
	Vector2 cpos = get_viewport()->get_camera_coords(in_pos_arg);
	Vector3 ray;

	if (mode == PROJECTION_ORTHOGONAL) {
		ray = Vector3(0, 0, -1);
	} else {
		Projection cm = _get_camera_projection(_near);
		Vector2 screen_he = cm.get_viewport_half_extents();
		ray = Vector3(((cpos.x / viewport_size.width) * 2.0 - 1.0) * screen_he.x, ((1.0 - (cpos.y / viewport_size.height)) * 2.0 - 1.0) * screen_he.y, -_near).normalized();
	}

	return ray;
}

Vector3 Camera3D::project_ray_origin(const Point2 &in_pos_arg) const {
	RETURN_VALUE_IF_MSG(!is_inside_stage(), Vector3(), "Camera is not inside scene.");

	Size2 viewport_size = get_viewport()->get_camera_rect_size();
	Vector2 cpos = get_viewport()->get_camera_coords(in_pos_arg);
	RETURN_VALUE_IF(viewport_size.y == 0, Vector3());

	if (mode == PROJECTION_ORTHOGONAL) {
		Vector2 pos = cpos / viewport_size;
		real_t vsize, hsize;
		if (keep_aspect == KEEP_WIDTH) {
			vsize = size / viewport_size.aspect();
			hsize = size;
		} else {
			hsize = size * viewport_size.aspect();
			vsize = size;
		}

		Vector3 ray;
		ray.x = pos.x * (hsize)-hsize / 2;
		ray.y = (1.0 - pos.y) * (vsize)-vsize / 2;
		ray.z = -_near;
		ray = get_camera_transform().xform(ray);
		return ray;
	} else {
		return get_camera_transform().origin;
	};
}

bool Camera3D::is_position_behind(const Vector3 &in_pos_arg) const {
	Transform3D t = get_global_transform();
	Vector3 eyedir = -t.basis.get_column(2).normalized();
	return eyedir.dot(in_pos_arg - t.origin) < _near;
}

Vector<Vector3> Camera3D::get_near_plane_points() const {
	RETURN_VALUE_IF_MSG(!is_inside_stage(), Vector<Vector3>(), "Camera is not inside scene.");

	Projection cm = _get_camera_projection(_near);

	Vector3 endpoints[8];
	cm.get_endpoints(Transform3D(), endpoints);

	Vector<Vector3> points = {
		Vector3(),
		endpoints[4],
		endpoints[5],
		endpoints[6],
		endpoints[7]
	};
	return points;
}

bool Camera3D::safe_unproject_position(const Vector3 &in_pos_arg, Point2 &out_result) const {
	RETURN_VALUE_IF_MSG(!is_inside_stage(), false, "Camera is not inside scene.");

	Size2 viewport_size = get_viewport()->get_visible_rect().size;

	Projection cm = _get_camera_projection(_near);

	// These are homogeneous coordinates.
	// The 1.0 will later become w, the perspective divide.
	Plane p(get_camera_transform().xform_inv(in_pos_arg), 1.0);

	p = cm.xform4(p);

	// If p.d is zero, there is a potential divide by zero ahead.
	// This can occur if the test point is exactly on the focal plane
	// with a perspective camera matrix (i.e. behind the near plane).

	// There are two possibilities here:
	// Either the test point is exactly at the origin, in which case the unprojected
	// point should theoretically be the center of the viewport, OR
	// infinity distance from the center of the viewport.

	// We should also handle the case where the test point is CLOSE
	// to the focal plane.
	// This can cause returned unprojected results near infinity.
	// The epsilon chosen here must be small, but still allow for near planes quite close to zero.

	// Here we return false and let the calling routine handle this error condition.
	if (Math::abs(p.d) < CMP_EPSILON) {
		// Establish the viewport center as our baseline
		Point2 center = viewport_size * 0.5f;
		out_result = center;

		// The viewport size here is irrelevant, we just want a high number
		// (representing infinity) but not actually close to infinity to prevent
		// knock on bugs if later math later does something with these values.
		// Suffice is for them to be WAY off the main viewport.
		const float SOME_HIGH_VALUE = 100000.0f;
		if (p.normal.x > 0) {
			out_result.x += SOME_HIGH_VALUE;
		} else if (p.normal.x < 0) {
			out_result.x -= SOME_HIGH_VALUE;
		}

		// +y is down in 2D viewport,
		// whereas in 3D, +y is up, so we need to flip here.
		if (p.normal.y > 0) {
			out_result.y -= SOME_HIGH_VALUE;
		} else if (p.normal.y < 0) {
			out_result.y += SOME_HIGH_VALUE;
		}

		return false;
	}
	p.normal /= p.d;

	out_result.x = (p.normal.x * 0.5 + 0.5) * viewport_size.x;
	out_result.y = (-p.normal.y * 0.5 + 0.5) * viewport_size.y;

	return true;
}

Point2 Camera3D::unproject_position(const Vector3 &in_pos_arg) const {
	RETURN_VALUE_IF_MSG(!is_inside_stage(), Point2(), "Camera is not inside scene.");

	Point2 res;

	// Unproject can fail if the test point is on the camera matrix focal plane
	// with a perspective transform.
	// In this case, the unprojected point is potentially at infinity from the viewport
	// center.
	if (!safe_unproject_position(in_pos_arg, res)) {
#ifdef DEV_ENABLED
		PRINT_WARNING_ONCE("Camera::unproject_position() unprojecting points on the focal plane is unreliable.");
#endif
	}
	return res;
}

Vector3 Camera3D::project_position(const Point2 &in_point, real_t in_z_depth) const {
	RETURN_VALUE_IF_MSG(!is_inside_stage(), Vector3(), "Camera is not inside scene.");

	if (in_z_depth == 0 && mode != PROJECTION_ORTHOGONAL) {
		return get_global_transform().origin;
	}
	Size2 viewport_size = get_viewport()->get_visible_rect().size;

	Projection cm = _get_camera_projection(_near);

	Plane z_slice(Vector3(0, 0, 1), -in_z_depth);
	Vector3 res;
	z_slice.intersect_3(cm.get_projection_plane(Projection::Planes::PLANE_RIGHT), cm.get_projection_plane(Projection::Planes::PLANE_TOP), &res);
	Vector2 vp_he(res.x, res.y);

	Vector2 point;
	point.x = (in_point.x / viewport_size.x) * 2.0 - 1.0;
	point.y = (1.0 - (in_point.y / viewport_size.y)) * 2.0 - 1.0;
	point *= vp_he;

	Vector3 p(point.x, point.y, -in_z_depth);

	return get_camera_transform().xform(p);
}

void Camera3D::set_environment(const Ref<Environment> &in_environment) {
	environment = in_environment;
	if (environment.is_valid()) {
		RS::get_singleton()->camera_set_environment(camera, environment->get_rid());
	} else {
		RS::get_singleton()->camera_set_environment(camera, RID());
	}
	_update_camera_mode();
}

Ref<Environment> Camera3D::get_environment() const {
	return environment;
}

void Camera3D::set_attributes(const Ref<CameraAttributes> &in_attributes) {
	if (attributes.is_valid()) {
		CameraAttributesPhysical *physical_attributes = Object::cast_to<CameraAttributesPhysical>(attributes.ptr());
		if (physical_attributes) {
			attributes->disconnect_changed(member_callable(this, &Camera3D::_attributes_changed));
		}
	}

	attributes = in_attributes;

	if (attributes.is_valid()) {
		CameraAttributesPhysical *physical_attributes = Object::cast_to<CameraAttributesPhysical>(attributes.ptr());
		if (physical_attributes) {
			attributes->connect_changed(member_callable(this, &Camera3D::_attributes_changed));
			_attributes_changed();
		}

		RS::get_singleton()->camera_set_camera_attributes(camera, attributes->get_rid());
	} else {
		RS::get_singleton()->camera_set_camera_attributes(camera, RID());
	}

	notify_property_list_changed();
}

Ref<CameraAttributes> Camera3D::get_attributes() const {
	return attributes;
}

void Camera3D::_attributes_changed() {
	CameraAttributesPhysical *physical_attributes = Object::cast_to<CameraAttributesPhysical>(attributes.ptr());
	RETURN_IF_NULL(physical_attributes);

	fov = physical_attributes->get_fov();
	_near = physical_attributes->get_near();
	_far = physical_attributes->get_far();
	keep_aspect = KEEP_HEIGHT;
	_update_camera_mode();
}

void Camera3D::set_compositor(const Ref<Compositor> &in_compositor) {
	compositor = in_compositor;
	if (compositor.is_valid()) {
		RS::get_singleton()->camera_set_compositor(camera, compositor->get_rid());
	} else {
		RS::get_singleton()->camera_set_compositor(camera, RID());
	}
	_update_camera_mode();
}

Ref<Compositor> Camera3D::get_compositor() const {
	return compositor;
}

void Camera3D::set_keep_aspect_mode(KeepAspect in_aspect) {
	keep_aspect = in_aspect;
	RenderingSystem::get_singleton()->camera_set_use_vertical_aspect(camera, in_aspect == KEEP_WIDTH);
	_update_camera_mode();
	notify_property_list_changed();
}

Camera3D::KeepAspect Camera3D::get_keep_aspect_mode() const {
	return keep_aspect;
}

void Camera3D::set_doppler_tracking(DopplerTracking in_tracking) {
	if (doppler_tracking == in_tracking) {
		return;
	}

	doppler_tracking = in_tracking;
	if (in_tracking != DOPPLER_TRACKING_DISABLED) {
		velocity_tracker->set_track_physics_step(doppler_tracking == DOPPLER_TRACKING_PHYSICS_STEP);
		if (is_inside_stage()) {
			velocity_tracker->reset(get_global_transform().origin);
		}
	}
	_update_camera_mode();
}

Camera3D::DopplerTracking Camera3D::get_doppler_tracking() const {
	return doppler_tracking;
}

void Camera3D::register_members() {
	ClassRegistry::bind_method(D_METHOD("project_ray_normal", "screen_point"), &Camera3D::project_ray_normal);
	ClassRegistry::bind_method(D_METHOD("project_local_ray_normal", "screen_point"), &Camera3D::project_local_ray_normal);
	ClassRegistry::bind_method(D_METHOD("project_ray_origin", "screen_point"), &Camera3D::project_ray_origin);
	ClassRegistry::bind_method(D_METHOD("unproject_position", "world_point"), &Camera3D::unproject_position);
	ClassRegistry::bind_method(D_METHOD("is_position_behind", "world_point"), &Camera3D::is_position_behind);
	ClassRegistry::bind_method(D_METHOD("project_position", "screen_point", "z_depth"), &Camera3D::project_position);
	ClassRegistry::bind_method(D_METHOD("set_perspective", "fov", "z_near", "z_far"), &Camera3D::set_perspective);
	ClassRegistry::bind_method(D_METHOD("set_orthogonal", "size", "z_near", "z_far"), &Camera3D::set_orthogonal);
	ClassRegistry::bind_method(D_METHOD("set_frustum", "size", "offset", "z_near", "z_far"), &Camera3D::set_frustum);
	ClassRegistry::bind_method(D_METHOD("make_current"), &Camera3D::make_current);
	ClassRegistry::bind_method(D_METHOD("clear_current", "enable_next"), &Camera3D::clear_current, DEFVAL(true));
	ClassRegistry::bind_method(D_METHOD("set_current", "enabled"), &Camera3D::set_current);
	ClassRegistry::bind_method(D_METHOD("is_current"), &Camera3D::is_current);
	ClassRegistry::bind_method(D_METHOD("get_camera_transform"), &Camera3D::get_camera_transform);
	ClassRegistry::bind_method(D_METHOD("get_camera_projection"), &Camera3D::get_camera_projection);
	ClassRegistry::bind_method(D_METHOD("get_fov"), &Camera3D::get_fov);
	ClassRegistry::bind_method(D_METHOD("get_frustum_offset"), &Camera3D::get_frustum_offset);
	ClassRegistry::bind_method(D_METHOD("get_size"), &Camera3D::get_size);
	ClassRegistry::bind_method(D_METHOD("get_far"), &Camera3D::get_far);
	ClassRegistry::bind_method(D_METHOD("get_near"), &Camera3D::get_near);
	ClassRegistry::bind_method(D_METHOD("set_fov", "fov"), &Camera3D::set_fov);
	ClassRegistry::bind_method(D_METHOD("set_frustum_offset", "offset"), &Camera3D::set_frustum_offset);
	ClassRegistry::bind_method(D_METHOD("set_size", "size"), &Camera3D::set_size);
	ClassRegistry::bind_method(D_METHOD("set_far", "far"), &Camera3D::set_far);
	ClassRegistry::bind_method(D_METHOD("set_near", "near"), &Camera3D::set_near);
	ClassRegistry::bind_method(D_METHOD("get_projection"), &Camera3D::get_projection);
	ClassRegistry::bind_method(D_METHOD("set_projection", "mode"), &Camera3D::set_projection);
	ClassRegistry::bind_method(D_METHOD("set_h_offset", "offset"), &Camera3D::set_h_offset);
	ClassRegistry::bind_method(D_METHOD("get_h_offset"), &Camera3D::get_h_offset);
	ClassRegistry::bind_method(D_METHOD("set_v_offset", "offset"), &Camera3D::set_v_offset);
	ClassRegistry::bind_method(D_METHOD("get_v_offset"), &Camera3D::get_v_offset);
	ClassRegistry::bind_method(D_METHOD("set_cull_mask", "mask"), &Camera3D::set_cull_mask);
	ClassRegistry::bind_method(D_METHOD("get_cull_mask"), &Camera3D::get_cull_mask);
	ClassRegistry::bind_method(D_METHOD("set_environment", "env"), &Camera3D::set_environment);
	ClassRegistry::bind_method(D_METHOD("get_environment"), &Camera3D::get_environment);
	ClassRegistry::bind_method(D_METHOD("set_attributes", "env"), &Camera3D::set_attributes);
	ClassRegistry::bind_method(D_METHOD("get_attributes"), &Camera3D::get_attributes);
	ClassRegistry::bind_method(D_METHOD("set_compositor", "compositor"), &Camera3D::set_compositor);
	ClassRegistry::bind_method(D_METHOD("get_compositor"), &Camera3D::get_compositor);
	ClassRegistry::bind_method(D_METHOD("set_keep_aspect_mode", "mode"), &Camera3D::set_keep_aspect_mode);
	ClassRegistry::bind_method(D_METHOD("get_keep_aspect_mode"), &Camera3D::get_keep_aspect_mode);
	ClassRegistry::bind_method(D_METHOD("set_doppler_tracking", "mode"), &Camera3D::set_doppler_tracking);
	ClassRegistry::bind_method(D_METHOD("get_doppler_tracking"), &Camera3D::get_doppler_tracking);
	ClassRegistry::bind_method(D_METHOD("get_frustum"), &Camera3D::_get_frustum);
	ClassRegistry::bind_method(D_METHOD("is_position_in_frustum", "world_point"), &Camera3D::is_position_in_frustum);
	ClassRegistry::bind_method(D_METHOD("get_camera_rid"), &Camera3D::get_camera);
#ifndef PHYSICS_SPATIAL_DISABLED
	ClassRegistry::bind_method(D_METHOD("get_pyramid_shape_rid"), &Camera3D::get_pyramid_shape_rid);
#endif // PHYSICS_SPATIAL_DISABLED

	ClassRegistry::bind_method(D_METHOD("set_cull_mask_value", "layer_number", "value"), &Camera3D::set_cull_mask_value);
	ClassRegistry::bind_method(D_METHOD("get_cull_mask_value", "layer_number"), &Camera3D::get_cull_mask_value);

	//ClassRegistry::bind_method(D_METHOD("_camera_make_current"),&Camera::_camera_make_current );

	ADD_PROPERTY(PropertyInfo(Variant::INT, "keep_aspect", PROPERTY_HINT_ENUM, "Keep Width,Keep Height"), "set_keep_aspect_mode", "get_keep_aspect_mode");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "cull_mask", PROPERTY_HINT_LAYERS_3D_RENDER), "set_cull_mask", "get_cull_mask");
	ADD_PROPERTY(PropertyInfo(Variant::OBJECT, "environment", PROPERTY_HINT_RESOURCE_TYPE, Environment::get_static_class_name()), "set_environment", "get_environment");
	ADD_PROPERTY(PropertyInfo(Variant::OBJECT, "attributes", PROPERTY_HINT_RESOURCE_TYPE, "CameraAttributesPractical,CameraAttributesPhysical"), "set_attributes", "get_attributes");
	ADD_PROPERTY(PropertyInfo(Variant::OBJECT, "compositor", PROPERTY_HINT_RESOURCE_TYPE, Compositor::get_static_class_name()), "set_compositor", "get_compositor");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "h_offset", PROPERTY_HINT_NONE, "suffix:m"), "set_h_offset", "get_h_offset");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "v_offset", PROPERTY_HINT_NONE, "suffix:m"), "set_v_offset", "get_v_offset");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "doppler_tracking", PROPERTY_HINT_ENUM, "Disabled,Idle,Physics"), "set_doppler_tracking", "get_doppler_tracking");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "projection", PROPERTY_HINT_ENUM, "Perspective,Orthogonal,Frustum"), "set_projection", "get_projection");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "current"), "set_current", "is_current");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "fov", PROPERTY_HINT_RANGE, "1,179,0.1,degrees"), "set_fov", "get_fov");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "size", PROPERTY_HINT_RANGE, "0.001,100,0.001,or_greater,suffix:m"), "set_size", "get_size");
	ADD_PROPERTY(PropertyInfo(Variant::VECTOR2, "frustum_offset", PROPERTY_HINT_NONE, "suffix:m"), "set_frustum_offset", "get_frustum_offset");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "near", PROPERTY_HINT_RANGE, "0.001,10,0.001,or_greater,exp,suffix:m"), "set_near", "get_near");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "far", PROPERTY_HINT_RANGE, "0.01,4000,0.01,or_greater,exp,suffix:m"), "set_far", "get_far");

	BIND_ENUM_VALUE(PROJECTION_PERSPECTIVE);
	BIND_ENUM_VALUE(PROJECTION_ORTHOGONAL);
	BIND_ENUM_VALUE(PROJECTION_FRUSTUM);

	BIND_ENUM_VALUE(KEEP_WIDTH);
	BIND_ENUM_VALUE(KEEP_HEIGHT);

	BIND_ENUM_VALUE(DOPPLER_TRACKING_DISABLED);
	BIND_ENUM_VALUE(DOPPLER_TRACKING_IDLE_STEP);
	BIND_ENUM_VALUE(DOPPLER_TRACKING_PHYSICS_STEP);
}

real_t Camera3D::get_fov() const {
	return fov;
}

real_t Camera3D::get_size() const {
	return size;
}

real_t Camera3D::get_near() const {
	return _near;
}

Vector2 Camera3D::get_frustum_offset() const {
	return frustum_offset;
}

real_t Camera3D::get_far() const {
	return _far;
}

Camera3D::ProjectionType Camera3D::get_projection() const {
	return mode;
}

void Camera3D::set_fov(real_t in_fov) {
	RETURN_IF(in_fov <= CMP_EPSILON || in_fov >= 180.0 - CMP_EPSILON);
	fov = in_fov;
	_update_camera_mode();
}

void Camera3D::set_size(real_t in_size_arg) {
	RETURN_IF(in_size_arg <= CMP_EPSILON);
	size = in_size_arg;
	_update_camera_mode();
}

void Camera3D::set_near(real_t in_near) {
	_near = in_near;
	_update_camera_mode();
}

void Camera3D::set_frustum_offset(Vector2 in_offset_arg) {
	frustum_offset = in_offset_arg;
	_update_camera_mode();
}

void Camera3D::set_far(real_t in_far) {
	_far = in_far;
	_update_camera_mode();
}

void Camera3D::set_cull_mask(uint32_t in_layers) {
	layers = in_layers;
	RenderingSystem::get_singleton()->camera_set_cull_mask(camera, layers);
	_update_camera_mode();
}

uint32_t Camera3D::get_cull_mask() const {
	return layers;
}

void Camera3D::set_cull_mask_value(int in_layer_number, bool in_value) {
	RETURN_IF_MSG(in_layer_number < 1, "Render layer number must be between 1 and 20 inclusive.");
	RETURN_IF_MSG(in_layer_number > 20, "Render layer number must be between 1 and 20 inclusive.");
	uint32_t mask = get_cull_mask();
	if (in_value) {
		mask |= 1 << (in_layer_number - 1);
	} else {
		mask &= ~(1 << (in_layer_number - 1));
	}
	set_cull_mask(mask);
}

bool Camera3D::get_cull_mask_value(int in_layer_number) const {
	RETURN_VALUE_IF_MSG(in_layer_number < 1, false, "Render layer number must be between 1 and 20 inclusive.");
	RETURN_VALUE_IF_MSG(in_layer_number > 20, false, "Render layer number must be between 1 and 20 inclusive.");
	return layers & (1 << (in_layer_number - 1));
}

Vector<Plane> Camera3D::get_frustum() const {
	RETURN_VALUE_IF(!is_inside_world(), Vector<Plane>());

	Projection cm = _get_camera_projection(_near);

	return cm.get_projection_planes(get_camera_transform());
}

TypedArray<Plane> Camera3D::_get_frustum() const {
	Variant ret = get_frustum();
	return ret;
}

bool Camera3D::is_position_in_frustum(const Vector3 &in_position) const {
	Vector<Plane> frustum = get_frustum();
	for (int i = 0; i < frustum.size(); i++) {
		if (frustum[i].is_point_over(in_position)) {
			return false;
		}
	}
	return true;
}

void Camera3D::set_v_offset(real_t in_offset_arg) {
	v_offset = in_offset_arg;
	_update_camera();
}

real_t Camera3D::get_v_offset() const {
	return v_offset;
}

void Camera3D::set_h_offset(real_t in_offset_arg) {
	h_offset = in_offset_arg;
	_update_camera();
}

real_t Camera3D::get_h_offset() const {
	return h_offset;
}

Vector3 Camera3D::get_doppler_tracked_velocity() const {
	if (doppler_tracking != DOPPLER_TRACKING_DISABLED) {
		return velocity_tracker->get_tracked_linear_velocity();
	} else {
		return Vector3();
	}
}

#ifndef PHYSICS_SPATIAL_DISABLED
RID Camera3D::get_pyramid_shape_rid() {
	RETURN_VALUE_IF_MSG(!is_inside_stage(), RID(), "Camera is not inside scene.");
	if (pyramid_shape == RID()) {
		pyramid_shape_points = get_near_plane_points();
		pyramid_shape = PhysicsSystem3D::get_singleton()->convex_polygon_shape_create();
		PhysicsSystem3D::get_singleton()->shape_set_data(pyramid_shape, pyramid_shape_points);

	} else { //check if points changed
		Vector<Vector3> local_points = get_near_plane_points();

		bool all_equal = true;

		for (int i = 0; i < 5; i++) {
			if (local_points[i] != pyramid_shape_points[i]) {
				all_equal = false;
				break;
			}
		}

		if (!all_equal) {
			PhysicsSystem3D::get_singleton()->shape_set_data(pyramid_shape, local_points);
			pyramid_shape_points = local_points;
		}
	}

	return pyramid_shape;
}
#endif // PHYSICS_SPATIAL_DISABLED

Camera3D::Camera3D() {
	camera = RenderingSystem::get_singleton()->camera_create();
	set_perspective(75.0, 0.05, 4000.0);
	RenderingSystem::get_singleton()->camera_set_cull_mask(camera, layers);
	//active=false;
	velocity_tracker.instantiate();
	set_notify_transform(true);
	set_disable_scale(true);
}

Camera3D::~Camera3D() {
	RETURN_IF_NULL(RenderingSystem::get_singleton());
	RenderingSystem::get_singleton()->free_rid(camera);
#ifndef PHYSICS_SPATIAL_DISABLED
	if (pyramid_shape.is_valid()) {
		RETURN_IF_NULL(PhysicsSystem3D::get_singleton());
		PhysicsSystem3D::get_singleton()->free_rid(pyramid_shape);
	}
#endif // PHYSICS_SPATIAL_DISABLED
}
