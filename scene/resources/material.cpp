/**************************************************************************/
/*  material.cpp                                                          */

#include "material.h"

#include "core/config/engine.h"
#include "core/config/project_settings.h"
#include "core/error/error_macros.h"
#include "core/io/resource_loader.h"
#include "core/object/callable_mp.h"
#include "core/object/class_registry.h"
#include "core/object/property_info.h"
#include "core/os/os.h"
#include "scene/resources/base_material_shader.h"
#include "scene/resources/texture.h"
#include "scene/stage/stage.h"
#include "systems/rendering/rendering_system.h"

void Material::set_next_pass(const Ref<Material> &in_pass) {
	for (Ref<Material> pass_child = in_pass; pass_child.is_valid(); pass_child = pass_child->get_next_pass()) {
		RETURN_IF_MSG(pass_child == this, "Can't set as next_pass one of its parents to prevent crashes due to recursive loop.");
	}

	if (next_pass == in_pass) {
		return;
	}

	next_pass = in_pass;

	if (material.is_valid()) {
		RID next_pass_rid;
		if (next_pass.is_valid()) {
			next_pass_rid = next_pass->get_rid();
		}

		RS::get_singleton()->material_set_next_pass(material, next_pass_rid);
	}
}

Ref<Material> Material::get_next_pass() const {
	return next_pass;
}

void Material::set_render_priority(int in_priority) {
	RETURN_IF(in_priority < RENDER_PRIORITY_MIN);
	RETURN_IF(in_priority > RENDER_PRIORITY_MAX);

	render_priority = in_priority;

	if (material.is_valid()) {
		RS::get_singleton()->material_set_render_priority(material, in_priority);
	}
}

int Material::get_render_priority() const {
	return render_priority;
}

RID Material::get_rid() const {
	return material;
}

void Material::_validate_property(PropertyInfo &in_property) const {
	if (!_can_do_next_pass() && in_property.name == "next_pass") {
		in_property.usage = PROPERTY_USAGE_NONE;
	} else if (!_can_use_render_priority() && in_property.name == "render_priority") {
		in_property.usage = PROPERTY_USAGE_NONE;
	}
}

void Material::_mark_ready() {
	init_state = INIT_STATE_READY;
}

void Material::_mark_initialized(const Callable &in_add_to_dirty_list, const Callable &in_update_shader) {
	// If this is happening as part of resource loading, it is not safe to queue the update
	// as an addition to the dirty list. It would be if the load is happening on the main thread,
	// but even so we'd rather perform the update directly instead of using the dirty list.
	if (ResourceLoader::is_within_load()) {
		ASSERT_IN_DEV_BUILD(init_state != INIT_STATE_READY);
		if (init_state == INIT_STATE_UNINITIALIZED) { // Prevent queueing twice.
			if (in_update_shader.is_valid()) {
				init_state = INIT_STATE_INITIALIZING;
				member_callable(this, &Material::_mark_ready).call_deferred();
				in_update_shader.call_deferred();
			} else {
				init_state = INIT_STATE_READY;
			}
		}
	} else {
		// Straightforward conditions.
		init_state = INIT_STATE_READY;
		in_add_to_dirty_list.call();
	}
}

void Material::inspect_native_shader_code() {
	Stage *st = Object::cast_to<Stage>(OS::get_singleton()->get_main_loop());
	RID shader = get_shader_rid();
	if (st && shader.is_valid()) {
		st->call_group_flags(Stage::GROUP_CALL_DEFERRED, "_native_shader_source_visualizer", "_inspect_shader", shader);
	}
}

RID Material::get_shader_rid() const {
	RID ret;
	ORBLIT_VIRTUAL_CALL(_get_shader_rid, ret);
	return ret;
}
Shader::Mode Material::get_shader_mode() const {
	Shader::Mode ret = Shader::MODE_MAX;
	ORBLIT_VIRTUAL_CALL(_get_shader_mode, ret);
	return ret;
}

bool Material::_can_do_next_pass() const {
	bool ret = false;
	ORBLIT_VIRTUAL_CALL(_can_do_next_pass, ret);
	return ret;
}

bool Material::_can_use_render_priority() const {
	bool ret = false;
	ORBLIT_VIRTUAL_CALL(_can_use_render_priority, ret);
	return ret;
}

Ref<Resource> Material::create_placeholder() const {
	Ref<PlaceholderMaterial> placeholder;
	placeholder.instantiate();
	return placeholder;
}

void Material::register_members() {
	ClassRegistry::bind_method(D_METHOD("set_next_pass", "next_pass"), &Material::set_next_pass);
	ClassRegistry::bind_method(D_METHOD("get_next_pass"), &Material::get_next_pass);

	ClassRegistry::bind_method(D_METHOD("set_render_priority", "priority"), &Material::set_render_priority);
	ClassRegistry::bind_method(D_METHOD("get_render_priority"), &Material::get_render_priority);

	ClassRegistry::bind_method(D_METHOD("inspect_native_shader_code"), &Material::inspect_native_shader_code);
	ClassRegistry::set_method_flags(get_static_class_name(), StringName("inspect_native_shader_code"), METHOD_FLAGS_DEFAULT | METHOD_FLAG_EDITOR);

	ClassRegistry::bind_method(D_METHOD("create_placeholder"), &Material::create_placeholder);

	ADD_PROPERTY(PropertyInfo(Variant::INT, "render_priority", PROPERTY_HINT_RANGE, itos(RENDER_PRIORITY_MIN) + "," + itos(RENDER_PRIORITY_MAX) + ",1"), "set_render_priority", "get_render_priority");
	ADD_PROPERTY(PropertyInfo(Variant::OBJECT, "next_pass", PROPERTY_HINT_RESOURCE_TYPE, Material::get_static_class_name()), "set_next_pass", "get_next_pass");

	BIND_CONSTANT(RENDER_PRIORITY_MAX);
	BIND_CONSTANT(RENDER_PRIORITY_MIN);

	ORBLIT_VIRTUAL_BIND(_get_shader_rid)
	ORBLIT_VIRTUAL_BIND(_get_shader_mode)
	ORBLIT_VIRTUAL_BIND(_can_do_next_pass)
	ORBLIT_VIRTUAL_BIND(_can_use_render_priority)
}

Material::Material() {
	render_priority = 0;
}

Material::~Material() {
	if (material.is_valid()) {
		RETURN_IF_NULL(RenderingSystem::get_singleton());
		RenderingSystem::get_singleton()->free_rid(material);
	}
}

///////////////////////////////////

bool ShaderMaterial::_set(const StringName &in_name_arg, const Variant &in_value) {
	if (shader.is_valid()) {
		const StringName *sn = remap_cache.getptr(in_name_arg);
		if (sn) {
			set_shader_parameter(*sn, in_value);
			return true;
		}
		String s = in_name_arg;
		if (s.begins_with("shader_parameter/")) {
			String param = s.replace_first("shader_parameter/", "");
			remap_cache[s] = param;
			set_shader_parameter(param, in_value);
			return true;
		}
	}

	return false;
}

bool ShaderMaterial::_get(const StringName &in_name_arg, Variant &out_ret) const {
	if (shader.is_valid()) {
		const StringName *sn = remap_cache.getptr(in_name_arg);
		if (sn) {
			// Only return a parameter if it was previously set.
			out_ret = get_shader_parameter(*sn);
			return true;
		}
	}

	return false;
}

void ShaderMaterial::_get_property_list(List<PropertyInfo> *in_list_arg) const {
	if (shader.is_valid()) {
		List<PropertyInfo> list;
		shader->get_shader_uniform_list(&list, true);

		HashMap<String, List<PropertyInfo>> groups;
		LocalVector<String> vgroups;

		String last_group = "<None>";

		bool is_none_group_undefined = true;
		bool is_none_group = true;

		for (const PropertyInfo &pi : list) {
			if (pi.usage == PROPERTY_USAGE_GROUP) {
				if (!pi.name.is_empty()) {
					last_group = pi.name;
					is_none_group = false;

					if (!groups.has(last_group)) {
						PropertyInfo info;
						info.usage = PROPERTY_USAGE_GROUP;
						info.name = last_group.capitalize();
						info.hint_string = "shader_parameter/";

						List<PropertyInfo> props;
						props.push_back(info);

						groups.insert(last_group, props);
						vgroups.push_back(last_group);
					}
				} else {
					last_group = "<None>";
					is_none_group = true;
				}
				continue; // Pass group.
			}

			if (is_none_group_undefined && is_none_group) {
				is_none_group_undefined = false;

				PropertyInfo info;
				info.usage = PROPERTY_USAGE_GROUP;
				info.name = "Shader Parameters";
				info.hint_string = "shader_parameter/";

				List<PropertyInfo> props;
				props.push_back(info);

				groups.insert("<None>", props);
				vgroups.push_back("<None>");
			}

			const bool is_uniform_cached = param_cache.has(pi.name);
			bool is_uniform_type_compatible = true;

			if (is_uniform_cached) {
				// Check if the uniform Variant type changed, for example vec3 to vec4.
				const Variant &cached = param_cache.get(pi.name);

				if (cached.is_array()) {
					// Allow some array conversions for backwards compatibility.
					is_uniform_type_compatible = Variant::can_convert(pi.type, cached.get_type());
				} else {
					is_uniform_type_compatible = pi.type == cached.get_type();
				}

				if (is_uniform_type_compatible && pi.type == Variant::OBJECT && cached.get_type() == Variant::OBJECT) {
					// Check if the Object class (hint string) changed, for example Texture2D sampler to Texture3D.
					// Allow inheritance, Texture2D type sampler should also accept CompressedTexture2D.
					Object *cached_obj = cached;
					if (!cached_obj->is_class(pi.hint_string)) {
						is_uniform_type_compatible = false;
					}
				}
			}

			PropertyInfo info = pi;
			info.name = "shader_parameter/" + info.name;
			if (!is_uniform_cached || !is_uniform_type_compatible) {
				// Property has never been edited or its type changed, retrieve with default value.
				Variant default_value = RenderingSystem::get_singleton()->shader_get_parameter_default(shader->get_rid(), pi.name);
				param_cache.insert(pi.name, default_value);
				remap_cache.insert(info.name, pi.name);
			}
			groups[last_group].push_back(info);
		}

		for (const String &group : vgroups) {
			List<PropertyInfo> &prop_infos = groups[group];
			for (const PropertyInfo &item : prop_infos) {
				in_list_arg->push_back(item);
			}
		}
	}
}

bool ShaderMaterial::_property_can_revert(const StringName &in_name_arg) const {
	if (shader.is_valid()) {
		if (remap_cache.has(in_name_arg)) {
			return true;
		}
		const String sname = in_name_arg;
		return sname == "render_priority" || sname == "next_pass";
	}
	return false;
}

bool ShaderMaterial::_property_get_revert(const StringName &in_name_arg, Variant &out_property) const {
	if (shader.is_valid()) {
		const StringName *pr = remap_cache.getptr(in_name_arg);
		if (pr) {
			out_property = RenderingSystem::get_singleton()->shader_get_parameter_default(shader->get_rid(), *pr);
			return true;
		} else if (in_name_arg == "render_priority") {
			out_property = 0;
			return true;
		} else if (in_name_arg == "next_pass") {
			out_property = Variant();
			return true;
		}
	}
	return false;
}

void ShaderMaterial::set_shader(const Ref<Shader> &in_shader) {
	// Only connect/disconnect the signal when running in the editor.
	// This can be a slow operation, and `notify_property_list_changed()` (which is called by `_shader_changed()`)
	// does nothing in non-editor builds anyway. See GH-34741 for details.
	if (shader.is_valid() && Engine::get_singleton()->is_editor_hint()) {
		shader->disconnect_changed(member_callable(this, &ShaderMaterial::_shader_changed));
	}

	shader = in_shader;

	RID rid;
	if (shader.is_valid()) {
		rid = shader->get_rid();

		if (Engine::get_singleton()->is_editor_hint()) {
			shader->connect_changed(member_callable(this, &ShaderMaterial::_shader_changed));
		}
	}

	RID material_rid = _get_material();
	if (material_rid.is_valid()) {
		RS::get_singleton()->material_set_shader(material_rid, rid);
	}

	notify_property_list_changed(); //properties for shader exposed
	emit_changed();
}

Ref<Shader> ShaderMaterial::get_shader() const {
	return shader;
}

void ShaderMaterial::set_shader_parameter(const StringName &in_param, const Variant &in_value) {
	RID material_rid = _get_material();
	if (in_value.get_type() == Variant::NIL) {
		param_cache.erase(in_param);
		if (material_rid.is_valid()) {
			RS::get_singleton()->material_set_param(material_rid, in_param, Variant());
		}
	} else {
		Variant *v = param_cache.getptr(in_param);
		if (!v) {
			// Never assigned, also update the remap cache.
			remap_cache["shader_parameter/" + in_param.string()] = in_param;
			param_cache.insert(in_param, in_value);
		} else {
			*v = in_value;
		}

		if (in_value.get_type() == Variant::OBJECT) {
			RID tex_rid = in_value;
			if (tex_rid == RID()) {
				param_cache.erase(in_param);

				if (material_rid.is_valid()) {
					RS::get_singleton()->material_set_param(material_rid, in_param, Variant());
				}
			} else if (material_rid.is_valid()) {
				RS::get_singleton()->material_set_param(material_rid, in_param, tex_rid);
			}
		} else if (material_rid.is_valid()) {
			RS::get_singleton()->material_set_param(material_rid, in_param, in_value);
		}
	}
}

Variant ShaderMaterial::get_shader_parameter(const StringName &in_param) const {
	if (param_cache.has(in_param)) {
		return param_cache[in_param];
	} else {
		return Variant();
	}
}

void ShaderMaterial::_shader_changed() {
	notify_property_list_changed(); //update all properties
}

void ShaderMaterial::_check_material_rid() const {
	MutexLock lock(material_rid_mutex);
	if (_get_material().is_null()) {
		RID shader_rid = shader.is_valid() ? shader->get_rid() : RID();
		RID next_pass_rid;
		if (get_next_pass().is_valid()) {
			next_pass_rid = get_next_pass()->get_rid();
		}

		_set_material(RS::get_singleton()->material_create_from_shader(next_pass_rid, get_render_priority(), shader_rid));

		for (KeyValue<StringName, Variant> param : param_cache) {
			if (param.value.get_type() == Variant::OBJECT) {
				RID tex_rid = param.value;
				if (tex_rid.is_valid()) {
					RS::get_singleton()->material_set_param(_get_material(), param.key, tex_rid);
				} else {
					RS::get_singleton()->material_set_param(_get_material(), param.key, Variant());
				}
			} else {
				RS::get_singleton()->material_set_param(_get_material(), param.key, param.value);
			}
		}
	}
}

void ShaderMaterial::register_members() {
	ClassRegistry::bind_method(D_METHOD("set_shader", "shader"), &ShaderMaterial::set_shader);
	ClassRegistry::bind_method(D_METHOD("get_shader"), &ShaderMaterial::get_shader);
	ClassRegistry::bind_method(D_METHOD("set_shader_parameter", "param", "value"), &ShaderMaterial::set_shader_parameter);
	ClassRegistry::bind_method(D_METHOD("get_shader_parameter", "param"), &ShaderMaterial::get_shader_parameter);

	ADD_PROPERTY(PropertyInfo(Variant::OBJECT, "shader", PROPERTY_HINT_RESOURCE_TYPE, Shader::get_static_class_name()), "set_shader", "get_shader");
}

#ifdef TOOLS_ENABLED
void ShaderMaterial::get_argument_options(const StringName &in_function, int in_idx_arg, List<String> *out_options) const {
	const String pf = in_function;
	if (in_idx_arg == 0 && (pf == "get_shader_parameter" || pf == "set_shader_parameter")) {
		if (shader.is_valid()) {
			List<PropertyInfo> pl;
			shader->get_shader_uniform_list(&pl);
			for (const PropertyInfo &E : pl) {
				out_options->push_back(E.name.replace_first("shader_parameter/", "").quote());
			}
		}
	}
	Material::get_argument_options(in_function, in_idx_arg, out_options);
}
#endif

bool ShaderMaterial::_can_do_next_pass() const {
	return shader.is_valid() && shader->get_mode() == Shader::MODE_SPATIAL;
}

bool ShaderMaterial::_can_use_render_priority() const {
	return shader.is_valid() && shader->get_mode() == Shader::MODE_SPATIAL;
}

Shader::Mode ShaderMaterial::get_shader_mode() const {
	if (shader.is_valid()) {
		return shader->get_mode();
	} else {
		return Shader::MODE_SPATIAL;
	}
}

RID ShaderMaterial::get_rid() const {
	_check_material_rid();
	return Material::get_rid();
}

RID ShaderMaterial::get_shader_rid() const {
	if (shader.is_valid()) {
		return shader->get_rid();
	} else {
		return RID();
	}
}

ShaderMaterial::ShaderMaterial() {
	// Material RID will be empty until it is required.
}

ShaderMaterial::~ShaderMaterial() {
}

/////////////////////////////////

HashMap<BaseMaterial3D::MaterialKey, BaseMaterial3D::ShaderData, BaseMaterial3D::MaterialKey> BaseMaterial3D::shader_map;
Mutex BaseMaterial3D::shader_map_mutex;
BaseMaterial3D::ShaderNames *BaseMaterial3D::shader_names = nullptr;
Mutex BaseMaterial3D::material_mutex;
SelfList<BaseMaterial3D>::List BaseMaterial3D::dirty_materials;

void BaseMaterial3D::init_shaders() {
	shader_names = heap_new(ShaderNames);

	shader_names->albedo = "albedo";
	shader_names->specular = "specular";
	shader_names->roughness = "roughness";
	shader_names->metallic = "metallic";
	shader_names->emission = "emission";
	shader_names->emission_energy = "emission_energy";
	shader_names->normal_scale = "normal_scale";
	shader_names->rim = "rim";
	shader_names->rim_tint = "rim_tint";
	shader_names->clearcoat = "clearcoat";
	shader_names->clearcoat_roughness = "clearcoat_roughness";
	shader_names->anisotropy = "anisotropy_ratio";
	shader_names->heightmap_scale = "heightmap_scale";
	shader_names->subsurface_scattering_strength = "subsurface_scattering_strength";
	shader_names->backlight = "backlight";
	shader_names->refraction = "refraction";
	shader_names->point_size = "point_size";
	shader_names->uv1_scale = "uv1_scale";
	shader_names->uv1_offset = "uv1_offset";
	shader_names->uv2_scale = "uv2_scale";
	shader_names->uv2_offset = "uv2_offset";
	shader_names->uv1_blend_sharpness = "uv1_blend_sharpness";
	shader_names->uv2_blend_sharpness = "uv2_blend_sharpness";

	shader_names->particles_anim_h_frames = "particles_anim_h_frames";
	shader_names->particles_anim_v_frames = "particles_anim_v_frames";
	shader_names->particles_anim_loop = "particles_anim_loop";
	shader_names->heightmap_min_layers = "heightmap_min_layers";
	shader_names->heightmap_max_layers = "heightmap_max_layers";
	shader_names->heightmap_flip = "heightmap_flip";

	shader_names->grow = "grow";

	shader_names->ao_light_affect = "ao_light_affect";

	shader_names->proximity_fade_distance = "proximity_fade_distance";
	shader_names->distance_fade_min = "distance_fade_min";
	shader_names->distance_fade_max = "distance_fade_max";

	shader_names->msdf_pixel_range = "msdf_pixel_range";
	shader_names->msdf_outline_size = "msdf_outline_size";

	shader_names->metallic_texture_channel = "metallic_texture_channel";
	shader_names->ao_texture_channel = "ao_texture_channel";
	shader_names->clearcoat_texture_channel = "clearcoat_texture_channel";
	shader_names->rim_texture_channel = "rim_texture_channel";
	shader_names->heightmap_texture_channel = "heightmap_texture_channel";
	shader_names->refraction_texture_channel = "refraction_texture_channel";

	shader_names->transmittance_color = "transmittance_color";
	shader_names->transmittance_depth = "transmittance_depth";
	shader_names->transmittance_boost = "transmittance_boost";

	shader_names->texture_names[TEXTURE_ALBEDO] = "texture_albedo";
	shader_names->texture_names[TEXTURE_METALLIC] = "texture_metallic";
	shader_names->texture_names[TEXTURE_ROUGHNESS] = "texture_roughness";
	shader_names->texture_names[TEXTURE_EMISSION] = "texture_emission";
	shader_names->texture_names[TEXTURE_NORMAL] = "texture_normal";
	shader_names->texture_names[TEXTURE_BENT_NORMAL] = "texture_bent_normal";
	shader_names->texture_names[TEXTURE_RIM] = "texture_rim";
	shader_names->texture_names[TEXTURE_CLEARCOAT] = "texture_clearcoat";
	shader_names->texture_names[TEXTURE_FLOWMAP] = "texture_flowmap";
	shader_names->texture_names[TEXTURE_AMBIENT_OCCLUSION] = "texture_ambient_occlusion";
	shader_names->texture_names[TEXTURE_HEIGHTMAP] = "texture_heightmap";
	shader_names->texture_names[TEXTURE_SUBSURFACE_SCATTERING] = "texture_subsurface_scattering";
	shader_names->texture_names[TEXTURE_SUBSURFACE_TRANSMITTANCE] = "texture_subsurface_transmittance";
	shader_names->texture_names[TEXTURE_BACKLIGHT] = "texture_backlight";
	shader_names->texture_names[TEXTURE_REFRACTION] = "texture_refraction";
	shader_names->texture_names[TEXTURE_DETAIL_MASK] = "texture_detail_mask";
	shader_names->texture_names[TEXTURE_DETAIL_ALBEDO] = "texture_detail_albedo";
	shader_names->texture_names[TEXTURE_DETAIL_NORMAL] = "texture_detail_normal";
	shader_names->texture_names[TEXTURE_ORM] = "texture_orm";

	shader_names->alpha_scissor_threshold = "alpha_scissor_threshold";
	shader_names->alpha_hash_scale = "alpha_hash_scale";

	shader_names->alpha_antialiasing_edge = "alpha_antialiasing_edge";
	shader_names->albedo_texture_size = "albedo_texture_size";
	shader_names->z_clip_scale = "z_clip_scale";
	shader_names->fov_override = "fov_override";
}

HashMap<uint64_t, Ref<StandardMaterial3D>> BaseMaterial3D::materials_for_2d;

void BaseMaterial3D::finish_shaders() {
	materials_for_2d.clear();

	dirty_materials.clear();

	heap_delete(shader_names);
	shader_names = nullptr;
}

// Moves to the shader of in_key and lets go of the one held before. Returns false
// when no material has written that shader yet.
bool BaseMaterial3D::_try_share_shader(const MaterialKey &in_key) {
	MutexLock lock(shader_map_mutex);
	ShaderData *held = shader_map.getptr(current_key);
	if (held) {
		held->users--;
		if (held->users == 0) {
			shader_rid = RID();
			RS::get_singleton()->free_rid(held->shader);
			shader_map.erase(current_key);
		}
	}

	current_key = in_key;
	ShaderData *shared = shader_map.getptr(in_key);
	if (!shared) {
		return false;
	}
	shader_rid = shared->shader;
	shared->users++;
	return true;
}

// Several materials may write the same shader at once. The first one stored is
// used by all of them, and the others free theirs.
void BaseMaterial3D::_adopt_shader(const MaterialKey &in_key, RID in_shader) {
	MutexLock lock(shader_map_mutex);
	ShaderData *stored = shader_map.getptr(in_key);
	if (unlikely(stored)) {
		RS::get_singleton()->free_rid(in_shader);
	} else {
		ShaderData shader_data;
		shader_data.shader = in_shader;
		stored = &shader_map.insert(in_key, shader_data)->value;
	}
	shader_rid = stored->shader;
	stored->users++;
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
		// Made outside the lock. Tasks that make materials on the worker threads
		// can hold it, so compiling under it could deadlock.
		const String code = BaseMaterialShaderWriter(*this, orm).write();
		_adopt_shader(key, RS::get_singleton()->shader_create_from_code(code));
	}

	if (_get_material().is_valid()) {
		RS::get_singleton()->material_set_shader(_get_material(), shader_rid);
	}
}

void BaseMaterial3D::_check_material_rid() {
	MutexLock lock(material_rid_mutex);
	if (_get_material().is_null()) {
		RID next_pass_rid;
		if (get_next_pass().is_valid()) {
			next_pass_rid = get_next_pass()->get_rid();
		}

		_set_material(RS::get_singleton()->material_create_from_shader(next_pass_rid, get_render_priority(), shader_rid));

		for (KeyValue<StringName, Variant> param : pending_params) {
			RS::get_singleton()->material_set_param(_get_material(), param.key, param.value);
		}

		pending_params.clear();
	}
}

void BaseMaterial3D::flush_changes() {
	SelfList<BaseMaterial3D>::List copy;
	{
		MutexLock lock(material_mutex);
		while (SelfList<BaseMaterial3D> *E = dirty_materials.first()) {
			dirty_materials.remove(E);
			copy.add(E);
		}
	}

	while (SelfList<BaseMaterial3D> *E = copy.first()) {
		E->self()->_update_shader();
		copy.remove(E);
	}
}

void BaseMaterial3D::_queue_shader_change() {
	if (!_is_initialized()) {
		return;
	}

	MutexLock lock(material_mutex);

	if (!element.in_list()) {
		dirty_materials.add(&element);
	}
}

void BaseMaterial3D::_material_set_param(const StringName &in_name_arg, const Variant &in_value) {
	if (_get_material().is_valid()) {
		RS::get_singleton()->material_set_param(_get_material(), in_name_arg, in_value);
	} else {
		pending_params[in_name_arg] = in_value;
	}
}

void BaseMaterial3D::set_albedo(const Color &in_albedo) {
	albedo = in_albedo;
	_material_set_param(shader_names->albedo, in_albedo);
}

Color BaseMaterial3D::get_albedo() const {
	return albedo;
}

void BaseMaterial3D::set_specular(float in_specular) {
	specular = in_specular;
	_material_set_param(shader_names->specular, in_specular);
}

float BaseMaterial3D::get_specular() const {
	return specular;
}

void BaseMaterial3D::set_roughness(float in_roughness) {
	roughness = in_roughness;
	_material_set_param(shader_names->roughness, in_roughness);
}

float BaseMaterial3D::get_roughness() const {
	return roughness;
}

void BaseMaterial3D::set_metallic(float in_metallic) {
	metallic = in_metallic;
	_material_set_param(shader_names->metallic, in_metallic);
}

float BaseMaterial3D::get_metallic() const {
	return metallic;
}

void BaseMaterial3D::set_emission(const Color &in_emission) {
	emission = in_emission;
	_material_set_param(shader_names->emission, in_emission);
}

Color BaseMaterial3D::get_emission() const {
	return emission;
}

void BaseMaterial3D::set_emission_energy_multiplier(float in_emission_energy_multiplier) {
	emission_energy_multiplier = in_emission_energy_multiplier;

	if (GET_PROJECT_SETTING_CACHED(bool, "rendering/lights_and_shadows/use_physical_light_units")) {
		_material_set_param(shader_names->emission_energy, in_emission_energy_multiplier * emission_intensity);
	} else {
		_material_set_param(shader_names->emission_energy, in_emission_energy_multiplier);
	}
}

float BaseMaterial3D::get_emission_energy_multiplier() const {
	return emission_energy_multiplier;
}

void BaseMaterial3D::set_emission_intensity(float in_emission_intensity) {
	RETURN_IF_EDITOR_MSG(!GET_PROJECT_SETTING_CACHED(bool, "rendering/lights_and_shadows/use_physical_light_units"), "Cannot set material emission intensity when Physical Light Units disabled.");
	emission_intensity = in_emission_intensity;
	_material_set_param(shader_names->emission_energy, emission_energy_multiplier * emission_intensity);
}

float BaseMaterial3D::get_emission_intensity() const {
	return emission_intensity;
}

void BaseMaterial3D::set_normal_scale(float in_normal_scale) {
	normal_scale = in_normal_scale;
	_material_set_param(shader_names->normal_scale, in_normal_scale);
}

float BaseMaterial3D::get_normal_scale() const {
	return normal_scale;
}

void BaseMaterial3D::set_rim(float in_rim) {
	rim = in_rim;
	_material_set_param(shader_names->rim, in_rim);
}

float BaseMaterial3D::get_rim() const {
	return rim;
}

void BaseMaterial3D::set_rim_tint(float in_rim_tint) {
	rim_tint = in_rim_tint;
	_material_set_param(shader_names->rim_tint, in_rim_tint);
}

float BaseMaterial3D::get_rim_tint() const {
	return rim_tint;
}

void BaseMaterial3D::set_ao_light_affect(float in_ao_light_affect) {
	ao_light_affect = in_ao_light_affect;
	_material_set_param(shader_names->ao_light_affect, in_ao_light_affect);
}

float BaseMaterial3D::get_ao_light_affect() const {
	return ao_light_affect;
}

void BaseMaterial3D::set_clearcoat(float in_clearcoat) {
	clearcoat = in_clearcoat;
	_material_set_param(shader_names->clearcoat, in_clearcoat);
}

float BaseMaterial3D::get_clearcoat() const {
	return clearcoat;
}

void BaseMaterial3D::set_clearcoat_roughness(float in_clearcoat_roughness) {
	clearcoat_roughness = in_clearcoat_roughness;
	_material_set_param(shader_names->clearcoat_roughness, in_clearcoat_roughness);
}

float BaseMaterial3D::get_clearcoat_roughness() const {
	return clearcoat_roughness;
}

void BaseMaterial3D::set_anisotropy(float in_anisotropy) {
	anisotropy = in_anisotropy;
	_material_set_param(shader_names->anisotropy, in_anisotropy);
}

float BaseMaterial3D::get_anisotropy() const {
	return anisotropy;
}

void BaseMaterial3D::set_heightmap_scale(float in_heightmap_scale) {
	heightmap_scale = in_heightmap_scale;
	_material_set_param(shader_names->heightmap_scale, in_heightmap_scale);
}

float BaseMaterial3D::get_heightmap_scale() const {
	return heightmap_scale;
}

void BaseMaterial3D::set_subsurface_scattering_strength(float in_subsurface_scattering_strength) {
	subsurface_scattering_strength = in_subsurface_scattering_strength;
	_material_set_param(shader_names->subsurface_scattering_strength, subsurface_scattering_strength);
}

float BaseMaterial3D::get_subsurface_scattering_strength() const {
	return subsurface_scattering_strength;
}

void BaseMaterial3D::set_transmittance_color(const Color &in_color) {
	transmittance_color = in_color;
	_material_set_param(shader_names->transmittance_color, in_color);
}

Color BaseMaterial3D::get_transmittance_color() const {
	return transmittance_color;
}

void BaseMaterial3D::set_transmittance_depth(float in_depth) {
	transmittance_depth = in_depth;
	_material_set_param(shader_names->transmittance_depth, in_depth);
}

float BaseMaterial3D::get_transmittance_depth() const {
	return transmittance_depth;
}

void BaseMaterial3D::set_transmittance_boost(float in_boost) {
	transmittance_boost = in_boost;
	_material_set_param(shader_names->transmittance_boost, in_boost);
}

float BaseMaterial3D::get_transmittance_boost() const {
	return transmittance_boost;
}

void BaseMaterial3D::set_backlight(const Color &in_backlight) {
	backlight = in_backlight;
	_material_set_param(shader_names->backlight, backlight);
}

Color BaseMaterial3D::get_backlight() const {
	return backlight;
}

void BaseMaterial3D::set_refraction(float in_refraction) {
	refraction = in_refraction;
	_material_set_param(shader_names->refraction, refraction);
}

float BaseMaterial3D::get_refraction() const {
	return refraction;
}

void BaseMaterial3D::set_detail_uv(DetailUV in_detail_uv) {
	if (detail_uv == in_detail_uv) {
		return;
	}

	detail_uv = in_detail_uv;
	_queue_shader_change();
}

BaseMaterial3D::DetailUV BaseMaterial3D::get_detail_uv() const {
	return detail_uv;
}

void BaseMaterial3D::set_blend_mode(BlendMode in_mode) {
	if (blend_mode == in_mode) {
		return;
	}

	blend_mode = in_mode;
	_queue_shader_change();
}

BaseMaterial3D::BlendMode BaseMaterial3D::get_blend_mode() const {
	return blend_mode;
}

void BaseMaterial3D::set_detail_blend_mode(BlendMode in_mode) {
	detail_blend_mode = in_mode;
	_queue_shader_change();
}

BaseMaterial3D::BlendMode BaseMaterial3D::get_detail_blend_mode() const {
	return detail_blend_mode;
}

void BaseMaterial3D::set_transparency(Transparency in_transparency) {
	if (transparency == in_transparency) {
		return;
	}

	transparency = in_transparency;
	_queue_shader_change();
	notify_property_list_changed();
}

BaseMaterial3D::Transparency BaseMaterial3D::get_transparency() const {
	return transparency;
}

void BaseMaterial3D::set_alpha_antialiasing(AlphaAntiAliasing in_alpha_aa) {
	if (alpha_antialiasing_mode == in_alpha_aa) {
		return;
	}

	alpha_antialiasing_mode = in_alpha_aa;
	_queue_shader_change();
	notify_property_list_changed();
}

BaseMaterial3D::AlphaAntiAliasing BaseMaterial3D::get_alpha_antialiasing() const {
	return alpha_antialiasing_mode;
}

void BaseMaterial3D::set_shading_mode(ShadingMode in_shading_mode) {
	if (shading_mode == in_shading_mode) {
		return;
	}

	shading_mode = in_shading_mode;
	_queue_shader_change();
	notify_property_list_changed();
}

BaseMaterial3D::ShadingMode BaseMaterial3D::get_shading_mode() const {
	return shading_mode;
}

void BaseMaterial3D::set_depth_draw_mode(DepthDrawMode in_mode) {
	if (depth_draw_mode == in_mode) {
		return;
	}

	depth_draw_mode = in_mode;
	_queue_shader_change();
}

BaseMaterial3D::DepthDrawMode BaseMaterial3D::get_depth_draw_mode() const {
	return depth_draw_mode;
}

void BaseMaterial3D::set_depth_test(DepthTest in_func_arg) {
	if (depth_test == in_func_arg) {
		return;
	}

	depth_test = in_func_arg;
	_queue_shader_change();
}

BaseMaterial3D::DepthTest BaseMaterial3D::get_depth_test() const {
	return depth_test;
}

void BaseMaterial3D::set_cull_mode(CullMode in_mode) {
	if (cull_mode == in_mode) {
		return;
	}

	cull_mode = in_mode;
	_queue_shader_change();
}

BaseMaterial3D::CullMode BaseMaterial3D::get_cull_mode() const {
	return cull_mode;
}

void BaseMaterial3D::set_diffuse_mode(DiffuseMode in_mode) {
	if (diffuse_mode == in_mode) {
		return;
	}

	diffuse_mode = in_mode;
	_queue_shader_change();
}

BaseMaterial3D::DiffuseMode BaseMaterial3D::get_diffuse_mode() const {
	return diffuse_mode;
}

void BaseMaterial3D::set_specular_mode(SpecularMode in_mode) {
	if (specular_mode == in_mode) {
		return;
	}

	specular_mode = in_mode;
	_queue_shader_change();
}

BaseMaterial3D::SpecularMode BaseMaterial3D::get_specular_mode() const {
	return specular_mode;
}

void BaseMaterial3D::set_flag(Flags p_flag, bool in_enabled) {
	RETURN_IF_BAD_INDEX(p_flag, FLAG_MAX);

	if (flags[p_flag] == in_enabled) {
		return;
	}

	flags[p_flag] = in_enabled;

	if (
			p_flag == FLAG_USE_SHADOW_TO_OPACITY ||
			p_flag == FLAG_USE_TEXTURE_REPEAT ||
			p_flag == FLAG_SUBSURFACE_MODE_SKIN ||
			p_flag == FLAG_USE_POINT_SIZE ||
			p_flag == FLAG_UV1_USE_TRIPLANAR ||
			p_flag == FLAG_UV2_USE_TRIPLANAR ||
			p_flag == FLAG_USE_Z_CLIP_SCALE ||
			p_flag == FLAG_USE_FOV_OVERRIDE ||
			p_flag == FLAG_DISABLE_DEPTH_TEST) {
		notify_property_list_changed();
	}

	if (p_flag == FLAG_PARTICLE_TRAILS_MODE) {
		update_configuration_warning();
	}

	_queue_shader_change();
}

bool BaseMaterial3D::get_flag(Flags p_flag) const {
	RETURN_VALUE_IF_BAD_INDEX(p_flag, FLAG_MAX, false);
	return flags[p_flag];
}

void BaseMaterial3D::set_feature(Feature in_feature, bool in_enabled) {
	RETURN_IF_BAD_INDEX(in_feature, FEATURE_MAX);
	if (features[in_feature] == in_enabled) {
		return;
	}

	features[in_feature] = in_enabled;
	_queue_shader_change();
}

bool BaseMaterial3D::get_feature(Feature in_feature) const {
	RETURN_VALUE_IF_BAD_INDEX(in_feature, FEATURE_MAX, false);
	return features[in_feature];
}

void BaseMaterial3D::set_texture(TextureParam in_param, const Ref<Texture2D> &in_texture) {
	RETURN_IF_BAD_INDEX(in_param, TEXTURE_MAX);

	textures[in_param] = in_texture;
	Variant rid = in_texture.is_valid() ? Variant(in_texture->get_rid()) : Variant();
	_material_set_param(shader_names->texture_names[in_param], rid);

	if (in_texture.is_valid() && in_param == TEXTURE_ALBEDO) {
		_material_set_param(shader_names->albedo_texture_size, Vector2i(in_texture->get_width(), in_texture->get_height()));
	}

	notify_property_list_changed();
	_queue_shader_change();
}

Ref<Texture2D> BaseMaterial3D::get_texture(TextureParam in_param) const {
	RETURN_VALUE_IF_BAD_INDEX(in_param, TEXTURE_MAX, Ref<Texture2D>());
	return textures[in_param];
}

Ref<Texture2D> BaseMaterial3D::get_texture_by_name(const StringName &in_name_arg) const {
	for (int i = 0; i < (int)BaseMaterial3D::TEXTURE_MAX; i++) {
		TextureParam param = TextureParam(i);
		if (in_name_arg == shader_names->texture_names[param]) {
			return textures[param];
		}
	}
	return Ref<Texture2D>();
}

void BaseMaterial3D::set_texture_filter(TextureFilter in_filter) {
	texture_filter = in_filter;
	_queue_shader_change();
}

BaseMaterial3D::TextureFilter BaseMaterial3D::get_texture_filter() const {
	return texture_filter;
}

void BaseMaterial3D::_validate_property(PropertyInfo &in_property) const {
	if (in_property.name == "emission_intensity" && !GET_PROJECT_SETTING_CACHED(bool, "rendering/lights_and_shadows/use_physical_light_units")) {
		in_property.usage = PROPERTY_USAGE_NONE;
	}

	if (Engine::get_singleton()->is_editor_hint()) {
		if (in_property.name == "billboard_keep_scale" && billboard_mode == BILLBOARD_DISABLED) {
			in_property.usage = PROPERTY_USAGE_NO_EDITOR;
		}

		if (in_property.name == "grow_amount" && !grow_enabled) {
			in_property.usage = PROPERTY_USAGE_NO_EDITOR;
		}

		if (in_property.name == "point_size" && !flags[FLAG_USE_POINT_SIZE]) {
			in_property.usage = PROPERTY_USAGE_NO_EDITOR;
		}

		if (in_property.name == "proximity_fade_distance" && !proximity_fade_enabled) {
			in_property.usage = PROPERTY_USAGE_NO_EDITOR;
		}

		if (in_property.name == "msdf_pixel_range" && !flags[FLAG_ALBEDO_TEXTURE_MSDF]) {
			in_property.usage = PROPERTY_USAGE_NO_EDITOR;
		}

		if (in_property.name == "msdf_outline_size" && !flags[FLAG_ALBEDO_TEXTURE_MSDF]) {
			in_property.usage = PROPERTY_USAGE_NO_EDITOR;
		}

		if ((in_property.name == "distance_fade_max_distance" || in_property.name == "distance_fade_min_distance") && distance_fade == DISTANCE_FADE_DISABLED) {
			in_property.usage = PROPERTY_USAGE_NO_EDITOR;
		}

		if ((in_property.name == "uv1_triplanar_sharpness" || in_property.name == "uv1_world_triplanar") && !flags[FLAG_UV1_USE_TRIPLANAR]) {
			in_property.usage = PROPERTY_USAGE_NO_EDITOR;
		}

		if ((in_property.name == "uv2_triplanar_sharpness" || in_property.name == "uv2_world_triplanar") && !flags[FLAG_UV2_USE_TRIPLANAR]) {
			in_property.usage = PROPERTY_USAGE_NO_EDITOR;
		}

		if (in_property.name == "z_clip_scale" && !flags[FLAG_USE_Z_CLIP_SCALE]) {
			in_property.usage = PROPERTY_USAGE_NO_EDITOR;
		}

		if (in_property.name == "fov_override" && !flags[FLAG_USE_FOV_OVERRIDE]) {
			in_property.usage = PROPERTY_USAGE_NO_EDITOR;
		}
	}

	// you can only enable anti-aliasing (in materials) on alpha scissor and alpha hash
	const bool can_select_aa = (transparency == TRANSPARENCY_ALPHA_SCISSOR || transparency == TRANSPARENCY_ALPHA_HASH);
	// alpha anti aliasiasing is only enabled when you can select aa
	const bool alpha_aa_enabled = (alpha_antialiasing_mode != ALPHA_ANTIALIASING_OFF) && can_select_aa;

	// alpha scissor slider isn't needed when alpha antialiasing is enabled
	if (in_property.name == "alpha_scissor_threshold" && transparency != TRANSPARENCY_ALPHA_SCISSOR) {
		in_property.usage = PROPERTY_USAGE_NONE;
	}

	// alpha hash scale slider is only needed if transparency is alpha hash
	if (in_property.name == "alpha_hash_scale" && transparency != TRANSPARENCY_ALPHA_HASH) {
		in_property.usage = PROPERTY_USAGE_NONE;
	}

	if (in_property.name == "alpha_antialiasing_mode" && !can_select_aa) {
		in_property.usage = PROPERTY_USAGE_NONE;
	}

	// we can't choose an antialiasing mode if alpha isn't possible
	if (in_property.name == "alpha_antialiasing_edge" && !alpha_aa_enabled) {
		in_property.usage = PROPERTY_USAGE_NONE;
	}

	if (in_property.name == "blend_mode" && alpha_aa_enabled) {
		in_property.usage = PROPERTY_USAGE_NONE;
	}

	if ((in_property.name == "heightmap_min_layers" || in_property.name == "heightmap_max_layers") && !deep_parallax) {
		in_property.usage = PROPERTY_USAGE_NONE;
	}

	if (Engine::get_singleton()->is_editor_hint()) {
		if (in_property.name == "depth_test" && flags[FLAG_DISABLE_DEPTH_TEST]) {
			in_property.usage = PROPERTY_USAGE_NO_EDITOR;
		}

		if (in_property.name == "stencil_reference" && stencil_mode == STENCIL_MODE_DISABLED) {
			in_property.usage = PROPERTY_USAGE_NO_EDITOR;
		}

		if ((in_property.name == "stencil_flags" || in_property.name == "stencil_compare") && stencil_mode != STENCIL_MODE_CUSTOM) {
			in_property.usage = PROPERTY_USAGE_NO_EDITOR;
		}

		if (in_property.name == "stencil_color" && stencil_mode != STENCIL_MODE_OUTLINE && stencil_mode != STENCIL_MODE_XRAY) {
			in_property.usage = PROPERTY_USAGE_NO_EDITOR;
		}

		if (in_property.name == "stencil_outline_thickness" && stencil_mode != STENCIL_MODE_OUTLINE) {
			in_property.usage = PROPERTY_USAGE_NO_EDITOR;
		}
	}

	if (flags[FLAG_SUBSURFACE_MODE_SKIN] && (in_property.name == "subsurf_scatter_transmittance_color" || in_property.name == "subsurf_scatter_transmittance_texture")) {
		in_property.usage = PROPERTY_USAGE_NONE;
	}

	if (orm) {
		if (in_property.name == "shading_mode") {
			// Vertex not supported in ORM mode, since no individual roughness.
			in_property.hint_string = "Unshaded,Per-Pixel";
		}
		if (in_property.name.begins_with("roughness") || in_property.name.begins_with("metallic") || in_property.name.begins_with("ao_texture")) {
			in_property.usage = PROPERTY_USAGE_NONE;
		}

	} else {
		if (in_property.name == "orm_texture") {
			in_property.usage = PROPERTY_USAGE_NONE;
		}
	}

	if (shading_mode != SHADING_MODE_PER_PIXEL) {
		if (shading_mode != SHADING_MODE_PER_VERTEX) {
			//these may still work per vertex
			if (in_property.name.begins_with("ao")) {
				in_property.usage = PROPERTY_USAGE_NONE;
			}
			if (in_property.name.begins_with("emission")) {
				in_property.usage = PROPERTY_USAGE_NONE;
			}

			if (in_property.name.begins_with("metallic")) {
				in_property.usage = PROPERTY_USAGE_NONE;
			}
			if (in_property.name.begins_with("rim")) {
				in_property.usage = PROPERTY_USAGE_NONE;
			}

			if (in_property.name.begins_with("roughness")) {
				in_property.usage = PROPERTY_USAGE_NONE;
			}

			if (in_property.name.begins_with("subsurf_scatter")) {
				in_property.usage = PROPERTY_USAGE_NONE;
			}
		}

		//these definitely only need per pixel
		if (in_property.name.begins_with("anisotropy")) {
			in_property.usage = PROPERTY_USAGE_NONE;
		}

		if (in_property.name.begins_with("clearcoat")) {
			in_property.usage = PROPERTY_USAGE_NONE;
		}

		if (in_property.name.begins_with("normal")) {
			in_property.usage = PROPERTY_USAGE_NONE;
		}

		if (in_property.name.begins_with("bent_normal")) {
			in_property.usage = PROPERTY_USAGE_NONE;
		}

		if (in_property.name.begins_with("backlight")) {
			in_property.usage = PROPERTY_USAGE_NONE;
		}

		if (in_property.name.begins_with("transmittance")) {
			in_property.usage = PROPERTY_USAGE_NONE;
		}
	}
}

void BaseMaterial3D::set_point_size(float in_point_size) {
	point_size = in_point_size;
	_material_set_param(shader_names->point_size, in_point_size);
}

float BaseMaterial3D::get_point_size() const {
	return point_size;
}

void BaseMaterial3D::set_uv1_scale(const Vector3 &in_scale) {
	uv1_scale = in_scale;
	_material_set_param(shader_names->uv1_scale, in_scale);
}

Vector3 BaseMaterial3D::get_uv1_scale() const {
	return uv1_scale;
}

void BaseMaterial3D::set_uv1_offset(const Vector3 &in_offset_arg) {
	uv1_offset = in_offset_arg;
	_material_set_param(shader_names->uv1_offset, in_offset_arg);
}

Vector3 BaseMaterial3D::get_uv1_offset() const {
	return uv1_offset;
}

void BaseMaterial3D::set_uv1_triplanar_blend_sharpness(float in_sharpness) {
	// Negative values or values higher than 150 can result in NaNs, leading to broken rendering.
	uv1_triplanar_sharpness = CLAMP(in_sharpness, 0.0, 150.0);
	_material_set_param(shader_names->uv1_blend_sharpness, uv1_triplanar_sharpness);
}

float BaseMaterial3D::get_uv1_triplanar_blend_sharpness() const {
	return uv1_triplanar_sharpness;
}

void BaseMaterial3D::set_uv2_scale(const Vector3 &in_scale) {
	uv2_scale = in_scale;
	_material_set_param(shader_names->uv2_scale, in_scale);
}

Vector3 BaseMaterial3D::get_uv2_scale() const {
	return uv2_scale;
}

void BaseMaterial3D::set_uv2_offset(const Vector3 &in_offset_arg) {
	uv2_offset = in_offset_arg;
	_material_set_param(shader_names->uv2_offset, in_offset_arg);
}

Vector3 BaseMaterial3D::get_uv2_offset() const {
	return uv2_offset;
}

void BaseMaterial3D::set_uv2_triplanar_blend_sharpness(float in_sharpness) {
	// Negative values or values higher than 150 can result in NaNs, leading to broken rendering.
	uv2_triplanar_sharpness = CLAMP(in_sharpness, 0.0, 150.0);
	_material_set_param(shader_names->uv2_blend_sharpness, uv2_triplanar_sharpness);
}

float BaseMaterial3D::get_uv2_triplanar_blend_sharpness() const {
	return uv2_triplanar_sharpness;
}

void BaseMaterial3D::set_billboard_mode(BillboardMode in_mode) {
	billboard_mode = in_mode;
	_queue_shader_change();
	notify_property_list_changed();
}

BaseMaterial3D::BillboardMode BaseMaterial3D::get_billboard_mode() const {
	return billboard_mode;
}

void BaseMaterial3D::set_particles_anim_h_frames(int in_frames) {
	particles_anim_h_frames = in_frames;
	_material_set_param(shader_names->particles_anim_h_frames, in_frames);
}

int BaseMaterial3D::get_particles_anim_h_frames() const {
	return particles_anim_h_frames;
}

void BaseMaterial3D::set_particles_anim_v_frames(int in_frames) {
	particles_anim_v_frames = in_frames;
	_material_set_param(shader_names->particles_anim_v_frames, in_frames);
}

int BaseMaterial3D::get_particles_anim_v_frames() const {
	return particles_anim_v_frames;
}

void BaseMaterial3D::set_particles_anim_loop(bool in_loop) {
	particles_anim_loop = in_loop;
	_material_set_param(shader_names->particles_anim_loop, particles_anim_loop);
}

bool BaseMaterial3D::get_particles_anim_loop() const {
	return particles_anim_loop;
}

void BaseMaterial3D::set_heightmap_deep_parallax(bool in_enable) {
	deep_parallax = in_enable;
	_queue_shader_change();
	notify_property_list_changed();
}

bool BaseMaterial3D::is_heightmap_deep_parallax_enabled() const {
	return deep_parallax;
}

void BaseMaterial3D::set_heightmap_deep_parallax_min_layers(int in_layer) {
	deep_parallax_min_layers = in_layer;
	_material_set_param(shader_names->heightmap_min_layers, in_layer);
}

int BaseMaterial3D::get_heightmap_deep_parallax_min_layers() const {
	return deep_parallax_min_layers;
}

void BaseMaterial3D::set_heightmap_deep_parallax_max_layers(int in_layer) {
	deep_parallax_max_layers = in_layer;
	_material_set_param(shader_names->heightmap_max_layers, in_layer);
}

int BaseMaterial3D::get_heightmap_deep_parallax_max_layers() const {
	return deep_parallax_max_layers;
}

void BaseMaterial3D::set_heightmap_deep_parallax_flip_tangent(bool in_flip) {
	heightmap_parallax_flip_tangent = in_flip;
	_material_set_param(shader_names->heightmap_flip, Vector2(heightmap_parallax_flip_tangent ? -1 : 1, heightmap_parallax_flip_binormal ? -1 : 1));
}

bool BaseMaterial3D::get_heightmap_deep_parallax_flip_tangent() const {
	return heightmap_parallax_flip_tangent;
}

void BaseMaterial3D::set_heightmap_deep_parallax_flip_binormal(bool in_flip) {
	heightmap_parallax_flip_binormal = in_flip;
	_material_set_param(shader_names->heightmap_flip, Vector2(heightmap_parallax_flip_tangent ? -1 : 1, heightmap_parallax_flip_binormal ? -1 : 1));
}

bool BaseMaterial3D::get_heightmap_deep_parallax_flip_binormal() const {
	return heightmap_parallax_flip_binormal;
}

void BaseMaterial3D::set_grow_enabled(bool in_enable) {
	grow_enabled = in_enable;
	_queue_shader_change();
	notify_property_list_changed();
}

bool BaseMaterial3D::is_grow_enabled() const {
	return grow_enabled;
}

void BaseMaterial3D::set_alpha_scissor_threshold(float in_threshold) {
	alpha_scissor_threshold = in_threshold;
	_material_set_param(shader_names->alpha_scissor_threshold, in_threshold);
}

float BaseMaterial3D::get_alpha_scissor_threshold() const {
	return alpha_scissor_threshold;
}

void BaseMaterial3D::set_alpha_hash_scale(float in_scale) {
	alpha_hash_scale = in_scale;
	_material_set_param(shader_names->alpha_hash_scale, in_scale);
}

float BaseMaterial3D::get_alpha_hash_scale() const {
	return alpha_hash_scale;
}

void BaseMaterial3D::set_alpha_antialiasing_edge(float in_edge) {
	alpha_antialiasing_edge = in_edge;
	_material_set_param(shader_names->alpha_antialiasing_edge, in_edge);
}

float BaseMaterial3D::get_alpha_antialiasing_edge() const {
	return alpha_antialiasing_edge;
}

void BaseMaterial3D::set_grow(float in_grow) {
	grow = in_grow;
	_material_set_param(shader_names->grow, in_grow);
}

float BaseMaterial3D::get_grow() const {
	return grow;
}

static Vector4 _get_texture_mask(BaseMaterial3D::TextureChannel in_channel) {
	static const Vector4 masks[5] = {
		Vector4(1, 0, 0, 0),
		Vector4(0, 1, 0, 0),
		Vector4(0, 0, 1, 0),
		Vector4(0, 0, 0, 1),
		Vector4(0.3333333, 0.3333333, 0.3333333, 0),
	};

	return masks[in_channel];
}

void BaseMaterial3D::set_metallic_texture_channel(TextureChannel in_channel) {
	RETURN_IF_BAD_INDEX(in_channel, 5);
	metallic_texture_channel = in_channel;
	_material_set_param(shader_names->metallic_texture_channel, _get_texture_mask(in_channel));
}

BaseMaterial3D::TextureChannel BaseMaterial3D::get_metallic_texture_channel() const {
	return metallic_texture_channel;
}

void BaseMaterial3D::set_roughness_texture_channel(TextureChannel in_channel) {
	RETURN_IF_BAD_INDEX(in_channel, 5);
	roughness_texture_channel = in_channel;
	_queue_shader_change();
}

BaseMaterial3D::TextureChannel BaseMaterial3D::get_roughness_texture_channel() const {
	return roughness_texture_channel;
}

void BaseMaterial3D::set_ao_texture_channel(TextureChannel in_channel) {
	RETURN_IF_BAD_INDEX(in_channel, 5);
	ao_texture_channel = in_channel;
	_material_set_param(shader_names->ao_texture_channel, _get_texture_mask(in_channel));
}

BaseMaterial3D::TextureChannel BaseMaterial3D::get_ao_texture_channel() const {
	return ao_texture_channel;
}

void BaseMaterial3D::set_refraction_texture_channel(TextureChannel in_channel) {
	RETURN_IF_BAD_INDEX(in_channel, 5);
	refraction_texture_channel = in_channel;
	_material_set_param(shader_names->refraction_texture_channel, _get_texture_mask(in_channel));
}

BaseMaterial3D::TextureChannel BaseMaterial3D::get_refraction_texture_channel() const {
	return refraction_texture_channel;
}

void BaseMaterial3D::set_z_clip_scale(float in_z_clip_scale) {
	z_clip_scale = in_z_clip_scale;
	_material_set_param(shader_names->z_clip_scale, in_z_clip_scale);
}

float BaseMaterial3D::get_z_clip_scale() const {
	return z_clip_scale;
}

void BaseMaterial3D::set_fov_override(float in_fov_override) {
	fov_override = in_fov_override;
	_material_set_param(shader_names->fov_override, in_fov_override);
}

float BaseMaterial3D::get_fov_override() const {
	return fov_override;
}

Ref<Material> BaseMaterial3D::get_material_for_2d(bool in_shaded, Transparency in_transparency, bool in_double_sided, bool in_billboard, bool in_billboard_y, bool in_msdf, bool in_no_depth, bool in_fixed_size, TextureFilter in_filter, AlphaAntiAliasing in_alpha_antialiasing_mode, bool in_texture_repeat, RID *out_shader_rid) {
	uint64_t key = 0;
	key |= ((int8_t)in_shaded & 0x01) << 0;
	key |= ((int8_t)in_transparency & 0x07) << 1; // Bits 1-3.
	key |= ((int8_t)in_double_sided & 0x01) << 4;
	key |= ((int8_t)in_billboard & 0x01) << 5;
	key |= ((int8_t)in_billboard_y & 0x01) << 6;
	key |= ((int8_t)in_msdf & 0x01) << 7;
	key |= ((int8_t)in_no_depth & 0x01) << 8;
	key |= ((int8_t)in_fixed_size & 0x01) << 9;
	key |= ((int8_t)in_filter & 0x07) << 10; // Bits 10-12.
	key |= ((int8_t)in_alpha_antialiasing_mode & 0x07) << 13; // Bits 13-15.
	key |= ((int8_t)in_texture_repeat & 0x01) << 16;

	if (materials_for_2d.has(key)) {
		if (out_shader_rid) {
			*out_shader_rid = materials_for_2d[key]->get_shader_rid();
		}
		return materials_for_2d[key];
	}

	Ref<StandardMaterial3D> material;
	material.instantiate();

	material->set_shading_mode(in_shaded ? SHADING_MODE_PER_PIXEL : SHADING_MODE_UNSHADED);
	material->set_transparency(in_transparency);
	material->set_cull_mode(in_double_sided ? CULL_DISABLED : CULL_BACK);
	material->set_flag(FLAG_SRGB_VERTEX_COLOR, true);
	material->set_flag(FLAG_ALBEDO_FROM_VERTEX_COLOR, true);
	material->set_flag(FLAG_ALBEDO_TEXTURE_MSDF, in_msdf);
	material->set_flag(FLAG_DISABLE_DEPTH_TEST, in_no_depth);
	material->set_flag(FLAG_FIXED_SIZE, in_fixed_size);
	material->set_flag(FLAG_USE_TEXTURE_REPEAT, in_texture_repeat);
	material->set_alpha_antialiasing(in_alpha_antialiasing_mode);
	material->set_texture_filter(in_filter);
	if (in_billboard || in_billboard_y) {
		material->set_flag(FLAG_BILLBOARD_KEEP_SCALE, true);
		material->set_billboard_mode(in_billboard_y ? BILLBOARD_FIXED_Y : BILLBOARD_ENABLED);
	}

	materials_for_2d[key] = material;

	if (out_shader_rid) {
		*out_shader_rid = materials_for_2d[key]->get_shader_rid();
	}

	return materials_for_2d[key];
}

void BaseMaterial3D::set_on_top_of_alpha() {
	set_transparency(TRANSPARENCY_DISABLED);
	set_render_priority(RENDER_PRIORITY_MAX);
	set_flag(FLAG_DISABLE_DEPTH_TEST, true);
}

void BaseMaterial3D::set_proximity_fade_enabled(bool in_enable) {
	proximity_fade_enabled = in_enable;
	_queue_shader_change();
	notify_property_list_changed();
}

bool BaseMaterial3D::is_proximity_fade_enabled() const {
	return proximity_fade_enabled;
}

void BaseMaterial3D::set_proximity_fade_distance(float in_distance) {
	proximity_fade_distance = MAX(in_distance, 0.01);
	_material_set_param(shader_names->proximity_fade_distance, proximity_fade_distance);
}

float BaseMaterial3D::get_proximity_fade_distance() const {
	return proximity_fade_distance;
}

void BaseMaterial3D::set_msdf_pixel_range(float in_range_arg) {
	msdf_pixel_range = in_range_arg;
	_material_set_param(shader_names->msdf_pixel_range, in_range_arg);
}

float BaseMaterial3D::get_msdf_pixel_range() const {
	return msdf_pixel_range;
}

void BaseMaterial3D::set_msdf_outline_size(float in_size_arg) {
	msdf_outline_size = in_size_arg;
	_material_set_param(shader_names->msdf_outline_size, in_size_arg);
}

float BaseMaterial3D::get_msdf_outline_size() const {
	return msdf_outline_size;
}

void BaseMaterial3D::set_distance_fade(DistanceFadeMode in_mode) {
	distance_fade = in_mode;
	_queue_shader_change();
	notify_property_list_changed();
}

BaseMaterial3D::DistanceFadeMode BaseMaterial3D::get_distance_fade() const {
	return distance_fade;
}

void BaseMaterial3D::set_distance_fade_max_distance(float in_distance) {
	distance_fade_max_distance = in_distance;
	_material_set_param(shader_names->distance_fade_max, distance_fade_max_distance);
}

float BaseMaterial3D::get_distance_fade_max_distance() const {
	return distance_fade_max_distance;
}

void BaseMaterial3D::set_distance_fade_min_distance(float in_distance) {
	distance_fade_min_distance = in_distance;
	_material_set_param(shader_names->distance_fade_min, distance_fade_min_distance);
}

float BaseMaterial3D::get_distance_fade_min_distance() const {
	return distance_fade_min_distance;
}

void BaseMaterial3D::set_emission_operator(EmissionOperator in_op) {
	if (emission_op == in_op) {
		return;
	}
	emission_op = in_op;
	_queue_shader_change();
}

BaseMaterial3D::EmissionOperator BaseMaterial3D::get_emission_operator() const {
	return emission_op;
}

RID BaseMaterial3D::get_rid() const {
	const_cast<BaseMaterial3D *>(this)->_update_shader();
	const_cast<BaseMaterial3D *>(this)->_check_material_rid();
	return _get_material();
}

void BaseMaterial3D::_prepare_stencil_effect() {
	const Ref<Material> current_next_pass = get_next_pass();

	if (stencil_mode == STENCIL_MODE_DISABLED || stencil_mode == STENCIL_MODE_CUSTOM) {
		if (current_next_pass.is_valid() && current_next_pass->has_meta("_stencil_owned")) {
			set_next_pass(current_next_pass->get_next_pass());
		}
		return;
	}

	Ref<BaseMaterial3D> stencil_next_pass;

	if (current_next_pass.is_null() || !current_next_pass->has_meta("_stencil_owned")) {
		stencil_next_pass = Ref<BaseMaterial3D>(heap_new(StandardMaterial3D));
		stencil_next_pass->set_meta("_stencil_owned", true);
		stencil_next_pass->set_next_pass(current_next_pass);
		set_next_pass(stencil_next_pass);
	} else {
		stencil_next_pass = current_next_pass;
	}

	switch (stencil_mode) {
		case STENCIL_MODE_DISABLED:
			break;
		case STENCIL_MODE_OUTLINE:
			set_stencil_flags(STENCIL_FLAG_WRITE);
			set_stencil_compare(STENCIL_COMPARE_ALWAYS);
			stencil_next_pass->set_render_priority(get_render_priority() + 1);
			stencil_next_pass->set_shading_mode(SHADING_MODE_UNSHADED);
			stencil_next_pass->set_transparency(TRANSPARENCY_ALPHA);
			stencil_next_pass->set_flag(FLAG_DISABLE_DEPTH_TEST, false);
			stencil_next_pass->set_grow_enabled(true);
			stencil_next_pass->set_grow(stencil_effect_outline_thickness);
			stencil_next_pass->set_albedo(stencil_effect_color);
			stencil_next_pass->set_stencil_mode(STENCIL_MODE_CUSTOM);
			stencil_next_pass->set_stencil_flags(STENCIL_FLAG_READ);
			stencil_next_pass->set_stencil_compare(STENCIL_COMPARE_NOT_EQUAL);
			stencil_next_pass->set_stencil_reference(stencil_reference);
			break;
		case STENCIL_MODE_XRAY:
			set_stencil_flags(STENCIL_FLAG_WRITE);
			set_stencil_compare(STENCIL_COMPARE_ALWAYS);
			stencil_next_pass->set_render_priority(get_render_priority() + 1);
			stencil_next_pass->set_shading_mode(SHADING_MODE_UNSHADED);
			stencil_next_pass->set_transparency(TRANSPARENCY_ALPHA);
			stencil_next_pass->set_flag(FLAG_DISABLE_DEPTH_TEST, true);
			stencil_next_pass->set_grow_enabled(false);
			stencil_next_pass->set_grow(0);
			stencil_next_pass->set_albedo(stencil_effect_color);
			stencil_next_pass->set_stencil_mode(STENCIL_MODE_CUSTOM);
			stencil_next_pass->set_stencil_flags(STENCIL_FLAG_READ);
			stencil_next_pass->set_stencil_compare(STENCIL_COMPARE_NOT_EQUAL);
			stencil_next_pass->set_stencil_reference(stencil_reference);
			break;
		case STENCIL_MODE_CUSTOM:
			break;
		case STENCIL_MODE_MAX:
			break;
	}
}

Ref<BaseMaterial3D> BaseMaterial3D::_get_stencil_next_pass() const {
	const Ref<Material> current_next_pass = get_next_pass();
	Ref<BaseMaterial3D> stencil_next_pass;

	if (current_next_pass.is_valid() && current_next_pass->has_meta("_stencil_owned")) {
		stencil_next_pass = current_next_pass;
	}

	return stencil_next_pass;
}

void BaseMaterial3D::set_stencil_mode(StencilMode in_stencil_mode) {
	if (stencil_mode == in_stencil_mode) {
		return;
	}

	if (in_stencil_mode == StencilMode::STENCIL_MODE_OUTLINE || in_stencil_mode == StencilMode::STENCIL_MODE_XRAY) {
		RETURN_IF_EDITOR_MSG(get_render_priority() >= RENDER_PRIORITY_MAX,
				vformat("Cannot use stencil mode Outline or Xray, when render priority is RENDER_PRIORITY_MAX(%d).", RENDER_PRIORITY_MAX));
	}

	stencil_mode = in_stencil_mode;
	_prepare_stencil_effect();
	_queue_shader_change();
	notify_property_list_changed();
}

BaseMaterial3D::StencilMode BaseMaterial3D::get_stencil_mode() const {
	return stencil_mode;
}

void BaseMaterial3D::set_stencil_flags(int in_stencil_flags) {
	if (stencil_flags == in_stencil_flags) {
		return;
	}

	// If enabling read while already writing, switch to read only.
	if ((in_stencil_flags & STENCIL_FLAG_READ) && (stencil_flags & (STENCIL_FLAG_WRITE | STENCIL_FLAG_WRITE_DEPTH_FAIL))) {
		in_stencil_flags = in_stencil_flags & STENCIL_FLAG_READ;
	}

	// If enabling write while already reading, switch to write or write_depth_fail.
	if ((in_stencil_flags & (STENCIL_FLAG_WRITE | STENCIL_FLAG_WRITE_DEPTH_FAIL)) && (stencil_flags & STENCIL_FLAG_READ)) {
		in_stencil_flags = in_stencil_flags & (STENCIL_FLAG_WRITE | STENCIL_FLAG_WRITE_DEPTH_FAIL);
	}

	// If enabling read+write while already doing neither, only allow read.
	if ((in_stencil_flags & STENCIL_FLAG_READ) && (in_stencil_flags & (STENCIL_FLAG_WRITE | STENCIL_FLAG_WRITE_DEPTH_FAIL))) {
		in_stencil_flags = in_stencil_flags & STENCIL_FLAG_READ;
	}

	stencil_flags = in_stencil_flags;
	_queue_shader_change();
}

int BaseMaterial3D::get_stencil_flags() const {
	return stencil_flags;
}

void BaseMaterial3D::set_stencil_compare(BaseMaterial3D::StencilCompare in_op) {
	if (stencil_compare == in_op) {
		return;
	}

	stencil_compare = in_op;
	_queue_shader_change();
}

BaseMaterial3D::StencilCompare BaseMaterial3D::get_stencil_compare() const {
	return stencil_compare;
}

void BaseMaterial3D::set_stencil_reference(int in_reference) {
	if (stencil_reference == in_reference) {
		return;
	}

	stencil_reference = in_reference;
	_queue_shader_change();

	Ref<BaseMaterial3D> stencil_next_pass = _get_stencil_next_pass();
	if (stencil_next_pass.is_valid()) {
		stencil_next_pass->set_stencil_reference(in_reference);
	}
}

int BaseMaterial3D::get_stencil_reference() const {
	return stencil_reference;
}

void BaseMaterial3D::set_stencil_effect_color(const Color &in_color) {
	if (stencil_effect_color == in_color) {
		return;
	}

	stencil_effect_color = in_color;

	Ref<BaseMaterial3D> stencil_next_pass = _get_stencil_next_pass();
	if (stencil_next_pass.is_valid()) {
		stencil_next_pass->set_albedo(in_color);
	}
}

Color BaseMaterial3D::get_stencil_effect_color() const {
	return stencil_effect_color;
}

void BaseMaterial3D::set_stencil_effect_outline_thickness(float in_outline_thickness) {
	if (stencil_effect_outline_thickness == in_outline_thickness) {
		return;
	}

	stencil_effect_outline_thickness = in_outline_thickness;

	Ref<BaseMaterial3D> stencil_next_pass = _get_stencil_next_pass();
	if (stencil_next_pass.is_valid()) {
		stencil_next_pass->set_grow(in_outline_thickness);
	}
}

float BaseMaterial3D::get_stencil_effect_outline_thickness() const {
	return stencil_effect_outline_thickness;
}

RID BaseMaterial3D::get_shader_rid() const {
	const_cast<BaseMaterial3D *>(this)->_update_shader();
	return shader_rid;
}

Shader::Mode BaseMaterial3D::get_shader_mode() const {
	return Shader::MODE_SPATIAL;
}

void BaseMaterial3D::register_members() {
	static_assert(sizeof(MaterialKey) == 16, "MaterialKey should be 16 bytes");

	ClassRegistry::bind_method(D_METHOD("set_albedo", "albedo"), &BaseMaterial3D::set_albedo);
	ClassRegistry::bind_method(D_METHOD("get_albedo"), &BaseMaterial3D::get_albedo);

	ClassRegistry::bind_method(D_METHOD("set_transparency", "transparency"), &BaseMaterial3D::set_transparency);
	ClassRegistry::bind_method(D_METHOD("get_transparency"), &BaseMaterial3D::get_transparency);

	ClassRegistry::bind_method(D_METHOD("set_alpha_antialiasing", "alpha_aa"), &BaseMaterial3D::set_alpha_antialiasing);
	ClassRegistry::bind_method(D_METHOD("get_alpha_antialiasing"), &BaseMaterial3D::get_alpha_antialiasing);

	ClassRegistry::bind_method(D_METHOD("set_alpha_antialiasing_edge", "edge"), &BaseMaterial3D::set_alpha_antialiasing_edge);
	ClassRegistry::bind_method(D_METHOD("get_alpha_antialiasing_edge"), &BaseMaterial3D::get_alpha_antialiasing_edge);

	ClassRegistry::bind_method(D_METHOD("set_shading_mode", "shading_mode"), &BaseMaterial3D::set_shading_mode);
	ClassRegistry::bind_method(D_METHOD("get_shading_mode"), &BaseMaterial3D::get_shading_mode);

	ClassRegistry::bind_method(D_METHOD("set_specular", "specular"), &BaseMaterial3D::set_specular);
	ClassRegistry::bind_method(D_METHOD("get_specular"), &BaseMaterial3D::get_specular);

	ClassRegistry::bind_method(D_METHOD("set_metallic", "metallic"), &BaseMaterial3D::set_metallic);
	ClassRegistry::bind_method(D_METHOD("get_metallic"), &BaseMaterial3D::get_metallic);

	ClassRegistry::bind_method(D_METHOD("set_roughness", "roughness"), &BaseMaterial3D::set_roughness);
	ClassRegistry::bind_method(D_METHOD("get_roughness"), &BaseMaterial3D::get_roughness);

	ClassRegistry::bind_method(D_METHOD("set_emission", "emission"), &BaseMaterial3D::set_emission);
	ClassRegistry::bind_method(D_METHOD("get_emission"), &BaseMaterial3D::get_emission);

	ClassRegistry::bind_method(D_METHOD("set_emission_energy_multiplier", "emission_energy_multiplier"), &BaseMaterial3D::set_emission_energy_multiplier);
	ClassRegistry::bind_method(D_METHOD("get_emission_energy_multiplier"), &BaseMaterial3D::get_emission_energy_multiplier);

	ClassRegistry::bind_method(D_METHOD("set_emission_intensity", "emission_energy_multiplier"), &BaseMaterial3D::set_emission_intensity);
	ClassRegistry::bind_method(D_METHOD("get_emission_intensity"), &BaseMaterial3D::get_emission_intensity);

	ClassRegistry::bind_method(D_METHOD("set_normal_scale", "normal_scale"), &BaseMaterial3D::set_normal_scale);
	ClassRegistry::bind_method(D_METHOD("get_normal_scale"), &BaseMaterial3D::get_normal_scale);

	ClassRegistry::bind_method(D_METHOD("set_rim", "rim"), &BaseMaterial3D::set_rim);
	ClassRegistry::bind_method(D_METHOD("get_rim"), &BaseMaterial3D::get_rim);

	ClassRegistry::bind_method(D_METHOD("set_rim_tint", "rim_tint"), &BaseMaterial3D::set_rim_tint);
	ClassRegistry::bind_method(D_METHOD("get_rim_tint"), &BaseMaterial3D::get_rim_tint);

	ClassRegistry::bind_method(D_METHOD("set_clearcoat", "clearcoat"), &BaseMaterial3D::set_clearcoat);
	ClassRegistry::bind_method(D_METHOD("get_clearcoat"), &BaseMaterial3D::get_clearcoat);

	ClassRegistry::bind_method(D_METHOD("set_clearcoat_roughness", "clearcoat_roughness"), &BaseMaterial3D::set_clearcoat_roughness);
	ClassRegistry::bind_method(D_METHOD("get_clearcoat_roughness"), &BaseMaterial3D::get_clearcoat_roughness);

	ClassRegistry::bind_method(D_METHOD("set_anisotropy", "anisotropy"), &BaseMaterial3D::set_anisotropy);
	ClassRegistry::bind_method(D_METHOD("get_anisotropy"), &BaseMaterial3D::get_anisotropy);

	ClassRegistry::bind_method(D_METHOD("set_heightmap_scale", "heightmap_scale"), &BaseMaterial3D::set_heightmap_scale);
	ClassRegistry::bind_method(D_METHOD("get_heightmap_scale"), &BaseMaterial3D::get_heightmap_scale);

	ClassRegistry::bind_method(D_METHOD("set_subsurface_scattering_strength", "strength"), &BaseMaterial3D::set_subsurface_scattering_strength);
	ClassRegistry::bind_method(D_METHOD("get_subsurface_scattering_strength"), &BaseMaterial3D::get_subsurface_scattering_strength);

	ClassRegistry::bind_method(D_METHOD("set_transmittance_color", "color"), &BaseMaterial3D::set_transmittance_color);
	ClassRegistry::bind_method(D_METHOD("get_transmittance_color"), &BaseMaterial3D::get_transmittance_color);

	ClassRegistry::bind_method(D_METHOD("set_transmittance_depth", "depth"), &BaseMaterial3D::set_transmittance_depth);
	ClassRegistry::bind_method(D_METHOD("get_transmittance_depth"), &BaseMaterial3D::get_transmittance_depth);

	ClassRegistry::bind_method(D_METHOD("set_transmittance_boost", "boost"), &BaseMaterial3D::set_transmittance_boost);
	ClassRegistry::bind_method(D_METHOD("get_transmittance_boost"), &BaseMaterial3D::get_transmittance_boost);

	ClassRegistry::bind_method(D_METHOD("set_backlight", "backlight"), &BaseMaterial3D::set_backlight);
	ClassRegistry::bind_method(D_METHOD("get_backlight"), &BaseMaterial3D::get_backlight);

	ClassRegistry::bind_method(D_METHOD("set_refraction", "refraction"), &BaseMaterial3D::set_refraction);
	ClassRegistry::bind_method(D_METHOD("get_refraction"), &BaseMaterial3D::get_refraction);

	ClassRegistry::bind_method(D_METHOD("set_point_size", "point_size"), &BaseMaterial3D::set_point_size);
	ClassRegistry::bind_method(D_METHOD("get_point_size"), &BaseMaterial3D::get_point_size);

	ClassRegistry::bind_method(D_METHOD("set_detail_uv", "detail_uv"), &BaseMaterial3D::set_detail_uv);
	ClassRegistry::bind_method(D_METHOD("get_detail_uv"), &BaseMaterial3D::get_detail_uv);

	ClassRegistry::bind_method(D_METHOD("set_blend_mode", "blend_mode"), &BaseMaterial3D::set_blend_mode);
	ClassRegistry::bind_method(D_METHOD("get_blend_mode"), &BaseMaterial3D::get_blend_mode);

	ClassRegistry::bind_method(D_METHOD("set_depth_draw_mode", "depth_draw_mode"), &BaseMaterial3D::set_depth_draw_mode);
	ClassRegistry::bind_method(D_METHOD("get_depth_draw_mode"), &BaseMaterial3D::get_depth_draw_mode);

	ClassRegistry::bind_method(D_METHOD("set_depth_test", "depth_test"), &BaseMaterial3D::set_depth_test);
	ClassRegistry::bind_method(D_METHOD("get_depth_test"), &BaseMaterial3D::get_depth_test);

	ClassRegistry::bind_method(D_METHOD("set_cull_mode", "cull_mode"), &BaseMaterial3D::set_cull_mode);
	ClassRegistry::bind_method(D_METHOD("get_cull_mode"), &BaseMaterial3D::get_cull_mode);

	ClassRegistry::bind_method(D_METHOD("set_diffuse_mode", "diffuse_mode"), &BaseMaterial3D::set_diffuse_mode);
	ClassRegistry::bind_method(D_METHOD("get_diffuse_mode"), &BaseMaterial3D::get_diffuse_mode);

	ClassRegistry::bind_method(D_METHOD("set_specular_mode", "specular_mode"), &BaseMaterial3D::set_specular_mode);
	ClassRegistry::bind_method(D_METHOD("get_specular_mode"), &BaseMaterial3D::get_specular_mode);

	ClassRegistry::bind_method(D_METHOD("set_flag", "flag", "enable"), &BaseMaterial3D::set_flag);
	ClassRegistry::bind_method(D_METHOD("get_flag", "flag"), &BaseMaterial3D::get_flag);

	ClassRegistry::bind_method(D_METHOD("set_texture_filter", "mode"), &BaseMaterial3D::set_texture_filter);
	ClassRegistry::bind_method(D_METHOD("get_texture_filter"), &BaseMaterial3D::get_texture_filter);

	ClassRegistry::bind_method(D_METHOD("set_feature", "feature", "enable"), &BaseMaterial3D::set_feature);
	ClassRegistry::bind_method(D_METHOD("get_feature", "feature"), &BaseMaterial3D::get_feature);

	ClassRegistry::bind_method(D_METHOD("set_texture", "param", "texture"), &BaseMaterial3D::set_texture);
	ClassRegistry::bind_method(D_METHOD("get_texture", "param"), &BaseMaterial3D::get_texture);

	ClassRegistry::bind_method(D_METHOD("set_detail_blend_mode", "detail_blend_mode"), &BaseMaterial3D::set_detail_blend_mode);
	ClassRegistry::bind_method(D_METHOD("get_detail_blend_mode"), &BaseMaterial3D::get_detail_blend_mode);

	ClassRegistry::bind_method(D_METHOD("set_uv1_scale", "scale"), &BaseMaterial3D::set_uv1_scale);
	ClassRegistry::bind_method(D_METHOD("get_uv1_scale"), &BaseMaterial3D::get_uv1_scale);

	ClassRegistry::bind_method(D_METHOD("set_uv1_offset", "offset"), &BaseMaterial3D::set_uv1_offset);
	ClassRegistry::bind_method(D_METHOD("get_uv1_offset"), &BaseMaterial3D::get_uv1_offset);

	ClassRegistry::bind_method(D_METHOD("set_uv1_triplanar_blend_sharpness", "sharpness"), &BaseMaterial3D::set_uv1_triplanar_blend_sharpness);
	ClassRegistry::bind_method(D_METHOD("get_uv1_triplanar_blend_sharpness"), &BaseMaterial3D::get_uv1_triplanar_blend_sharpness);

	ClassRegistry::bind_method(D_METHOD("set_uv2_scale", "scale"), &BaseMaterial3D::set_uv2_scale);
	ClassRegistry::bind_method(D_METHOD("get_uv2_scale"), &BaseMaterial3D::get_uv2_scale);

	ClassRegistry::bind_method(D_METHOD("set_uv2_offset", "offset"), &BaseMaterial3D::set_uv2_offset);
	ClassRegistry::bind_method(D_METHOD("get_uv2_offset"), &BaseMaterial3D::get_uv2_offset);

	ClassRegistry::bind_method(D_METHOD("set_uv2_triplanar_blend_sharpness", "sharpness"), &BaseMaterial3D::set_uv2_triplanar_blend_sharpness);
	ClassRegistry::bind_method(D_METHOD("get_uv2_triplanar_blend_sharpness"), &BaseMaterial3D::get_uv2_triplanar_blend_sharpness);

	ClassRegistry::bind_method(D_METHOD("set_billboard_mode", "mode"), &BaseMaterial3D::set_billboard_mode);
	ClassRegistry::bind_method(D_METHOD("get_billboard_mode"), &BaseMaterial3D::get_billboard_mode);

	ClassRegistry::bind_method(D_METHOD("set_particles_anim_h_frames", "frames"), &BaseMaterial3D::set_particles_anim_h_frames);
	ClassRegistry::bind_method(D_METHOD("get_particles_anim_h_frames"), &BaseMaterial3D::get_particles_anim_h_frames);

	ClassRegistry::bind_method(D_METHOD("set_particles_anim_v_frames", "frames"), &BaseMaterial3D::set_particles_anim_v_frames);
	ClassRegistry::bind_method(D_METHOD("get_particles_anim_v_frames"), &BaseMaterial3D::get_particles_anim_v_frames);

	ClassRegistry::bind_method(D_METHOD("set_particles_anim_loop", "loop"), &BaseMaterial3D::set_particles_anim_loop);
	ClassRegistry::bind_method(D_METHOD("get_particles_anim_loop"), &BaseMaterial3D::get_particles_anim_loop);

	ClassRegistry::bind_method(D_METHOD("set_heightmap_deep_parallax", "enable"), &BaseMaterial3D::set_heightmap_deep_parallax);
	ClassRegistry::bind_method(D_METHOD("is_heightmap_deep_parallax_enabled"), &BaseMaterial3D::is_heightmap_deep_parallax_enabled);

	ClassRegistry::bind_method(D_METHOD("set_heightmap_deep_parallax_min_layers", "layer"), &BaseMaterial3D::set_heightmap_deep_parallax_min_layers);
	ClassRegistry::bind_method(D_METHOD("get_heightmap_deep_parallax_min_layers"), &BaseMaterial3D::get_heightmap_deep_parallax_min_layers);

	ClassRegistry::bind_method(D_METHOD("set_heightmap_deep_parallax_max_layers", "layer"), &BaseMaterial3D::set_heightmap_deep_parallax_max_layers);
	ClassRegistry::bind_method(D_METHOD("get_heightmap_deep_parallax_max_layers"), &BaseMaterial3D::get_heightmap_deep_parallax_max_layers);

	ClassRegistry::bind_method(D_METHOD("set_heightmap_deep_parallax_flip_tangent", "flip"), &BaseMaterial3D::set_heightmap_deep_parallax_flip_tangent);
	ClassRegistry::bind_method(D_METHOD("get_heightmap_deep_parallax_flip_tangent"), &BaseMaterial3D::get_heightmap_deep_parallax_flip_tangent);

	ClassRegistry::bind_method(D_METHOD("set_heightmap_deep_parallax_flip_binormal", "flip"), &BaseMaterial3D::set_heightmap_deep_parallax_flip_binormal);
	ClassRegistry::bind_method(D_METHOD("get_heightmap_deep_parallax_flip_binormal"), &BaseMaterial3D::get_heightmap_deep_parallax_flip_binormal);

	ClassRegistry::bind_method(D_METHOD("set_grow", "amount"), &BaseMaterial3D::set_grow);
	ClassRegistry::bind_method(D_METHOD("get_grow"), &BaseMaterial3D::get_grow);

	ClassRegistry::bind_method(D_METHOD("set_emission_operator", "operator"), &BaseMaterial3D::set_emission_operator);
	ClassRegistry::bind_method(D_METHOD("get_emission_operator"), &BaseMaterial3D::get_emission_operator);

	ClassRegistry::bind_method(D_METHOD("set_ao_light_affect", "amount"), &BaseMaterial3D::set_ao_light_affect);
	ClassRegistry::bind_method(D_METHOD("get_ao_light_affect"), &BaseMaterial3D::get_ao_light_affect);

	ClassRegistry::bind_method(D_METHOD("set_alpha_scissor_threshold", "threshold"), &BaseMaterial3D::set_alpha_scissor_threshold);
	ClassRegistry::bind_method(D_METHOD("get_alpha_scissor_threshold"), &BaseMaterial3D::get_alpha_scissor_threshold);

	ClassRegistry::bind_method(D_METHOD("set_alpha_hash_scale", "threshold"), &BaseMaterial3D::set_alpha_hash_scale);
	ClassRegistry::bind_method(D_METHOD("get_alpha_hash_scale"), &BaseMaterial3D::get_alpha_hash_scale);

	ClassRegistry::bind_method(D_METHOD("set_grow_enabled", "enable"), &BaseMaterial3D::set_grow_enabled);
	ClassRegistry::bind_method(D_METHOD("is_grow_enabled"), &BaseMaterial3D::is_grow_enabled);

	ClassRegistry::bind_method(D_METHOD("set_metallic_texture_channel", "channel"), &BaseMaterial3D::set_metallic_texture_channel);
	ClassRegistry::bind_method(D_METHOD("get_metallic_texture_channel"), &BaseMaterial3D::get_metallic_texture_channel);

	ClassRegistry::bind_method(D_METHOD("set_roughness_texture_channel", "channel"), &BaseMaterial3D::set_roughness_texture_channel);
	ClassRegistry::bind_method(D_METHOD("get_roughness_texture_channel"), &BaseMaterial3D::get_roughness_texture_channel);

	ClassRegistry::bind_method(D_METHOD("set_ao_texture_channel", "channel"), &BaseMaterial3D::set_ao_texture_channel);
	ClassRegistry::bind_method(D_METHOD("get_ao_texture_channel"), &BaseMaterial3D::get_ao_texture_channel);

	ClassRegistry::bind_method(D_METHOD("set_refraction_texture_channel", "channel"), &BaseMaterial3D::set_refraction_texture_channel);
	ClassRegistry::bind_method(D_METHOD("get_refraction_texture_channel"), &BaseMaterial3D::get_refraction_texture_channel);

	ClassRegistry::bind_method(D_METHOD("set_proximity_fade_enabled", "enabled"), &BaseMaterial3D::set_proximity_fade_enabled);
	ClassRegistry::bind_method(D_METHOD("is_proximity_fade_enabled"), &BaseMaterial3D::is_proximity_fade_enabled);

	ClassRegistry::bind_method(D_METHOD("set_proximity_fade_distance", "distance"), &BaseMaterial3D::set_proximity_fade_distance);
	ClassRegistry::bind_method(D_METHOD("get_proximity_fade_distance"), &BaseMaterial3D::get_proximity_fade_distance);

	ClassRegistry::bind_method(D_METHOD("set_msdf_pixel_range", "range"), &BaseMaterial3D::set_msdf_pixel_range);
	ClassRegistry::bind_method(D_METHOD("get_msdf_pixel_range"), &BaseMaterial3D::get_msdf_pixel_range);

	ClassRegistry::bind_method(D_METHOD("set_msdf_outline_size", "size"), &BaseMaterial3D::set_msdf_outline_size);
	ClassRegistry::bind_method(D_METHOD("get_msdf_outline_size"), &BaseMaterial3D::get_msdf_outline_size);

	ClassRegistry::bind_method(D_METHOD("set_distance_fade", "mode"), &BaseMaterial3D::set_distance_fade);
	ClassRegistry::bind_method(D_METHOD("get_distance_fade"), &BaseMaterial3D::get_distance_fade);

	ClassRegistry::bind_method(D_METHOD("set_distance_fade_max_distance", "distance"), &BaseMaterial3D::set_distance_fade_max_distance);
	ClassRegistry::bind_method(D_METHOD("get_distance_fade_max_distance"), &BaseMaterial3D::get_distance_fade_max_distance);

	ClassRegistry::bind_method(D_METHOD("set_distance_fade_min_distance", "distance"), &BaseMaterial3D::set_distance_fade_min_distance);
	ClassRegistry::bind_method(D_METHOD("get_distance_fade_min_distance"), &BaseMaterial3D::get_distance_fade_min_distance);

	ClassRegistry::bind_method(D_METHOD("set_z_clip_scale", "scale"), &BaseMaterial3D::set_z_clip_scale);
	ClassRegistry::bind_method(D_METHOD("get_z_clip_scale"), &BaseMaterial3D::get_z_clip_scale);

	ClassRegistry::bind_method(D_METHOD("set_fov_override", "scale"), &BaseMaterial3D::set_fov_override);
	ClassRegistry::bind_method(D_METHOD("get_fov_override"), &BaseMaterial3D::get_fov_override);

	ClassRegistry::bind_method(D_METHOD("set_stencil_mode", "stencil_mode"), &BaseMaterial3D::set_stencil_mode);
	ClassRegistry::bind_method(D_METHOD("get_stencil_mode"), &BaseMaterial3D::get_stencil_mode);

	ClassRegistry::bind_method(D_METHOD("set_stencil_flags", "stencil_flags"), &BaseMaterial3D::set_stencil_flags);
	ClassRegistry::bind_method(D_METHOD("get_stencil_flags"), &BaseMaterial3D::get_stencil_flags);

	ClassRegistry::bind_method(D_METHOD("set_stencil_compare", "stencil_compare"), &BaseMaterial3D::set_stencil_compare);
	ClassRegistry::bind_method(D_METHOD("get_stencil_compare"), &BaseMaterial3D::get_stencil_compare);

	ClassRegistry::bind_method(D_METHOD("set_stencil_reference", "stencil_reference"), &BaseMaterial3D::set_stencil_reference);
	ClassRegistry::bind_method(D_METHOD("get_stencil_reference"), &BaseMaterial3D::get_stencil_reference);

	ClassRegistry::bind_method(D_METHOD("set_stencil_effect_color", "stencil_color"), &BaseMaterial3D::set_stencil_effect_color);
	ClassRegistry::bind_method(D_METHOD("get_stencil_effect_color"), &BaseMaterial3D::get_stencil_effect_color);

	ClassRegistry::bind_method(D_METHOD("set_stencil_effect_outline_thickness", "stencil_outline_thickness"), &BaseMaterial3D::set_stencil_effect_outline_thickness);
	ClassRegistry::bind_method(D_METHOD("get_stencil_effect_outline_thickness"), &BaseMaterial3D::get_stencil_effect_outline_thickness);

	ADD_GROUP("Transparency", "");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "transparency", PROPERTY_HINT_ENUM, "Disabled,Alpha,Alpha Scissor,Alpha Hash,Depth Pre-Pass"), "set_transparency", "get_transparency");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "alpha_scissor_threshold", PROPERTY_HINT_RANGE, "0,1,0.001"), "set_alpha_scissor_threshold", "get_alpha_scissor_threshold");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "alpha_hash_scale", PROPERTY_HINT_RANGE, "0,2,0.01"), "set_alpha_hash_scale", "get_alpha_hash_scale");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "alpha_antialiasing_mode", PROPERTY_HINT_ENUM, "Disabled,Alpha Edge Blend,Alpha Edge Clip"), "set_alpha_antialiasing", "get_alpha_antialiasing");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "alpha_antialiasing_edge", PROPERTY_HINT_RANGE, "0,1,0.01"), "set_alpha_antialiasing_edge", "get_alpha_antialiasing_edge");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "blend_mode", PROPERTY_HINT_ENUM, "Mix,Add,Subtract,Multiply,Premultiplied Alpha"), "set_blend_mode", "get_blend_mode");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "cull_mode", PROPERTY_HINT_ENUM, "Back,Front,Disabled"), "set_cull_mode", "get_cull_mode");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "depth_draw_mode", PROPERTY_HINT_ENUM, "Opaque Only,Always,Never"), "set_depth_draw_mode", "get_depth_draw_mode");
	ADD_PROPERTYI(PropertyInfo(Variant::BOOL, "no_depth_test"), "set_flag", "get_flag", FLAG_DISABLE_DEPTH_TEST);
	ADD_PROPERTY(PropertyInfo(Variant::INT, "depth_test", PROPERTY_HINT_ENUM, "Default,Inverted"), "set_depth_test", "get_depth_test");

	ADD_GROUP("Shading", "");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "shading_mode", PROPERTY_HINT_ENUM, "Unshaded,Per-Pixel,Per-Vertex"), "set_shading_mode", "get_shading_mode");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "diffuse_mode", PROPERTY_HINT_ENUM, "Burley,Lambert,Lambert Wrap,Toon"), "set_diffuse_mode", "get_diffuse_mode");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "specular_mode", PROPERTY_HINT_ENUM, "SchlickGGX,Toon,Disabled"), "set_specular_mode", "get_specular_mode");
	ADD_PROPERTYI(PropertyInfo(Variant::BOOL, "disable_ambient_light"), "set_flag", "get_flag", FLAG_DISABLE_AMBIENT_LIGHT);
	ADD_PROPERTYI(PropertyInfo(Variant::BOOL, "disable_fog"), "set_flag", "get_flag", FLAG_DISABLE_FOG);
	ADD_PROPERTYI(PropertyInfo(Variant::BOOL, "disable_specular_occlusion"), "set_flag", "get_flag", FLAG_DISABLE_SPECULAR_OCCLUSION);

	ADD_GROUP("Vertex Color", "vertex_color");
	ADD_PROPERTYI(PropertyInfo(Variant::BOOL, "vertex_color_use_as_albedo"), "set_flag", "get_flag", FLAG_ALBEDO_FROM_VERTEX_COLOR);
	ADD_PROPERTYI(PropertyInfo(Variant::BOOL, "vertex_color_is_srgb"), "set_flag", "get_flag", FLAG_SRGB_VERTEX_COLOR);

	ADD_GROUP("Albedo", "albedo_");
	ADD_PROPERTY(PropertyInfo(Variant::COLOR, "albedo_color"), "set_albedo", "get_albedo");
	ADD_PROPERTYI(PropertyInfo(Variant::OBJECT, "albedo_texture", PROPERTY_HINT_RESOURCE_TYPE, Texture2D::get_static_class_name()), "set_texture", "get_texture", TEXTURE_ALBEDO);
	ADD_PROPERTYI(PropertyInfo(Variant::BOOL, "albedo_texture_force_srgb"), "set_flag", "get_flag", FLAG_ALBEDO_TEXTURE_FORCE_SRGB);
	ADD_PROPERTYI(PropertyInfo(Variant::BOOL, "albedo_texture_msdf"), "set_flag", "get_flag", FLAG_ALBEDO_TEXTURE_MSDF);

	ADD_GROUP("ORM", "orm_");
	ADD_PROPERTYI(PropertyInfo(Variant::OBJECT, "orm_texture", PROPERTY_HINT_RESOURCE_TYPE, Texture2D::get_static_class_name()), "set_texture", "get_texture", TEXTURE_ORM);

	ADD_GROUP("Metallic", "metallic_");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "metallic", PROPERTY_HINT_RANGE, "0,1,0.01"), "set_metallic", "get_metallic");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "metallic_specular", PROPERTY_HINT_RANGE, "0,1,0.01"), "set_specular", "get_specular");
	ADD_PROPERTYI(PropertyInfo(Variant::OBJECT, "metallic_texture", PROPERTY_HINT_RESOURCE_TYPE, Texture2D::get_static_class_name()), "set_texture", "get_texture", TEXTURE_METALLIC);
	ADD_PROPERTY(PropertyInfo(Variant::INT, "metallic_texture_channel", PROPERTY_HINT_ENUM, "Red,Green,Blue,Alpha,Gray"), "set_metallic_texture_channel", "get_metallic_texture_channel");

	ADD_GROUP("Roughness", "roughness_");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "roughness", PROPERTY_HINT_RANGE, "0,1,0.01"), "set_roughness", "get_roughness");
	ADD_PROPERTYI(PropertyInfo(Variant::OBJECT, "roughness_texture", PROPERTY_HINT_RESOURCE_TYPE, Texture2D::get_static_class_name()), "set_texture", "get_texture", TEXTURE_ROUGHNESS);
	ADD_PROPERTY(PropertyInfo(Variant::INT, "roughness_texture_channel", PROPERTY_HINT_ENUM, "Red,Green,Blue,Alpha,Gray"), "set_roughness_texture_channel", "get_roughness_texture_channel");

	ADD_GROUP("Emission", "emission_");
	ADD_PROPERTYI(PropertyInfo(Variant::BOOL, "emission_enabled", PROPERTY_HINT_GROUP_ENABLE), "set_feature", "get_feature", FEATURE_EMISSION);
	ADD_PROPERTY(PropertyInfo(Variant::COLOR, "emission", PROPERTY_HINT_COLOR_NO_ALPHA), "set_emission", "get_emission");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "emission_energy_multiplier", PROPERTY_HINT_RANGE, "0,16,0.01,or_greater"), "set_emission_energy_multiplier", "get_emission_energy_multiplier");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "emission_intensity", PROPERTY_HINT_RANGE, "0,100000.0,0.01,or_greater,suffix:nt"), "set_emission_intensity", "get_emission_intensity");

	ADD_PROPERTY(PropertyInfo(Variant::INT, "emission_operator", PROPERTY_HINT_ENUM, "Add,Multiply"), "set_emission_operator", "get_emission_operator");
	ADD_PROPERTYI(PropertyInfo(Variant::BOOL, "emission_on_uv2"), "set_flag", "get_flag", FLAG_EMISSION_ON_UV2);
	ADD_PROPERTYI(PropertyInfo(Variant::OBJECT, "emission_texture", PROPERTY_HINT_RESOURCE_TYPE, Texture2D::get_static_class_name()), "set_texture", "get_texture", TEXTURE_EMISSION);

	ADD_GROUP("Normal Map", "normal_");
	ADD_PROPERTYI(PropertyInfo(Variant::BOOL, "normal_enabled", PROPERTY_HINT_GROUP_ENABLE), "set_feature", "get_feature", FEATURE_NORMAL_MAPPING);
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "normal_scale", PROPERTY_HINT_RANGE, "-16,16,0.01"), "set_normal_scale", "get_normal_scale");
	ADD_PROPERTYI(PropertyInfo(Variant::OBJECT, "normal_texture", PROPERTY_HINT_RESOURCE_TYPE, Texture2D::get_static_class_name()), "set_texture", "get_texture", TEXTURE_NORMAL);

	ADD_GROUP("Bent Normal Map", "bent_normal_");
	ADD_PROPERTYI(PropertyInfo(Variant::BOOL, "bent_normal_enabled", PROPERTY_HINT_GROUP_ENABLE), "set_feature", "get_feature", FEATURE_BENT_NORMAL_MAPPING);
	ADD_PROPERTYI(PropertyInfo(Variant::OBJECT, "bent_normal_texture", PROPERTY_HINT_RESOURCE_TYPE, Texture2D::get_static_class_name()), "set_texture", "get_texture", TEXTURE_BENT_NORMAL);

	ADD_GROUP("Rim", "rim_");
	ADD_PROPERTYI(PropertyInfo(Variant::BOOL, "rim_enabled", PROPERTY_HINT_GROUP_ENABLE), "set_feature", "get_feature", FEATURE_RIM);
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "rim", PROPERTY_HINT_RANGE, "0,1,0.01"), "set_rim", "get_rim");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "rim_tint", PROPERTY_HINT_RANGE, "0,1,0.01"), "set_rim_tint", "get_rim_tint");
	ADD_PROPERTYI(PropertyInfo(Variant::OBJECT, "rim_texture", PROPERTY_HINT_RESOURCE_TYPE, Texture2D::get_static_class_name()), "set_texture", "get_texture", TEXTURE_RIM);

	ADD_GROUP("Clearcoat", "clearcoat_");
	ADD_PROPERTYI(PropertyInfo(Variant::BOOL, "clearcoat_enabled", PROPERTY_HINT_GROUP_ENABLE), "set_feature", "get_feature", FEATURE_CLEARCOAT);
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "clearcoat", PROPERTY_HINT_RANGE, "0,1,0.01"), "set_clearcoat", "get_clearcoat");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "clearcoat_roughness", PROPERTY_HINT_RANGE, "0,1,0.01"), "set_clearcoat_roughness", "get_clearcoat_roughness");
	ADD_PROPERTYI(PropertyInfo(Variant::OBJECT, "clearcoat_texture", PROPERTY_HINT_RESOURCE_TYPE, Texture2D::get_static_class_name()), "set_texture", "get_texture", TEXTURE_CLEARCOAT);

	ADD_GROUP("Anisotropy", "anisotropy_");
	ADD_PROPERTYI(PropertyInfo(Variant::BOOL, "anisotropy_enabled", PROPERTY_HINT_GROUP_ENABLE), "set_feature", "get_feature", FEATURE_ANISOTROPY);
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "anisotropy", PROPERTY_HINT_RANGE, "-1,1,0.01"), "set_anisotropy", "get_anisotropy");
	ADD_PROPERTYI(PropertyInfo(Variant::OBJECT, "anisotropy_flowmap", PROPERTY_HINT_RESOURCE_TYPE, Texture2D::get_static_class_name()), "set_texture", "get_texture", TEXTURE_FLOWMAP);

	ADD_GROUP("Ambient Occlusion", "ao_");
	ADD_PROPERTYI(PropertyInfo(Variant::BOOL, "ao_enabled", PROPERTY_HINT_GROUP_ENABLE), "set_feature", "get_feature", FEATURE_AMBIENT_OCCLUSION);
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "ao_light_affect", PROPERTY_HINT_RANGE, "0,1,0.01"), "set_ao_light_affect", "get_ao_light_affect");
	ADD_PROPERTYI(PropertyInfo(Variant::OBJECT, "ao_texture", PROPERTY_HINT_RESOURCE_TYPE, Texture2D::get_static_class_name()), "set_texture", "get_texture", TEXTURE_AMBIENT_OCCLUSION);
	ADD_PROPERTYI(PropertyInfo(Variant::BOOL, "ao_on_uv2"), "set_flag", "get_flag", FLAG_AO_ON_UV2);
	ADD_PROPERTY(PropertyInfo(Variant::INT, "ao_texture_channel", PROPERTY_HINT_ENUM, "Red,Green,Blue,Alpha,Gray"), "set_ao_texture_channel", "get_ao_texture_channel");

	ADD_GROUP("Height", "heightmap_");
	ADD_PROPERTYI(PropertyInfo(Variant::BOOL, "heightmap_enabled", PROPERTY_HINT_GROUP_ENABLE), "set_feature", "get_feature", FEATURE_HEIGHT_MAPPING);
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "heightmap_scale", PROPERTY_HINT_RANGE, "-16,16,0.001"), "set_heightmap_scale", "get_heightmap_scale");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "heightmap_deep_parallax"), "set_heightmap_deep_parallax", "is_heightmap_deep_parallax_enabled");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "heightmap_min_layers", PROPERTY_HINT_RANGE, "1,64,1"), "set_heightmap_deep_parallax_min_layers", "get_heightmap_deep_parallax_min_layers");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "heightmap_max_layers", PROPERTY_HINT_RANGE, "1,64,1"), "set_heightmap_deep_parallax_max_layers", "get_heightmap_deep_parallax_max_layers");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "heightmap_flip_tangent"), "set_heightmap_deep_parallax_flip_tangent", "get_heightmap_deep_parallax_flip_tangent");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "heightmap_flip_binormal"), "set_heightmap_deep_parallax_flip_binormal", "get_heightmap_deep_parallax_flip_binormal");
	ADD_PROPERTYI(PropertyInfo(Variant::OBJECT, "heightmap_texture", PROPERTY_HINT_RESOURCE_TYPE, Texture2D::get_static_class_name()), "set_texture", "get_texture", TEXTURE_HEIGHTMAP);
	ADD_PROPERTYI(PropertyInfo(Variant::BOOL, "heightmap_flip_texture"), "set_flag", "get_flag", FLAG_INVERT_HEIGHTMAP);

	ADD_GROUP("Subsurf Scatter", "subsurf_scatter_");
	ADD_PROPERTYI(PropertyInfo(Variant::BOOL, "subsurf_scatter_enabled", PROPERTY_HINT_GROUP_ENABLE), "set_feature", "get_feature", FEATURE_SUBSURFACE_SCATTERING);
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "subsurf_scatter_strength", PROPERTY_HINT_RANGE, "0,1,0.01"), "set_subsurface_scattering_strength", "get_subsurface_scattering_strength");
	ADD_PROPERTYI(PropertyInfo(Variant::BOOL, "subsurf_scatter_skin_mode"), "set_flag", "get_flag", FLAG_SUBSURFACE_MODE_SKIN);
	ADD_PROPERTYI(PropertyInfo(Variant::OBJECT, "subsurf_scatter_texture", PROPERTY_HINT_RESOURCE_TYPE, Texture2D::get_static_class_name()), "set_texture", "get_texture", TEXTURE_SUBSURFACE_SCATTERING);

	ADD_SUBGROUP("Transmittance", "subsurf_scatter_transmittance_");
	ADD_PROPERTYI(PropertyInfo(Variant::BOOL, "subsurf_scatter_transmittance_enabled", PROPERTY_HINT_GROUP_ENABLE), "set_feature", "get_feature", FEATURE_SUBSURFACE_TRANSMITTANCE);
	ADD_PROPERTY(PropertyInfo(Variant::COLOR, "subsurf_scatter_transmittance_color"), "set_transmittance_color", "get_transmittance_color");
	ADD_PROPERTYI(PropertyInfo(Variant::OBJECT, "subsurf_scatter_transmittance_texture", PROPERTY_HINT_RESOURCE_TYPE, Texture2D::get_static_class_name()), "set_texture", "get_texture", TEXTURE_SUBSURFACE_TRANSMITTANCE);
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "subsurf_scatter_transmittance_depth", PROPERTY_HINT_RANGE, "0.001,8,0.001,or_greater"), "set_transmittance_depth", "get_transmittance_depth");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "subsurf_scatter_transmittance_boost", PROPERTY_HINT_RANGE, "0.00,1.0,0.01"), "set_transmittance_boost", "get_transmittance_boost");

	ADD_GROUP("Back Lighting", "backlight_");
	ADD_PROPERTYI(PropertyInfo(Variant::BOOL, "backlight_enabled", PROPERTY_HINT_GROUP_ENABLE), "set_feature", "get_feature", FEATURE_BACKLIGHT);
	ADD_PROPERTY(PropertyInfo(Variant::COLOR, "backlight", PROPERTY_HINT_COLOR_NO_ALPHA), "set_backlight", "get_backlight");
	ADD_PROPERTYI(PropertyInfo(Variant::OBJECT, "backlight_texture", PROPERTY_HINT_RESOURCE_TYPE, Texture2D::get_static_class_name()), "set_texture", "get_texture", TEXTURE_BACKLIGHT);

	ADD_GROUP("Refraction", "refraction_");
	ADD_PROPERTYI(PropertyInfo(Variant::BOOL, "refraction_enabled", PROPERTY_HINT_GROUP_ENABLE), "set_feature", "get_feature", FEATURE_REFRACTION);
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "refraction_scale", PROPERTY_HINT_RANGE, "-1,1,0.01"), "set_refraction", "get_refraction");
	ADD_PROPERTYI(PropertyInfo(Variant::OBJECT, "refraction_texture", PROPERTY_HINT_RESOURCE_TYPE, Texture2D::get_static_class_name()), "set_texture", "get_texture", TEXTURE_REFRACTION);
	ADD_PROPERTY(PropertyInfo(Variant::INT, "refraction_texture_channel", PROPERTY_HINT_ENUM, "Red,Green,Blue,Alpha,Gray"), "set_refraction_texture_channel", "get_refraction_texture_channel");

	ADD_GROUP("Detail", "detail_");
	ADD_PROPERTYI(PropertyInfo(Variant::BOOL, "detail_enabled", PROPERTY_HINT_GROUP_ENABLE), "set_feature", "get_feature", FEATURE_DETAIL);
	ADD_PROPERTYI(PropertyInfo(Variant::OBJECT, "detail_mask", PROPERTY_HINT_RESOURCE_TYPE, Texture2D::get_static_class_name()), "set_texture", "get_texture", TEXTURE_DETAIL_MASK);
	ADD_PROPERTY(PropertyInfo(Variant::INT, "detail_blend_mode", PROPERTY_HINT_ENUM, "Mix,Add,Subtract,Multiply"), "set_detail_blend_mode", "get_detail_blend_mode");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "detail_uv_layer", PROPERTY_HINT_ENUM, "UV1,UV2"), "set_detail_uv", "get_detail_uv");
	ADD_PROPERTYI(PropertyInfo(Variant::OBJECT, "detail_albedo", PROPERTY_HINT_RESOURCE_TYPE, Texture2D::get_static_class_name()), "set_texture", "get_texture", TEXTURE_DETAIL_ALBEDO);
	ADD_PROPERTYI(PropertyInfo(Variant::OBJECT, "detail_normal", PROPERTY_HINT_RESOURCE_TYPE, Texture2D::get_static_class_name()), "set_texture", "get_texture", TEXTURE_DETAIL_NORMAL);

	ADD_GROUP("UV1", "uv1_");
	ADD_PROPERTY(PropertyInfo(Variant::VECTOR3, "uv1_scale", PROPERTY_HINT_LINK), "set_uv1_scale", "get_uv1_scale");
	ADD_PROPERTY(PropertyInfo(Variant::VECTOR3, "uv1_offset"), "set_uv1_offset", "get_uv1_offset");
	ADD_PROPERTYI(PropertyInfo(Variant::BOOL, "uv1_triplanar"), "set_flag", "get_flag", FLAG_UV1_USE_TRIPLANAR);
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "uv1_triplanar_sharpness", PROPERTY_HINT_EXP_EASING), "set_uv1_triplanar_blend_sharpness", "get_uv1_triplanar_blend_sharpness");
	ADD_PROPERTYI(PropertyInfo(Variant::BOOL, "uv1_world_triplanar"), "set_flag", "get_flag", FLAG_UV1_USE_WORLD_TRIPLANAR);

	ADD_GROUP("UV2", "uv2_");
	ADD_PROPERTY(PropertyInfo(Variant::VECTOR3, "uv2_scale", PROPERTY_HINT_LINK), "set_uv2_scale", "get_uv2_scale");
	ADD_PROPERTY(PropertyInfo(Variant::VECTOR3, "uv2_offset"), "set_uv2_offset", "get_uv2_offset");
	ADD_PROPERTYI(PropertyInfo(Variant::BOOL, "uv2_triplanar"), "set_flag", "get_flag", FLAG_UV2_USE_TRIPLANAR);
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "uv2_triplanar_sharpness", PROPERTY_HINT_EXP_EASING), "set_uv2_triplanar_blend_sharpness", "get_uv2_triplanar_blend_sharpness");
	ADD_PROPERTYI(PropertyInfo(Variant::BOOL, "uv2_world_triplanar"), "set_flag", "get_flag", FLAG_UV2_USE_WORLD_TRIPLANAR);

	ADD_GROUP("Sampling", "texture_");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "texture_filter", PROPERTY_HINT_ENUM, "Nearest,Linear,Nearest Mipmap,Linear Mipmap,Nearest Mipmap Anisotropic,Linear Mipmap Anisotropic"), "set_texture_filter", "get_texture_filter");
	ADD_PROPERTYI(PropertyInfo(Variant::BOOL, "texture_repeat"), "set_flag", "get_flag", FLAG_USE_TEXTURE_REPEAT);

	ADD_GROUP("Shadows", "");
	ADD_PROPERTYI(PropertyInfo(Variant::BOOL, "disable_receive_shadows"), "set_flag", "get_flag", FLAG_DONT_RECEIVE_SHADOWS);
	ADD_PROPERTYI(PropertyInfo(Variant::BOOL, "shadow_to_opacity"), "set_flag", "get_flag", FLAG_USE_SHADOW_TO_OPACITY);

	ADD_GROUP("Billboard", "billboard_");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "billboard_mode", PROPERTY_HINT_ENUM, "Disabled,Enabled,Y-Billboard,Particle Billboard"), "set_billboard_mode", "get_billboard_mode");
	ADD_PROPERTYI(PropertyInfo(Variant::BOOL, "billboard_keep_scale"), "set_flag", "get_flag", FLAG_BILLBOARD_KEEP_SCALE);

	ADD_GROUP("Particles Anim", "particles_anim_");
	ADD_PROPERTYI(PropertyInfo(Variant::BOOL, "particles_anim_enabled", PROPERTY_HINT_GROUP_ENABLE), "set_feature", "get_feature", FEATURE_PARTICLES_ANIMATION);
	ADD_PROPERTY(PropertyInfo(Variant::INT, "particles_anim_h_frames", PROPERTY_HINT_RANGE, "1,128,1"), "set_particles_anim_h_frames", "get_particles_anim_h_frames");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "particles_anim_v_frames", PROPERTY_HINT_RANGE, "1,128,1"), "set_particles_anim_v_frames", "get_particles_anim_v_frames");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "particles_anim_loop"), "set_particles_anim_loop", "get_particles_anim_loop");

	ADD_GROUP("Grow", "grow_");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "grow", PROPERTY_HINT_GROUP_ENABLE), "set_grow_enabled", "is_grow_enabled");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "grow_amount", PROPERTY_HINT_RANGE, "-16,16,0.001,suffix:m"), "set_grow", "get_grow");

	ADD_GROUP("Transform", "");
	ADD_PROPERTYI(PropertyInfo(Variant::BOOL, "fixed_size"), "set_flag", "get_flag", FLAG_FIXED_SIZE);
	ADD_PROPERTYI(PropertyInfo(Variant::BOOL, "use_point_size"), "set_flag", "get_flag", FLAG_USE_POINT_SIZE);
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "point_size", PROPERTY_HINT_RANGE, "0.1,128,0.1,suffix:px"), "set_point_size", "get_point_size");
	ADD_PROPERTYI(PropertyInfo(Variant::BOOL, "use_particle_trails"), "set_flag", "get_flag", FLAG_PARTICLE_TRAILS_MODE);
	ADD_PROPERTYI(PropertyInfo(Variant::BOOL, "use_z_clip_scale"), "set_flag", "get_flag", FLAG_USE_Z_CLIP_SCALE);
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "z_clip_scale", PROPERTY_HINT_RANGE, "0.01,1.0,0.01"), "set_z_clip_scale", "get_z_clip_scale");
	ADD_PROPERTYI(PropertyInfo(Variant::BOOL, "use_fov_override"), "set_flag", "get_flag", FLAG_USE_FOV_OVERRIDE);
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "fov_override", PROPERTY_HINT_RANGE, "1,179,0.1,degrees"), "set_fov_override", "get_fov_override");

	ADD_GROUP("Proximity Fade", "proximity_fade_");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "proximity_fade_enabled", PROPERTY_HINT_GROUP_ENABLE), "set_proximity_fade_enabled", "is_proximity_fade_enabled");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "proximity_fade_distance", PROPERTY_HINT_RANGE, "0.01,4096,0.01,suffix:m"), "set_proximity_fade_distance", "get_proximity_fade_distance");

	ADD_GROUP("MSDF", "msdf_");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "msdf_pixel_range", PROPERTY_HINT_RANGE, "1,100,1"), "set_msdf_pixel_range", "get_msdf_pixel_range");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "msdf_outline_size", PROPERTY_HINT_RANGE, "0,250,1"), "set_msdf_outline_size", "get_msdf_outline_size");

	ADD_GROUP("Distance Fade", "distance_fade_");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "distance_fade_mode", PROPERTY_HINT_ENUM, "Disabled,PixelAlpha,PixelDither,ObjectDither"), "set_distance_fade", "get_distance_fade");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "distance_fade_min_distance", PROPERTY_HINT_RANGE, "0,4096,0.01,suffix:m"), "set_distance_fade_min_distance", "get_distance_fade_min_distance");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "distance_fade_max_distance", PROPERTY_HINT_RANGE, "0,4096,0.01,suffix:m"), "set_distance_fade_max_distance", "get_distance_fade_max_distance");

	ADD_GROUP("Stencil", "stencil_");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "stencil_mode", PROPERTY_HINT_ENUM, "Disabled,Outline,X-Ray,Custom"), "set_stencil_mode", "get_stencil_mode");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "stencil_flags", PROPERTY_HINT_FLAGS, "Read,Write,Write Depth Fail"), "set_stencil_flags", "get_stencil_flags");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "stencil_compare", PROPERTY_HINT_ENUM, "Always,Less,Equal,Less Or Equal,Greater,Not Equal,Greater Or Equal"), "set_stencil_compare", "get_stencil_compare");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "stencil_reference", PROPERTY_HINT_RANGE, "0,255,1"), "set_stencil_reference", "get_stencil_reference");

	ADD_PROPERTY(PropertyInfo(Variant::COLOR, "stencil_color", PROPERTY_HINT_NONE), "set_stencil_effect_color", "get_stencil_effect_color");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "stencil_outline_thickness", PROPERTY_HINT_RANGE, "0,1,0.001,or_greater,suffix:m"), "set_stencil_effect_outline_thickness", "get_stencil_effect_outline_thickness");

	BIND_ENUM_VALUE(TEXTURE_ALBEDO);
	BIND_ENUM_VALUE(TEXTURE_METALLIC);
	BIND_ENUM_VALUE(TEXTURE_ROUGHNESS);
	BIND_ENUM_VALUE(TEXTURE_EMISSION);
	BIND_ENUM_VALUE(TEXTURE_NORMAL);
	BIND_ENUM_VALUE(TEXTURE_BENT_NORMAL);
	BIND_ENUM_VALUE(TEXTURE_RIM);
	BIND_ENUM_VALUE(TEXTURE_CLEARCOAT);
	BIND_ENUM_VALUE(TEXTURE_FLOWMAP);
	BIND_ENUM_VALUE(TEXTURE_AMBIENT_OCCLUSION);
	BIND_ENUM_VALUE(TEXTURE_HEIGHTMAP);
	BIND_ENUM_VALUE(TEXTURE_SUBSURFACE_SCATTERING);
	BIND_ENUM_VALUE(TEXTURE_SUBSURFACE_TRANSMITTANCE);
	BIND_ENUM_VALUE(TEXTURE_BACKLIGHT);
	BIND_ENUM_VALUE(TEXTURE_REFRACTION);
	BIND_ENUM_VALUE(TEXTURE_DETAIL_MASK);
	BIND_ENUM_VALUE(TEXTURE_DETAIL_ALBEDO);
	BIND_ENUM_VALUE(TEXTURE_DETAIL_NORMAL);
	BIND_ENUM_VALUE(TEXTURE_ORM);
	BIND_ENUM_VALUE(TEXTURE_MAX);

	BIND_ENUM_VALUE(TEXTURE_FILTER_NEAREST);
	BIND_ENUM_VALUE(TEXTURE_FILTER_LINEAR);
	BIND_ENUM_VALUE(TEXTURE_FILTER_NEAREST_WITH_MIPMAPS);
	BIND_ENUM_VALUE(TEXTURE_FILTER_LINEAR_WITH_MIPMAPS);
	BIND_ENUM_VALUE(TEXTURE_FILTER_NEAREST_WITH_MIPMAPS_ANISOTROPIC);
	BIND_ENUM_VALUE(TEXTURE_FILTER_LINEAR_WITH_MIPMAPS_ANISOTROPIC);
	BIND_ENUM_VALUE(TEXTURE_FILTER_MAX);

	BIND_ENUM_VALUE(DETAIL_UV_1);
	BIND_ENUM_VALUE(DETAIL_UV_2);

	BIND_ENUM_VALUE(TRANSPARENCY_DISABLED);
	BIND_ENUM_VALUE(TRANSPARENCY_ALPHA);
	BIND_ENUM_VALUE(TRANSPARENCY_ALPHA_SCISSOR);
	BIND_ENUM_VALUE(TRANSPARENCY_ALPHA_HASH);
	BIND_ENUM_VALUE(TRANSPARENCY_ALPHA_DEPTH_PRE_PASS);
	BIND_ENUM_VALUE(TRANSPARENCY_MAX);

	BIND_ENUM_VALUE(SHADING_MODE_UNSHADED);
	BIND_ENUM_VALUE(SHADING_MODE_PER_PIXEL);
	BIND_ENUM_VALUE(SHADING_MODE_PER_VERTEX);
	BIND_ENUM_VALUE(SHADING_MODE_MAX);

	BIND_ENUM_VALUE(FEATURE_EMISSION);
	BIND_ENUM_VALUE(FEATURE_NORMAL_MAPPING);
	BIND_ENUM_VALUE(FEATURE_RIM);
	BIND_ENUM_VALUE(FEATURE_CLEARCOAT);
	BIND_ENUM_VALUE(FEATURE_ANISOTROPY);
	BIND_ENUM_VALUE(FEATURE_AMBIENT_OCCLUSION);
	BIND_ENUM_VALUE(FEATURE_HEIGHT_MAPPING);
	BIND_ENUM_VALUE(FEATURE_SUBSURFACE_SCATTERING);
	BIND_ENUM_VALUE(FEATURE_SUBSURFACE_TRANSMITTANCE);
	BIND_ENUM_VALUE(FEATURE_BACKLIGHT);
	BIND_ENUM_VALUE(FEATURE_REFRACTION);
	BIND_ENUM_VALUE(FEATURE_DETAIL);
	BIND_ENUM_VALUE(FEATURE_BENT_NORMAL_MAPPING);
	BIND_ENUM_VALUE(FEATURE_PARTICLES_ANIMATION);
	BIND_ENUM_VALUE(FEATURE_MAX);

	BIND_ENUM_VALUE(BLEND_MODE_MIX);
	BIND_ENUM_VALUE(BLEND_MODE_ADD);
	BIND_ENUM_VALUE(BLEND_MODE_SUB);
	BIND_ENUM_VALUE(BLEND_MODE_MUL);
	BIND_ENUM_VALUE(BLEND_MODE_PREMULT_ALPHA);

	BIND_ENUM_VALUE(ALPHA_ANTIALIASING_OFF);
	BIND_ENUM_VALUE(ALPHA_ANTIALIASING_ALPHA_TO_COVERAGE);
	BIND_ENUM_VALUE(ALPHA_ANTIALIASING_ALPHA_TO_COVERAGE_AND_TO_ONE);

	BIND_ENUM_VALUE(DEPTH_DRAW_OPAQUE_ONLY);
	BIND_ENUM_VALUE(DEPTH_DRAW_ALWAYS);
	BIND_ENUM_VALUE(DEPTH_DRAW_DISABLED);

	BIND_ENUM_VALUE(DEPTH_TEST_DEFAULT);
	BIND_ENUM_VALUE(DEPTH_TEST_INVERTED);

	BIND_ENUM_VALUE(CULL_BACK);
	BIND_ENUM_VALUE(CULL_FRONT);
	BIND_ENUM_VALUE(CULL_DISABLED);

	BIND_ENUM_VALUE(FLAG_DISABLE_DEPTH_TEST);
	BIND_ENUM_VALUE(FLAG_ALBEDO_FROM_VERTEX_COLOR);
	BIND_ENUM_VALUE(FLAG_SRGB_VERTEX_COLOR);
	BIND_ENUM_VALUE(FLAG_USE_POINT_SIZE);
	BIND_ENUM_VALUE(FLAG_FIXED_SIZE);
	BIND_ENUM_VALUE(FLAG_BILLBOARD_KEEP_SCALE);
	BIND_ENUM_VALUE(FLAG_UV1_USE_TRIPLANAR);
	BIND_ENUM_VALUE(FLAG_UV2_USE_TRIPLANAR);
	BIND_ENUM_VALUE(FLAG_UV1_USE_WORLD_TRIPLANAR);
	BIND_ENUM_VALUE(FLAG_UV2_USE_WORLD_TRIPLANAR);
	BIND_ENUM_VALUE(FLAG_AO_ON_UV2);
	BIND_ENUM_VALUE(FLAG_EMISSION_ON_UV2);
	BIND_ENUM_VALUE(FLAG_ALBEDO_TEXTURE_FORCE_SRGB);
	BIND_ENUM_VALUE(FLAG_DONT_RECEIVE_SHADOWS);
	BIND_ENUM_VALUE(FLAG_DISABLE_AMBIENT_LIGHT);
	BIND_ENUM_VALUE(FLAG_USE_SHADOW_TO_OPACITY);
	BIND_ENUM_VALUE(FLAG_USE_TEXTURE_REPEAT);
	BIND_ENUM_VALUE(FLAG_INVERT_HEIGHTMAP);
	BIND_ENUM_VALUE(FLAG_SUBSURFACE_MODE_SKIN);
	BIND_ENUM_VALUE(FLAG_PARTICLE_TRAILS_MODE);
	BIND_ENUM_VALUE(FLAG_ALBEDO_TEXTURE_MSDF);
	BIND_ENUM_VALUE(FLAG_DISABLE_FOG);
	BIND_ENUM_VALUE(FLAG_DISABLE_SPECULAR_OCCLUSION);
	BIND_ENUM_VALUE(FLAG_USE_Z_CLIP_SCALE);
	BIND_ENUM_VALUE(FLAG_USE_FOV_OVERRIDE);
	BIND_ENUM_VALUE(FLAG_MAX);

	BIND_ENUM_VALUE(DIFFUSE_BURLEY);
	BIND_ENUM_VALUE(DIFFUSE_LAMBERT);
	BIND_ENUM_VALUE(DIFFUSE_LAMBERT_WRAP);
	BIND_ENUM_VALUE(DIFFUSE_TOON);

	BIND_ENUM_VALUE(SPECULAR_SCHLICK_GGX);
	BIND_ENUM_VALUE(SPECULAR_TOON);
	BIND_ENUM_VALUE(SPECULAR_DISABLED);

	BIND_ENUM_VALUE(BILLBOARD_DISABLED);
	BIND_ENUM_VALUE(BILLBOARD_ENABLED);
	BIND_ENUM_VALUE(BILLBOARD_FIXED_Y);
	BIND_ENUM_VALUE(BILLBOARD_PARTICLES);

	BIND_ENUM_VALUE(TEXTURE_CHANNEL_RED);
	BIND_ENUM_VALUE(TEXTURE_CHANNEL_GREEN);
	BIND_ENUM_VALUE(TEXTURE_CHANNEL_BLUE);
	BIND_ENUM_VALUE(TEXTURE_CHANNEL_ALPHA);
	BIND_ENUM_VALUE(TEXTURE_CHANNEL_GRAYSCALE);

	BIND_ENUM_VALUE(EMISSION_OP_ADD);
	BIND_ENUM_VALUE(EMISSION_OP_MULTIPLY);

	BIND_ENUM_VALUE(DISTANCE_FADE_DISABLED);
	BIND_ENUM_VALUE(DISTANCE_FADE_PIXEL_ALPHA);
	BIND_ENUM_VALUE(DISTANCE_FADE_PIXEL_DITHER);
	BIND_ENUM_VALUE(DISTANCE_FADE_OBJECT_DITHER);

	BIND_ENUM_VALUE(STENCIL_MODE_DISABLED);
	BIND_ENUM_VALUE(STENCIL_MODE_OUTLINE);
	BIND_ENUM_VALUE(STENCIL_MODE_XRAY);
	BIND_ENUM_VALUE(STENCIL_MODE_CUSTOM);

	BIND_ENUM_VALUE(STENCIL_FLAG_READ);
	BIND_ENUM_VALUE(STENCIL_FLAG_WRITE);
	BIND_ENUM_VALUE(STENCIL_FLAG_WRITE_DEPTH_FAIL);

	BIND_ENUM_VALUE(STENCIL_COMPARE_ALWAYS);
	BIND_ENUM_VALUE(STENCIL_COMPARE_LESS);
	BIND_ENUM_VALUE(STENCIL_COMPARE_EQUAL);
	BIND_ENUM_VALUE(STENCIL_COMPARE_LESS_OR_EQUAL);
	BIND_ENUM_VALUE(STENCIL_COMPARE_GREATER);
	BIND_ENUM_VALUE(STENCIL_COMPARE_NOT_EQUAL);
	BIND_ENUM_VALUE(STENCIL_COMPARE_GREATER_OR_EQUAL);
}

BaseMaterial3D::BaseMaterial3D(bool in_orm) :
		element(this) {
	orm = in_orm;
	// Initialize to the same values as the shader
	set_albedo(Color(1.0, 1.0, 1.0, 1.0));
	set_specular(0.5);
	set_roughness(1.0);
	set_metallic(0.0);
	set_emission(Color(0, 0, 0));
	set_emission_energy_multiplier(1.0);
	set_normal_scale(1);
	set_rim(1.0);
	set_rim_tint(0.5);
	set_clearcoat(1);
	set_clearcoat_roughness(0.5);
	set_anisotropy(0);
	set_heightmap_scale(5.0);
	set_subsurface_scattering_strength(0);
	set_backlight(Color(0, 0, 0));
	set_transmittance_color(Color(1, 1, 1, 1));
	set_transmittance_depth(0.1);
	set_transmittance_boost(0.0);
	set_refraction(0.05);
	set_point_size(1);
	set_uv1_offset(Vector3(0, 0, 0));
	set_uv1_scale(Vector3(1, 1, 1));
	set_uv1_triplanar_blend_sharpness(1);
	set_uv2_offset(Vector3(0, 0, 0));
	set_uv2_scale(Vector3(1, 1, 1));
	set_uv2_triplanar_blend_sharpness(1);
	set_billboard_mode(BILLBOARD_DISABLED);
	set_particles_anim_h_frames(1);
	set_particles_anim_v_frames(1);
	set_particles_anim_loop(false);

	set_transparency(TRANSPARENCY_DISABLED);
	set_alpha_antialiasing(ALPHA_ANTIALIASING_OFF);
	// Alpha scissor threshold of 0.5 matches the glTF specification and Label3D default.
	// <https://www.khronos.org/registry/glTF/specs/2.0/glTF-2.0.html#_material_alphacutoff>
	set_alpha_scissor_threshold(0.5);
	set_alpha_hash_scale(1.0);
	set_alpha_antialiasing_edge(0.3);

	set_proximity_fade_distance(1);
	set_distance_fade_min_distance(0);
	set_distance_fade_max_distance(10);

	set_ao_light_affect(0.0);

	set_metallic_texture_channel(TEXTURE_CHANNEL_RED);
	set_roughness_texture_channel(TEXTURE_CHANNEL_RED);
	set_ao_texture_channel(TEXTURE_CHANNEL_RED);
	set_refraction_texture_channel(TEXTURE_CHANNEL_RED);

	set_grow(0.0);

	set_msdf_pixel_range(4.0);
	set_msdf_outline_size(0.0);

	set_heightmap_deep_parallax_min_layers(8);
	set_heightmap_deep_parallax_max_layers(32);
	set_heightmap_deep_parallax_flip_tangent(false); //also sets binormal

	set_z_clip_scale(1.0);
	set_fov_override(75.0);

	set_stencil_mode(STENCIL_MODE_DISABLED);

	flags[FLAG_ALBEDO_TEXTURE_MSDF] = false;
	flags[FLAG_USE_TEXTURE_REPEAT] = true;

	current_key.invalid_key = 1;
}

BaseMaterial3D::~BaseMaterial3D() {
	RETURN_IF_NULL(RS::get_singleton());

	{
		MutexLock lock(shader_map_mutex);
		if (shader_map.has(current_key)) {
			shader_map[current_key].users--;
			if (shader_map[current_key].users == 0) {
				// Deallocate shader which is no longer in use.
				RS::get_singleton()->free_rid(shader_map[current_key].shader);
				shader_map.erase(current_key);
			}
		}
	}

	if (_get_material().is_valid()) {
		RS::get_singleton()->material_set_shader(_get_material(), RID());
	}
}

//////////////////////

///////////////////////
