/**************************************************************************/
/*  project_settings_globals.cpp                                          */

#include "core/config/project_settings.h"
#include "core/io/config_file.h"
#include "core/io/resource_uid.h"
#include "core/object/script_language.h"
#include "core/variant/typed_array.h"

// The position of the entry for a class, or -1.
static int _find_global_class_entry(const Array &in_list, const Variant &in_class) {
	for (int i = 0; i < in_list.size(); i++) {
		const Dictionary entry = in_list[i];
		if (entry.get("class", Variant()) == in_class) {
			return i;
		}
	}
	return -1;
}

static bool _describes_global_class(const Dictionary &in_entry) {
	for (const char *key : { "class", "language", "path", "base", "is_abstract", "is_tool" }) {
		if (!in_entry.has(key)) {
			return false;
		}
	}
	return true;
}

Array ProjectSettings::merge_global_class_lists(const Array &in_known, const Array &in_added) {
	Array merged = in_known.duplicate();
	for (const Variant &added : in_added) {
		const Dictionary entry = added;
		if (!entry.has("class")) {
			continue;
		}
		const int at = _find_global_class_entry(merged, entry["class"]);
		if (at >= 0) {
			merged[at] = entry;
		} else {
			merged.push_back(entry);
		}
	}
	return merged;
}

// A newly mounted pack's cache lists only its own classes, so they are added to the
// known ones, not put in their place.
void ProjectSettings::refresh_global_class_list() {
	const Array known = global_class_list;
	is_global_class_list_loaded = false;
	const Array mounted = get_global_class_list();
	for (int i = 0; i < mounted.size(); i++) {
		const Dictionary c = mounted[i];
		if (_describes_global_class(c)) {
			ScriptSystem::add_global_class(c["class"], c["base"], c["language"], c["path"], c["is_abstract"], c["is_tool"]);
		}
	}
	global_class_list = merge_global_class_lists(known, mounted);
}

void ProjectSettings::_load_global_class_list() {
	Ref<ConfigFile> cache;
	cache.instantiate();
	if (cache->load(get_global_class_list_path()) == OK) {
		global_class_list = cache->get_value("", "list", Array());
	} else {
#ifndef TOOLS_ENABLED
		// An exported project cannot rebuild the list.
		PRINT_ERROR("Could not load global script cache.");
#endif
	}
	// Tried once. The editor fills the list later through store_global_class_list().
	is_global_class_list_loaded = true;
}

TypedArray<Dictionary> ProjectSettings::get_global_class_list() {
	if (!is_global_class_list_loaded) {
		_load_global_class_list();
	}
	return global_class_list;
}

void ProjectSettings::store_global_class_list(const Array &in_classes) {
	Ref<ConfigFile> cache;
	cache.instantiate();
	cache->set_value("", "list", in_classes);
	cache->save(get_global_class_list_path());

	global_class_list = in_classes;
}

void ProjectSettings::add_autoload(const AutoloadInfo &in_autoload, bool in_front_insert) {
	RETURN_IF_MSG(in_autoload.name == StringName(), "Trying to add autoload with no name.");
	if (in_front_insert) {
		// Erased first, so that one already listed moves to the front too.
		autoloads.erase(in_autoload.name);
		autoloads.insert(in_autoload.name, in_autoload, true);
	} else {
		autoloads[in_autoload.name] = in_autoload;
	}
}

void ProjectSettings::remove_autoload(const StringName &in_autoload) {
	RETURN_IF_MSG(!autoloads.has(in_autoload), "Trying to remove non-existent autoload.");
	autoloads.erase(in_autoload);
}

ProjectSettings::AutoloadInfo ProjectSettings::get_autoload(const StringName &in_name_arg) const {
	RETURN_VALUE_IF_MSG(!autoloads.has(in_name_arg), AutoloadInfo(), "Trying to get non-existent autoload.");
	return autoloads[in_name_arg];
}

void ProjectSettings::fix_autoload_paths() {
	for (KeyValue<StringName, AutoloadInfo> &kv : autoloads) {
		kv.value.path = ResourceUID::ensure_path(kv.value.path);
	}
}

void ProjectSettings::add_global_group(const StringName &in_name_arg, const String &in_description) {
	RETURN_IF_MSG(in_name_arg == StringName(), "Trying to add global group with no name.");
	global_groups[in_name_arg] = in_description;
}

void ProjectSettings::remove_global_group(const StringName &in_name_arg) {
	RETURN_IF_MSG(!global_groups.has(in_name_arg), "Trying to remove non-existent global group.");
	global_groups.erase(in_name_arg);
}

void ProjectSettings::add_scene_groups_cache(const StringName &in_path, const HashSet<StringName> &in_cache) {
	scene_groups_cache[in_path] = in_cache;
}

void ProjectSettings::remove_scene_groups_cache(const StringName &in_path) {
	scene_groups_cache.erase(in_path);
}

static Array _group_array(const HashSet<StringName> &in_groups) {
	Array list;
	for (const StringName &group : in_groups) {
		list.push_back(group);
	}
	return list;
}

void ProjectSettings::save_scene_groups_cache() {
	Ref<ConfigFile> cache;
	cache.instantiate();
	for (const KeyValue<StringName, HashSet<StringName>> &scene : scene_groups_cache) {
		if (!scene.value.is_empty()) {
			cache->set_value(scene.key, "groups", _group_array(scene.value));
		}
	}
	cache->save(get_scene_groups_cache_path());
}

void ProjectSettings::load_scene_groups_cache() {
	Ref<ConfigFile> cache;
	cache.instantiate();
	if (cache->load(get_scene_groups_cache_path()) != OK) {
		return;
	}
	for (const String &scene : cache->get_sections()) {
		HashSet<StringName> groups;
		for (const Variant &group : Array(cache->get_value(scene, "groups", Array()))) {
			groups.insert(group);
		}
		add_scene_groups_cache(scene, groups);
	}
}
