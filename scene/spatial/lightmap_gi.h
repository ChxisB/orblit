/**************************************************************************/
/*  lightmap_gi.h                                                         */

#pragma once

#include "scene/spatial/lightmap_gi_data.h"
#include "scene/spatial/lightmapper.h"
#include "scene/spatial/visual_instance_spatial.h"

class CameraAttributes;
class Image;
class Sky;
struct LightmapBakeJob;
struct LightmapBakedTextures;

// Bakes global illumination for the meshes under it and shows the result.
class LightmapGI : public VisualInstance3D {
	ORBLIT_CLASS(LightmapGI, VisualInstance3D);

public:
	enum BakeQuality { BAKE_QUALITY_LOW,
		BAKE_QUALITY_MEDIUM,
		BAKE_QUALITY_HIGH,
		BAKE_QUALITY_ULTRA };
	enum GenerateProbes { GENERATE_PROBES_DISABLED,
		GENERATE_PROBES_SUBDIV_4,
		GENERATE_PROBES_SUBDIV_8,
		GENERATE_PROBES_SUBDIV_16,
		GENERATE_PROBES_SUBDIV_32 };
	enum EnvironmentMode { ENVIRONMENT_MODE_DISABLED,
		ENVIRONMENT_MODE_SCENE,
		ENVIRONMENT_MODE_CUSTOM_SKY,
		ENVIRONMENT_MODE_CUSTOM_COLOR };

	enum BakeError {
		BAKE_ERROR_OK,
		BAKE_ERROR_NO_SCENE_ROOT, // Reported by the editor.
		BAKE_ERROR_FOREIGN_DATA, // Reported by the editor.
		BAKE_ERROR_NO_LIGHTMAPPER,
		BAKE_ERROR_NO_SAVE_PATH,
		BAKE_ERROR_NO_MESHES,
		BAKE_ERROR_MESHES_INVALID,
		BAKE_ERROR_CANT_CREATE_IMAGE,
		BAKE_ERROR_USER_ABORTED,
		BAKE_ERROR_TEXTURE_SIZE_TOO_SMALL,
		BAKE_ERROR_LIGHTMAP_TOO_SMALL,
		BAKE_ERROR_ATLAS_TOO_SMALL,
		BAKE_ERROR_TEXTURE_EXCEEDS_DEVICE_LIMIT,
	};

private:
	struct Denoiser {
		bool enabled = true;
		float strength = 0.1f;
		int range = 10;
	};

	struct EnvironmentSettings {
		EnvironmentMode mode = ENVIRONMENT_MODE_SCENE;
		Ref<Sky> sky;
		Color color = Color(1, 1, 1);
		float energy = 1.0;
	};

	// Baking at a higher density and scaling down smooths shadow edges.
	struct Supersampling {
		bool enabled = false;
		float factor = 2.0;
	};

	BakeQuality bake_quality = BAKE_QUALITY_MEDIUM;
	GenerateProbes gen_probes = GENERATE_PROBES_SUBDIV_8;
	int bounces = 3;
	float bounce_indirect_energy = 1.0;
	bool use_texture_for_bounces = true;
	float bias = 0.0005;
	float texel_scale = 1.0;
	int max_texture_size = 16384;
	bool directional = false;
	bool interior = false;
	float specular_intensity = 0.0f;
	LightmapGIData::ShadowmaskMode shadowmask_mode = LightmapGIData::SHADOWMASK_MODE_NONE;
	Denoiser denoiser;
	EnvironmentSettings environment;
	Supersampling supersampling;
	Ref<CameraAttributes> camera_attributes;

	Ref<LightmapGIData> light_data;
	Entity *last_owner = nullptr;

	void _attach_lightmaps();
	void _assign_lightmaps();
	void _clear_lightmaps();
	void _release_data();
	void _show_data();

	template <typename Apply>
	void _visit_users(Vector<String> *r_missing, Apply in_apply) const;

	[[nodiscard]] bool _is_setting_unused(const String &in_name) const;

	[[nodiscard]] BakeError _prepare_meshes(LightmapBakeJob &r_job) const;
	void _place_probes(LightmapBakeJob &r_job) const;
	[[nodiscard]] Ref<Image> _render_environment(Basis &r_transform) const;
	[[nodiscard]] BakeError _run_bake(LightmapBakeJob &r_job) const;
	[[nodiscard]] BakeError _save_atlases(const LightmapBakeJob &in_job, const String &in_path, LightmapBakedTextures &r_textures) const;
	[[nodiscard]] LightmapGIData::CaptureData _build_capture_data(const LightmapBakeJob &in_job, const LightmapGIData &in_previous) const;
	[[nodiscard]] BakeError _store_bake(const LightmapBakeJob &in_job, const String &in_path);

	static void _bind_accessors();
	static void _bind_properties();

protected:
	void _validate_property(PropertyInfo &in_property) const;
	static void register_members();
	void _notification(int in_what);

public:
	void set_light_data(const Ref<LightmapGIData> &in_data_arg);
	Ref<LightmapGIData> get_light_data() const { return light_data; }

	void set_bake_quality(BakeQuality in_quality) { bake_quality = in_quality; }
	BakeQuality get_bake_quality() const { return bake_quality; }

	void set_use_denoiser(bool in_enable);
	bool is_using_denoiser() const { return denoiser.enabled; }

	void set_denoiser_strength(float in_denoiser_strength) { denoiser.strength = in_denoiser_strength; }
	float get_denoiser_strength() const { return denoiser.strength; }

	void set_denoiser_range(int in_denoiser_range) { denoiser.range = in_denoiser_range; }
	int get_denoiser_range() const { return denoiser.range; }

	void set_directional(bool in_enable);
	bool is_directional() const { return directional; }

	void set_shadowmask_mode(LightmapGIData::ShadowmaskMode in_mode);
	LightmapGIData::ShadowmaskMode get_shadowmask_mode() const { return shadowmask_mode; }

	void set_use_texture_for_bounces(bool in_enable) { use_texture_for_bounces = in_enable; }
	bool is_using_texture_for_bounces() const { return use_texture_for_bounces; }

	void set_interior(bool in_interior) { interior = in_interior; }
	bool is_interior() const { return interior; }

	void set_environment_mode(EnvironmentMode in_mode);
	EnvironmentMode get_environment_mode() const { return environment.mode; }

	// Out of line, since the sky class is only declared here.
	void set_environment_custom_sky(const Ref<Sky> &in_sky);
	Ref<Sky> get_environment_custom_sky() const;

	void set_environment_custom_color(const Color &in_color) { environment.color = in_color; }
	Color get_environment_custom_color() const { return environment.color; }

	void set_environment_custom_energy(float in_energy) { environment.energy = in_energy; }
	float get_environment_custom_energy() const { return environment.energy; }

	void set_bounces(int in_bounces);
	int get_bounces() const { return bounces; }

	void set_bounce_indirect_energy(float in_indirect_energy);
	float get_bounce_indirect_energy() const { return bounce_indirect_energy; }

	void set_bias(float in_bias);
	float get_bias() const { return bias; }

	void set_texel_scale(float in_multiplier);
	float get_texel_scale() const { return texel_scale; }

	void set_max_texture_size(int in_size_arg);
	int get_max_texture_size() const { return max_texture_size; }

	void set_supersampling_enabled(bool in_enable);
	bool is_supersampling_enabled() const { return supersampling.enabled; }

	void set_supersampling_factor(float in_factor);
	float get_supersampling_factor() const { return supersampling.factor; }

	void set_generate_probes(GenerateProbes in_generate_probes) { gen_probes = in_generate_probes; }
	GenerateProbes get_generate_probes() const { return gen_probes; }

	void set_camera_attributes(const Ref<CameraAttributes> &in_camera_attributes);
	Ref<CameraAttributes> get_camera_attributes() const;

	void set_specular_intensity(float in_strength);
	float get_specular_intensity() const { return specular_intensity; }

	AABB get_aabb() const override { return AABB(); }

	BakeError bake(Entity *in_from_node, String in_image_data_path = "", Lightmapper::BakeStepFunc in_bake_step = nullptr, void *in_bake_userdata = nullptr);

	virtual PackedStringArray get_configuration_warnings() const override;

	LightmapGI();
};

DECLARE_VARIANT_ENUM(LightmapGI::BakeError);
DECLARE_VARIANT_ENUM(LightmapGI::BakeQuality);
DECLARE_VARIANT_ENUM(LightmapGI::EnvironmentMode);
DECLARE_VARIANT_ENUM(LightmapGI::GenerateProbes);
