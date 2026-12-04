/**************************************************************************/
/*  light_spatial.h                                                            */

#pragma once

#include "scene/spatial/visual_instance_spatial.h"

class Light3D : public VisualInstance3D {
	ORBLIT_CLASS(Light3D, VisualInstance3D);

public:
	enum Param {
		PARAM_ENERGY = RenderingSystemEnums::LIGHT_PARAM_ENERGY,
		PARAM_INDIRECT_ENERGY = RenderingSystemEnums::LIGHT_PARAM_INDIRECT_ENERGY,
		PARAM_VOLUMETRIC_FOG_ENERGY = RenderingSystemEnums::LIGHT_PARAM_VOLUMETRIC_FOG_ENERGY,
		PARAM_SPECULAR = RenderingSystemEnums::LIGHT_PARAM_SPECULAR,
		PARAM_RANGE = RenderingSystemEnums::LIGHT_PARAM_RANGE,
		PARAM_SIZE = RenderingSystemEnums::LIGHT_PARAM_SIZE,
		PARAM_ATTENUATION = RenderingSystemEnums::LIGHT_PARAM_ATTENUATION,
		PARAM_SPOT_ANGLE = RenderingSystemEnums::LIGHT_PARAM_SPOT_ANGLE,
		PARAM_SPOT_ATTENUATION = RenderingSystemEnums::LIGHT_PARAM_SPOT_ATTENUATION,
		PARAM_SHADOW_MAX_DISTANCE = RenderingSystemEnums::LIGHT_PARAM_SHADOW_MAX_DISTANCE,
		PARAM_SHADOW_SPLIT_1_OFFSET = RenderingSystemEnums::LIGHT_PARAM_SHADOW_SPLIT_1_OFFSET,
		PARAM_SHADOW_SPLIT_2_OFFSET = RenderingSystemEnums::LIGHT_PARAM_SHADOW_SPLIT_2_OFFSET,
		PARAM_SHADOW_SPLIT_3_OFFSET = RenderingSystemEnums::LIGHT_PARAM_SHADOW_SPLIT_3_OFFSET,
		PARAM_SHADOW_FADE_START = RenderingSystemEnums::LIGHT_PARAM_SHADOW_FADE_START,
		PARAM_SHADOW_NORMAL_BIAS = RenderingSystemEnums::LIGHT_PARAM_SHADOW_NORMAL_BIAS,
		PARAM_SHADOW_BIAS = RenderingSystemEnums::LIGHT_PARAM_SHADOW_BIAS,
		PARAM_SHADOW_PANCAKE_SIZE = RenderingSystemEnums::LIGHT_PARAM_SHADOW_PANCAKE_SIZE,
		PARAM_SHADOW_OPACITY = RenderingSystemEnums::LIGHT_PARAM_SHADOW_OPACITY,
		PARAM_SHADOW_BLUR = RenderingSystemEnums::LIGHT_PARAM_SHADOW_BLUR,
		PARAM_TRANSMITTANCE_BIAS = RenderingSystemEnums::LIGHT_PARAM_TRANSMITTANCE_BIAS,
		PARAM_INTENSITY = RenderingSystemEnums::LIGHT_PARAM_INTENSITY,
		PARAM_CONTACT_SHADOW_BLUR = RenderingSystemEnums::LIGHT_PARAM_CONTACT_SHADOW_BLUR,
		PARAM_MAX = RenderingSystemEnums::LIGHT_PARAM_MAX
	};

	enum BakeMode {
		BAKE_DISABLED,
		BAKE_STATIC,
		BAKE_DYNAMIC,
	};

private:
	Color color;
	real_t param[PARAM_MAX] = {};
	bool shadow = false;
	bool negative = false;
	bool reverse_cull = false;
	uint32_t cull_mask = 0;
	uint32_t shadow_caster_mask = 0xFFFFFFFF;
	bool distance_fade_enabled = false;
	real_t distance_fade_begin = 40.0;
	real_t distance_fade_shadow = 50.0;
	real_t distance_fade_length = 10.0;
	RenderingSystemEnums::LightType type = RenderingSystemEnums::LIGHT_DIRECTIONAL;
	bool editor_only = false;
	void _update_visibility();
	BakeMode bake_mode = BAKE_DYNAMIC;
	Ref<Texture2D> projector;
	Color correlated_color = Color(1.0, 1.0, 1.0);
	float temperature = 6500.0;
	bool allow_contact_shadows = true;
	// bind helpers

	virtual void owner_changed_notify() override;

protected:
	RID light;

	static void register_members();
	void _notification(int in_what);
	void _validate_property(PropertyInfo &in_property) const;

	Light3D(RenderingSystemEnums::LightType in_type_arg);

public:
	RenderingSystemEnums::LightType get_light_type() const { return type; }

	void set_editor_only(bool in_editor_only);
	bool is_editor_only() const;

	void set_param(Param in_param, real_t in_value);
	real_t get_param(Param in_param) const;

	void set_shadow(bool in_enable);
	bool has_shadow() const;

	void set_negative(bool in_enable);
	bool is_negative() const;

	void set_enable_distance_fade(bool in_enable);
	bool is_distance_fade_enabled() const;

	void set_distance_fade_begin(real_t in_distance);
	real_t get_distance_fade_begin() const;

	void set_distance_fade_shadow(real_t in_distance);
	real_t get_distance_fade_shadow() const;

	void set_distance_fade_length(real_t in_length_arg);
	real_t get_distance_fade_length() const;

	void set_cull_mask(uint32_t in_cull_mask);
	uint32_t get_cull_mask() const;

	void set_color(const Color &in_color);
	Color get_color() const;

	void set_shadow_reverse_cull_face(bool in_enable);
	bool get_shadow_reverse_cull_face() const;

	void set_shadow_caster_mask(uint32_t in_caster_mask);
	uint32_t get_shadow_caster_mask() const;

	void set_allow_contact_shadows(bool in_enable);
	bool get_allow_contact_shadows() const;

	void set_bake_mode(BakeMode in_mode);
	BakeMode get_bake_mode() const;

	void set_projector(const Ref<Texture2D> &in_texture);
	Ref<Texture2D> get_projector() const;

	void set_temperature(const float in_temperature);
	float get_temperature() const;
	Color get_correlated_color() const;

	virtual AABB get_aabb() const override;
	virtual PackedStringArray get_configuration_warnings() const override;

	Light3D();
	~Light3D();
};

DECLARE_VARIANT_ENUM(Light3D::Param);
DECLARE_VARIANT_ENUM(Light3D::BakeMode);

class DirectionalLight3D : public Light3D {
	ORBLIT_CLASS(DirectionalLight3D, Light3D);

public:
	enum ShadowMode {
		SHADOW_ORTHOGONAL,
		SHADOW_PARALLEL_2_SPLITS,
		SHADOW_PARALLEL_4_SPLITS,
	};

	enum SkyMode {
		SKY_MODE_LIGHT_AND_SKY,
		SKY_MODE_LIGHT_ONLY,
		SKY_MODE_SKY_ONLY,
	};

private:
	bool blend_splits;
	ShadowMode shadow_mode;
	SkyMode sky_mode = SKY_MODE_LIGHT_AND_SKY;

protected:
	static void register_members();
	void _validate_property(PropertyInfo &in_property) const;

public:
	void set_shadow_mode(ShadowMode in_mode);
	ShadowMode get_shadow_mode() const;

	void set_blend_splits(bool in_enable);
	bool is_blend_splits_enabled() const;

	void set_sky_mode(SkyMode in_mode);
	SkyMode get_sky_mode() const;

	DirectionalLight3D();
};

DECLARE_VARIANT_ENUM(DirectionalLight3D::ShadowMode)
DECLARE_VARIANT_ENUM(DirectionalLight3D::SkyMode)

class OmniLight3D : public Light3D {
	ORBLIT_CLASS(OmniLight3D, Light3D);

public:
	// omni light
	enum ShadowMode {
		SHADOW_DUAL_PARABOLOID,
		SHADOW_CUBE,
	};

private:
	ShadowMode shadow_mode;

protected:
	static void register_members();

public:
	void set_shadow_mode(ShadowMode in_mode);
	ShadowMode get_shadow_mode() const;

	PackedStringArray get_configuration_warnings() const override;

	OmniLight3D();
};

DECLARE_VARIANT_ENUM(OmniLight3D::ShadowMode)

class SpotLight3D : public Light3D {
	ORBLIT_CLASS(SpotLight3D, Light3D);

protected:
	static void register_members();

public:
	PackedStringArray get_configuration_warnings() const override;

	SpotLight3D();
};

class AreaLight3D : public Light3D {
	ORBLIT_CLASS(AreaLight3D, Light3D);

private:
	Vector2 area_size;
	Ref<Texture2D> area_texture;
	bool area_normalize_energy = true;

protected:
	static void register_members();

public:
	void set_area_size(const Vector2 &in_size_arg);
	Vector2 get_area_size() const;

	void set_area_texture(const Ref<Texture2D> &in_texture);
	Ref<Texture2D> get_area_texture() const;

	void set_area_normalize_energy(bool in_enable);
	bool is_area_normalizing_energy() const;

	PackedStringArray get_configuration_warnings() const override;

	AreaLight3D();
	~AreaLight3D();
};
