/**************************************************************************/
/*  environment.h                                                         */

#pragma once

#include "core/io/resource.h"
#include "scene/resources/texture.h"

class Sky;

// The look of a 3D world: what is behind the geometry, how it is lit and which
// screen effects run. The rendering system holds a copy, so every setter pushes.
class Environment : public Resource {
	ORBLIT_CLASS(Environment, Resource);

public:
	// Scenes and scripts store these enums as numbers, so their order is fixed.

	// What fills the pixels that no geometry covers.
	enum BGMode {
		BG_CLEAR_COLOR,
		BG_COLOR,
		BG_SKY,
		BG_CANVAS,
		BG_KEEP,
		BG_CAMERA_FEED,
		BG_MAX
	};

	void set_background(BGMode in_bg);
	[[nodiscard]] BGMode get_background() const { return background.mode; }
	void set_sky(const Ref<Sky> &in_sky);
	[[nodiscard]] Ref<Sky> get_sky() const;
	void set_sky_custom_fov(float in_scale);
	[[nodiscard]] float get_sky_custom_fov() const { return background.sky_custom_fov; }
	void set_sky_rotation(const Vector3 &in_rotation);
	[[nodiscard]] Vector3 get_sky_rotation() const { return background.sky_rotation; }
	void set_bg_color(const Color &in_color);
	[[nodiscard]] Color get_bg_color() const { return background.color; }
	void set_bg_energy_multiplier(float in_energy);
	[[nodiscard]] float get_bg_energy_multiplier() const { return background.energy_multiplier; }
	void set_bg_intensity(float in_energy);
	[[nodiscard]] float get_bg_intensity() const { return background.intensity; }
	void set_canvas_max_layer(int in_max_layer);
	[[nodiscard]] int get_canvas_max_layer() const { return background.canvas_max_layer; }
	void set_camera_feed_id(int in_id_arg);
	[[nodiscard]] int get_camera_feed_id() const { return background.camera_feed_id; }

	// Where the light that reaches every surface comes from.
	enum AmbientSource {
		AMBIENT_SOURCE_BG,
		AMBIENT_SOURCE_DISABLED,
		AMBIENT_SOURCE_COLOR,
		AMBIENT_SOURCE_SKY,
	};

	// What shiny surfaces mirror when nothing nearer is available.
	enum ReflectionSource {
		REFLECTION_SOURCE_BG,
		REFLECTION_SOURCE_DISABLED,
		REFLECTION_SOURCE_SKY,
	};

	void set_ambient_light_color(const Color &in_color);
	[[nodiscard]] Color get_ambient_light_color() const { return ambient.color; }
	void set_ambient_source(AmbientSource in_source);
	[[nodiscard]] AmbientSource get_ambient_source() const { return ambient.source; }
	void set_ambient_light_energy(float in_energy);
	[[nodiscard]] float get_ambient_light_energy() const { return ambient.energy; }
	void set_ambient_light_sky_contribution(float in_ratio);
	[[nodiscard]] float get_ambient_light_sky_contribution() const { return ambient.sky_contribution; }
	void set_reflection_source(ReflectionSource in_source);
	[[nodiscard]] ReflectionSource get_reflection_source() const { return ambient.reflection_source; }

	// The curve that maps scene brightness to screen brightness.
	enum ToneMapper {
		TONE_MAPPER_LINEAR,
		TONE_MAPPER_REINHARDT,
		TONE_MAPPER_FILMIC,
		TONE_MAPPER_ACES,
		TONE_MAPPER_AGX,
	};

	void set_tonemapper(ToneMapper in_tone_mapper);
	[[nodiscard]] ToneMapper get_tonemapper() const { return tonemap.mapper; }
	void set_tonemap_exposure(float in_exposure);
	[[nodiscard]] float get_tonemap_exposure() const { return tonemap.exposure; }
	void set_tonemap_white(float in_white);
	[[nodiscard]] float get_tonemap_white() const { return tonemap.white; }
	void set_tonemap_agx_white(float in_white);
	[[nodiscard]] float get_tonemap_agx_white() const { return tonemap.agx_white; }
	void set_tonemap_agx_contrast(float in_agx_contrast);
	[[nodiscard]] float get_tonemap_agx_contrast() const { return tonemap.agx_contrast; }

	// Screen space reflections.
	void set_ssr_enabled(bool in_enabled);
	[[nodiscard]] bool is_ssr_enabled() const { return ssr.enabled; }
	void set_ssr_max_steps(int in_steps);
	[[nodiscard]] int get_ssr_max_steps() const { return ssr.max_steps; }
	void set_ssr_fade_in(float in_fade_in);
	[[nodiscard]] float get_ssr_fade_in() const { return ssr.fade_in; }
	void set_ssr_fade_out(float in_fade_out);
	[[nodiscard]] float get_ssr_fade_out() const { return ssr.fade_out; }
	void set_ssr_depth_tolerance(float in_depth_tolerance);
	[[nodiscard]] float get_ssr_depth_tolerance() const { return ssr.depth_tolerance; }

	// Screen space ambient occlusion.
	void set_ssao_enabled(bool in_enabled);
	[[nodiscard]] bool is_ssao_enabled() const { return ssao.enabled; }
	void set_ssao_radius(float in_radius);
	[[nodiscard]] float get_ssao_radius() const { return ssao.radius; }
	void set_ssao_intensity(float in_intensity);
	[[nodiscard]] float get_ssao_intensity() const { return ssao.intensity; }
	void set_ssao_power(float in_power);
	[[nodiscard]] float get_ssao_power() const { return ssao.power; }
	void set_ssao_detail(float in_detail);
	[[nodiscard]] float get_ssao_detail() const { return ssao.detail; }
	void set_ssao_horizon(float in_horizon);
	[[nodiscard]] float get_ssao_horizon() const { return ssao.horizon; }
	void set_ssao_sharpness(float in_sharpness);
	[[nodiscard]] float get_ssao_sharpness() const { return ssao.sharpness; }
	void set_ssao_direct_light_affect(float in_direct_light_affect);
	[[nodiscard]] float get_ssao_direct_light_affect() const { return ssao.direct_light_affect; }
	void set_ssao_ao_channel_affect(float in_ao_channel_affect);
	[[nodiscard]] float get_ssao_ao_channel_affect() const { return ssao.ao_channel_affect; }

	// Screen space indirect lighting.
	void set_ssil_enabled(bool in_enabled);
	[[nodiscard]] bool is_ssil_enabled() const { return ssil.enabled; }
	void set_ssil_radius(float in_radius);
	[[nodiscard]] float get_ssil_radius() const { return ssil.radius; }
	void set_ssil_intensity(float in_intensity);
	[[nodiscard]] float get_ssil_intensity() const { return ssil.intensity; }
	void set_ssil_sharpness(float in_sharpness);
	[[nodiscard]] float get_ssil_sharpness() const { return ssil.sharpness; }
	void set_ssil_normal_rejection(float in_normal_rejection);
	[[nodiscard]] float get_ssil_normal_rejection() const { return ssil.normal_rejection; }

	// How much the distance field grid is squashed vertically.
	enum SDFGIYScale {
		SDFGI_Y_SCALE_50_PERCENT,
		SDFGI_Y_SCALE_75_PERCENT,
		SDFGI_Y_SCALE_100_PERCENT,
	};

	// Global illumination traced through signed distance fields. The two
	// distance properties are other ways of choosing the cell size.
	void set_sdfgi_enabled(bool in_enabled);
	[[nodiscard]] bool is_sdfgi_enabled() const { return sdfgi.enabled; }
	void set_sdfgi_cascades(int in_cascades);
	[[nodiscard]] int get_sdfgi_cascades() const { return sdfgi.cascades; }
	void set_sdfgi_min_cell_size(float in_size_arg);
	[[nodiscard]] float get_sdfgi_min_cell_size() const { return sdfgi.min_cell_size; }
	void set_sdfgi_max_distance(float in_distance);
	[[nodiscard]] float get_sdfgi_max_distance() const;
	void set_sdfgi_cascade0_distance(float in_distance);
	[[nodiscard]] float get_sdfgi_cascade0_distance() const;
	void set_sdfgi_y_scale(SDFGIYScale in_y_scale);
	[[nodiscard]] SDFGIYScale get_sdfgi_y_scale() const { return sdfgi.y_scale; }
	void set_sdfgi_use_occlusion(bool in_enabled);
	[[nodiscard]] bool is_sdfgi_using_occlusion() const { return sdfgi.use_occlusion; }
	void set_sdfgi_bounce_feedback(float in_amount);
	[[nodiscard]] float get_sdfgi_bounce_feedback() const { return sdfgi.bounce_feedback; }
	void set_sdfgi_read_sky_light(bool in_enabled);
	[[nodiscard]] bool is_sdfgi_reading_sky_light() const { return sdfgi.read_sky_light; }
	void set_sdfgi_energy(float in_energy);
	[[nodiscard]] float get_sdfgi_energy() const { return sdfgi.energy; }
	void set_sdfgi_normal_bias(float in_bias);
	[[nodiscard]] float get_sdfgi_normal_bias() const { return sdfgi.normal_bias; }
	void set_sdfgi_probe_bias(float in_bias);
	[[nodiscard]] float get_sdfgi_probe_bias() const { return sdfgi.probe_bias; }

	// How the glow is added back over the picture.
	enum GlowBlendMode {
		GLOW_BLEND_MODE_ADDITIVE,
		GLOW_BLEND_MODE_SCREEN,
		GLOW_BLEND_MODE_SOFTLIGHT,
		GLOW_BLEND_MODE_REPLACE,
		GLOW_BLEND_MODE_MIX,
	};

	void set_glow_enabled(bool in_enabled);
	[[nodiscard]] bool is_glow_enabled() const { return glow.enabled; }
	void set_glow_level(int in_level, float in_intensity);
	[[nodiscard]] float get_glow_level(int in_level) const;
	void set_glow_normalized(bool in_normalized);
	[[nodiscard]] bool is_glow_normalized() const { return glow.normalize_levels; }
	void set_glow_intensity(float in_intensity);
	[[nodiscard]] float get_glow_intensity() const { return glow.intensity; }
	void set_glow_strength(float in_strength);
	[[nodiscard]] float get_glow_strength() const { return glow.strength; }
	void set_glow_mix(float in_mix);
	[[nodiscard]] float get_glow_mix() const { return glow.mix; }
	void set_glow_bloom(float in_threshold);
	[[nodiscard]] float get_glow_bloom() const { return glow.bloom; }
	void set_glow_blend_mode(GlowBlendMode in_mode);
	[[nodiscard]] GlowBlendMode get_glow_blend_mode() const { return glow.blend_mode; }
	void set_glow_hdr_bleed_threshold(float in_threshold);
	[[nodiscard]] float get_glow_hdr_bleed_threshold() const { return glow.hdr_bleed_threshold; }
	void set_glow_hdr_bleed_scale(float in_scale);
	[[nodiscard]] float get_glow_hdr_bleed_scale() const { return glow.hdr_bleed_scale; }
	void set_glow_hdr_luminance_cap(float in_amount);
	[[nodiscard]] float get_glow_hdr_luminance_cap() const { return glow.hdr_luminance_cap; }
	void set_glow_map_strength(float in_strength);
	[[nodiscard]] float get_glow_map_strength() const { return glow.map_strength; }
	void set_glow_map(Ref<Texture> in_glow_map);
	[[nodiscard]] Ref<Texture> get_glow_map() const { return glow.map; }

	// Exponential fog thickens with distance. Depth fog ramps between two
	// distances that the author picks.
	enum FogMode {
		FOG_MODE_EXPONENTIAL,
		FOG_MODE_DEPTH,
	};

	void set_fog_enabled(bool in_enabled);
	[[nodiscard]] bool is_fog_enabled() const { return fog.enabled; }
	void set_fog_mode(FogMode in_mode);
	[[nodiscard]] FogMode get_fog_mode() const { return fog.mode; }
	void set_fog_light_color(const Color &in_light_color);
	[[nodiscard]] Color get_fog_light_color() const { return fog.light_color; }
	void set_fog_light_energy(float in_amount);
	[[nodiscard]] float get_fog_light_energy() const { return fog.light_energy; }
	void set_fog_sun_scatter(float in_amount);
	[[nodiscard]] float get_fog_sun_scatter() const { return fog.sun_scatter; }
	void set_fog_density(float in_amount);
	[[nodiscard]] float get_fog_density() const { return fog.density; }
	void set_fog_height(float in_amount);
	[[nodiscard]] float get_fog_height() const { return fog.height; }
	void set_fog_height_density(float in_amount);
	[[nodiscard]] float get_fog_height_density() const { return fog.height_density; }
	void set_fog_aerial_perspective(float in_aerial_perspective);
	[[nodiscard]] float get_fog_aerial_perspective() const { return fog.aerial_perspective; }
	void set_fog_sky_affect(float in_sky_affect);
	[[nodiscard]] float get_fog_sky_affect() const { return fog.sky_affect; }
	void set_fog_depth_curve(float in_curve);
	[[nodiscard]] float get_fog_depth_curve() const { return fog.depth_curve; }
	void set_fog_depth_begin(float in_begin);
	[[nodiscard]] float get_fog_depth_begin() const { return fog.depth_begin; }
	void set_fog_depth_end(float in_end_arg);
	[[nodiscard]] float get_fog_depth_end() const { return fog.depth_end; }

	// Fog that the scene's lights shine through, sampled in a volume.
	void set_volumetric_fog_enabled(bool in_enable);
	[[nodiscard]] bool is_volumetric_fog_enabled() const { return volumetric_fog.enabled; }
	void set_volumetric_fog_density(float in_density);
	[[nodiscard]] float get_volumetric_fog_density() const { return volumetric_fog.density; }
	void set_volumetric_fog_albedo(Color in_color);
	[[nodiscard]] Color get_volumetric_fog_albedo() const { return volumetric_fog.albedo; }
	void set_volumetric_fog_emission(Color in_color);
	[[nodiscard]] Color get_volumetric_fog_emission() const { return volumetric_fog.emission; }
	void set_volumetric_fog_emission_energy(float in_begin);
	[[nodiscard]] float get_volumetric_fog_emission_energy() const { return volumetric_fog.emission_energy; }
	void set_volumetric_fog_anisotropy(float in_anisotropy);
	[[nodiscard]] float get_volumetric_fog_anisotropy() const { return volumetric_fog.anisotropy; }
	void set_volumetric_fog_length(float in_length_arg);
	[[nodiscard]] float get_volumetric_fog_length() const { return volumetric_fog.length; }
	void set_volumetric_fog_detail_spread(float in_detail_spread);
	[[nodiscard]] float get_volumetric_fog_detail_spread() const { return volumetric_fog.detail_spread; }
	void set_volumetric_fog_gi_inject(float in_gi_inject);
	[[nodiscard]] float get_volumetric_fog_gi_inject() const { return volumetric_fog.gi_inject; }
	void set_volumetric_fog_ambient_inject(float in_ambient_inject);
	[[nodiscard]] float get_volumetric_fog_ambient_inject() const { return volumetric_fog.ambient_inject; }
	void set_volumetric_fog_sky_affect(float in_sky_affect);
	[[nodiscard]] float get_volumetric_fog_sky_affect() const { return volumetric_fog.sky_affect; }
	void set_volumetric_fog_temporal_reprojection_enabled(bool in_enable);
	[[nodiscard]] bool is_volumetric_fog_temporal_reprojection_enabled() const { return volumetric_fog.reproject; }
	void set_volumetric_fog_temporal_reprojection_amount(float in_amount);
	[[nodiscard]] float get_volumetric_fog_temporal_reprojection_amount() const { return volumetric_fog.reproject_amount; }

	// Color grading applied to the finished picture.
	void set_adjustment_enabled(bool in_enabled);
	[[nodiscard]] bool is_adjustment_enabled() const { return adjustment.enabled; }
	void set_adjustment_brightness(float in_brightness);
	[[nodiscard]] float get_adjustment_brightness() const { return adjustment.brightness; }
	void set_adjustment_contrast(float in_contrast);
	[[nodiscard]] float get_adjustment_contrast() const { return adjustment.contrast; }
	void set_adjustment_saturation(float in_saturation);
	[[nodiscard]] float get_adjustment_saturation() const { return adjustment.saturation; }
	void set_adjustment_color_correction(Ref<Texture> in_color_correction);
	[[nodiscard]] Ref<Texture> get_adjustment_color_correction() const { return adjustment.color_correction; }

	[[nodiscard]] virtual RID get_rid() const override { return environment; }

	Environment();
	~Environment();

protected:
	static void register_members();
	void _validate_property(PropertyInfo &in_property) const;

private:
	// Each struct holds what the rendering system takes in one or two calls, so
	// a change to any field means sending its neighbors again.
	struct Background {
		BGMode mode = BG_CLEAR_COLOR;
		Ref<Sky> sky;
		float sky_custom_fov = 0.0;
		Vector3 sky_rotation;
		Color color;
		int canvas_max_layer = 0;
		int camera_feed_id = 1;
		float energy_multiplier = 1.0;
		float intensity = 30000.0; // In nits, which is candela per square meter.
	};
	struct AmbientLight {
		Color color;
		AmbientSource source = AMBIENT_SOURCE_BG;
		float energy = 1.0;
		float sky_contribution = 1.0;
		ReflectionSource reflection_source = REFLECTION_SOURCE_BG;
	};
	struct Tonemap {
		ToneMapper mapper = TONE_MAPPER_LINEAR;
		float exposure = 1.0;
		float white = 1.0;
		// AgX needs a far higher white point than the other curves, so it keeps
		// its own.
		float agx_white = 16.29;
		float agx_contrast = 1.25;
	};
	struct ScreenReflections {
		bool enabled = false;
		int max_steps = 64;
		float fade_in = 0.15;
		float fade_out = 2.0;
		float depth_tolerance = 0.5;
	};
	struct AmbientOcclusion {
		bool enabled = false;
		float radius = 1.0;
		float intensity = 2.0;
		float power = 1.5;
		float detail = 0.5;
		float horizon = 0.06;
		float sharpness = 0.98;
		float direct_light_affect = 0.0;
		float ao_channel_affect = 0.0;
	};
	struct IndirectLighting {
		bool enabled = false;
		float radius = 5.0;
		float intensity = 1.0;
		float sharpness = 0.98;
		float normal_rejection = 1.0;
	};
	struct DistanceFieldLighting {
		bool enabled = false;
		int cascades = 4;
		float min_cell_size = 0.2;
		SDFGIYScale y_scale = SDFGI_Y_SCALE_75_PERCENT;
		bool use_occlusion = false;
		float bounce_feedback = 0.5;
		bool read_sky_light = true;
		float energy = 1.0;
		float normal_bias = 1.1;
		float probe_bias = 1.1;
	};
	struct Glow {
		bool enabled = false;
		// One weight per blur level, smallest blur first.
		Vector<float> levels = { 0.0f, 0.8f, 0.4f, 0.1f, 0.0f, 0.0f, 0.0f };
		bool normalize_levels = false;
		float intensity = 0.3;
		float strength = 1.0;
		float mix = 0.05;
		float bloom = 0.0;
		GlowBlendMode blend_mode = GLOW_BLEND_MODE_SCREEN;
		float hdr_bleed_threshold = 1.0;
		float hdr_bleed_scale = 2.0;
		float hdr_luminance_cap = 12.0;
		float map_strength = 0.8f;
		Ref<Texture> map;
	};
	struct Fog {
		bool enabled = false;
		FogMode mode = FOG_MODE_EXPONENTIAL;
		Color light_color = Color(0.518, 0.553, 0.608);
		float light_energy = 1.0;
		float sun_scatter = 0.0;
		float density = 0.01;
		float height = 0.0;
		float height_density = 0.0; // Negative flips the direction it thickens.
		float aerial_perspective = 0.0;
		float sky_affect = 1.0;
		float depth_curve = 1.0;
		float depth_begin = 10.0;
		float depth_end = 100.0;
	};
	struct VolumetricFog {
		bool enabled = false;
		float density = 0.05;
		Color albedo = Color(1.0, 1.0, 1.0);
		Color emission = Color(0.0, 0.0, 0.0);
		float emission_energy = 1.0;
		float anisotropy = 0.2;
		float length = 64.0;
		float detail_spread = 2.0;
		float gi_inject = 1.0;
		float ambient_inject = 0.0;
		float sky_affect = 1.0;
		bool reproject = true; // Blends each frame with the ones before it.
		float reproject_amount = 0.9;
	};
	struct Adjustment {
		bool enabled = false;
		float brightness = 1.0;
		float contrast = 1.0;
		float saturation = 1.0;
		bool use_1d_color_correction = true;
		Ref<Texture> color_correction;
	};

	RID environment;
	Background background;
	AmbientLight ambient;
	Tonemap tonemap;
	ScreenReflections ssr;
	AmbientOcclusion ssao;
	IndirectLighting ssil;
	DistanceFieldLighting sdfgi;
	Glow glow;
	Fog fog;
	VolumetricFog volumetric_fog;
	Adjustment adjustment;

	void _update_bg_energy();
	void _update_ambient_light();
	void _update_tonemap();
	void _update_ssr();
	void _update_ssao();
	void _update_ssil();
	void _update_sdfgi();
	void _update_glow();
	void _update_fog();
	void _update_fog_depth();
	void _update_volumetric_fog();
	void _update_adjustment();

	// Whether the current modes or renderer leave a property with no effect.
	[[nodiscard]] bool _hides_background_property(const String &in_name) const;
	[[nodiscard]] bool _hides_lighting_property(const String &in_name) const;
	[[nodiscard]] bool _hides_tone_or_fog_property(const String &in_name) const;
	[[nodiscard]] bool _hides_glow_property(const String &in_name) const;
	[[nodiscard]] bool _hides_ssao_property(const String &in_name) const;

	// Script and inspector registration, one feature per function.
	static void _add_value(const PropertyInfo &in_info, const char *in_value);
	static void _add_group_switch(const char *in_name);
	static void _bind_background();
	static void _bind_ambient_light();
	static void _bind_tonemap();
	static void _bind_ssr();
	static void _bind_ssao();
	static void _bind_ssil();
	static void _bind_sdfgi();
	static void _bind_glow_methods();
	static void _add_glow_properties();
	static void _bind_fog_methods();
	static void _add_fog_properties();
	static void _bind_volumetric_fog_methods();
	static void _add_volumetric_fog_properties();
	static void _bind_adjustment();
	static void _bind_constants();
};

DECLARE_VARIANT_ENUM(Environment::BGMode)
DECLARE_VARIANT_ENUM(Environment::AmbientSource)
DECLARE_VARIANT_ENUM(Environment::ReflectionSource)
DECLARE_VARIANT_ENUM(Environment::ToneMapper)
DECLARE_VARIANT_ENUM(Environment::SDFGIYScale)
DECLARE_VARIANT_ENUM(Environment::GlowBlendMode)
DECLARE_VARIANT_ENUM(Environment::FogMode)
