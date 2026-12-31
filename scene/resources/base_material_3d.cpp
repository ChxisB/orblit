/**************************************************************************/
/*  base_material_3d.cpp                                                  */

#include "core/math/math_funcs_binary.h"
#include "scene/resources/base_material_shader.h"
#include "scene/resources/material.h"
#include "scene/resources/texture.h"
#include "systems/rendering/rendering_system.h"

HashMap<BaseMaterial3D::MaterialKey, BaseMaterial3D::ShaderData, BaseMaterial3D::MaterialKey> BaseMaterial3D::shader_map;
Mutex BaseMaterial3D::shader_map_mutex;
Mutex BaseMaterial3D::material_mutex;
SelfList<BaseMaterial3D>::List BaseMaterial3D::dirty_materials;
StringName BaseMaterial3D::texture_uniforms[BaseMaterial3D::TEXTURE_MAX];
HashMap<uint64_t, Ref<StandardMaterial3D>> BaseMaterial3D::materials_for_2d;

// Packs small choices side by side. Each takes the bits its count of values needs.
class MaterialKeyBits {
	uint64_t bits = 0;
	uint32_t used = 0;

public:
	void add(uint64_t in_value, uint32_t in_count) {
		const uint32_t width = Math::get_num_bits(in_count - 1);
		bits |= (in_value & ((uint64_t(1) << width) - 1)) << used;
		used += width;
	}

	[[nodiscard]] uint64_t get() const { return bits; }
};

template <size_t N>
static uint32_t material_switch_mask(const bool (&in_switches)[N]) {
	uint32_t mask = 0;
	for (size_t i = 0; i < N; i++) {
		mask |= uint32_t(in_switches[i]) << i;
	}
	return mask;
}

BaseMaterial3D::MaterialKey BaseMaterial3D::_compute_key() const {
	MaterialKeyBits choices;
	choices.add(orm, 2);
	choices.add(transparency, TRANSPARENCY_MAX);
	choices.add(alpha_antialiasing_mode, ALPHA_ANTIALIASING_MAX);
	choices.add(blend_mode, BLEND_MODE_MAX);
	choices.add(cull_mode, CULL_MAX);
	choices.add(depth_draw_mode, DEPTH_DRAW_MAX);
	choices.add(depth_test, DEPTH_TEST_MAX);
	choices.add(shading_mode, SHADING_MODE_MAX);
	choices.add(diffuse_mode, DIFFUSE_MAX);
	choices.add(specular_mode, SPECULAR_MAX);
	choices.add(texture_filter, TEXTURE_FILTER_MAX);
	choices.add(roughness_texture_channel, TEXTURE_CHANNEL_MAX);
	choices.add(detail_uv, DETAIL_UV_MAX);
	choices.add(detail_blend_mode, BLEND_MODE_MAX);
	choices.add(emission_op, EMISSION_OP_MAX);
	choices.add(billboard_mode, BILLBOARD_MAX);
	choices.add(distance_fade, DISTANCE_FADE_MAX);
	choices.add(deep_parallax, 2);
	choices.add(grow_enabled, 2);
	choices.add(wind_enabled, 2);
	choices.add(weather_enabled, 2);
	choices.add(proximity_fade_enabled, 2);
	choices.add(stencil_mode, STENCIL_MODE_MAX);
	choices.add(stencil_flags, 1 << STENCIL_FLAG_NUM_BITS);
	choices.add(stencil_compare, STENCIL_COMPARE_MAX);
	choices.add(stencil_reference, 256);

	MaterialKey key;
	key.options = choices.get();
	key.feature_mask = material_switch_mask(features);
	key.flag_mask = material_switch_mask(flags);
	return key;
}

void BaseMaterial3D::init_shaders() {
	// The uniform of each texture slot, in the order of TextureParam.
	static const char *const UNIFORMS[TEXTURE_MAX] = {
		"texture_albedo",
		"texture_metallic",
		"texture_roughness",
		"texture_emission",
		"texture_normal",
		"texture_rim",
		"texture_clearcoat",
		"texture_flowmap",
		"texture_ambient_occlusion",
		"texture_heightmap",
		"texture_subsurface_scattering",
		"texture_subsurface_transmittance",
		"texture_backlight",
		"texture_refraction",
		"texture_detail_mask",
		"texture_detail_albedo",
		"texture_detail_normal",
		"texture_orm",
		"texture_bent_normal",
	};
	for (int slot = 0; slot < TEXTURE_MAX; slot++) {
		texture_uniforms[slot] = UNIFORMS[slot];
	}
}

void BaseMaterial3D::finish_shaders() {
	materials_for_2d.clear();
	dirty_materials.clear();
	for (StringName &uniform : texture_uniforms) {
		uniform = StringName();
	}
}

void BaseMaterial3D::_release_shader_locked() {
	ShaderData *held = shader_map.getptr(current_key);
	if (!held) {
		return;
	}
	held->users--;
	if (held->users != 0) {
		return;
	}
	shader_rid = RID();
	RS::get_singleton()->free_rid(held->shader);
	shader_map.erase(current_key);
}

// Moves to the shader of in_key. Returns false when no material has written that shader yet.
bool BaseMaterial3D::_try_share_shader(const MaterialKey &in_key) {
	MutexLock lock(shader_map_mutex);
	_release_shader_locked();
	current_key = in_key;

	ShaderData *shared = shader_map.getptr(in_key);
	if (!shared) {
		return false;
	}
	shared->users++;
	shader_rid = shared->shader;
	return true;
}

// Several materials may write the same shader at once. The first one stored serves
// all of them, and the others free theirs.
void BaseMaterial3D::_adopt_shader(const MaterialKey &in_key, RID in_shader) {
	MutexLock lock(shader_map_mutex);
	ShaderData *stored = shader_map.getptr(in_key);
	if (unlikely(stored)) {
		RS::get_singleton()->free_rid(in_shader);
	} else {
		stored = &shader_map.insert(in_key, ShaderData{ in_shader, 0 })->value;
	}
	stored->users++;
	shader_rid = stored->shader;
}

void BaseMaterial3D::_update_shader() {
	if (!_is_initialized()) {
		_mark_ready();
	}
	const MaterialKey key = _compute_key();
	if (key == current_key) {
		return;
	}
	if (!_try_share_shader(key)) {
		// Written outside the lock. Tasks that make materials on the worker threads
		// can hold it, so compiling under it could deadlock.
		const String code = BaseMaterialShaderWriter(*this, orm).write();
		_adopt_shader(key, RS::get_singleton()->shader_create_from_code(code));
	}
	if (_get_material().is_valid()) {
		RS::get_singleton()->material_set_shader(_get_material(), shader_rid);
	}
}

void BaseMaterial3D::flush_changes() {
	// Shaders are built outside the lock, so other threads can queue materials meanwhile.
	SelfList<BaseMaterial3D>::List pending;
	{
		MutexLock lock(material_mutex);
		while (dirty_materials.first()) {
			SelfList<BaseMaterial3D> *entry = dirty_materials.first();
			dirty_materials.remove(entry);
			pending.add(entry);
		}
	}
	while (pending.first()) {
		SelfList<BaseMaterial3D> *entry = pending.first();
		entry->self()->_update_shader();
		pending.remove(entry);
	}
}

void BaseMaterial3D::_queue_shader_change() {
	// Before the first shader is asked for there is nothing to rebuild.
	if (!_is_initialized()) {
		return;
	}
	MutexLock lock(material_mutex);
	if (!element.in_list()) {
		dirty_materials.add(&element);
	}
}

void BaseMaterial3D::_check_material_rid() {
	MutexLock lock(material_rid_mutex);
	if (_get_material().is_valid()) {
		return;
	}
	const Ref<Material> next = get_next_pass();
	const RID next_rid = next.is_valid() ? next->get_rid() : RID();
	_set_material(RS::get_singleton()->material_create_from_shader(next_rid, get_render_priority(), shader_rid));

	for (const KeyValue<StringName, Variant> &param : pending_params) {
		RS::get_singleton()->material_set_param(_get_material(), param.key, param.value);
	}
	pending_params.clear();
}

void BaseMaterial3D::_material_set_param(const StringName &in_uniform, const Variant &in_value) {
	if (_get_material().is_valid()) {
		RS::get_singleton()->material_set_param(_get_material(), in_uniform, in_value);
	} else {
		pending_params[in_uniform] = in_value;
	}
}

bool BaseMaterial3D::_flag_shows_or_hides_properties(Flags in_flag) {
	switch (in_flag) {
		case FLAG_DISABLE_DEPTH_TEST:
		case FLAG_USE_POINT_SIZE:
		case FLAG_UV1_USE_TRIPLANAR:
		case FLAG_UV2_USE_TRIPLANAR:
		case FLAG_USE_SHADOW_TO_OPACITY:
		case FLAG_USE_TEXTURE_REPEAT:
		case FLAG_SUBSURFACE_MODE_SKIN:
		case FLAG_USE_Z_CLIP_SCALE:
		case FLAG_USE_FOV_OVERRIDE:
			return true;
		default:
			return false;
	}
}

void BaseMaterial3D::set_flag(Flags p_flag, bool in_enabled) {
	RETURN_IF_BAD_INDEX(p_flag, FLAG_MAX);
	if (flags[p_flag] == in_enabled) {
		return;
	}
	flags[p_flag] = in_enabled;

	if (_flag_shows_or_hides_properties(p_flag)) {
		notify_property_list_changed();
	}
	if (p_flag == FLAG_PARTICLE_TRAILS_MODE) {
		update_configuration_warning(); // Particle systems warn about trail meshes without this flag.
	}
	_queue_shader_change();
}

bool BaseMaterial3D::get_flag(Flags p_flag) const {
	RETURN_VALUE_IF_BAD_INDEX(p_flag, FLAG_MAX, false);
	return flags[p_flag];
}

void BaseMaterial3D::set_feature(Feature in_feature, bool in_enabled) {
	RETURN_IF_BAD_INDEX(in_feature, FEATURE_MAX);
	_switch_variant(features[in_feature], in_enabled);
}

bool BaseMaterial3D::get_feature(Feature in_feature) const {
	RETURN_VALUE_IF_BAD_INDEX(in_feature, FEATURE_MAX, false);
	return features[in_feature];
}

void BaseMaterial3D::set_texture(TextureParam in_param, const Ref<Texture2D> &in_texture) {
	RETURN_IF_BAD_INDEX(in_param, TEXTURE_MAX);
	textures[in_param] = in_texture;

	const bool has_texture = in_texture.is_valid();
	_material_set_param(texture_uniforms[in_param], has_texture ? Variant(in_texture->get_rid()) : Variant());
	// Distance field and triplanar shaders need the albedo size in pixels.
	if (has_texture && in_param == TEXTURE_ALBEDO) {
		_material_set_param(CACHED_NAME("albedo_texture_size"), Vector2i(in_texture->get_width(), in_texture->get_height()));
	}
	notify_property_list_changed();
	_queue_shader_change();
}

Ref<Texture2D> BaseMaterial3D::get_texture(TextureParam in_param) const {
	RETURN_VALUE_IF_BAD_INDEX(in_param, TEXTURE_MAX, Ref<Texture2D>());
	return textures[in_param];
}

Ref<Texture2D> BaseMaterial3D::get_texture_by_name(const StringName &in_uniform) const {
	for (int slot = 0; slot < TEXTURE_MAX; slot++) {
		if (texture_uniforms[slot] == in_uniform) {
			return textures[slot];
		}
	}
	return Ref<Texture2D>();
}

// The choices a sprite or label material is made from. Each combination is made once.
struct MaterialLook2D {
	bool shaded = false;
	BaseMaterial3D::Transparency transparency = BaseMaterial3D::TRANSPARENCY_DISABLED;
	bool double_sided = false;
	bool billboard = false;
	bool billboard_y = false;
	bool msdf = false;
	bool no_depth = false;
	bool fixed_size = false;
	BaseMaterial3D::TextureFilter filter = BaseMaterial3D::TEXTURE_FILTER_LINEAR_WITH_MIPMAPS;
	BaseMaterial3D::AlphaAntiAliasing antialiasing = BaseMaterial3D::ALPHA_ANTIALIASING_OFF;
	bool repeat = false;

	[[nodiscard]] uint64_t key() const {
		MaterialKeyBits bits;
		for (const bool choice : { shaded, double_sided, billboard, billboard_y, msdf, no_depth, fixed_size, repeat }) {
			bits.add(choice, 2);
		}
		bits.add(transparency, 8);
		bits.add(filter, 8);
		bits.add(antialiasing, 8);
		return bits.get();
	}

	void apply(BaseMaterial3D &out_material) const {
		out_material.set_shading_mode(shaded ? BaseMaterial3D::SHADING_MODE_PER_PIXEL : BaseMaterial3D::SHADING_MODE_UNSHADED);
		out_material.set_transparency(transparency);
		out_material.set_cull_mode(double_sided ? BaseMaterial3D::CULL_DISABLED : BaseMaterial3D::CULL_BACK);
		out_material.set_alpha_antialiasing(antialiasing);
		out_material.set_texture_filter(filter);
		// The caller tints through vertex colors.
		out_material.set_flag(BaseMaterial3D::FLAG_ALBEDO_FROM_VERTEX_COLOR, true);
		out_material.set_flag(BaseMaterial3D::FLAG_SRGB_VERTEX_COLOR, true);
		out_material.set_flag(BaseMaterial3D::FLAG_ALBEDO_TEXTURE_MSDF, msdf);
		out_material.set_flag(BaseMaterial3D::FLAG_DISABLE_DEPTH_TEST, no_depth);
		out_material.set_flag(BaseMaterial3D::FLAG_FIXED_SIZE, fixed_size);
		out_material.set_flag(BaseMaterial3D::FLAG_USE_TEXTURE_REPEAT, repeat);
		if (billboard || billboard_y) {
			out_material.set_flag(BaseMaterial3D::FLAG_BILLBOARD_KEEP_SCALE, true);
			out_material.set_billboard_mode(billboard_y ? BaseMaterial3D::BILLBOARD_FIXED_Y : BaseMaterial3D::BILLBOARD_ENABLED);
		}
	}
};

Ref<Material> BaseMaterial3D::get_material_for_2d(bool in_shaded, Transparency in_transparency, bool in_double_sided, bool in_billboard, bool in_billboard_y, bool in_msdf, bool in_no_depth, bool in_fixed_size, TextureFilter in_filter, AlphaAntiAliasing in_alpha_antialiasing_mode, bool in_texture_repeat, RID *out_shader_rid) {
	const MaterialLook2D look{ in_shaded, in_transparency, in_double_sided, in_billboard, in_billboard_y, in_msdf, in_no_depth, in_fixed_size, in_filter, in_alpha_antialiasing_mode, in_texture_repeat };
	const uint64_t key = look.key();

	Ref<StandardMaterial3D> material;
	const Ref<StandardMaterial3D> *made = materials_for_2d.getptr(key);
	if (made) {
		material = *made;
	} else {
		material.instantiate();
		look.apply(*material.ptr());
		materials_for_2d.insert(key, material);
	}
	if (out_shader_rid) {
		*out_shader_rid = material->get_shader_rid();
	}
	return material;
}

RID BaseMaterial3D::get_rid() const {
	BaseMaterial3D *self = const_cast<BaseMaterial3D *>(this);
	self->_update_shader();
	self->_check_material_rid();
	return _get_material();
}

RID BaseMaterial3D::get_shader_rid() const {
	const_cast<BaseMaterial3D *>(this)->_update_shader();
	return shader_rid;
}

Shader::Mode BaseMaterial3D::get_shader_mode() const {
	return Shader::MODE_SPATIAL;
}

// The defaults below match the uniform defaults in the generated shader.
void BaseMaterial3D::_apply_default_surface() {
	set_albedo(Color(1.0, 1.0, 1.0, 1.0));
	set_metallic(0.0);
	set_specular(0.5);
	set_roughness(1.0);
	set_emission(Color(0, 0, 0));
	set_emission_energy_multiplier(1.0);
	set_normal_scale(1);
	set_rim(1.0);
	set_rim_tint(0.5);
	set_clearcoat(1);
	set_clearcoat_roughness(0.5);
	set_anisotropy(0);
	set_ao_light_affect(0.0);
	set_subsurface_scattering_strength(0);
	set_transmittance_color(Color(1, 1, 1, 1));
	set_transmittance_depth(0.1);
	set_transmittance_boost(0.0);
	set_backlight(Color(0, 0, 0));
	set_refraction(0.05);
}

void BaseMaterial3D::_apply_default_mapping() {
	set_uv1_offset(Vector3(0, 0, 0));
	set_uv2_offset(Vector3(0, 0, 0));
	set_uv1_scale(Vector3(1, 1, 1));
	set_uv2_scale(Vector3(1, 1, 1));
	set_uv1_triplanar_blend_sharpness(1);
	set_uv2_triplanar_blend_sharpness(1);
	set_metallic_texture_channel(TEXTURE_CHANNEL_RED);
	set_ao_texture_channel(TEXTURE_CHANNEL_RED);
	set_refraction_texture_channel(TEXTURE_CHANNEL_RED);
	set_heightmap_scale(5.0);
	set_heightmap_deep_parallax_min_layers(8);
	set_heightmap_deep_parallax_max_layers(32);
	set_heightmap_deep_parallax_flip_tangent(false); // Sends both flips.
	set_particles_anim_h_frames(1);
	set_particles_anim_v_frames(1);
	set_particles_anim_loop(false);
	flags[FLAG_USE_TEXTURE_REPEAT] = true;
}

void BaseMaterial3D::_apply_default_effects() {
	// A scissor threshold of 0.5 matches Label3D and the glTF alpha cutoff.
	// <https://www.khronos.org/registry/glTF/specs/2.0/glTF-2.0.html#_material_alphacutoff>
	set_alpha_scissor_threshold(0.5);
	set_alpha_hash_scale(1.0);
	set_alpha_antialiasing_edge(0.3);
	set_point_size(1);
	set_grow(0.0);
	set_wind_bend(0.3);
	set_wind_height(4.0);
	set_wind_flutter(0.02);
	set_wind_sway(0.0);
	set_z_clip_scale(1.0);
	set_fov_override(75.0);
	set_proximity_fade_distance(1);
	set_distance_fade_min_distance(0);
	set_distance_fade_max_distance(10);
	set_msdf_pixel_range(4.0);
	set_msdf_outline_size(0.0);
}

BaseMaterial3D::BaseMaterial3D(bool in_orm) :
		orm(in_orm),
		element(this) {
	_apply_default_surface();
	_apply_default_mapping();
	_apply_default_effects();
}

BaseMaterial3D::~BaseMaterial3D() {
	RETURN_IF_NULL(RS::get_singleton());
	{
		MutexLock lock(shader_map_mutex);
		_release_shader_locked();
	}
	if (_get_material().is_valid()) {
		RS::get_singleton()->material_set_shader(_get_material(), RID());
	}
}
