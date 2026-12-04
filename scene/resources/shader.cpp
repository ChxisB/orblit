/**************************************************************************/
/*  shader.cpp                                                            */

#include "shader.h"

#include "core/config/engine.h"
#include "core/object/callable_mp.h"
#include "core/object/class_registry.h"
#include "scene/resources/texture.h"
#include "scene/stage/stage.h"
#include "systems/rendering/rendering_system.h"
#include "systems/rendering/shader_language.h"
#include "systems/rendering/shader_preprocessor.h"

#ifdef TOOLS_ENABLED
#include "core/string/regex.h"
#include "editor/doc/editor_help.h"
#endif

Shader::Mode Shader::get_mode() const {
	return mode;
}

void Shader::_check_shader_rid() const {
	MutexLock lock(shader_rid_mutex);
	if (shader_rid.is_null() && !preprocessed_code.is_empty()) {
		shader_rid = RenderingSystem::get_singleton()->shader_create_from_code(preprocessed_code, get_path());
		preprocessed_code = String();
	}
}

void Shader::_dependency_changed() {
	// Preprocess and compile the code again because a dependency has changed. It also calls emit_changed() for us.
	_recompile();
}

void Shader::_recompile() {
	set_code(get_code());
}

void Shader::set_path(const String &in_path, bool in_take_over) {
	Resource::set_path(in_path, in_take_over);

	if (shader_rid.is_valid()) {
		RS::get_singleton()->shader_set_path_hint(shader_rid, in_path);
	}
}

void Shader::set_include_path(const String &in_path) {
	// Used only if the shader does not have a resource path set,
	// for example during loading stage or when created by code.
	include_path = in_path;
}

void Shader::set_code(const String &in_code_arg) {
	for (const Ref<ShaderInclude> &E : include_dependencies) {
		E->disconnect_changed(member_callable(this, &Shader::_dependency_changed));
	}

	code = in_code_arg;
	preprocessed_code = in_code_arg;

	{
		String path = get_path();
		if (path.is_empty()) {
			path = include_path;
		}
		// Preprocessor must run here and not in the server because:
		// 1) Need to keep track of include dependencies at resource level
		// 2) Server does not do interaction with Resource filetypes, this is a scene level feature.
		HashSet<Ref<ShaderInclude>> new_include_dependencies;
		ShaderPreprocessor preprocessor;
		Error result = preprocessor.preprocess(in_code_arg, path, preprocessed_code, &new_include_dependencies);
		if (result == OK) {
			// This ensures previous include resources are not freed and then re-loaded during parse (which would make compiling slower)
			include_dependencies = new_include_dependencies;
		}
	}

	// Try to get the shader type from the final, fully preprocessed shader code.
	String type = ShaderLanguage::get_shader_type(preprocessed_code);

	if (type == "canvas_item") {
		mode = MODE_CANVAS_ITEM;
	} else if (type == "particles") {
		mode = MODE_PARTICLES;
	} else if (type == "sky") {
		mode = MODE_SKY;
	} else if (type == "fog") {
		mode = MODE_FOG;
	} else if (type == "texture_blit") {
		mode = MODE_TEXTURE_BLIT;
	} else {
		mode = MODE_SPATIAL;
	}

	for (const Ref<ShaderInclude> &E : include_dependencies) {
		E->connect_changed(member_callable(this, &Shader::_dependency_changed));
	}

	if (shader_rid.is_valid()) {
		RenderingSystem::get_singleton()->shader_set_code(shader_rid, preprocessed_code);
		preprocessed_code = String();
	}

	emit_changed();
}

String Shader::get_code() const {
	_update_shader();
	return code;
}

void Shader::inspect_native_shader_code() {
	Stage *st = Stage::get_singleton();
	RID _shader = get_rid();
	if (st && _shader.is_valid()) {
		st->call_group_flags(Stage::GROUP_CALL_DEFERRED, "_native_shader_source_visualizer", "_inspect_shader", _shader);
	}
}

void Shader::get_shader_uniform_list(List<PropertyInfo> *in_params, bool in_get_groups) const {
	_update_shader();
	_check_shader_rid();

	List<PropertyInfo> local;
	RenderingSystem::get_singleton()->get_shader_parameter_list(shader_rid, &local);

#ifdef TOOLS_ENABLED
	DocData::ClassDoc class_doc;
	bool generate_doc = Engine::get_singleton()->is_editor_hint() && !get_path().is_empty();
	if (generate_doc) {
		class_doc.name = get_path().trim_prefix("res://").quote();
		class_doc.is_script_doc = true;
		class_doc.inherits = "Shader";
	}
#endif

	for (PropertyInfo &pi : local) {
		bool is_group = pi.usage == PROPERTY_USAGE_GROUP || pi.usage == PROPERTY_USAGE_SUBGROUP;
		if (!in_get_groups && is_group) {
			continue;
		}
		if (!is_group) {
			if (default_textures.has(pi.name)) { //do not show default textures
				continue;
			}
		}
		if (in_params) {
			//small little hack
			if (pi.type == Variant::RID) {
				pi.type = Variant::OBJECT;
			}
#ifdef TOOLS_ENABLED
			if (generate_doc) {
				DocData::PropertyDoc prop_doc;
				prop_doc.name = "shader_parameter/" + pi.name;
				const RegEx pattern("/\\*\\*\\s([^*]|[\\r\\n]|(\\*+([^*/]|[\\r\\n])))*\\*+/\\s*uniform\\s+\\w+\\s+" + pi.name + "(?=[\\s:;=])");
				Ref<RegExMatch> pattern_ref = pattern.search(code);
				if (pattern_ref.is_valid()) {
					RegExMatch *match = pattern_ref.ptr();
					const RegEx pattern_tip("\\/\\*\\*([\\s\\S]*?)\\*/");
					Ref<RegExMatch> pattern_tip_ref = pattern_tip.search(match->get_string(0));
					RegExMatch *match_tip = pattern_tip_ref.ptr();
					const RegEx pattern_stripped("\\n\\s*\\*\\s*");
					prop_doc.description = pattern_stripped.sub(match_tip->get_string(1), "\n", true);

					pi.class_name = class_doc.name;
					class_doc.properties.push_back(prop_doc);
				}
			}
#endif
			in_params->push_back(pi);
		}
	}
#ifdef TOOLS_ENABLED
	if (generate_doc && class_doc.properties.size() > 0) {
		EditorHelp::add_doc(class_doc);
	}
#endif
}

RID Shader::get_rid() const {
	_update_shader();
	_check_shader_rid();

	return shader_rid;
}

void Shader::set_default_texture_parameter(const StringName &in_name_arg, const Ref<Texture> &in_texture, int in_index) {
	_check_shader_rid();

	if (in_texture.is_valid()) {
		if (!default_textures.has(in_name_arg)) {
			default_textures[in_name_arg] = HashMap<int, Ref<Texture>>();
		}
		default_textures[in_name_arg][in_index] = in_texture;
		RS::get_singleton()->shader_set_default_texture_parameter(shader_rid, in_name_arg, in_texture->get_rid(), in_index);
	} else {
		if (default_textures.has(in_name_arg) && default_textures[in_name_arg].has(in_index)) {
			default_textures[in_name_arg].erase(in_index);

			if (default_textures[in_name_arg].is_empty()) {
				default_textures.erase(in_name_arg);
			}
		}
		RS::get_singleton()->shader_set_default_texture_parameter(shader_rid, in_name_arg, RID(), in_index);
	}

	emit_changed();
}

Ref<Texture> Shader::get_default_texture_parameter(const StringName &in_name_arg, int in_index) const {
	if (default_textures.has(in_name_arg) && default_textures[in_name_arg].has(in_index)) {
		return default_textures[in_name_arg][in_index];
	}
	return Ref<Texture2D>();
}

void Shader::get_default_texture_parameter_list(List<StringName> *out_textures) const {
	for (const KeyValue<StringName, HashMap<int, Ref<Texture>>> &E : default_textures) {
		out_textures->push_back(E.key);
	}
}

bool Shader::is_text_shader() const {
	return true;
}

void Shader::_update_shader() const {
	// Base implementation does nothing.
}

Array Shader::_get_shader_uniform_list(bool in_get_groups) {
	List<PropertyInfo> uniform_list;
	get_shader_uniform_list(&uniform_list, in_get_groups);
	Array ret;
	for (const PropertyInfo &pi : uniform_list) {
		ret.push_back(pi.operator Dictionary());
	}
	return ret;
}

void Shader::register_members() {
	ClassRegistry::bind_method(D_METHOD("get_mode"), &Shader::get_mode);

	ClassRegistry::bind_method(D_METHOD("set_code", "code"), &Shader::set_code);
	ClassRegistry::bind_method(D_METHOD("get_code"), &Shader::get_code);

	ClassRegistry::bind_method(D_METHOD("set_default_texture_parameter", "name", "texture", "index"), &Shader::set_default_texture_parameter, DEFVAL(0));
	ClassRegistry::bind_method(D_METHOD("get_default_texture_parameter", "name", "index"), &Shader::get_default_texture_parameter, DEFVAL(0));

	ClassRegistry::bind_method(D_METHOD("get_shader_uniform_list", "get_groups"), &Shader::_get_shader_uniform_list, DEFVAL(false));

	ClassRegistry::bind_method(D_METHOD("set_include_path", "path"), &Shader::set_include_path);

	ClassRegistry::bind_method(D_METHOD("inspect_native_shader_code"), &Shader::inspect_native_shader_code);
	ClassRegistry::set_method_flags(get_static_class_name(), StringName("inspect_native_shader_code"), METHOD_FLAGS_DEFAULT | METHOD_FLAG_EDITOR);

	ADD_PROPERTY(PropertyInfo(Variant::STRING, "code", PROPERTY_HINT_NONE, "", PROPERTY_USAGE_NO_EDITOR), "set_code", "get_code");

	BIND_ENUM_VALUE(MODE_SPATIAL);
	BIND_ENUM_VALUE(MODE_CANVAS_ITEM);
	BIND_ENUM_VALUE(MODE_PARTICLES);
	BIND_ENUM_VALUE(MODE_SKY);
	BIND_ENUM_VALUE(MODE_FOG);
	BIND_ENUM_VALUE(MODE_TEXTURE_BLIT);
}

Shader::Shader() {
	// Shader RID will be empty until it is required.
}

Shader::~Shader() {
	if (shader_rid.is_valid()) {
		RETURN_IF_NULL(RenderingSystem::get_singleton());
		RenderingSystem::get_singleton()->free_rid(shader_rid);
	}
}
