/**************************************************************************/
/*  lightmap_gi_data.cpp                                                  */

#include "lightmap_gi_data.h"

#include "core/object/class_registry.h"
#include "scene/resources/image_texture.h"
#include "scene/spatial/lightmap_binding.h"
#include "systems/rendering/rendering_system.h"

LightmapGIData::LightmapGIData() :
		lightmap(RS::get_singleton()->lightmap_create()) {
}

LightmapGIData::~LightmapGIData() {
	// Resources can outlive the renderer at shutdown.
	RETURN_IF_NULL(RenderingSystem::get_singleton());
	RS::get_singleton()->free_rid(lightmap);
}

void LightmapGIData::add_user(const EntityPath &in_path, const Rect2 &in_uv_scale, int in_slice_index, int32_t in_sub_instance) {
	users.push_back(User{ in_path, in_sub_instance, in_uv_scale, in_slice_index });
}

int LightmapGIData::get_user_lightmap_slice_index(int in_user) const {
	RETURN_VALUE_IF_BAD_INDEX(in_user, users.size(), -1);
	return users[in_user].slice_index;
}

Rect2 LightmapGIData::get_user_lightmap_uv_scale(int in_user) const {
	RETURN_VALUE_IF_BAD_INDEX(in_user, users.size(), Rect2());
	return users[in_user].uv_scale;
}

int32_t LightmapGIData::get_user_sub_instance(int in_user) const {
	RETURN_VALUE_IF_BAD_INDEX(in_user, users.size(), -1);
	return users[in_user].sub_instance;
}

EntityPath LightmapGIData::get_user_path(int in_user) const {
	RETURN_VALUE_IF_BAD_INDEX(in_user, users.size(), EntityPath());
	return users[in_user].path;
}

// The saved form is flat, four values for each user.
void LightmapGIData::_set_user_data(const Array &in_data_arg) {
	RETURN_IF((in_data_arg.size() % 4) != 0);
	users.clear();
	for (int at = 0; at < in_data_arg.size(); at += 4) {
		add_user(in_data_arg[at], in_data_arg[at + 1], in_data_arg[at + 2], in_data_arg[at + 3]);
	}
}

Array LightmapGIData::_get_user_data() const {
	Array flat;
	flat.resize(users.size() * 4);
	int at = 0;
	for (const User &user : users) {
		flat[at++] = user.path;
		flat[at++] = user.uv_scale;
		flat[at++] = user.slice_index;
		flat[at++] = user.sub_instance;
	}
	return flat;
}

void LightmapGIData::set_lightmap_textures(const TypedArray<TextureLayered> &in_data_arg) {
	light_atlas.parts = in_data_arg;
	_combine_atlas(light_atlas, &LightmapGIData::_upload_light_textures);
}

void LightmapGIData::set_shadowmask_textures(const TypedArray<TextureLayered> &in_data_arg) {
	shadowmask_atlas.parts = in_data_arg;
	_combine_atlas(shadowmask_atlas, &LightmapGIData::_upload_shadowmask_textures);
}

// An atlas too large for one file is saved in parts, which are joined on load.
// A part that fails to load leaves the renderer with what it had.
void LightmapGIData::_combine_atlas(Atlas &r_atlas, void (LightmapGIData::*in_upload)()) {
	const TypedArray<TextureLayered> &parts = r_atlas.parts;
	if (parts.size() > 1) {
		Vector<Ref<Image>> layers;
		for (int i = 0; i < parts.size(); i++) {
			Ref<TextureLayered> texture = parts[i];
			RETURN_IF_MSG(texture.is_null(), vformat("Invalid TextureLayered at index %d.", i));
			for (int j = 0; j < texture->get_layers(); j++) {
				layers.push_back(texture->get_layer_data(j));
			}
		}
		Ref<Texture2DArray> merged;
		merged.instantiate();
		merged->create_from_images(layers);
		r_atlas.combined = merged;
	} else {
		r_atlas.combined = parts.is_empty() ? Ref<TextureLayered>() : Ref<TextureLayered>(parts[0]);
	}
	(this->*in_upload)();
}

void LightmapGIData::_upload_light_textures() {
	RS::get_singleton()->lightmap_set_textures(lightmap, light_atlas.texture_rid(), uses_spherical_harmonics);
}

void LightmapGIData::_upload_shadowmask_textures() {
	RS::get_singleton()->lightmap_set_shadowmask_textures(lightmap, shadowmask_atlas.texture_rid());
}

void LightmapGIData::clear_shadowmask_textures() {
	// The renderer lets go first, while the texture still exists.
	RS::get_singleton()->lightmap_set_shadowmask_textures(lightmap, RID());
	// Cleared in place, since arrays handed out earlier share this data.
	shadowmask_atlas.parts.clear();
	shadowmask_atlas.combined.unref();
}

void LightmapGIData::set_uses_spherical_harmonics(bool in_enable) {
	uses_spherical_harmonics = in_enable;
	_upload_light_textures();
}

void LightmapGIData::update_shadowmask_mode(ShadowmaskMode in_mode) {
	RS::get_singleton()->lightmap_set_shadowmask_mode(lightmap, static_cast<RenderingSystemEnums::ShadowmaskMode>(in_mode));
}

LightmapGIData::ShadowmaskMode LightmapGIData::get_shadowmask_mode() const {
	return static_cast<ShadowmaskMode>(RS::get_singleton()->lightmap_get_shadowmask_mode(lightmap));
}

void LightmapGIData::update_specular_intensity(float in_specular_intensity) {
	RS::get_singleton()->lightmap_set_specular_intensity(lightmap, in_specular_intensity);
}

void LightmapGIData::set_capture_data(const CaptureData &in_data) {
	const bool has_probes = !in_data.points.is_empty();
	if (has_probes) {
		const int pc = in_data.points.size();
		const PackedColorArray &in_point_sh = in_data.sh;
		const PackedInt32Array &in_tetrahedra = in_data.tetrahedra;
		const PackedInt32Array &in_bsp_tree = in_data.bsp_tree;
		RETURN_IF(pc * 9 != in_point_sh.size());
		RETURN_IF((in_tetrahedra.size() % 4) != 0);
		RETURN_IF((in_bsp_tree.size() % 6) != 0);
	}

	// Without probes the renderer is cleared, whatever else was passed in.
	const CaptureData none;
	_upload_probes(has_probes ? in_data : none);

	RS::get_singleton()->lightmap_set_baked_exposure_normalization(lightmap, in_data.baked_exposure);
	baked_exposure = in_data.baked_exposure;
	lightprobe_hash = in_data.lightprobe_hash;
	interior = in_data.interior;
	bounds = in_data.bounds;
}

void LightmapGIData::_upload_probes(const CaptureData &in_data) {
	RenderingSystem *renderer = RS::get_singleton();
	renderer->lightmap_set_probe_capture_data(lightmap, in_data.points, in_data.sh, in_data.tetrahedra, in_data.bsp_tree);
	renderer->lightmap_set_probe_bounds(lightmap, in_data.bounds);
	renderer->lightmap_set_probe_interior(lightmap, in_data.interior);
}

PackedVector3Array LightmapGIData::get_capture_points() const {
	return RS::get_singleton()->lightmap_get_probe_capture_points(lightmap);
}

PackedInt32Array LightmapGIData::get_capture_tetrahedra() const {
	return RS::get_singleton()->lightmap_get_probe_capture_tetrahedra(lightmap);
}

PackedInt32Array LightmapGIData::get_capture_bsp_tree() const {
	return RS::get_singleton()->lightmap_get_probe_capture_bsp_tree(lightmap);
}

PackedColorArray LightmapGIData::get_capture_sh() const {
	return RS::get_singleton()->lightmap_get_probe_capture_sh(lightmap);
}

void LightmapGIData::_set_probe_data(const Dictionary &in_data_arg) {
	RETURN_IF(!in_data_arg.has("bounds"));
	RETURN_IF(!in_data_arg.has("points"));
	RETURN_IF(!in_data_arg.has("tetrahedra"));
	RETURN_IF(!in_data_arg.has("bsp"));
	RETURN_IF(!in_data_arg.has("sh"));
	RETURN_IF(!in_data_arg.has("interior"));
	RETURN_IF(!in_data_arg.has("baked_exposure"));
	// Older bakes have no hash.
	const uint32_t phash = in_data_arg.get("lightprobe_hash", 0);
	set_capture_data({ in_data_arg["bounds"], in_data_arg["interior"], in_data_arg["points"], in_data_arg["sh"], in_data_arg["tetrahedra"], in_data_arg["bsp"], in_data_arg["baked_exposure"], phash });
}

// Key order is the order these are saved in.
Dictionary LightmapGIData::_get_probe_data() const {
	return Dictionary{
		{ "bounds", get_capture_bounds() },
		{ "points", get_capture_points() },
		{ "tetrahedra", get_capture_tetrahedra() },
		{ "bsp", get_capture_bsp_tree() },
		{ "sh", get_capture_sh() },
		{ "interior", is_interior() },
		{ "baked_exposure", get_baked_exposure() },
		{ "lightprobe_hash", lightprobe_hash },
	};
}

void LightmapGIData::register_members() {
	using LightmapBinding::bind_accessors;

	bind_accessors(D_METHOD("_set_user_data", "data"), &LightmapGIData::_set_user_data, D_METHOD("_get_user_data"), &LightmapGIData::_get_user_data);
	bind_accessors(D_METHOD("set_lightmap_textures", "light_textures"), &LightmapGIData::set_lightmap_textures, D_METHOD("get_lightmap_textures"), &LightmapGIData::get_lightmap_textures);
	bind_accessors(D_METHOD("set_shadowmask_textures", "shadowmask_textures"), &LightmapGIData::set_shadowmask_textures, D_METHOD("get_shadowmask_textures"), &LightmapGIData::get_shadowmask_textures);
	bind_accessors(D_METHOD("set_uses_spherical_harmonics", "uses_spherical_harmonics"), &LightmapGIData::set_uses_spherical_harmonics, D_METHOD("is_using_spherical_harmonics"), &LightmapGIData::is_using_spherical_harmonics);
	bind_accessors(D_METHOD("_set_uses_packed_directional", "_uses_packed_directional"), &LightmapGIData::_set_uses_packed_directional, D_METHOD("_is_using_packed_directional"), &LightmapGIData::_is_using_packed_directional);

	ClassRegistry::bind_method(D_METHOD("add_user", "path", "uv_scale", "slice_index", "sub_instance"), &LightmapGIData::add_user);
	ClassRegistry::bind_method(D_METHOD("get_user_count"), &LightmapGIData::get_user_count);
	ClassRegistry::bind_method(D_METHOD("get_user_path", "user_idx"), &LightmapGIData::get_user_path);
	ClassRegistry::bind_method(D_METHOD("clear_users"), &LightmapGIData::clear_users);
	bind_accessors(D_METHOD("_set_probe_data", "data"), &LightmapGIData::_set_probe_data, D_METHOD("_get_probe_data"), &LightmapGIData::_get_probe_data);

	constexpr uint32_t listed = PROPERTY_USAGE_DEFAULT | PROPERTY_USAGE_READ_ONLY;
	constexpr uint32_t stored = PROPERTY_USAGE_NO_EDITOR | PROPERTY_USAGE_INTERNAL;
	const LightmapBinding::PropertyRow rows[] = {
		{ PropertyInfo(Variant::ARRAY, "lightmap_textures", PROPERTY_HINT_ARRAY_TYPE, "TextureLayered", listed), "set_lightmap_textures", "get_lightmap_textures" },
		{ PropertyInfo(Variant::ARRAY, "shadowmask_textures", PROPERTY_HINT_ARRAY_TYPE, "TextureLayered", listed), "set_shadowmask_textures", "get_shadowmask_textures" },
		{ PropertyInfo(Variant::BOOL, "uses_spherical_harmonics", PROPERTY_HINT_NONE, "", stored), "set_uses_spherical_harmonics", "is_using_spherical_harmonics" },
		{ PropertyInfo(Variant::ARRAY, "user_data", PROPERTY_HINT_NONE, "", stored), "_set_user_data", "_get_user_data" },
		{ PropertyInfo(Variant::DICTIONARY, "probe_data", PROPERTY_HINT_NONE, "", stored), "_set_probe_data", "_get_probe_data" },
		{ PropertyInfo(Variant::BOOL, "_uses_packed_directional", PROPERTY_HINT_NONE, "", stored), "_set_uses_packed_directional", "_is_using_packed_directional" },
	};
	LightmapBinding::add_properties(get_static_class_name(), rows);

	BIND_ENUM_VALUE(SHADOWMASK_MODE_NONE);
	BIND_ENUM_VALUE(SHADOWMASK_MODE_REPLACE);
	BIND_ENUM_VALUE(SHADOWMASK_MODE_OVERLAY);
}
