/**************************************************************************/
/*  editor_export_platform_customize.cpp                                  */

#include "editor_export_platform_customize.h"

#include "core/io/resource_loader.h"
#include "core/io/resource_saver.h"
#include "scene/resources/prefab.h"
#include "scene/stage/entity.h"

namespace {

// True for a node the scene owns, or one in an instance opened for editing.
bool is_saved_with(Entity *in_root, Entity *in_node) {
	if (in_root == in_node || in_node->get_owner() == in_root) {
		return true;
	}
	for (Entity *node = in_node; node != nullptr && node != in_root; node = node->get_owner()) {
		if (in_root->is_editable_instance(node)) {
			return true;
		}
	}
	return false;
}

} // namespace

// The first plugin that answers wins, even when it hands back the same resource.
bool EditorExportPlatform::Customizer::_replace_resource(Ref<Resource> &r_res, const String &in_path) {
	for (Ref<EditorExportPlugin> &plugin : resource_plugins) {
		Ref<Resource> new_res = plugin->_customize_resource(r_res, in_path);
		if (new_res.is_valid()) {
			r_res = new_res;
			return true;
		}
	}
	return false;
}

// Customizes the resource a value holds. The store callback writes a replacement back.
template <typename Store>
bool EditorExportPlatform::Customizer::_customize_held(const Variant &in_value, const Store &in_store) {
	Ref<Resource> res = in_value;
	if (res.is_null()) {
		return false;
	}
	const Ref<Resource> original = res;
	bool changed = _replace_resource(res, "");
	if (res != original) {
		in_store(res);
	}
	// A resource without its own file is saved inside the holder, so it is searched too.
	if (!res->get_path().is_resource_file() && _customize_object(res.ptr())) {
		changed = true;
	}
	return changed;
}

template <typename Store>
bool EditorExportPlatform::Customizer::_customize_value(const Variant &in_value, const Store &in_store) {
	switch (in_value.get_type()) {
		case Variant::OBJECT:
			return _customize_held(in_value, in_store);
		case Variant::DICTIONARY: {
			// Containers are shared, so changing this copy changes the original.
			Dictionary dict = in_value;
			return _customize_dictionary(dict);
		}
		case Variant::ARRAY: {
			Array array = in_value;
			return _customize_array(array);
		}
		default:
			return false;
	}
}

bool EditorExportPlatform::Customizer::_customize_dictionary(Dictionary &r_dict) {
	bool changed = false;
	for (const Variant &key : r_dict.get_key_list()) {
		const Variant value = r_dict[key];
		changed |= _customize_value(value, [&](const Ref<Resource> &in_res) { r_dict[key] = in_res; });
	}
	return changed;
}

bool EditorExportPlatform::Customizer::_customize_array(Array &r_array) {
	bool changed = false;
	for (int i = 0; i < r_array.size(); i++) {
		const Variant value = r_array.get(i);
		changed |= _customize_value(value, [&](const Ref<Resource> &in_res) { r_array.set(i, in_res); });
	}
	return changed;
}

// The declared type picks the branch, so that no other getter is called.
bool EditorExportPlatform::Customizer::_customize_property(Object *in_object, const PropertyInfo &in_property) {
	const StringName name = in_property.name;
	switch (in_property.type) {
		case Variant::OBJECT:
			return _customize_held(in_object->get(name), [&](const Ref<Resource> &in_res) { in_object->set(name, in_res); });
		case Variant::DICTIONARY: {
			Dictionary dict = in_object->get(name);
			if (!_customize_dictionary(dict)) {
				return false;
			}
			// A getter may hand out a copy, which has to be set back.
			if (in_object->get(name) != dict) {
				in_object->set(name, dict);
			}
			return true;
		}
		case Variant::ARRAY: {
			Array array = in_object->get(name);
			if (!_customize_array(array)) {
				return false;
			}
			if (in_object->get(name) != array) {
				in_object->set(name, array);
			}
			return true;
		}
		default:
			return false;
	}
}

bool EditorExportPlatform::Customizer::_customize_object(Object *in_object) {
	List<PropertyInfo> properties;
	in_object->get_property_list(&properties);

	bool changed = false;
	for (const PropertyInfo &property : properties) {
		changed |= _customize_property(in_object, property);
	}
	return changed;
}

bool EditorExportPlatform::Customizer::_customize_scene_nodes(Entity *in_root, Entity *in_node) {
	bool changed = is_saved_with(in_root, in_node) && _customize_object(in_node);
	// Every child is visited, whatever the ones before it returned.
	for (int i = 0; i < in_node->get_child_count(); i++) {
		changed |= _customize_scene_nodes(in_root, in_node->get_child(i));
	}
	return changed;
}

// Rewritten files are named after their source path, which keeps them apart.
String EditorExportPlatform::Customizer::_target_path(const String &in_path, const String &in_extension) const {
	return export_base_path.path_join("export-" + in_path.md5_text() + "-" + in_path.get_file().get_basename() + in_extension);
}

bool EditorExportPlatform::Customizer::_customize_scene_file(const String &in_path, bool in_force_save, String &r_saved_path) {
	Ref<Prefab> ps = ResourceLoader::load(in_path, "Prefab", ResourceFormatLoader::CACHE_MODE_IGNORE);
	RETURN_VALUE_IF(ps.is_null(), false);
	// This edit state gives an inherited root the right chain of parents.
	Entity *node = ps->instantiate(Prefab::GEN_EDIT_STATE_INSTANCE);
	RETURN_VALUE_IF_NULL(node, false);

	bool modified = false;
	for (Ref<EditorExportPlugin> &plugin : scene_plugins) {
		Entity *customized = plugin->_customize_scene(node, in_path);
		if (customized != nullptr) {
			node = customized;
			modified = true;
		}
	}
	if (!resource_plugins.is_empty()) {
		modified |= _customize_scene_nodes(node, node);
	}

	if (modified || in_force_save) {
		// Packed again in binary, which loads faster than the text form.
		r_saved_path = _target_path(in_path, ".oscnb");
		Ref<Prefab> s;
		s.instantiate();
		s->pack(node);
		const Error err = ResourceSaver::save(s, r_saved_path);
		RETURN_VALUE_IF_MSG(err != OK, false, "Unable to save export scene file to: " + r_saved_path);
	}
	node->queue_destroy();
	return true;
}

bool EditorExportPlatform::Customizer::_customize_resource_file(const String &in_path, bool in_force_save, String &r_saved_path) {
	Ref<Resource> res = ResourceLoader::load(in_path, "", ResourceFormatLoader::CACHE_MODE_IGNORE);
	RETURN_VALUE_IF(res.is_null(), false);

	bool modified = false;
	if (!resource_plugins.is_empty()) {
		modified = _replace_resource(res, in_path);
		// Its own properties are searched even when it was just replaced.
		modified |= _customize_object(res.ptr());
	}

	if (modified || in_force_save) {
		r_saved_path = _target_path(in_path, ".oresb");
		const Error err = ResourceSaver::save(res, r_saved_path);
		RETURN_VALUE_IF_MSG(err != OK, false, "Unable to save export resource file to: " + r_saved_path);
	}
	return true;
}

String EditorExportPlatform::Customizer::_export_customize(const String &in_path, bool in_force_save) {
	if (!in_force_save && !has_plugins()) {
		return in_path;
	}
	String saved_path;
	if (cache.try_reuse(in_path, saved_path)) {
		return saved_path.is_empty() ? in_path : saved_path;
	}

	ExportFileCache::Entry entry = ExportFileCache::stamp(in_path);
	const bool is_scene = ResourceLoader::get_resource_type(in_path) == "Prefab";
	const bool done = is_scene ? _customize_scene_file(in_path, in_force_save, saved_path) : _customize_resource_file(in_path, in_force_save, saved_path);
	// A failure records nothing, so the next export tries again.
	if (!done) {
		return in_path;
	}

	entry.saved_path = saved_path;
	cache.record(in_path, entry);
	return saved_path.is_empty() ? in_path : saved_path;
}
