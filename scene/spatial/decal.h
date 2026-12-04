/**************************************************************************/
/*  decal.h                                                               */

#pragma once

#include "scene/spatial/visual_instance_spatial.h"

class Decal : public VisualInstance3D {
	ORBLIT_CLASS(Decal, VisualInstance3D);

public:
	enum DecalTexture {
		TEXTURE_ALBEDO,
		TEXTURE_NORMAL,
		TEXTURE_ORM,
		TEXTURE_EMISSION,
		TEXTURE_MAX
	};

private:
	RID decal;
	Vector3 size = Vector3(2, 2, 2);
	Ref<Texture2D> textures[TEXTURE_MAX];
	real_t emission_energy = 1.0;
	real_t albedo_mix = 1.0;
	Color modulate = Color(1, 1, 1, 1);
	uint32_t cull_mask = (1 << 20) - 1;
	real_t normal_fade = 0.0;
	real_t upper_fade = 0.3;
	real_t lower_fade = 0.3;
	bool distance_fade_enabled = false;
	real_t distance_fade_begin = 40.0;
	real_t distance_fade_length = 10.0;

protected:
	static void register_members();
	void _validate_property(PropertyInfo &in_property) const;

public:
	virtual PackedStringArray get_configuration_warnings() const override;

	void set_size(const Vector3 &in_size_arg);
	Vector3 get_size() const;

	void set_texture(DecalTexture in_type_arg, const Ref<Texture2D> &in_texture);
	Ref<Texture2D> get_texture(DecalTexture in_type_arg) const;

	void set_emission_energy(real_t in_energy);
	real_t get_emission_energy() const;

	void set_albedo_mix(real_t in_mix);
	real_t get_albedo_mix() const;

	void set_modulate(Color in_modulate);
	Color get_modulate() const;

	void set_upper_fade(real_t in_energy);
	real_t get_upper_fade() const;

	void set_lower_fade(real_t in_fade);
	real_t get_lower_fade() const;

	void set_normal_fade(real_t in_fade);
	real_t get_normal_fade() const;

	void set_enable_distance_fade(bool in_enable);
	bool is_distance_fade_enabled() const;

	void set_distance_fade_begin(real_t in_distance);
	real_t get_distance_fade_begin() const;

	void set_distance_fade_length(real_t in_length_arg);
	real_t get_distance_fade_length() const;

	void set_cull_mask(uint32_t in_layers);
	uint32_t get_cull_mask() const;

	virtual AABB get_aabb() const override;

	Decal();
	~Decal();
};

DECLARE_VARIANT_ENUM(Decal::DecalTexture);
