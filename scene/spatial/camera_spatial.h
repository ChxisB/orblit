/**************************************************************************/
/*  camera_spatial.h                                                           */

#pragma once

#include "core/containers/interpolated_property.h"
#include "scene/resources/camera_attributes.h"
#include "scene/resources/compositor.h"
#include "scene/resources/environment.h"
#include "scene/spatial/entity_spatial.h"
#include "scene/spatial/velocity_tracker_spatial.h"

class Camera3D : public Entity3D {
	ORBLIT_CLASS(Camera3D, Entity3D);

public:
	enum ProjectionType {
		PROJECTION_PERSPECTIVE,
		PROJECTION_ORTHOGONAL,
		PROJECTION_FRUSTUM
	};

	enum KeepAspect {
		KEEP_WIDTH,
		KEEP_HEIGHT
	};

	enum DopplerTracking {
		DOPPLER_TRACKING_DISABLED,
		DOPPLER_TRACKING_IDLE_STEP,
		DOPPLER_TRACKING_PHYSICS_STEP
	};

private:
	bool force_change = false;
	bool current = false;
	Viewport *viewport = nullptr;

	ProjectionType mode = PROJECTION_PERSPECTIVE;

	InterpolatedProperty<real_t> fov = 75.0;
	InterpolatedProperty<real_t> size = 1.0;
	InterpolatedProperty<Vector2> frustum_offset;
	// _ prefix to avoid conflict with Windows defines.
	InterpolatedProperty<real_t> _near = 0.05;
	InterpolatedProperty<real_t> _far = 4000.0;
	real_t v_offset = 0.0;
	real_t h_offset = 0.0;
	KeepAspect keep_aspect = KEEP_HEIGHT;

	RID camera;
	RID scenario_id;

	// String camera_group;

	uint32_t layers = 0xfffff;

	Ref<Environment> environment;
	Ref<CameraAttributes> attributes;
	Ref<Compositor> compositor;
	void _attributes_changed();

	// void _camera_make_current(Entity *in_camera);
	friend class Viewport;
	void _update_audio_listener_state();
	TypedArray<Plane> _get_frustum() const;

	DopplerTracking doppler_tracking = DOPPLER_TRACKING_DISABLED;
	Ref<VelocityTracker3D> velocity_tracker;

#ifndef PHYSICS_SPATIAL_DISABLED
	RID pyramid_shape;
	Vector<Vector3> pyramid_shape_points;
#endif // PHYSICS_SPATIAL_DISABLED

	// These can be set by derived Cameras.
	bool _desired_process_internal = false;
	bool _desired_physics_process_internal = false;

	void _update_process_mode();

protected:
	// Use from derived classes to set process modes instead of setting directly.
	// This is because physics interpolation may need to request process modes additionally.
	void set_desired_process_modes(bool in_process_internal, bool in_physics_process_internal);

	virtual void _physics_interpolated_changed() override;
	virtual Transform3D _get_adjusted_camera_transform(const Transform3D &in_xform) const;
	///////////////////////////////////////////////////////

	void _update_camera();
	virtual void _request_camera_update();
	virtual void _update_camera_mode();

	virtual void fti_pump_property() override;
	virtual void fti_update_systems_property() override;
	virtual void fti_update_systems_xform() override;

	void _notification(int in_what);
	void _validate_property(PropertyInfo &in_property) const;

	static void register_members();

	Projection _get_camera_projection(real_t in_near) const;

public:
	enum {
		NOTIFICATION_BECAME_CURRENT = 50,
		NOTIFICATION_LOST_CURRENT = 51
	};

	void set_perspective(real_t in_fovy_degrees, real_t in_z_near, real_t in_z_far);
	void set_orthogonal(real_t in_size_arg, real_t in_z_near, real_t in_z_far);
	void set_frustum(real_t in_size_arg, Vector2 in_offset_arg, real_t in_z_near, real_t in_z_far);
	void set_projection(Camera3D::ProjectionType in_mode);

	void make_current();
	void clear_current(bool in_enable_next = true);
	void set_current(bool in_enabled);
	bool is_current() const;

	RID get_camera() const;

	real_t get_fov() const;
	real_t get_size() const;
	real_t get_far() const;
	real_t get_near() const;
	Vector2 get_frustum_offset() const;

	ProjectionType get_projection() const;

	void set_fov(real_t in_fov);
	void set_size(real_t in_size_arg);
	void set_far(real_t in_far);
	void set_near(real_t in_near);
	void set_frustum_offset(Vector2 in_offset_arg);

	virtual Transform3D get_camera_transform() const;
	virtual Projection get_camera_projection() const;

	virtual Vector3 project_ray_normal(const Point2 &in_pos_arg) const;
	virtual Vector3 project_ray_origin(const Point2 &in_pos_arg) const;
	virtual Vector3 project_local_ray_normal(const Point2 &in_pos_arg) const;
	virtual Point2 unproject_position(const Vector3 &in_pos_arg) const;
	bool safe_unproject_position(const Vector3 &in_pos_arg, Point2 &out_result) const;
	bool is_position_behind(const Vector3 &in_pos_arg) const;
	virtual Vector3 project_position(const Point2 &in_point, real_t in_z_depth) const;

	Vector<Vector3> get_near_plane_points() const;

	void set_cull_mask(uint32_t in_layers);
	uint32_t get_cull_mask() const;

	void set_cull_mask_value(int in_layer_number, bool in_enable);
	bool get_cull_mask_value(int in_layer_number) const;

	virtual Vector<Plane> get_frustum() const;
	bool is_position_in_frustum(const Vector3 &in_position) const;

	void set_environment(const Ref<Environment> &in_environment);
	Ref<Environment> get_environment() const;

	void set_attributes(const Ref<CameraAttributes> &in_effects);
	Ref<CameraAttributes> get_attributes() const;

	void set_compositor(const Ref<Compositor> &in_compositor);
	Ref<Compositor> get_compositor() const;

	void set_keep_aspect_mode(KeepAspect in_aspect);
	KeepAspect get_keep_aspect_mode() const;

	void set_v_offset(real_t in_offset_arg);
	real_t get_v_offset() const;

	void set_h_offset(real_t in_offset_arg);
	real_t get_h_offset() const;

	void set_doppler_tracking(DopplerTracking in_tracking);
	DopplerTracking get_doppler_tracking() const;

	Vector3 get_doppler_tracked_velocity() const;

#ifndef PHYSICS_SPATIAL_DISABLED
	RID get_pyramid_shape_rid();
#endif // PHYSICS_SPATIAL_DISABLED

	Camera3D();
	~Camera3D();
};

DECLARE_VARIANT_ENUM(Camera3D::ProjectionType);
DECLARE_VARIANT_ENUM(Camera3D::KeepAspect);
DECLARE_VARIANT_ENUM(Camera3D::DopplerTracking);
