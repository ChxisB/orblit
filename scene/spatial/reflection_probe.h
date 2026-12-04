/**************************************************************************/
/*  reflection_probe.h                                                    */

#pragma once

#include "scene/spatial/visual_instance_spatial.h"

class ReflectionProbe : public VisualInstance3D {
	ORBLIT_CLASS(ReflectionProbe, VisualInstance3D);

public:
	enum UpdateMode {
		UPDATE_ONCE,
		UPDATE_ALWAYS,
	};

	enum AmbientMode {
		AMBIENT_DISABLED,
		AMBIENT_ENVIRONMENT,
		AMBIENT_COLOR
	};

private:
	float intensity = 1.0;
	float blend_distance = 1.0;
	float max_distance = 0.0;
	Vector3 size = Vector3(20, 20, 20);
	Vector3 origin_offset = Vector3(0, 0, 0);
	bool box_projection = false;
	bool enable_shadows = false;
	bool interior = false;
	AmbientMode ambient_mode = AMBIENT_ENVIRONMENT;
	Color ambient_color = Color(0, 0, 0);
	float ambient_color_energy = 1.0;
	float mesh_lod_threshold = 1.0;

	uint32_t cull_mask = (1 << 20) - 1;
	uint32_t reflection_mask = (1 << 20) - 1;
	UpdateMode update_mode = UPDATE_ONCE;

protected:
	static void register_members();
	void _validate_property(PropertyInfo &in_property) const;

public:
	void set_intensity(float in_intensity);
	float get_intensity() const;

	void set_blend_distance(float in_blend_distance);
	float get_blend_distance() const;

	void set_ambient_mode(AmbientMode in_mode);
	AmbientMode get_ambient_mode() const;

	void set_ambient_color(Color in_ambient);
	Color get_ambient_color() const;

	void set_ambient_color_energy(float in_energy);
	float get_ambient_color_energy() const;

	void set_interior_ambient_probe_contribution(float in_contribution);
	float get_interior_ambient_probe_contribution() const;

	void set_max_distance(float in_distance);
	float get_max_distance() const;

	void set_mesh_lod_threshold(float in_pixels);
	float get_mesh_lod_threshold() const;

	void set_size(const Vector3 &in_size_arg);
	Vector3 get_size() const;

	void set_origin_offset(const Vector3 &in_offset_arg);
	Vector3 get_origin_offset() const;

	void set_as_interior(bool in_enable);
	bool is_set_as_interior() const;

	void set_enable_box_projection(bool in_enable);
	bool is_box_projection_enabled() const;

	void set_enable_shadows(bool in_enable);
	bool are_shadows_enabled() const;

	void set_cull_mask(uint32_t in_layers);
	uint32_t get_cull_mask() const;

	void set_reflection_mask(uint32_t in_layers);
	uint32_t get_reflection_mask() const;

	void set_update_mode(UpdateMode in_mode);
	UpdateMode get_update_mode() const;

	virtual AABB get_aabb() const override;

	ReflectionProbe();
	~ReflectionProbe();
};

DECLARE_VARIANT_ENUM(ReflectionProbe::AmbientMode);
DECLARE_VARIANT_ENUM(ReflectionProbe::UpdateMode);
