/**************************************************************************/
/*  editor_resource_picker_types.cpp                                      */

#include "core/containers/local_vector.h"
#include "core/io/resource_loader.h"
#include "core/object/class_registry.h"
#include "editor/editor_node.h"
#include "editor/inspector/editor_inspector.h"
#include "editor/inspector/editor_resource_picker.h"

static bool _picker_hides_type(const StringName &p_type) {
	if (ClassRegistry::class_exists(p_type) && ClassRegistry::is_virtual(p_type)) {
		return true;
	}
	if (ScriptSystem::is_global_class(p_type)) {
		const Ref<Script> script = ResourceLoader::load(ScriptSystem::get_global_class_path(p_type));
		return script.is_null() || !script->is_script_valid() || script->is_abstract();
	}
	return p_type == CACHED_NAME("MissingResource");
}

// Lists a type and then everything that inherits it. The order is the order of the "new" menu.
static void _picker_collect_type(const StringName &p_type, LocalVector<StringName> &r_types) {
	if (r_types.has(p_type)) {
		return;
	}

	const bool is_engine_class = ClassRegistry::class_exists(p_type);
	if (!is_engine_class || !_picker_hides_type(p_type)) {
		r_types.push_back(p_type);
	}
	if (is_engine_class) {
		LocalVector<StringName> subclasses;
		ClassRegistry::get_inheriters_from_class(p_type, subclasses);
		for (const StringName &subclass : subclasses) {
			_picker_collect_type(subclass, r_types);
		}
	}

	List<StringName> scripts;
	ScriptSystem::get_inheriters_list(p_type, &scripts);
	for (const StringName &script : scripts) {
		_picker_collect_type(script, r_types);
	}
}

// The extra type that may be dropped on a base type, because the picker can wrap it in one.
static const char *_picker_wrappable_type(const String &p_base) {
	if (p_base == "BaseMaterial3D" || p_base == "PanoramaSkyMaterial") {
		return "Texture2D";
	}
	if (ClassRegistry::is_parent_class("ShaderMaterial", p_base)) {
		return "Shader";
	}
	if (ClassRegistry::is_parent_class("ImageTexture", p_base)) {
		return "Image";
	}
	return nullptr;
}

void EditorResourcePicker::_ensure_allowed_types() const {
	if (!allowed_types_without_convert.is_empty()) {
		return;
	}

	const Vector<String> bases = base_type.split(",");
	LocalVector<StringName> types;
	for (const String &entry : bases) {
		const String base = entry.strip_edges();
		// A leading "-" takes a type back out of what the earlier entries listed.
		if (base.begins_with("-")) {
			types.erase(base.right(-1));
		} else {
			_picker_collect_type(base, types);
		}
	}

	for (const StringName &type : types) {
		allowed_types_without_convert.insert(type);
	}
	allowed_types_with_convert = allowed_types_without_convert;
	for (const String &entry : bases) {
		const char *extra = _picker_wrappable_type(entry.strip_edges());
		if (extra) {
			allowed_types_with_convert.insert(extra);
		}
	}
}

bool EditorResourcePicker::_is_type_valid(const String &p_type_name, const HashSet<StringName> &p_allowed_types) const {
	for (const StringName &allowed : p_allowed_types) {
		const String base = allowed;
		if (p_type_name == base || ClassRegistry::is_parent_class(p_type_name, base) || EditorNode::get_editor_data().script_class_is_parent(p_type_name, base)) {
			return true;
		}
	}
	return false;
}

// The global class name of the script on a resource, or else its engine class.
String EditorResourcePicker::_get_resource_type(const Ref<Resource> &p_resource) const {
	if (p_resource.is_null()) {
		return String();
	}
	const Ref<Script> script = p_resource->get_script();
	if (script.is_valid()) {
		const String global_name = EditorNode::get_editor_data().script_class_get_name(script->get_path());
		if (!global_name.is_empty()) {
			return global_name;
		}
	}
	return p_resource->get_class();
}

StringName EditorResourcePicker::_get_custom_type_name(const Ref<Resource> &p_resource) const {
	if (!p_resource->get_script()) {
		return StringName();
	}
	return EditorNode::get_singleton()->get_object_custom_type_name(p_resource->get_script());
}

// For messages: "CustomName (EngineClass)" when the two differ.
String EditorResourcePicker::_describe_type(const Ref<Resource> &p_resource) const {
	const StringName custom_name = _get_custom_type_name(p_resource);
	if (custom_name.is_empty()) {
		return p_resource->get_class();
	}
	return vformat("%s (%s)", custom_name, p_resource->get_class());
}

bool EditorResourcePicker::_is_custom_type_script() const {
	const EditorProperty *property = Object::cast_to<EditorProperty>(get_parent());
	if (!property || property->get_edited_property() != CoreStringName(script)) {
		return false;
	}
	// A script on an object with a custom type is that type's script, or extends it.
	const Ref<Script> script = edited_resource;
	return script.is_valid() && resource_owner && resource_owner->has_meta(SCENE_NAME(_custom_type_script));
}

// The path that a new built-in resource assigned here belongs to.
String EditorResourcePicker::_get_owner_path() const {
	EditorProperty *row = Object::cast_to<EditorProperty>(get_parent());
	if (!row) {
		return String();
	}
	Object *object = row->get_edited_object();

	Entity *node = Object::cast_to<Entity>(object);
	if (!node) {
		const Resource *resource = Object::cast_to<Resource>(object);
		// A resource nested inside another built-in resource gets no path.
		return resource && !resource->is_built_in() ? resource->get_path() : String();
	}

	Entity *root = EditorNode::get_singleton()->get_editor_data().get_edited_scene_root();
	const bool is_prefab_root = !node->get_scene_file_path().is_empty();
	Entity *scene_node = is_prefab_root ? node : node->get_owner();
	if (!scene_node) {
		return String();
	}
	// A prefab, or an editable child of one, saves into the scene being edited. Anything else would be foreign.
	const bool use_root = is_prefab_root
			? root && root->get_scene_file_path() != scene_node->get_scene_file_path()
			: root && scene_node != root && !root->get_scene_file_path().is_empty();
	return use_root ? root->get_scene_file_path() : scene_node->get_scene_file_path();
}
