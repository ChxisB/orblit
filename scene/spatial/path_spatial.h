/**************************************************************************/
/*  path_spatial.h                                                             */

#pragma once

#include "scene/resources/curve.h"
#include "scene/resources/material.h"
#include "scene/spatial/entity_spatial.h"

class ArrayMesh;

class Path3D : public Entity3D {
	ORBLIT_CLASS(Path3D, Entity3D);

private:
	Ref<Curve3D> curve;
	RID debug_instance;
	Color debug_custom_color;
	Ref<ArrayMesh> debug_mesh;
	Ref<Material> debug_material;

	Callable update_callback; // Used only by CSG currently.

	void _update_debug_mesh();
	void _update_debug_path_material();
	void _curve_changed();

protected:
	void _notification(int in_what);

	static void register_members();

public:
	void set_update_callback(Callable in_callback);

	void set_curve(const Ref<Curve3D> &in_curve);
	Ref<Curve3D> get_curve() const;

	const Color &get_debug_custom_color() const;
	void set_debug_custom_color(const Color &in_color);

	Ref<StandardMaterial3D> get_debug_material();

	Path3D();
	~Path3D();
};

class PathFollow3D : public Entity3D {
	ORBLIT_CLASS(PathFollow3D, Entity3D);

public:
	enum RotationMode {
		ROTATION_NONE,
		ROTATION_Y,
		ROTATION_XY,
		ROTATION_XYZ,
		ROTATION_ORIENTED
	};

private:
	Path3D *path = nullptr;
	real_t progress = 0.0;
	real_t h_offset = 0.0;
	real_t v_offset = 0.0;
	bool cubic = true;
	bool loop = true;
	bool tilt_enabled = true;
	bool use_model_front = false;
	RotationMode rotation_mode = ROTATION_XYZ;

protected:
	void _validate_property(PropertyInfo &in_property) const;

	void _notification(int in_what);

	static void register_members();

public:
	void set_progress(real_t in_progress_arg);
	real_t get_progress() const;

	void set_h_offset(real_t in_h_offset);
	real_t get_h_offset() const;

	void set_v_offset(real_t in_v_offset);
	real_t get_v_offset() const;

	void set_progress_ratio(real_t in_ratio);
	real_t get_progress_ratio() const;

	void set_loop(bool in_loop);
	bool has_loop() const;

	void set_tilt_enabled(bool in_enabled);
	bool is_tilt_enabled() const;

	void set_rotation_mode(RotationMode in_rotation_mode);
	RotationMode get_rotation_mode() const;

	void set_use_model_front(bool in_use_model_front);
	bool is_using_model_front() const;

	void set_cubic_interpolation_enabled(bool in_enabled);
	bool is_cubic_interpolation_enabled() const;

	PackedStringArray get_configuration_warnings() const override;

	void update_transform();

	static Transform3D correct_posture(Transform3D in_transform, PathFollow3D::RotationMode in_rotation_mode);
};

DECLARE_VARIANT_ENUM(PathFollow3D::RotationMode);
