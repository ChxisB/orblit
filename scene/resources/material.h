/**************************************************************************/
/*  material.h                                                            */

#pragma once

#include "core/containers/self_list.h"
#include "core/io/resource.h"
#include "scene/resources/shader.h"
#include "systems/rendering/rendering_system_enums.h"

class Material : public Resource {
	ORBLIT_CLASS(Material, Resource);
	RES_BASE_EXTENSION("omat")
	OBJ_SAVE_TYPE(Material);

public:
	enum {
		RENDER_PRIORITY_MAX = RenderingSystemEnums::MATERIAL_RENDER_PRIORITY_MAX,
		RENDER_PRIORITY_MIN = RenderingSystemEnums::MATERIAL_RENDER_PRIORITY_MIN,
	};

private:
	// A material made while loading on a thread stays unready until the main loop has seen it.
	enum {
		INIT_STATE_UNINITIALIZED,
		INIT_STATE_INITIALIZING,
		INIT_STATE_READY,
	} init_state = INIT_STATE_UNINITIALIZED;

	mutable RID material;
	Ref<Material> next_pass;
	int render_priority = 0;

	void inspect_native_shader_code();

protected:
	static void register_members();

	_FORCE_INLINE_ RID _get_material() const { return material; }
	_FORCE_INLINE_ void _set_material(RID in_material) const { material = in_material; }
	void _mark_initialized(const Callable &in_add_to_dirty_list, const Callable &in_update_shader);
	void _mark_ready();
	void _validate_property(PropertyInfo &in_property) const;

	virtual bool _can_do_next_pass() const;
	virtual bool _can_use_render_priority() const;

	ORBLIT_VIRTUAL0RC_REQUIRED(RID, _get_shader_rid)
	ORBLIT_VIRTUAL0RC_REQUIRED(Shader::Mode, _get_shader_mode)
	ORBLIT_VIRTUAL0RC(bool, _can_do_next_pass)
	ORBLIT_VIRTUAL0RC(bool, _can_use_render_priority)

public:
	[[nodiscard]] bool _is_initialized() const { return init_state == INIT_STATE_READY; }

	void set_render_priority(int in_priority);
	int get_render_priority() const { return render_priority; }
	void set_next_pass(const Ref<Material> &in_pass);
	Ref<Material> get_next_pass() const { return next_pass; }

	virtual Shader::Mode get_shader_mode() const;
	virtual RID get_shader_rid() const;
	virtual RID get_rid() const override { return material; }
	virtual Ref<Resource> create_placeholder() const;

	virtual ~Material();
};

// A material whose look comes from a shader the user wrote.
class ShaderMaterial : public Material {
	ORBLIT_CLASS(ShaderMaterial, Material);

	Ref<Shader> shader;
	// Inspector property name to uniform name.
	mutable HashMap<StringName, StringName> remap_cache;
	// Values set on this material, plus the defaults the inspector has listed.
	mutable HashMap<StringName, Variant> param_cache;
	mutable Mutex material_rid_mutex;

	bool _is_spatial_shader() const;

protected:
	static void register_members();

	bool _set(const StringName &in_property, const Variant &in_value);
	bool _get(const StringName &in_property, Variant &out_value) const;
	void _get_property_list(List<PropertyInfo> *out_properties) const;
	bool _property_can_revert(const StringName &in_property) const;
	bool _property_get_revert(const StringName &in_property, Variant &out_value) const;

#ifdef TOOLS_ENABLED
	void get_argument_options(const StringName &in_function, int in_argument, List<String> *out_options) const override;
#endif

	virtual bool _can_do_next_pass() const override;
	virtual bool _can_use_render_priority() const override;

	// The rendering system material is only made once something asks for it.
	void _check_material_rid() const;
	void _shader_changed();

public:
	void set_shader_parameter(const StringName &in_param, const Variant &in_value);
	Variant get_shader_parameter(const StringName &in_param) const;
	void set_shader(const Ref<Shader> &in_shader);
	Ref<Shader> get_shader() const { return shader; }

	virtual Shader::Mode get_shader_mode() const override;
	virtual RID get_shader_rid() const override;
	virtual RID get_rid() const override;
};

class StandardMaterial3D;

// A material that writes its own shader from the choices made in the inspector.
// Materials that make the same choices share one shader.
class BaseMaterial3D : public Material {
	ORBLIT_CLASS(BaseMaterial3D, Material);

public:
	enum Transparency {
		TRANSPARENCY_DISABLED, // opaque
		TRANSPARENCY_ALPHA, // blended
		TRANSPARENCY_ALPHA_SCISSOR, // cut at a threshold
		TRANSPARENCY_ALPHA_HASH, // dithered cut
		TRANSPARENCY_ALPHA_DEPTH_PRE_PASS, // blended over a depth pass
		TRANSPARENCY_MAX,
	};

	enum AlphaAntiAliasing {
		ALPHA_ANTIALIASING_OFF, // hard edges
		ALPHA_ANTIALIASING_ALPHA_TO_COVERAGE, // edges follow the sample mask
		ALPHA_ANTIALIASING_ALPHA_TO_COVERAGE_AND_TO_ONE, // also opaque inside the mask
		ALPHA_ANTIALIASING_MAX,
	};

	enum BlendMode {
		BLEND_MODE_MIX, // alpha over
		BLEND_MODE_ADD, // brightens
		BLEND_MODE_SUB, // darkens
		BLEND_MODE_MUL, // tints
		BLEND_MODE_PREMULT_ALPHA, // color already scaled by alpha
		BLEND_MODE_MAX,
	};

	enum CullMode {
		CULL_BACK, // draw front faces
		CULL_FRONT, // draw back faces
		CULL_DISABLED, // draw both
		CULL_MAX,
	};

	enum DepthDrawMode {
		DEPTH_DRAW_OPAQUE_ONLY, // blended surfaces write no depth
		DEPTH_DRAW_ALWAYS, // every surface writes depth
		DEPTH_DRAW_DISABLED, // no surface writes depth
		DEPTH_DRAW_MAX,
	};

	enum DepthTest {
		DEPTH_TEST_DEFAULT, // nearer wins
		DEPTH_TEST_INVERTED, // farther wins
		DEPTH_TEST_MAX,
	};

	enum ShadingMode {
		SHADING_MODE_UNSHADED, // no lights
		SHADING_MODE_PER_PIXEL, // lit per fragment
		SHADING_MODE_PER_VERTEX, // lit per vertex
		SHADING_MODE_MAX,
	};

	enum DiffuseMode {
		DIFFUSE_BURLEY, // rough edges darken or brighten
		DIFFUSE_LAMBERT, // flat falloff
		DIFFUSE_LAMBERT_WRAP, // light wraps past the terminator
		DIFFUSE_TOON, // banded
		DIFFUSE_MAX,
	};

	enum SpecularMode {
		SPECULAR_SCHLICK_GGX, // physically based highlight
		SPECULAR_TOON, // banded highlight
		SPECULAR_DISABLED, // no highlight
		SPECULAR_MAX,
	};

	enum Flags {
		FLAG_DISABLE_DEPTH_TEST, // draws over everything
		FLAG_ALBEDO_FROM_VERTEX_COLOR, // multiply by vertex color
		FLAG_SRGB_VERTEX_COLOR, // vertex color is sRGB
		FLAG_USE_POINT_SIZE, // point primitives get a size
		FLAG_FIXED_SIZE, // same size at any distance
		FLAG_BILLBOARD_KEEP_SCALE, // billboards keep node scale
		FLAG_UV1_USE_TRIPLANAR, // project UV1 from three axes
		FLAG_UV2_USE_TRIPLANAR, // project UV2 from three axes
		FLAG_UV1_USE_WORLD_TRIPLANAR, // UV1 projection in world space
		FLAG_UV2_USE_WORLD_TRIPLANAR, // UV2 projection in world space
		FLAG_AO_ON_UV2, // occlusion map reads UV2
		FLAG_EMISSION_ON_UV2, // emission map reads UV2
		FLAG_ALBEDO_TEXTURE_FORCE_SRGB, // decode the albedo map
		FLAG_DONT_RECEIVE_SHADOWS, // shadows skip this surface
		FLAG_DISABLE_AMBIENT_LIGHT, // ambient skips this surface
		FLAG_USE_SHADOW_TO_OPACITY, // shadowed parts become opaque
		FLAG_USE_TEXTURE_REPEAT, // maps tile
		FLAG_INVERT_HEIGHTMAP, // white is deep
		FLAG_SUBSURFACE_MODE_SKIN, // scattering tuned for skin
		FLAG_PARTICLE_TRAILS_MODE, // mesh follows particle trails
		FLAG_ALBEDO_TEXTURE_MSDF, // albedo map is a distance field
		FLAG_DISABLE_FOG, // fog skips this surface
		FLAG_DISABLE_SPECULAR_OCCLUSION, // reflections ignore occlusion
		FLAG_USE_Z_CLIP_SCALE, // scale depth to avoid clipping
		FLAG_USE_FOV_OVERRIDE, // draw with its own field of view
		FLAG_MAX,
	};

	// Optional parts of the shader, each off until asked for.
	enum Feature {
		FEATURE_EMISSION,
		FEATURE_NORMAL_MAPPING,
		FEATURE_RIM,
		FEATURE_CLEARCOAT,
		FEATURE_ANISOTROPY,
		FEATURE_AMBIENT_OCCLUSION,
		FEATURE_HEIGHT_MAPPING,
		FEATURE_SUBSURFACE_SCATTERING,
		FEATURE_SUBSURFACE_TRANSMITTANCE,
		FEATURE_BACKLIGHT,
		FEATURE_REFRACTION,
		FEATURE_DETAIL,
		FEATURE_BENT_NORMAL_MAPPING,
		FEATURE_PARTICLES_ANIMATION,
		FEATURE_MAX,
	};

	// Texture slots. The order indexes the uniform name table.
	enum TextureParam {
		TEXTURE_ALBEDO,
		TEXTURE_METALLIC,
		TEXTURE_ROUGHNESS,
		TEXTURE_EMISSION,
		TEXTURE_NORMAL,
		TEXTURE_RIM,
		TEXTURE_CLEARCOAT,
		TEXTURE_FLOWMAP,
		TEXTURE_AMBIENT_OCCLUSION,
		TEXTURE_HEIGHTMAP,
		TEXTURE_SUBSURFACE_SCATTERING,
		TEXTURE_SUBSURFACE_TRANSMITTANCE,
		TEXTURE_BACKLIGHT,
		TEXTURE_REFRACTION,
		TEXTURE_DETAIL_MASK,
		TEXTURE_DETAIL_ALBEDO,
		TEXTURE_DETAIL_NORMAL,
		TEXTURE_ORM, // occlusion, roughness and metallic in one
		TEXTURE_BENT_NORMAL,
		TEXTURE_MAX,
	};

	enum TextureChannel {
		TEXTURE_CHANNEL_RED,
		TEXTURE_CHANNEL_GREEN,
		TEXTURE_CHANNEL_BLUE,
		TEXTURE_CHANNEL_ALPHA,
		TEXTURE_CHANNEL_GRAYSCALE, // average of red, green and blue
		TEXTURE_CHANNEL_MAX,
	};

	enum TextureFilter {
		TEXTURE_FILTER_NEAREST,
		TEXTURE_FILTER_LINEAR,
		TEXTURE_FILTER_NEAREST_WITH_MIPMAPS,
		TEXTURE_FILTER_LINEAR_WITH_MIPMAPS,
		TEXTURE_FILTER_NEAREST_WITH_MIPMAPS_ANISOTROPIC,
		TEXTURE_FILTER_LINEAR_WITH_MIPMAPS_ANISOTROPIC,
		TEXTURE_FILTER_MAX,
	};

	enum DetailUV {
		DETAIL_UV_1, // detail maps read UV1
		DETAIL_UV_2, // detail maps read UV2
		DETAIL_UV_MAX,
	};

	enum EmissionOperator {
		EMISSION_OP_ADD, // color plus map
		EMISSION_OP_MULTIPLY, // color times map
		EMISSION_OP_MAX,
	};

	enum BillboardMode {
		BILLBOARD_DISABLED, // keeps its rotation
		BILLBOARD_ENABLED, // faces the camera
		BILLBOARD_FIXED_Y, // turns around Y only
		BILLBOARD_PARTICLES, // faces the camera and animates frames
		BILLBOARD_MAX,
	};

	enum DistanceFadeMode {
		DISTANCE_FADE_DISABLED, // always drawn
		DISTANCE_FADE_PIXEL_ALPHA, // blends out per pixel
		DISTANCE_FADE_PIXEL_DITHER, // dithers out per pixel
		DISTANCE_FADE_OBJECT_DITHER, // dithers out as one object
		DISTANCE_FADE_MAX,
	};

	enum StencilMode {
		STENCIL_MODE_DISABLED, // no stencil use
		STENCIL_MODE_OUTLINE, // adds an outline pass
		STENCIL_MODE_XRAY, // adds a see-through pass
		STENCIL_MODE_CUSTOM, // the flags below are used as set
		STENCIL_MODE_MAX,
	};

	// Bit flags.
	enum StencilFlags {
		STENCIL_FLAG_READ = 1, // test against the buffer
		STENCIL_FLAG_WRITE = 2, // write when the pixel draws
		STENCIL_FLAG_WRITE_DEPTH_FAIL = 4, // write when depth hides the pixel
		STENCIL_FLAG_NUM_BITS = 3,
	};

	enum StencilCompare {
		STENCIL_COMPARE_ALWAYS,
		STENCIL_COMPARE_LESS,
		STENCIL_COMPARE_EQUAL,
		STENCIL_COMPARE_LESS_OR_EQUAL,
		STENCIL_COMPARE_GREATER,
		STENCIL_COMPARE_NOT_EQUAL,
		STENCIL_COMPARE_GREATER_OR_EQUAL,
		STENCIL_COMPARE_MAX,
	};

private:
	// Everything that changes the generated shader source.
	struct MaterialKey {
		// No built key sets this bit, so a new material never matches a cached shader.
		static constexpr uint64_t UNBUILT = uint64_t(1) << 63;

		uint64_t options = 0;
		uint32_t feature_mask = 0;
		uint32_t flag_mask = 0;

		static uint32_t hash(const MaterialKey &in_key) {
			const uint32_t masks = hash_murmur3_one_32(in_key.flag_mask, hash_murmur3_one_32(in_key.feature_mask));
			return hash_fmix32(hash_murmur3_one_64(in_key.options, masks));
		}

		bool operator==(const MaterialKey &in_key) const {
			return options == in_key.options && feature_mask == in_key.feature_mask && flag_mask == in_key.flag_mask;
		}
	};

	struct ShaderData {
		RID shader;
		int users = 0;
	};

	static HashMap<MaterialKey, ShaderData, MaterialKey> shader_map;
	static Mutex shader_map_mutex;
	// Materials whose key may have changed since their shader was built.
	static Mutex material_mutex;
	static SelfList<BaseMaterial3D>::List dirty_materials;
	static StringName texture_uniforms[TEXTURE_MAX];
	// Materials built for sprites and labels, one per combination of look.
	static HashMap<uint64_t, Ref<StandardMaterial3D>> materials_for_2d;

	bool orm = false;
	RID shader_rid;
	// Uniforms set before the rendering system material exists.
	HashMap<StringName, Variant> pending_params;
	MaterialKey current_key = { MaterialKey::UNBUILT };
	SelfList<BaseMaterial3D> element;
	mutable Mutex material_rid_mutex;

	// Transparency and depth.
	Transparency transparency = TRANSPARENCY_DISABLED;
	float alpha_scissor_threshold = 0.0f;
	float alpha_hash_scale = 0.0f;
	AlphaAntiAliasing alpha_antialiasing_mode = ALPHA_ANTIALIASING_OFF;
	float alpha_antialiasing_edge = 0.0f;
	BlendMode blend_mode = BLEND_MODE_MIX;
	CullMode cull_mode = CULL_BACK;
	DepthDrawMode depth_draw_mode = DEPTH_DRAW_OPAQUE_ONLY;
	DepthTest depth_test = DEPTH_TEST_DEFAULT;

	// Lighting model.
	ShadingMode shading_mode = SHADING_MODE_PER_PIXEL;
	DiffuseMode diffuse_mode = DIFFUSE_BURLEY;
	SpecularMode specular_mode = SPECULAR_SCHLICK_GGX;

	// Base surface and emission.
	Color albedo;
	float metallic = 0.0f;
	float specular = 0.0f;
	float roughness = 0.0f;
	Color emission;
	float emission_energy_multiplier = 1.0f;
	float emission_intensity = 1000.0f; // In nits, about as bright as indoor lighting.
	EmissionOperator emission_op = EMISSION_OP_ADD;

	// Surface detail and coatings.
	float normal_scale = 0.0f;
	float rim = 0.0f;
	float rim_tint = 0.0f;
	float clearcoat = 0.0f;
	float clearcoat_roughness = 0.0f;
	float anisotropy = 0.0f;
	float ao_light_affect = 0.0f;

	// Height mapping.
	float heightmap_scale = 0.0f;
	bool deep_parallax = false;
	int deep_parallax_min_layers = 0;
	int deep_parallax_max_layers = 0;
	bool heightmap_parallax_flip_tangent = false;
	bool heightmap_parallax_flip_binormal = false;

	// Light passing through or bent by the surface.
	float subsurface_scattering_strength = 0.0f;
	Color transmittance_color;
	float transmittance_depth = 0.0f;
	float transmittance_boost = 0.0f;
	Color backlight;
	float refraction = 0.0f;

	// Detail layer and UV mapping.
	BlendMode detail_blend_mode = BLEND_MODE_MIX;
	DetailUV detail_uv = DETAIL_UV_1;
	Vector3 uv1_scale;
	Vector3 uv1_offset;
	float uv1_triplanar_sharpness = 0.0f;
	Vector3 uv2_scale;
	Vector3 uv2_offset;
	float uv2_triplanar_sharpness = 0.0f;

	// Sampling.
	TextureFilter texture_filter = TEXTURE_FILTER_LINEAR_WITH_MIPMAPS;
	TextureChannel metallic_texture_channel = TEXTURE_CHANNEL_RED;
	TextureChannel roughness_texture_channel = TEXTURE_CHANNEL_RED;
	TextureChannel ao_texture_channel = TEXTURE_CHANNEL_RED;
	TextureChannel refraction_texture_channel = TEXTURE_CHANNEL_RED;

	// Billboards and flipbook particles.
	BillboardMode billboard_mode = BILLBOARD_DISABLED;
	int particles_anim_h_frames = 0;
	int particles_anim_v_frames = 0;
	bool particles_anim_loop = false;

	// Vertex effects and projection.
	bool grow_enabled = false;
	bool weather_enabled = false;
	float grow = 0.0f;
	bool wind_enabled = false;
	float wind_bend = 0.0f;
	float wind_height = 0.0f;
	float wind_flutter = 0.0f;
	float wind_sway = 0.0f;
	float point_size = 0.0f;
	float z_clip_scale = 1.0f;
	float fov_override = 75.0f;

	// Fading by distance, and text edges.
	bool proximity_fade_enabled = false;
	float proximity_fade_distance = 0.0f;
	float msdf_pixel_range = 4.0f;
	float msdf_outline_size = 0.0f;
	DistanceFadeMode distance_fade = DISTANCE_FADE_DISABLED;
	float distance_fade_min_distance = 0.0f;
	float distance_fade_max_distance = 0.0f;

	// Stencil effects.
	StencilMode stencil_mode = STENCIL_MODE_DISABLED;
	int stencil_flags = 0;
	StencilCompare stencil_compare = STENCIL_COMPARE_ALWAYS;
	int stencil_reference = 1;
	Color stencil_effect_color;
	float stencil_effect_outline_thickness = 0.01f;

	// Indexed properties.
	bool flags[FLAG_MAX] = {};
	bool features[FEATURE_MAX] = {};
	Ref<Texture2D> textures[TEXTURE_MAX];

	MaterialKey _compute_key() const;
	void _queue_shader_change();
	void _update_shader();
	bool _try_share_shader(const MaterialKey &in_key);
	void _adopt_shader(const MaterialKey &in_key, RID in_shader);
	void _release_shader_locked();
	void _check_material_rid();
	void _material_set_param(const StringName &in_uniform, const Variant &in_value);
	void _send_heightmap_flip();

	template <typename T>
	void _store_uniform(T &out_member, const T &in_value, const StringName &in_uniform) {
		out_member = in_value;
		_material_set_param(in_uniform, in_value);
	}

	// A choice that picks a different shader.
	template <typename T>
	void _switch_variant(T &out_member, T in_value) {
		if (out_member == in_value) {
			return;
		}
		out_member = in_value;
		_queue_shader_change();
	}

	// A choice that also shows or hides other properties.
	template <typename T>
	void _switch_layout(T &out_member, T in_value) {
		if (out_member == in_value) {
			return;
		}
		_switch_variant(out_member, in_value);
		notify_property_list_changed();
	}

	static bool _flag_shows_or_hides_properties(Flags in_flag);
	static int _resolve_stencil_flags(int in_current, int in_wanted);
	void _prepare_stencil_effect();
	Ref<BaseMaterial3D> _get_stencil_next_pass() const;
	void _configure_stencil_pass(const Ref<BaseMaterial3D> &in_pass, bool in_xray);

	void _apply_default_surface();
	void _apply_default_mapping();
	void _apply_default_effects();

	bool _is_property_hidden(const String &in_name) const;
	bool _is_property_unused(const String &in_name) const;

	static void _bind_surface_methods();
	static void _bind_mode_methods();
	static void _bind_mapping_methods();
	static void _bind_effect_methods();
	static void _bind_constants();

	static void _add_value_property(const PropertyInfo &in_info, const String &in_accessor);
	static void _add_texture(const String &in_name, TextureParam in_slot);
	static void _add_flag(const String &in_name, Flags in_flag);
	static void _add_feature_toggle(const String &in_name, Feature in_feature);
	static void _add_transparency_properties();
	static void _add_shading_properties();
	static void _add_surface_properties();
	static void _add_emission_and_normal_properties();
	static void _add_coating_properties();
	static void _add_height_properties();
	static void _add_scattering_properties();
	static void _add_detail_and_uv_properties();
	static void _add_geometry_properties();
	static void _add_fade_and_stencil_properties();

protected:
	static void register_members();
	void _validate_property(PropertyInfo &in_property) const;
	virtual bool _can_do_next_pass() const override { return true; }
	virtual bool _can_use_render_priority() const override { return true; }

public:
	// Transparency and depth.
	void set_transparency(Transparency in_transparency);
	Transparency get_transparency() const { return transparency; }
	void set_alpha_scissor_threshold(float in_threshold);
	float get_alpha_scissor_threshold() const { return alpha_scissor_threshold; }
	void set_alpha_hash_scale(float in_scale);
	float get_alpha_hash_scale() const { return alpha_hash_scale; }
	void set_alpha_antialiasing(AlphaAntiAliasing in_alpha_aa);
	AlphaAntiAliasing get_alpha_antialiasing() const { return alpha_antialiasing_mode; }
	void set_alpha_antialiasing_edge(float in_edge);
	float get_alpha_antialiasing_edge() const { return alpha_antialiasing_edge; }
	void set_blend_mode(BlendMode in_mode);
	BlendMode get_blend_mode() const { return blend_mode; }
	void set_cull_mode(CullMode in_mode);
	CullMode get_cull_mode() const { return cull_mode; }
	void set_depth_draw_mode(DepthDrawMode in_mode);
	DepthDrawMode get_depth_draw_mode() const { return depth_draw_mode; }
	void set_depth_test(DepthTest in_test);
	DepthTest get_depth_test() const { return depth_test; }
	void set_on_top_of_alpha();

	// Lighting model.
	void set_shading_mode(ShadingMode in_shading_mode);
	ShadingMode get_shading_mode() const { return shading_mode; }
	void set_diffuse_mode(DiffuseMode in_mode);
	DiffuseMode get_diffuse_mode() const { return diffuse_mode; }
	void set_specular_mode(SpecularMode in_mode);
	SpecularMode get_specular_mode() const { return specular_mode; }

	// Base surface.
	void set_albedo(const Color &in_albedo);
	Color get_albedo() const { return albedo; }
	void set_metallic(float in_metallic);
	float get_metallic() const { return metallic; }
	void set_specular(float in_specular);
	float get_specular() const { return specular; }
	void set_roughness(float in_roughness);
	float get_roughness() const { return roughness; }

	// Emission.
	void set_emission(const Color &in_emission);
	Color get_emission() const { return emission; }
	void set_emission_energy_multiplier(float in_emission_energy_multiplier);
	float get_emission_energy_multiplier() const { return emission_energy_multiplier; }
	void set_emission_intensity(float in_emission_intensity);
	float get_emission_intensity() const { return emission_intensity; }
	void set_emission_operator(EmissionOperator in_op);
	EmissionOperator get_emission_operator() const { return emission_op; }

	// Surface detail and coatings.
	void set_normal_scale(float in_normal_scale);
	float get_normal_scale() const { return normal_scale; }
	void set_rim(float in_rim);
	float get_rim() const { return rim; }
	void set_rim_tint(float in_rim_tint);
	float get_rim_tint() const { return rim_tint; }
	void set_clearcoat(float in_clearcoat);
	float get_clearcoat() const { return clearcoat; }
	void set_clearcoat_roughness(float in_clearcoat_roughness);
	float get_clearcoat_roughness() const { return clearcoat_roughness; }
	void set_anisotropy(float in_anisotropy);
	float get_anisotropy() const { return anisotropy; }
	void set_ao_light_affect(float in_ao_light_affect);
	float get_ao_light_affect() const { return ao_light_affect; }

	// Height mapping.
	void set_heightmap_scale(float in_heightmap_scale);
	float get_heightmap_scale() const { return heightmap_scale; }
	void set_heightmap_deep_parallax(bool in_enable);
	bool is_heightmap_deep_parallax_enabled() const { return deep_parallax; }
	void set_heightmap_deep_parallax_min_layers(int in_layer);
	int get_heightmap_deep_parallax_min_layers() const { return deep_parallax_min_layers; }
	void set_heightmap_deep_parallax_max_layers(int in_layer);
	int get_heightmap_deep_parallax_max_layers() const { return deep_parallax_max_layers; }
	void set_heightmap_deep_parallax_flip_tangent(bool in_flip);
	bool get_heightmap_deep_parallax_flip_tangent() const { return heightmap_parallax_flip_tangent; }
	void set_heightmap_deep_parallax_flip_binormal(bool in_flip);
	bool get_heightmap_deep_parallax_flip_binormal() const { return heightmap_parallax_flip_binormal; }

	// Light passing through or bent by the surface.
	void set_subsurface_scattering_strength(float in_subsurface_scattering_strength);
	float get_subsurface_scattering_strength() const { return subsurface_scattering_strength; }
	void set_transmittance_color(const Color &in_color);
	Color get_transmittance_color() const { return transmittance_color; }
	void set_transmittance_depth(float in_depth);
	float get_transmittance_depth() const { return transmittance_depth; }
	void set_transmittance_boost(float in_boost);
	float get_transmittance_boost() const { return transmittance_boost; }
	void set_backlight(const Color &in_backlight);
	Color get_backlight() const { return backlight; }
	void set_refraction(float in_refraction);
	float get_refraction() const { return refraction; }

	// Detail layer and UV mapping.
	void set_detail_blend_mode(BlendMode in_mode);
	BlendMode get_detail_blend_mode() const { return detail_blend_mode; }
	void set_detail_uv(DetailUV in_detail_uv);
	DetailUV get_detail_uv() const { return detail_uv; }
	void set_uv1_scale(const Vector3 &in_scale);
	Vector3 get_uv1_scale() const { return uv1_scale; }
	void set_uv1_offset(const Vector3 &in_offset);
	Vector3 get_uv1_offset() const { return uv1_offset; }
	void set_uv1_triplanar_blend_sharpness(float in_sharpness);
	float get_uv1_triplanar_blend_sharpness() const { return uv1_triplanar_sharpness; }
	void set_uv2_scale(const Vector3 &in_scale);
	Vector3 get_uv2_scale() const { return uv2_scale; }
	void set_uv2_offset(const Vector3 &in_offset);
	Vector3 get_uv2_offset() const { return uv2_offset; }
	void set_uv2_triplanar_blend_sharpness(float in_sharpness);
	float get_uv2_triplanar_blend_sharpness() const { return uv2_triplanar_sharpness; }

	// Sampling. A channel setter rejects values past the last channel.
	void set_texture_filter(TextureFilter in_filter);
	TextureFilter get_texture_filter() const { return texture_filter; }
	void set_metallic_texture_channel(TextureChannel in_channel);
	TextureChannel get_metallic_texture_channel() const { return metallic_texture_channel; }
	void set_roughness_texture_channel(TextureChannel in_channel);
	TextureChannel get_roughness_texture_channel() const { return roughness_texture_channel; }
	void set_ao_texture_channel(TextureChannel in_channel);
	TextureChannel get_ao_texture_channel() const { return ao_texture_channel; }
	void set_refraction_texture_channel(TextureChannel in_channel);
	TextureChannel get_refraction_texture_channel() const { return refraction_texture_channel; }

	// Billboards and flipbook particles.
	void set_billboard_mode(BillboardMode in_mode);
	BillboardMode get_billboard_mode() const { return billboard_mode; }
	void set_particles_anim_h_frames(int in_frames);
	int get_particles_anim_h_frames() const { return particles_anim_h_frames; }
	void set_particles_anim_v_frames(int in_frames);
	int get_particles_anim_v_frames() const { return particles_anim_v_frames; }
	void set_particles_anim_loop(bool in_loop);
	bool get_particles_anim_loop() const { return particles_anim_loop; }

	// Vertex effects and projection.
	void set_grow_enabled(bool in_enable);
	bool is_grow_enabled() const { return grow_enabled; }
	void set_weather_enabled(bool in_enable);
	bool is_weather_enabled() const { return weather_enabled; }
	void set_grow(float in_grow);
	float get_grow() const { return grow; }
	void set_wind_enabled(bool in_enable);
	bool is_wind_enabled() const { return wind_enabled; }
	void set_wind_bend(float in_bend);
	float get_wind_bend() const { return wind_bend; }
	void set_wind_height(float in_height);
	float get_wind_height() const { return wind_height; }
	void set_wind_flutter(float in_flutter);
	float get_wind_flutter() const { return wind_flutter; }
	void set_wind_sway(float in_sway);
	float get_wind_sway() const { return wind_sway; }
	void set_point_size(float in_point_size);
	float get_point_size() const { return point_size; }
	void set_z_clip_scale(float in_z_clip_scale);
	float get_z_clip_scale() const { return z_clip_scale; }
	void set_fov_override(float in_fov_override);
	float get_fov_override() const { return fov_override; }

	// Fading by distance, and text edges.
	void set_proximity_fade_enabled(bool in_enable);
	bool is_proximity_fade_enabled() const { return proximity_fade_enabled; }
	void set_proximity_fade_distance(float in_distance);
	float get_proximity_fade_distance() const { return proximity_fade_distance; }
	void set_msdf_pixel_range(float in_range);
	float get_msdf_pixel_range() const { return msdf_pixel_range; }
	void set_msdf_outline_size(float in_size);
	float get_msdf_outline_size() const { return msdf_outline_size; }
	void set_distance_fade(DistanceFadeMode in_mode);
	DistanceFadeMode get_distance_fade() const { return distance_fade; }
	void set_distance_fade_min_distance(float in_distance);
	float get_distance_fade_min_distance() const { return distance_fade_min_distance; }
	void set_distance_fade_max_distance(float in_distance);
	float get_distance_fade_max_distance() const { return distance_fade_max_distance; }

	// Stencil effects. Outline and X-ray manage a next pass of their own.
	void set_stencil_mode(StencilMode in_stencil_mode);
	StencilMode get_stencil_mode() const { return stencil_mode; }
	void set_stencil_flags(int in_stencil_flags);
	int get_stencil_flags() const { return stencil_flags; }
	void set_stencil_compare(StencilCompare in_op);
	StencilCompare get_stencil_compare() const { return stencil_compare; }
	void set_stencil_reference(int in_reference);
	int get_stencil_reference() const { return stencil_reference; }
	void set_stencil_effect_color(const Color &in_color);
	Color get_stencil_effect_color() const { return stencil_effect_color; }
	void set_stencil_effect_outline_thickness(float in_outline_thickness);
	float get_stencil_effect_outline_thickness() const { return stencil_effect_outline_thickness; }

	// Indexed properties.
	void set_flag(Flags p_flag, bool in_enabled);
	bool get_flag(Flags p_flag) const;
	void set_feature(Feature in_feature, bool in_enabled);
	bool get_feature(Feature in_feature) const;
	void set_texture(TextureParam in_param, const Ref<Texture2D> &in_texture);
	Ref<Texture2D> get_texture(TextureParam in_param) const;
	// The shader conversion tool only knows uniform names.
	Ref<Texture2D> get_texture_by_name(const StringName &in_uniform) const;

	static void init_shaders();
	static void finish_shaders();
	static void flush_changes();

	static Ref<Material> get_material_for_2d(bool in_shaded, Transparency in_transparency, bool in_double_sided, bool in_billboard = false, bool in_billboard_y = false, bool in_msdf = false, bool in_no_depth = false, bool in_fixed_size = false, TextureFilter in_filter = TEXTURE_FILTER_LINEAR_WITH_MIPMAPS, AlphaAntiAliasing in_alpha_antialiasing_mode = ALPHA_ANTIALIASING_OFF, bool in_texture_repeat = false, RID *out_shader_rid = nullptr);

	virtual Shader::Mode get_shader_mode() const override;
	virtual RID get_shader_rid() const override;
	virtual RID get_rid() const override;

	BaseMaterial3D(bool in_orm);
	virtual ~BaseMaterial3D();
};

DECLARE_VARIANT_ENUM(BaseMaterial3D::Transparency)
DECLARE_VARIANT_ENUM(BaseMaterial3D::AlphaAntiAliasing)
DECLARE_VARIANT_ENUM(BaseMaterial3D::BlendMode)
DECLARE_VARIANT_ENUM(BaseMaterial3D::CullMode)
DECLARE_VARIANT_ENUM(BaseMaterial3D::DepthDrawMode)
DECLARE_VARIANT_ENUM(BaseMaterial3D::DepthTest)
DECLARE_VARIANT_ENUM(BaseMaterial3D::ShadingMode)
DECLARE_VARIANT_ENUM(BaseMaterial3D::DiffuseMode)
DECLARE_VARIANT_ENUM(BaseMaterial3D::SpecularMode)
DECLARE_VARIANT_ENUM(BaseMaterial3D::Flags)
DECLARE_VARIANT_ENUM(BaseMaterial3D::Feature)
DECLARE_VARIANT_ENUM(BaseMaterial3D::TextureParam)
DECLARE_VARIANT_ENUM(BaseMaterial3D::TextureChannel)
DECLARE_VARIANT_ENUM(BaseMaterial3D::TextureFilter)
DECLARE_VARIANT_ENUM(BaseMaterial3D::DetailUV)
DECLARE_VARIANT_ENUM(BaseMaterial3D::EmissionOperator)
DECLARE_VARIANT_ENUM(BaseMaterial3D::BillboardMode)
DECLARE_VARIANT_ENUM(BaseMaterial3D::DistanceFadeMode)
DECLARE_VARIANT_ENUM(BaseMaterial3D::StencilMode)
DECLARE_VARIANT_ENUM(BaseMaterial3D::StencilFlags)
DECLARE_VARIANT_ENUM(BaseMaterial3D::StencilCompare)

class StandardMaterial3D : public BaseMaterial3D {
	ORBLIT_CLASS(StandardMaterial3D, BaseMaterial3D)

public:
	StandardMaterial3D() :
			BaseMaterial3D(false) {}
};

class ORMMaterial3D : public BaseMaterial3D {
	ORBLIT_CLASS(ORMMaterial3D, BaseMaterial3D)

public:
	ORMMaterial3D() :
			BaseMaterial3D(true) {}
};

// Stands in for a material in builds that draw nothing, such as dedicated servers.
class PlaceholderMaterial : public Material {
	ORBLIT_CLASS(PlaceholderMaterial, Material)

public:
	virtual Shader::Mode get_shader_mode() const override { return Shader::MODE_CANVAS_ITEM; }
	virtual RID get_shader_rid() const override { return RID(); }
};
