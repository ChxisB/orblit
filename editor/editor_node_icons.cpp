/**************************************************************************/
/*  editor_node_icons.cpp                                                 */

#include "core/io/resource_loader.h"
#include "core/object/callable_mp.h"
#include "core/object/class_registry.h"
#include "editor/debugger/editor_debugger_inspector.h"
#include "editor/editor_data.h"
#include "editor/editor_node.h"
#include "editor/editor_string_names.h"
#include "editor/file_system/editor_file_system.h"
#include "editor/inspector/editor_resource_preview.h"
#include "editor/inspector/multi_entity_edit.h"
#include "scene/property_utils.h"
#include "scene/resources/image_texture.h"

namespace {
Ref<Script> script_of_object(const Object *in_object) {
	Ref<Script> script = in_object->get_script();
	if (script.is_null() && Object::cast_to<Script>(in_object)) {
		script = in_object;
	}
	return script;
}

bool is_concrete_native_class(const StringName &in_class) {
	return !ClassRegistry::is_virtual(in_class) && ClassRegistry::can_instantiate(in_class);
}

// A class counts as instantiable when it is a concrete native class or a global script class that is not abstract.
bool is_instantiable_class(const String &in_class) {
	if (ClassRegistry::class_exists(in_class)) {
		return is_concrete_native_class(in_class);
	}
	if (ScriptSystem::is_global_class(in_class)) {
		return !ScriptSystem::is_global_class_abstract(in_class);
	}
	return false;
}

// The native base class gives the icon of a script that has none. This matters for scripts that extend other scripts.
String native_base_of(const String &in_class, const String &in_script_path) {
	if (ScriptSystem::is_global_class(in_class)) {
		return ScriptSystem::get_global_class_native_base(in_class);
	}
	const Ref<Script> script = ResourceLoader::load(in_script_path, "Script");
	return script.is_valid() ? String(script->get_instance_base_type()) : String();
}

String script_path_for_class(const String &in_class) {
	if (ScriptSystem::is_global_class(in_class)) {
		return ScriptSystem::get_global_class_path(in_class);
	}
	// A class name that is a path to an existing script resource names that script.
	const bool names_script_file = !in_class.get_extension().is_empty() && ResourceLoader::exists(in_class);
	return names_script_file ? in_class : String();
}
} // namespace

Ref<Texture2D> EditorNode::_get_theme_class_icon(const String &in_class, const String &in_fallback, bool in_skip_fallback_virtual) {
	if (theme->has_icon(in_class, EditorStringName(EditorIcons))) {
		return theme->get_icon(in_class, EditorStringName(EditorIcons));
	}
	if (!in_fallback.is_empty() && theme->has_icon(in_fallback, EditorStringName(EditorIcons))) {
		return theme->get_icon(in_fallback, EditorStringName(EditorIcons));
	}
	if (!ClassRegistry::class_exists(in_class)) {
		return nullptr;
	}

	if (!in_skip_fallback_virtual && !is_concrete_native_class(in_class)) {
		const bool is_entity_class = ClassRegistry::is_parent_class(in_class, CACHED_NAME("Entity"));
		return theme->get_icon(is_entity_class ? "NodeDisabled" : "ObjectDisabled", EditorStringName(EditorIcons));
	}
	const StringName parent = ClassRegistry::get_parent_class_nocheck(in_class);
	if (!parent) {
		return nullptr;
	}
	// The parent is looked up with virtual classes skipped, since this class is concrete or skipping was asked for.
	return _get_class_or_script_icon(parent, "", "", false, true);
}

Ref<Texture2D> EditorNode::_get_class_or_script_icon(const String &in_class, const String &in_script_path, const String &in_fallback, bool in_fallback_script_to_theme, bool in_skip_fallback_virtual) {
	RETURN_VALUE_IF_MSG(in_class.is_empty(), nullptr, "Class name cannot be empty.");
	EditorData &data = EditorNode::get_editor_data();

	if (!in_script_path.is_empty()) {
		const Ref<Texture2D> script_icon = data.get_script_icon(in_script_path);
		if (script_icon.is_valid()) {
			return script_icon;
		}
		if (in_fallback_script_to_theme) {
			const String base_type = native_base_of(in_class, in_script_path);
			if (theme.is_valid()) {
				return _get_class_or_script_icon(base_type, "", "", false, in_skip_fallback_virtual || is_instantiable_class(in_class));
			}
		}
	}

	// The script gave nothing, so the class name itself is tried.
	const Ref<Texture2D> extension_icon = data.extension_class_get_icon(in_class);
	if (extension_icon.is_valid()) {
		return extension_icon;
	}
	const EditorData::CustomType *custom_type = data.get_custom_type_by_name(in_class);
	if (custom_type && custom_type->icon.is_valid()) {
		return custom_type->icon;
	}
	return theme.is_valid() ? _get_theme_class_icon(in_class, in_fallback, in_skip_fallback_virtual) : Ref<Texture2D>();
}

Ref<Texture2D> EditorNode::get_object_icon(const Object *in_object, const String &in_fallback) {
	RETURN_VALUE_IF_NULL_MSG(in_object, nullptr, "Object cannot be null.");
	Ref<Script> script = in_object->get_script();

	if (const EditorDebuggerRemoteObjects *remote = Object::cast_to<EditorDebuggerRemoteObjects>(in_object)) {
		String shown_class;
		if (script.is_valid()) {
			// A script without a global name is identified by its path.
			const String global_name = script->get_global_name();
			shown_class = global_name.is_empty() ? script->get_path() : global_name;
		}
		return get_class_icon(shown_class.is_empty() ? String(remote->type_name) : shown_class, in_fallback);
	}

	if (script.is_null() && in_object->is_class("Script")) {
		script = in_object;
	}
	if (auto *multi_edit = Object::cast_to<MultiEntityEdit>(in_object)) {
		return get_class_icon(multi_edit->get_edited_class_name(), in_fallback);
	}
	return _get_class_or_script_icon(in_object->get_class(), script.is_valid() ? script->get_path() : String(), in_fallback);
}

Ref<Texture2D> EditorNode::get_class_icon(const String &in_class, const String &in_fallback) {
	RETURN_VALUE_IF_MSG(in_class.is_empty(), nullptr, "Class name cannot be empty.");
	const Pair<String, String> key(in_class, in_fallback);
	if (const Ref<Texture2D> *cached = class_icon_cache.getptr(key)) {
		return *cached;
	}

	const Ref<Texture2D> icon = _get_class_or_script_icon(in_class, script_path_for_class(in_class), in_fallback, true);
	class_icon_cache[key] = icon;
	return icon;
}

bool EditorNode::is_object_of_custom_type(const Object *in_object, const StringName &in_class) {
	RETURN_VALUE_IF_NULL(in_object, false);
	for (Ref<Script> script = script_of_object(in_object); script.is_valid(); script = script->get_base_script()) {
		if (EditorNode::get_editor_data().script_class_get_name(script->get_path()) == in_class) {
			return true;
		}
	}
	return false;
}

Ref<Script> EditorNode::get_object_custom_type_base(const Object *in_object) const {
	RETURN_VALUE_IF_NULL(in_object, nullptr);

	const Entity *entity = Object::cast_to<const Entity>(in_object);
	if (entity && entity->has_meta(SCENE_NAME(_custom_type_script))) {
		return PropertyUtils::get_custom_type_script(entity);
	}

	const Ref<Script> script = in_object->get_script();
	if (script.is_null()) {
		return nullptr;
	}
	const StringName base = script->get_instance_base_type();
	const auto &custom_types = EditorNode::get_editor_data().get_custom_types();
	if (base == StringName() || !custom_types.has(base)) {
		return nullptr;
	}

	const Vector<EditorData::CustomType> &types = custom_types[base];
	for (Ref<Script> current = script; current.is_valid(); current = current->get_base_script()) {
		for (const EditorData::CustomType &type : types) {
			if (type.script == current) {
				return type.script;
			}
		}
	}
	return nullptr;
}

StringName EditorNode::get_object_custom_type_name(const Object *in_object) const {
	RETURN_VALUE_IF_NULL(in_object, StringName());

	const auto &custom_types = EditorNode::get_editor_data().get_custom_types();
	for (Ref<Script> script = script_of_object(in_object); script.is_valid(); script = script->get_base_script()) {
		const StringName global_name = EditorNode::get_editor_data().script_class_get_name(script->get_path());
		if (global_name != StringName()) {
			return global_name;
		}

		const StringName base = script->get_instance_base_type();
		if (base == StringName() || !custom_types.has(base)) {
			continue;
		}
		for (const EditorData::CustomType &type : custom_types[base]) {
			if (type.script == script) {
				return type.name;
			}
		}
	}
	return StringName();
}

Ref<Texture2D> EditorNode::_file_dialog_get_icon(const String &in_path) {
	HashMap<String, Ref<Texture2D>> &cache = singleton->icon_type_cache;
	EditorFileSystemDirectory *folder = EditorFileSystem::get_singleton()->get_filesystem_path(in_path.get_base_dir());
	if (folder) {
		const String file_name = in_path.get_file();
		for (int i = 0; i < folder->get_file_count(); i++) {
			if (folder->get_file(i) != file_name) {
				continue;
			}
			const String type = folder->get_file_type(i);
			return cache.has(type) ? cache[type] : cache["Object"];
		}
	}
	return cache["Object"];
}

Ref<Texture2D> EditorNode::_file_dialog_get_thumbnail(const String &in_path) {
	Ref<ImageTexture> placeholder = singleton->default_thumbnail->duplicate();
	EditorResourcePreview::get_singleton()->queue_resource_preview(in_path, static_callable(EditorNode::_file_dialog_thumbnail_callback).bind(placeholder));
	return placeholder;
}

void EditorNode::_file_dialog_thumbnail_callback(const String &in_path, const Ref<Texture2D> &in_preview, const Ref<Texture2D> &in_small_preview, Ref<ImageTexture> in_texture) {
	RETURN_IF(in_texture.is_null());
	if (in_preview.is_null()) {
		return;
	}
	in_texture->set_image(in_preview->get_image());
}

void EditorNode::_build_icon_type_cache() {
	List<StringName> icon_names;
	theme->get_icon_list(EditorStringName(EditorIcons), &icon_names);
	for (const StringName &name : icon_names) {
		if (ClassRegistry::class_exists(name)) {
			icon_type_cache[name] = theme->get_icon(name, EditorStringName(EditorIcons));
		}
	}
}
