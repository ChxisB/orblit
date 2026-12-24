/**************************************************************************/
/*  material.cpp                                                          */

#include "material.h"

#include "core/config/engine.h"
#include "core/io/resource_loader.h"
#include "core/object/callable_mp.h"
#include "core/object/class_registry.h"
#include "core/os/os.h"
#include "scene/stage/stage.h"
#include "systems/rendering/rendering_system.h"

void Material::set_next_pass(const Ref<Material> &in_pass) {
	// A chain of passes that led back here would never end.
	for (Ref<Material> chained = in_pass; chained.is_valid(); chained = chained->get_next_pass()) {
		RETURN_IF_MSG(chained == this, "Can't set as next_pass one of its parents to prevent crashes due to recursive loop.");
	}
	if (next_pass == in_pass) {
		return;
	}
	next_pass = in_pass;

	if (material.is_null()) {
		return;
	}
	const RID next_rid = next_pass.is_valid() ? next_pass->get_rid() : RID();
	RS::get_singleton()->material_set_next_pass(material, next_rid);
}

void Material::set_render_priority(int in_priority) {
	RETURN_IF(in_priority < RENDER_PRIORITY_MIN);
	RETURN_IF(in_priority > RENDER_PRIORITY_MAX);
	render_priority = in_priority;
	if (material.is_valid()) {
		RS::get_singleton()->material_set_render_priority(material, render_priority);
	}
}

void Material::_validate_property(PropertyInfo &in_property) const {
	const bool unused_pass = in_property.name == "next_pass" && !_can_do_next_pass();
	const bool unused_priority = in_property.name == "render_priority" && !_can_use_render_priority();
	if (unused_pass || unused_priority) {
		in_property.usage = PROPERTY_USAGE_NONE;
	}
}

void Material::_mark_ready() {
	init_state = INIT_STATE_READY;
}

void Material::_mark_initialized(const Callable &in_add_to_dirty_list, const Callable &in_update_shader) {
	// Outside a resource load the dirty list is safe to use.
	if (!ResourceLoader::is_within_load()) {
		_mark_ready();
		in_add_to_dirty_list.call();
		return;
	}

	// A load may run on a thread, so the shader is updated directly instead of through the dirty list.
	ASSERT_IN_DEV_BUILD(init_state != INIT_STATE_READY);
	if (init_state != INIT_STATE_UNINITIALIZED) {
		return; // Already queued.
	}
	if (!in_update_shader.is_valid()) {
		_mark_ready();
		return;
	}
	init_state = INIT_STATE_INITIALIZING;
	member_callable(this, &Material::_mark_ready).call_deferred();
	in_update_shader.call_deferred();
}

void Material::inspect_native_shader_code() {
	const RID shader = get_shader_rid();
	Stage *stage = Object::cast_to<Stage>(OS::get_singleton()->get_main_loop());
	if (!stage || !shader.is_valid()) {
		return;
	}
	stage->call_group_flags(Stage::GROUP_CALL_DEFERRED, "_native_shader_source_visualizer", "_inspect_shader", shader);
}

Shader::Mode Material::get_shader_mode() const {
	Shader::Mode mode = Shader::MODE_MAX;
	ORBLIT_VIRTUAL_CALL(_get_shader_mode, mode);
	return mode;
}

RID Material::get_shader_rid() const {
	RID shader;
	ORBLIT_VIRTUAL_CALL(_get_shader_rid, shader);
	return shader;
}

bool Material::_can_do_next_pass() const {
	bool allowed = false;
	ORBLIT_VIRTUAL_CALL(_can_do_next_pass, allowed);
	return allowed;
}

bool Material::_can_use_render_priority() const {
	bool allowed = false;
	ORBLIT_VIRTUAL_CALL(_can_use_render_priority, allowed);
	return allowed;
}

Ref<Resource> Material::create_placeholder() const {
	return Ref<PlaceholderMaterial>(heap_new(PlaceholderMaterial));
}

void Material::register_members() {
	ClassRegistry::bind_method(D_METHOD("set_next_pass", "next_pass"), &Material::set_next_pass);
	ClassRegistry::bind_method(D_METHOD("get_next_pass"), &Material::get_next_pass);
	ClassRegistry::bind_method(D_METHOD("set_render_priority", "priority"), &Material::set_render_priority);
	ClassRegistry::bind_method(D_METHOD("get_render_priority"), &Material::get_render_priority);

	ClassRegistry::bind_method(D_METHOD("inspect_native_shader_code"), &Material::inspect_native_shader_code);
	ClassRegistry::set_method_flags(get_static_class_name(), StringName("inspect_native_shader_code"), METHOD_FLAGS_DEFAULT | METHOD_FLAG_EDITOR);

	ClassRegistry::bind_method(D_METHOD("create_placeholder"), &Material::create_placeholder);

	const String priority_range = itos(RENDER_PRIORITY_MIN) + "," + itos(RENDER_PRIORITY_MAX) + ",1";
	ADD_PROPERTY(PropertyInfo(Variant::INT, "render_priority", PROPERTY_HINT_RANGE, priority_range), "set_render_priority", "get_render_priority");
	ADD_PROPERTY(PropertyInfo(Variant::OBJECT, "next_pass", PROPERTY_HINT_RESOURCE_TYPE, Material::get_static_class_name()), "set_next_pass", "get_next_pass");

	BIND_CONSTANT(RENDER_PRIORITY_MAX);
	BIND_CONSTANT(RENDER_PRIORITY_MIN);

	ORBLIT_VIRTUAL_BIND(_get_shader_rid)
	ORBLIT_VIRTUAL_BIND(_get_shader_mode)
	ORBLIT_VIRTUAL_BIND(_can_do_next_pass)
	ORBLIT_VIRTUAL_BIND(_can_use_render_priority)
}

Material::~Material() {
	if (material.is_null()) {
		return;
	}
	RETURN_IF_NULL(RenderingSystem::get_singleton());
	RenderingSystem::get_singleton()->free_rid(material);
}

// The rendering system takes a texture by its resource ID, and nil unsets a parameter.
static Variant material_param_to_server_value(const Variant &in_value) {
	if (in_value.get_type() != Variant::OBJECT) {
		return in_value;
	}
	const RID resource = in_value;
	return resource.is_valid() ? Variant(resource) : Variant();
}

// Whether a cached value still suits a uniform, which may have changed type since it was set.
static bool material_value_fits_uniform(const PropertyInfo &in_uniform, const Variant &in_value) {
	// Older projects stored other array types, so any array that converts is kept.
	if (in_value.is_array()) {
		return Variant::can_convert(in_uniform.type, in_value.get_type());
	}
	if (in_uniform.type != in_value.get_type()) {
		return false;
	}
	if (in_uniform.type != Variant::OBJECT) {
		return true;
	}
	// A subclass of the sampler type still fits. A freed object never does.
	const Object *object = in_value.get_validated_object();
	return object && object->is_class(in_uniform.hint_string);
}

// Sorts uniforms under their inspector group, keeping the order in which groups first appear.
class ShaderParameterGroups {
	HashMap<String, List<PropertyInfo>> groups;
	LocalVector<String> order;
	// Empty for uniforms outside every group.
	String current;

	List<PropertyInfo> &_open_current() {
		if (!groups.has(current)) {
			PropertyInfo header;
			header.usage = PROPERTY_USAGE_GROUP;
			header.name = current.is_empty() ? String("Shader Parameters") : current.capitalize();
			header.hint_string = "shader_parameter/";

			List<PropertyInfo> entries;
			entries.push_back(header);
			groups.insert(current, entries);
			order.push_back(current);
		}
		return groups[current];
	}

public:
	// An empty name closes the current group.
	void start_group(const String &in_name) {
		current = in_name;
		if (!current.is_empty()) {
			_open_current();
		}
	}

	void add(const PropertyInfo &in_property) {
		_open_current().push_back(in_property);
	}

	void append_to(List<PropertyInfo> *out_properties) const {
		for (const String &group : order) {
			for (const PropertyInfo &entry : groups[group]) {
				out_properties->push_back(entry);
			}
		}
	}
};

bool ShaderMaterial::_set(const StringName &in_property, const Variant &in_value) {
	if (shader.is_null()) {
		return false;
	}
	const StringName *known = remap_cache.getptr(in_property);
	if (known) {
		set_shader_parameter(*known, in_value);
		return true;
	}
	const String property = in_property;
	if (!property.begins_with("shader_parameter/")) {
		return false;
	}
	const String uniform = property.trim_prefix("shader_parameter/");
	remap_cache[property] = uniform;
	set_shader_parameter(uniform, in_value);
	return true;
}

bool ShaderMaterial::_get(const StringName &in_property, Variant &out_value) const {
	if (shader.is_null()) {
		return false;
	}
	const StringName *known = remap_cache.getptr(in_property);
	if (!known) {
		return false;
	}
	out_value = get_shader_parameter(*known);
	return true;
}

void ShaderMaterial::_get_property_list(List<PropertyInfo> *out_properties) const {
	if (shader.is_null()) {
		return;
	}
	List<PropertyInfo> uniforms;
	shader->get_shader_uniform_list(&uniforms, true);

	ShaderParameterGroups groups;
	for (const PropertyInfo &uniform : uniforms) {
		if (uniform.usage == PROPERTY_USAGE_GROUP) {
			groups.start_group(uniform.name);
			continue;
		}
		PropertyInfo property = uniform;
		property.name = "shader_parameter/" + property.name;

		const Variant *cached = param_cache.getptr(uniform.name);
		if (!cached || !material_value_fits_uniform(uniform, *cached)) {
			// Never edited, or the uniform changed type. Show the shader's default.
			param_cache.insert(uniform.name, RS::get_singleton()->shader_get_parameter_default(shader->get_rid(), uniform.name));
			remap_cache.insert(property.name, uniform.name);
		}
		groups.add(property);
	}
	groups.append_to(out_properties);
}

bool ShaderMaterial::_property_can_revert(const StringName &in_property) const {
	if (shader.is_null()) {
		return false;
	}
	return remap_cache.has(in_property) || in_property == StringName("render_priority") || in_property == StringName("next_pass");
}

bool ShaderMaterial::_property_get_revert(const StringName &in_property, Variant &out_value) const {
	if (shader.is_null()) {
		return false;
	}
	const StringName *uniform = remap_cache.getptr(in_property);
	if (uniform) {
		out_value = RS::get_singleton()->shader_get_parameter_default(shader->get_rid(), *uniform);
	} else if (in_property == "render_priority") {
		out_value = 0;
	} else if (in_property == "next_pass") {
		out_value = Variant();
	} else {
		return false;
	}
	return true;
}

void ShaderMaterial::set_shader(const Ref<Shader> &in_shader) {
	// Only the editor follows shader edits. Outside it the property list is never read again,
	// and connecting is slow enough to matter.
	const bool follow_edits = Engine::get_singleton()->is_editor_hint();
	const Callable on_changed = member_callable(this, &ShaderMaterial::_shader_changed);
	if (follow_edits && shader.is_valid()) {
		shader->disconnect_changed(on_changed);
	}
	shader = in_shader;

	const RID shader_rid = ShaderMaterial::get_shader_rid();
	if (follow_edits && shader.is_valid()) {
		shader->connect_changed(on_changed);
	}
	if (_get_material().is_valid()) {
		RS::get_singleton()->material_set_shader(_get_material(), shader_rid);
	}
	notify_property_list_changed(); // The shader decides which parameters exist.
	emit_changed();
}

void ShaderMaterial::set_shader_parameter(const StringName &in_param, const Variant &in_value) {
	// A parameter set for the first time needs its property name, so _get can find it.
	if (in_value.get_type() != Variant::NIL && !param_cache.has(in_param)) {
		remap_cache["shader_parameter/" + in_param.string()] = in_param;
	}
	// A texture without a resource ID is forgotten, the same as clearing the parameter.
	const Variant server_value = material_param_to_server_value(in_value);
	if (server_value.get_type() == Variant::NIL) {
		param_cache.erase(in_param);
	} else {
		param_cache[in_param] = in_value;
	}
	if (_get_material().is_valid()) {
		RS::get_singleton()->material_set_param(_get_material(), in_param, server_value);
	}
}

Variant ShaderMaterial::get_shader_parameter(const StringName &in_param) const {
	const Variant *cached = param_cache.getptr(in_param);
	return cached ? *cached : Variant();
}

void ShaderMaterial::_shader_changed() {
	notify_property_list_changed();
}

void ShaderMaterial::_check_material_rid() const {
	MutexLock lock(material_rid_mutex);
	if (_get_material().is_valid()) {
		return;
	}
	const Ref<Material> next = get_next_pass();
	const RID next_rid = next.is_valid() ? next->get_rid() : RID();
	_set_material(RS::get_singleton()->material_create_from_shader(next_rid, get_render_priority(), ShaderMaterial::get_shader_rid()));

	for (const KeyValue<StringName, Variant> &param : param_cache) {
		RS::get_singleton()->material_set_param(_get_material(), param.key, material_param_to_server_value(param.value));
	}
}

void ShaderMaterial::register_members() {
	ClassRegistry::bind_method(D_METHOD("set_shader", "shader"), &ShaderMaterial::set_shader);
	ClassRegistry::bind_method(D_METHOD("get_shader"), &ShaderMaterial::get_shader);
	ClassRegistry::bind_method(D_METHOD("set_shader_parameter", "param", "value"), &ShaderMaterial::set_shader_parameter);
	ClassRegistry::bind_method(D_METHOD("get_shader_parameter", "param"), &ShaderMaterial::get_shader_parameter);

	const PropertyInfo shader_info(Variant::OBJECT, "shader", PROPERTY_HINT_RESOURCE_TYPE, Shader::get_static_class_name());
	ADD_PROPERTY(shader_info, "set_shader", "get_shader");
}

#ifdef TOOLS_ENABLED
void ShaderMaterial::get_argument_options(const StringName &in_function, int in_argument, List<String> *out_options) const {
	const bool names_parameter = in_argument == 0 && (in_function == StringName("get_shader_parameter") || in_function == StringName("set_shader_parameter"));
	if (names_parameter && shader.is_valid()) {
		List<PropertyInfo> uniforms;
		shader->get_shader_uniform_list(&uniforms);
		for (const PropertyInfo &uniform : uniforms) {
			out_options->push_back(uniform.name.trim_prefix("shader_parameter/").quote());
		}
	}
	Material::get_argument_options(in_function, in_argument, out_options);
}
#endif

bool ShaderMaterial::_is_spatial_shader() const {
	return shader.is_valid() && shader->get_mode() == Shader::MODE_SPATIAL;
}

bool ShaderMaterial::_can_do_next_pass() const {
	return _is_spatial_shader();
}

bool ShaderMaterial::_can_use_render_priority() const {
	return _is_spatial_shader();
}

Shader::Mode ShaderMaterial::get_shader_mode() const {
	return shader.is_valid() ? shader->get_mode() : Shader::MODE_SPATIAL;
}

RID ShaderMaterial::get_rid() const {
	_check_material_rid();
	return Material::get_rid();
}

RID ShaderMaterial::get_shader_rid() const {
	return shader.is_valid() ? shader->get_rid() : RID();
}
