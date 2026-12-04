/**************************************************************************/
/*  project_settings.cpp                                                  */

#include "project_settings.h"

#include "core/containers/rb_set.h"
#include "core/input/input_map.h"
#include "core/io/compression.h"
#include "core/io/config_file.h"
#include "core/io/dir_access.h"
#include "core/io/file_access.h"
#include "core/io/file_access_pack.h"
#include "core/io/marshalls.h"
#include "core/io/resource_uid.h"
#include "core/object/callable_mp.h"
#include "core/object/class_registry.h"
#include "core/object/message_queue.h"
#include "core/object/script_language.h"
#include "core/os/os.h"
#include "core/variant/typed_array.h"
#include "core/variant/variant_parser.h"
#include "core/version.h"

#ifdef TOOLS_ENABLED
#include "core/config/engine.h"

#include "modules/modules_enabled.gen.h" // IWYU pragma: keep. For mono.
#endif // TOOLS_ENABLED

ProjectSettings *ProjectSettings::get_singleton() {
	return singleton;
}

String ProjectSettings::get_project_data_dir_name() const {
	return project_data_dir_name;
}

String ProjectSettings::get_project_data_path() const {
	return "res://" + get_project_data_dir_name();
}

String ProjectSettings::get_resource_path() const {
	return resource_path;
}

// This returns paths like "res://.orblit/imported".
String ProjectSettings::get_imported_files_path() const {
	return get_project_data_path().path_join("imported");
}

#ifdef TOOLS_ENABLED
// Returns the features that a project must have when opened with this build of Orblit.
// This is used by the project manager to provide the initial_settings for config/features.
const PackedStringArray ProjectSettings::get_required_features() {
	PackedStringArray features;
	features.append(ORBLIT_VERSION_BRANCH);
#ifdef REAL_T_IS_DOUBLE
	features.append("Double Precision");
#endif
	return features;
}

// Returns the features supported by this build of Orblit. Includes all required features.
const PackedStringArray ProjectSettings::_get_supported_features() {
	PackedStringArray features = get_required_features();

#ifdef LIBORBLIT_ENABLED
	features.append("LibOrblit");
#endif

#ifdef MODULE_CSHARP_ENABLED
	features.append("C#");
#endif
	// Allow pinning to a specific patch number or build type by marking
	// them as supported. They're only used if the user adds them manually.
	features.append(ORBLIT_VERSION_BRANCH "." _MKSTR(ORBLIT_VERSION_PATCH));
	features.append(ORBLIT_VERSION_FULL_CONFIG);
	features.append(ORBLIT_VERSION_FULL_BUILD);

#ifdef RD_ENABLED
#ifdef FORWARD_RD_ENABLED
	features.append("Forward Plus");
#endif // FORWARD_RD_ENABLED
#ifdef MOBILE_RD_ENABLED
	features.append("Mobile");
#endif // MOBILE_RD_ENABLED
#endif

#ifdef GLES3_ENABLED
	features.append("GL Compatibility");
#endif
	return features;
}

// Returns the features that this project needs but this build of Orblit lacks.
const PackedStringArray ProjectSettings::get_unsupported_features(const PackedStringArray &in_project_features) {
	PackedStringArray unsupported_features;
	PackedStringArray supported_features = singleton->_get_supported_features();
	for (int i = 0; i < in_project_features.size(); i++) {
		if (!supported_features.has(in_project_features[i])) {
			unsupported_features.append(in_project_features[i]);
		}
	}
	unsupported_features.sort();
	return unsupported_features;
}

// Returns the features that both this project has and this build of Orblit has, ensuring required features exist.
const PackedStringArray ProjectSettings::_trim_to_supported_features(const PackedStringArray &in_project_features) {
	// Remove unsupported features if present.
	PackedStringArray features = PackedStringArray(in_project_features);
	PackedStringArray supported_features = _get_supported_features();
	for (int i = in_project_features.size() - 1; i > -1; i--) {
		if (!supported_features.has(in_project_features[i])) {
			features.remove_at(i);
		}
	}
	// Add required features if not present.
	PackedStringArray required_features = get_required_features();
	for (int i = 0; i < required_features.size(); i++) {
		if (!features.has(required_features[i])) {
			features.append(required_features[i]);
		}
	}
	features.sort();
	return features;
}
#endif // TOOLS_ENABLED

String ProjectSettings::localize_path(const String &in_path) const {
	String path = in_path.simplify_path();

	if (resource_path.is_empty() || (path.is_absolute_path() && !path.begins_with(resource_path))) {
		return path;
	}

	// Check if we have a special path (like res://) or a protocol identifier.
	int p = path.find("://");
	bool found = false;
	if (p > 0) {
		found = true;
		for (int i = 0; i < p; i++) {
			if (!is_ascii_alphanumeric_char(path[i])) {
				found = false;
				break;
			}
		}
	}
	if (found) {
		return path;
	}

	Ref<DirAccess> dir = DirAccess::create(DirAccess::ACCESS_FILESYSTEM);

	if (dir->change_dir(path) == OK) {
		String cwd = dir->get_current_dir();
		cwd = cwd.replace_char('\\', '/');

		// Ensure that we end with a '/'.
		// This is important to ensure that we do not wrongly localize the resource path
		// in an absolute path that just happens to contain this string but points to a
		// different folder (e.g. "/my/project" as resource_path would be contained in
		// "/my/project_data", even though the latter is not part of res://.
		// `path_join("")` is an easy way to ensure we have a trailing '/'.
		const String res_path = resource_path.path_join("");

		// DirAccess::get_current_dir() is not guaranteed to return a path that with a trailing '/',
		// so we must make sure we have it as well in order to compare with 'res_path'.
		cwd = cwd.path_join("");

		if (!cwd.begins_with(res_path)) {
			return path;
		}

		return cwd.replace_first(res_path, "res://");
	} else {
		int sep = path.rfind_char('/');
		if (sep == -1) {
			return "res://" + path;
		}

		String parent = path.substr(0, sep);

		String plocal = localize_path(parent);
		if (plocal.is_empty()) {
			return "";
		}
		// Only strip the starting '/' from 'path' if its parent ('plocal') ends with '/'
		if (plocal[plocal.length() - 1] == '/') {
			sep += 1;
		}
		return plocal + path.substr(sep);
	}
}

void ProjectSettings::set_initial_value(const String &in_name_arg, const Variant &in_value) {
	RETURN_IF_MSG(!props.has(in_name_arg), vformat("Request for nonexistent project setting: '%s'.", in_name_arg));

	// Duplicate so that if value is array or dictionary, changing the setting will not change the stored initial value.
	props[in_name_arg].initial = in_value.duplicate();
}

void ProjectSettings::set_restart_if_changed(const String &in_name_arg, bool in_restart) {
	RETURN_IF_MSG(!props.has(in_name_arg), vformat("Request for nonexistent project setting: '%s'.", in_name_arg));
	props[in_name_arg].restart_if_changed = in_restart;
}

void ProjectSettings::set_as_basic(const String &in_name_arg, bool in_basic) {
	RETURN_IF_MSG(!props.has(in_name_arg), vformat("Request for nonexistent project setting: '%s'.", in_name_arg));
	props[in_name_arg].basic = in_basic;
}

void ProjectSettings::set_as_internal(const String &in_name_arg, bool in_internal) {
	RETURN_IF_MSG(!props.has(in_name_arg), vformat("Request for nonexistent project setting: '%s'.", in_name_arg));
	props[in_name_arg].internal = in_internal;
}

void ProjectSettings::set_ignore_value_in_docs(const String &in_name_arg, bool in_ignore) {
	RETURN_IF_MSG(!props.has(in_name_arg), vformat("Request for nonexistent project setting: '%s'.", in_name_arg));
#ifdef DEBUG_ENABLED
	props[in_name_arg].ignore_value_in_docs = in_ignore;
#endif // DEBUG_ENABLED
}

bool ProjectSettings::get_ignore_value_in_docs(const String &in_name_arg) const {
	RETURN_VALUE_IF_MSG(!props.has(in_name_arg), false, vformat("Request for nonexistent project setting: '%s'.", in_name_arg));
#ifdef DEBUG_ENABLED
	return props[in_name_arg].ignore_value_in_docs;
#else
	return false;
#endif // DEBUG_ENABLED
}

void ProjectSettings::add_hidden_prefix(const String &in_prefix) {
	RETURN_IF_MSG(hidden_prefixes.has(in_prefix), vformat("Hidden prefix '%s' already exists.", in_prefix));
	hidden_prefixes.push_back(in_prefix);
}

String ProjectSettings::globalize_path(const String &in_path) const {
	if (in_path.begins_with("res://")) {
		if (!resource_path.is_empty()) {
			return in_path.replace("res:/", resource_path);
		}
		return in_path.replace("res://", "");
	} else if (in_path.begins_with("uid://")) {
		const String path = ResourceUID::uid_to_path(in_path);
		if (!resource_path.is_empty()) {
			return path.replace("res:/", resource_path);
		}
		return path.replace("res://", "");
	} else if (in_path.begins_with("user://")) {
		String data_dir = OS::get_singleton()->get_user_data_dir();
		if (!data_dir.is_empty()) {
			return in_path.replace("user:/", data_dir);
		}
		return in_path.replace("user://", "");
	}

	return in_path;
}

bool ProjectSettings::_set(const StringName &in_name_arg, const Variant &in_value) {
	_THREAD_SAFE_METHOD_

	// Early return if value hasn't changed (unless it's being deleted)
	if (in_value.get_type() != Variant::NIL) {
		if (props.has(in_name_arg) && props[in_name_arg].variant == in_value) {
			return true;
		}
	}

	if (in_value.get_type() == Variant::NIL) {
		props.erase(in_name_arg);
		if (in_name_arg.string().begins_with("globals/")) {
			String node_name = in_name_arg.string().get_slicec('/', 1);
			if (autoloads.has(node_name)) {
				remove_autoload(node_name);
			}
		} else if (in_name_arg.string().begins_with("global_group/")) {
			String group_name = in_name_arg.string().get_slicec('/', 1);
			if (global_groups.has(group_name)) {
				remove_global_group(group_name);
			}
		}
	} else {
		if (in_name_arg == CoreStringName(_custom_features)) {
			Vector<String> custom_feature_array = String(in_value).split(",");
			for (int i = 0; i < custom_feature_array.size(); i++) {
				custom_features.insert(custom_feature_array[i]);
			}

			_version++;
			_queue_changed(in_name_arg);
			return true;
		}

		{ // Feature overrides.
			int dot = in_name_arg.string().find_char('.');
			if (dot != -1) {
				Vector<String> s = in_name_arg.string().split(".");

				for (int i = 1; i < s.size(); i++) {
					String feature = s[i].strip_edges();
					Pair<StringName, StringName> feature_override(feature, in_name_arg);

					if (!feature_overrides.has(s[0])) {
						feature_overrides[s[0]] = LocalVector<Pair<StringName, StringName>>();
					}

					feature_overrides[s[0]].push_back(feature_override);
				}
			}
		}

		if (props.has(in_name_arg)) {
			props[in_name_arg].variant = in_value;
		} else {
			props[in_name_arg] = VariantContainer(in_value, last_order++);
		}
		if (in_name_arg.string().begins_with("globals_prepend/")) {
			String node_name = in_name_arg.string().get_slicec('/', 1);
			AutoloadInfo autoload;
			autoload.name = node_name;
			String path = in_value;
			if (path.begins_with("*")) {
				autoload.is_singleton = true;
				autoload.path = path.substr(1).simplify_path();
			} else {
				autoload.path = path.simplify_path();
			}
			add_autoload(autoload, true);
		} else if (in_name_arg.string().begins_with("globals/")) {
			String node_name = in_name_arg.string().get_slicec('/', 1);
			AutoloadInfo autoload;
			autoload.name = node_name;
			String path = in_value;
			if (path.begins_with("*")) {
				autoload.is_singleton = true;
				autoload.path = path.substr(1).simplify_path();
			} else {
				autoload.path = path.simplify_path();
			}
			add_autoload(autoload);
		} else if (in_name_arg.string().begins_with("global_group/")) {
			String group_name = in_name_arg.string().get_slicec('/', 1);
			add_global_group(group_name, in_value);
		}
	}

	_version++;
	_queue_changed(in_name_arg);
	return true;
}

bool ProjectSettings::_get(const StringName &in_name_arg, Variant &out_ret) const {
	_THREAD_SAFE_METHOD_

	if (!props.has(in_name_arg)) {
		return false;
	}
	out_ret = props[in_name_arg].variant;
	return true;
}

Variant ProjectSettings::get_setting_with_override_and_custom_features(const StringName &in_name_arg, const Vector<String> &in_features) const {
	_THREAD_SAFE_METHOD_

	StringName name = in_name_arg;
	if (feature_overrides.has(name)) {
		const LocalVector<Pair<StringName, StringName>> &overrides = feature_overrides[name];
		for (uint32_t i = 0; i < overrides.size(); i++) {
			if (in_features.has(String(overrides[i].first).to_lower())) {
				if (props.has(overrides[i].second)) {
					name = overrides[i].second;
					break;
				}
			}
		}
	}

	if (!props.has(name)) {
		PRINT_WARNING("Property not found: " + String(name));
		return Variant();
	}
	return props[name].variant;
}

Variant ProjectSettings::get_setting_with_override(const StringName &in_name_arg) const {
	_THREAD_SAFE_METHOD_

	const LocalVector<Pair<StringName, StringName>> *overrides = feature_overrides.getptr(in_name_arg);
	if (overrides) {
		for (uint32_t i = 0; i < overrides->size(); i++) {
			if (!OS::get_singleton()->has_feature((*overrides)[i].first)) {
				continue;
			}

			// Custom features are checked in OS.has_feature() already. No need to check twice.
			const RBMap<StringName, VariantContainer>::Element *override_prop = props.find((*overrides)[i].second);
			if (override_prop) {
				return override_prop->get().variant;
			}
		}
	}

	const RBMap<StringName, VariantContainer>::Element *prop = props.find(in_name_arg);
	if (!prop) {
		PRINT_WARNING(vformat("Property not found: '%s'.", in_name_arg));
		return Variant();
	}

	return prop->get().variant;
}

struct _VCSort {
	String name;
	Variant::Type type = Variant::VARIANT_MAX;
	int order = 0;
	uint32_t flags = 0;

	bool operator<(const _VCSort &in_vcs) const { return order == in_vcs.order ? name < in_vcs.name : order < in_vcs.order; }
};

void ProjectSettings::_get_property_list(List<PropertyInfo> *in_list_arg) const {
	_THREAD_SAFE_METHOD_

	RBSet<_VCSort> vclist;
	HashMap<String, LocalVector<_VCSort>> setting_overrides;

	for (const KeyValue<StringName, VariantContainer> &E : props) {
		const VariantContainer *v = &E.value;

		if (v->hide_from_editor) {
			continue;
		}

		_VCSort vc;
		vc.name = E.key;
		vc.order = v->order;
		vc.type = v->variant.get_type();

		bool internal = v->internal;
		if (!internal) {
			for (const String &F : hidden_prefixes) {
				if (vc.name.begins_with(F)) {
					internal = true;
					break;
				}
			}
		}

		if (internal) {
			vc.flags = PROPERTY_USAGE_STORAGE;
		} else {
			vc.flags = PROPERTY_USAGE_EDITOR | PROPERTY_USAGE_STORAGE;
		}

		if (v->internal) {
			vc.flags |= PROPERTY_USAGE_INTERNAL;
		}

		if (v->basic) {
			vc.flags |= PROPERTY_USAGE_EDITOR_BASIC_SETTING;
		}

		if (v->restart_if_changed) {
			vc.flags |= PROPERTY_USAGE_RESTART_IF_CHANGED;
		}

		int dot = vc.name.rfind_char('.');
		if (dot != -1) {
			StringName n = vc.name.substr(0, dot);
			if (props.has(n)) {
				// Property is an override.
				setting_overrides[n].push_back(vc);
			} else {
				vclist.insert(vc);
			}
		} else {
			vclist.insert(vc);
		}
	}

	for (const _VCSort &base : vclist) {
		if (custom_prop_info.has(base.name)) {
			PropertyInfo pi = custom_prop_info[base.name];
			pi.name = base.name;
			pi.usage = base.flags;
			in_list_arg->push_back(pi);
#ifdef TOOLS_ENABLED
		} else if (base.name.begins_with(EDITOR_SETTING_OVERRIDE_PREFIX)) {
			PropertyInfo info(base.type, base.name, PROPERTY_HINT_NONE, "", base.flags);

			const PropertyInfo *pi = editor_settings_info.getptr(base.name.trim_prefix(EDITOR_SETTING_OVERRIDE_PREFIX));
			if (pi) {
				info.usage = pi->usage;
				info.hint = pi->hint;
				info.hint_string = pi->hint_string;
			}
			in_list_arg->push_back(info);
#endif
		} else {
			in_list_arg->push_back(PropertyInfo(base.type, base.name, PROPERTY_HINT_NONE, "", base.flags));
		}

		if (setting_overrides.has(base.name)) {
			for (const _VCSort &over : setting_overrides.get(base.name)) {
				if (custom_prop_info.has(over.name)) {
					PropertyInfo pi = custom_prop_info[over.name];
					pi.name = over.name;
					pi.usage = over.flags;
					in_list_arg->push_back(pi);
				} else if (custom_prop_info.has(base.name)) {
					// Fallback to base property info.
					PropertyInfo pi = custom_prop_info[base.name];
					pi.name = over.name;
					pi.usage = over.flags;
					in_list_arg->push_back(pi);
				} else {
					in_list_arg->push_back(PropertyInfo(over.type, over.name, PROPERTY_HINT_NONE, "", over.flags));
				}
			}
		}
	}
}

void ProjectSettings::_queue_changed(const StringName &in_name_arg) {
	changed_settings.insert(in_name_arg);

	if (!MessageQueue::get_singleton() || MessageQueue::get_singleton()->get_max_buffer_usage() == 0) {
		return;
	}

	// Only queue the deferred call once per frame.
	if (!is_changed) {
		is_changed = true;
		member_callable(this, &ProjectSettings::_emit_changed).call_deferred();
	}
}

void ProjectSettings::_emit_changed() {
	if (!is_changed) {
		return;
	}
	is_changed = false;

	// Emit the general settings_changed signal to indicate changes are complete.
	emit_signal("settings_changed");

	// Clear the changed settings after emitting the signal
	changed_settings.clear();
}

bool ProjectSettings::load_resource_pack(const String &in_pack, bool in_replace_files, int in_offset_arg) {
	return ProjectSettings::_load_resource_pack(in_pack, in_replace_files, in_offset_arg, false);
}

bool ProjectSettings::_load_resource_pack(const String &in_pack, bool in_replace_files, int in_offset_arg, bool in_main_pack) {
	if (PackedData::get_singleton()->is_disabled()) {
		return false;
	}

	if (in_pack == "res://") {
		// Loading the resource directory as a pack source is reserved for internal use only.
		return false;
	}

	if (!in_main_pack && !using_datapack && !OS::get_singleton()->get_resource_dir().is_empty()) {
		// Add the project's resource file system to PackedData so directory access keeps working when
		// the game is running without a main pack, like in the editor or on Android.
		PackedData::get_singleton()->add_pack_source(heap_new(PackedSourceDirectory));
		PackedData::get_singleton()->add_pack("res://", false, 0);
		DirAccess::make_default<DirAccessPack>(DirAccess::ACCESS_RESOURCES);
		using_datapack = true;
	}

	bool ok = PackedData::get_singleton()->add_pack(in_pack, in_replace_files, in_offset_arg) == OK;
	if (!ok) {
		return false;
	}

	if (project_loaded) {
		// This pack may have declared new global classes (make sure they are picked up).
		refresh_global_class_list();

		// This pack may have defined new UIDs, make sure they are cached.
		ResourceUID::get_singleton()->load_from_cache(false);
	}

	// If the data pack was found, all directory access will be from here.
	if (!using_datapack) {
		DirAccess::make_default<DirAccessPack>(DirAccess::ACCESS_RESOURCES);
		using_datapack = true;
	}

	return true;
}

void ProjectSettings::_convert_to_last_version(int in_from_version) {
}

/*
 * This method is responsible for loading a project.orblit file and/or data file
 * using the following merit order:
 *  - If using NetworkClient, try to lookup project file or fail.
 *  - If --main-pack was passed by the user (`in_main_pack`), load it or fail.
 *  - Search for project PCKs automatically. For each step we try loading a potential
 *    PCK, and if it doesn't work, we proceed to the next step. If any step succeeds,
 *    we try loading the project settings, and abort if it fails. Steps:
 *    o Bundled PCK in the executable.
 *    o [macOS only] PCK with same basename as the binary in the .app resource dir.
 *    o PCK with same basename as the binary in the binary's directory. We handle both
 *      changing the extension to '.opack' (e.g. 'win_game.exe' -> 'win_game.opack') and
 *      appending '.opack' to the binary name (e.g. 'linux_game' -> 'linux_game.opack').
 *    o PCK with the same basename as the binary in the current working directory.
 *      Same as above for the two possible PCK file names.
 *  - On Android, look for 'assets.sparsepck' and try loading it, if it doesn't work,
 *    proceed to the next step.
 *  - On relevant platforms (Android/iOS), lookup project file in OS resource path.
 *    If found, load it or fail.
 *  - Lookup project file in passed `in_path` (--path passed by the user), i.e. we
 *    are running from source code.
 *    If not found and `in_upwards` is true, look for project files in parent folders
 *    up to the system root (used to run a game from command line while in a subfolder).
 *    If a project file is found, load it or fail.
 *    If nothing was found, error out.
 */
Error ProjectSettings::_setup(const String &in_path, const String &in_main_pack, bool in_upwards, bool in_ignore_override) {
	if (!OS::get_singleton()->get_resource_dir().is_empty()) {
		// OS will call ProjectSettings->get_resource_path which will be empty if not overridden!
		// If the OS would rather use a specific location, then it will not be empty.
		resource_path = OS::get_singleton()->get_resource_dir().replace_char('\\', '/');
		if (!resource_path.is_empty() && resource_path[resource_path.length() - 1] == '/') {
			resource_path = resource_path.substr(0, resource_path.length() - 1); // Chop end.
		}
	}

	// Attempt with a user-defined main pack first

	if (!in_main_pack.is_empty()) {
		bool ok = _load_resource_pack(in_main_pack, false, 0, true);
		RETURN_VALUE_IF_MSG(!ok, ERR_CANT_OPEN, vformat("Cannot open resource pack '%s'.", in_main_pack));

		Error err = _load_settings_text_or_binary("res://project.orblit", "res://project.binary");
#ifdef OVERRIDE_ENABLED
		if (err == OK && !in_ignore_override) {
			// Load override from location of the main pack
			// Optional, we don't mind if it fails
			bool disable_override = GET_PROJECT_SETTING("application/config/disable_project_settings_override");
			if (!disable_override) {
				_load_settings_text(in_main_pack.get_base_dir().path_join("override.cfg"));
			}
		}
#endif // OVERRIDE_ENABLED
		return err;
	}

	String exec_path = OS::get_singleton()->get_executable_path();

	if (!exec_path.is_empty()) {
		// We do several tests sequentially until one succeeds to find a PCK,
		// and if so, we attempt loading it at the end.

		// Attempt with PCK bundled into executable.
		bool found = _load_resource_pack(exec_path, false, 0, true);

		// Attempt with exec_name.opack.
		// (This is the usual case when distributing a Orblit game.)
		String exec_dir = exec_path.get_base_dir();
		String exec_filename = exec_path.get_file();
		String exec_basename = exec_filename.get_basename();

		// Based on the OS, it can be the exec path + '.opack' (Linux w/o extension, macOS in .app bundle)
		// or the exec path's basename + '.opack' (Windows).
		// We need to test both possibilities as extensions for Linux binaries are optional
		// (so both 'mygame.bin' and 'mygame' should be able to find 'mygame.opack').

#if defined(MACOS_ENABLED) || defined(APPLE_EMBEDDED_ENABLED)
		if (!found) {
			// Attempt to load PCK from macOS .app bundle resources.
			found = _load_resource_pack(OS::get_singleton()->get_bundle_resource_dir().path_join(exec_basename + ".opack"), false, 0, true) || _load_resource_pack(OS::get_singleton()->get_bundle_resource_dir().path_join(exec_filename + ".opack"), false, 0, true);
		}
#endif

		if (!found) {
			// Try to load data pack at the location of the executable.
			// As mentioned above, we have two potential names to attempt.
			found = _load_resource_pack(exec_dir.path_join(exec_basename + ".opack"), false, 0, true) || _load_resource_pack(exec_dir.path_join(exec_filename + ".opack"), false, 0, true);
		}

		if (!found) {
			// If we couldn't find them next to the executable, we attempt
			// the current working directory. Same story, two tests.
			found = _load_resource_pack(exec_basename + ".opack", false, 0, true) || _load_resource_pack(exec_filename + ".opack", false, 0, true);
		}

		// If we opened our package, try and load our project.
		if (found) {
			Error err = _load_settings_text_or_binary("res://project.orblit", "res://project.binary");
#ifdef OVERRIDE_ENABLED
			if (err == OK && !in_ignore_override) {
				// Load overrides from the PCK and the executable location.
				// Optional, we don't mind if either fails.
				bool disable_override = GET_PROJECT_SETTING("application/config/disable_project_settings_override");
				if (!disable_override) {
					_load_settings_text("res://override.cfg");
					_load_settings_text(exec_path.get_base_dir().path_join("override.cfg"));
				}
			}
#endif // OVERRIDE_ENABLED
			return err;
		}
	}

#ifdef ANDROID_ENABLED
	// Attempt to load sparse PCK assets.
	_load_resource_pack("res://assets.sparsepck", false, 0, true);
#endif

	// Try to use the filesystem for files, according to OS.
	// (Only Android -when reading from PCK-.)

	if (!OS::get_singleton()->get_resource_dir().is_empty()) {
		Error err = _load_settings_text_or_binary("res://project.orblit", "res://project.binary");
#ifdef OVERRIDE_ENABLED
		if (err == OK && !in_ignore_override) {
			// Optional, we don't mind if it fails.
			bool disable_override = GET_PROJECT_SETTING("application/config/disable_project_settings_override");
			if (!disable_override) {
				_load_settings_text("res://override.cfg");
			}
		}
#endif // OVERRIDE_ENABLED
		return err;
	}

#if defined(MACOS_ENABLED) || defined(APPLE_EMBEDDED_ENABLED)
	// Attempt to load project file from macOS .app bundle resources.
	resource_path = OS::get_singleton()->get_bundle_resource_dir();
	if (!resource_path.is_empty()) {
		if (resource_path[resource_path.length() - 1] == '/') {
			resource_path = resource_path.substr(0, resource_path.length() - 1); // Chop end.
		}
		Ref<DirAccess> d = DirAccess::create(DirAccess::ACCESS_FILESYSTEM);
		RETURN_VALUE_IF_MSG(d.is_null(), ERR_CANT_CREATE, vformat("Cannot create DirAccess for path '%s'.", resource_path));
		d->change_dir(resource_path);

		Error err;

		err = _load_settings_text_or_binary(resource_path.path_join("project.orblit"), resource_path.path_join("project.binary"));
		if (err == OK && !in_ignore_override) {
			// Optional, we don't mind if it fails.
#ifdef OVERRIDE_ENABLED
			bool disable_override = GET_PROJECT_SETTING("application/config/disable_project_settings_override");
			if (!disable_override) {
				_load_settings_text(resource_path.path_join("override.cfg"));
			}
#endif // OVERRIDE_ENABLED
			return err;
		}
	}
#endif // MACOS_ENABLED

	// Nothing was found, try to find a project file in provided path (`in_path`)
	// or, if requested (`in_upwards`) in parent directories.

	Ref<DirAccess> d = DirAccess::create(DirAccess::ACCESS_FILESYSTEM);
	RETURN_VALUE_IF_MSG(d.is_null(), ERR_CANT_CREATE, vformat("Cannot create DirAccess for path '%s'.", in_path));
	d->change_dir(in_path);

	String current_dir = d->get_current_dir();
	bool found = false;
	Error err;

	while (true) {
		// Set the resource path early so things can be resolved when loading.
		resource_path = current_dir;
		resource_path = resource_path.replace_char('\\', '/'); // Windows path to Unix path just in case.
		err = _load_settings_text_or_binary(current_dir.path_join("project.orblit"), current_dir.path_join("project.binary"));
		if (err == OK) {
#ifdef OVERRIDE_ENABLED
			if (!in_ignore_override) {
				// Optional, we don't mind if it fails.
				bool disable_override = GET_PROJECT_SETTING("application/config/disable_project_settings_override");
				if (!disable_override) {
					_load_settings_text(current_dir.path_join("override.cfg"));
				}
			}
#endif // OVERRIDE_ENABLED
			found = true;
			break;
		}

#if defined(OVERRIDE_PATH_ENABLED)
		if (in_upwards) {
			// Try to load settings ascending through parent directories
			d->change_dir("..");
			if (d->get_current_dir() == current_dir) {
				break; // not doing anything useful
			}
			current_dir = d->get_current_dir();
		} else {
#else
		{
#endif
			break;
		}
	}

	if (!found) {
		return err;
	}

	if (resource_path.length() && resource_path[resource_path.length() - 1] == '/') {
		resource_path = resource_path.substr(0, resource_path.length() - 1); // Chop end.
	}

	return OK;
}

Error ProjectSettings::setup(const String &in_path, const String &in_main_pack, bool in_upwards, bool in_ignore_override) {
	Error err = _setup(in_path, in_main_pack, in_upwards, in_ignore_override);
#ifdef OVERRIDE_ENABLED
	if (err == OK && !in_ignore_override) {
		bool disable_override = GET_PROJECT_SETTING("application/config/disable_project_settings_override");
		if (!disable_override) {
			String custom_settings = GET_PROJECT_SETTING("application/config/project_settings_override");
			if (!custom_settings.is_empty()) {
				_load_settings_text(custom_settings);
			}
		}
	}
#endif

	// Updating the default value after the project settings have loaded.
	bool use_hidden_directory = GET_PROJECT_SETTING("application/config/use_hidden_project_data_directory");
	project_data_dir_name = (use_hidden_directory ? "." : "") + PROJECT_DATA_DIR_NAME_SUFFIX;

	// Using GET_PROJECT_SETTING on every block for compressing can be slow, so assigning here.
	Compression::zstd_long_distance_matching = GET_PROJECT_SETTING("compression/formats/zstd/long_distance_matching");
	Compression::zstd_level = GET_PROJECT_SETTING("compression/formats/zstd/compression_level");
	Compression::zstd_window_log_size = GET_PROJECT_SETTING("compression/formats/zstd/window_log_size");

	Compression::zlib_level = GET_PROJECT_SETTING("compression/formats/zlib/compression_level");

	Compression::gzip_level = GET_PROJECT_SETTING("compression/formats/gzip/compression_level");

	load_scene_groups_cache();

	project_loaded = err == OK;
	return err;
}

bool ProjectSettings::has_setting(const String &in_var_arg) const {
	_THREAD_SAFE_METHOD_

	return props.has(in_var_arg);
}

Error ProjectSettings::_load_settings_binary(const String &in_path) {
	Error err;
	Ref<FileAccess> f = FileAccess::open(in_path, FileAccess::READ, &err);
	if (err != OK) {
		return err;
	}

	uint8_t hdr[4];
	f->get_buffer(hdr, 4);
	RETURN_VALUE_IF_MSG((hdr[0] != 'E' || hdr[1] != 'C' || hdr[2] != 'F' || hdr[3] != 'G'), ERR_FILE_CORRUPT, "Corrupted header in binary project.binary (not ECFG).");

	uint32_t count = f->get_32();

	for (uint32_t i = 0; i < count; i++) {
		uint32_t slen = f->get_32();
		CharString cs;
		cs.resize_uninitialized(slen + 1);
		cs[slen] = 0;
		f->get_buffer((uint8_t *)cs.ptr(), slen);
		String key = String::utf8(cs.ptr(), slen);

		uint32_t vlen = f->get_32();
		Vector<uint8_t> d;
		d.resize(vlen);
		f->get_buffer(d.ptrw(), vlen);
		Variant value;
		err = decode_variant(value, d.ptr(), d.size(), nullptr, true);
		CONTINUE_IF_MSG(err != OK, vformat("Error decoding property: '%s'.", key));
		set(key, value);
	}

	return OK;
}

Error ProjectSettings::_load_settings_text(const String &in_path) {
	Error err;
	Ref<FileAccess> f = FileAccess::open(in_path, FileAccess::READ, &err);

	if (f.is_null()) {
		// FIXME: Above 'err' error code is ERR_FILE_CANT_OPEN if the file is missing
		// This needs to be streamlined if we want decent error reporting
		return ERR_FILE_NOT_FOUND;
	}

	VariantParser::StreamFile stream;
	stream.f = f;

	String assign;
	Variant value;
	VariantParser::Tag next_tag;

	int lines = 0;
	String error_text;
	String section;
	int config_version = 0;

	while (true) {
		assign = Variant();
		next_tag.fields.clear();
		next_tag.name = String();

		err = VariantParser::parse_tag_assign_eof(&stream, lines, error_text, next_tag, assign, value, nullptr, true);
		if (err == ERR_FILE_EOF) {
			// If we're loading a project.orblit from source code, we can operate some
			// ProjectSettings conversions if need be.
			_convert_to_last_version(config_version);
			last_save_time = FileAccess::get_modified_time(get_resource_path().path_join("project.orblit"));
			return OK;
		}
		RETURN_VALUE_IF_MSG(err != OK, err, vformat("Error parsing '%s' at line %d: %s File might be corrupted.", in_path, lines, error_text));

		if (!assign.is_empty()) {
			if (section.is_empty() && assign == "config_version") {
				config_version = value;
				RETURN_VALUE_IF_MSG(config_version > CONFIG_VERSION, ERR_FILE_CANT_OPEN, vformat("Can't open project at '%s', its `config_version` (%d) is from a more recent and incompatible version of the engine. Expected config version: %d.", in_path, config_version, CONFIG_VERSION));
			} else {
				if (section.is_empty()) {
					set(assign, value);
				} else {
					set(section + "/" + assign, value);
				}
			}
		} else if (!next_tag.name.is_empty()) {
			section = next_tag.name;
		}
	}
}

Error ProjectSettings::_load_settings_text_or_binary(const String &in_text_path, const String &in_bin_path) {
	// Attempt first to load the binary project.orblit file.
	Error err = _load_settings_binary(in_bin_path);
	if (err == OK) {
		return OK;
	} else if (err != ERR_FILE_NOT_FOUND) {
		// If the file exists but can't be loaded, we want to know it.
		PRINT_ERROR(vformat("Couldn't load file '%s', error code %d.", in_bin_path, err));
	}

	// Fallback to text-based project.orblit file if binary was not found.
	err = _load_settings_text(in_text_path);
	if (err == OK) {
		return OK;
	} else if (err != ERR_FILE_NOT_FOUND) {
		PRINT_ERROR(vformat("Couldn't load file '%s', error code %d.", in_text_path, err));
	}

	return err;
}

Error ProjectSettings::load_custom(const String &in_path) {
	if (in_path.ends_with(".binary")) {
		return _load_settings_binary(in_path);
	}
	return _load_settings_text(in_path);
}

int ProjectSettings::get_order(const String &in_name_arg) const {
	RETURN_VALUE_IF_MSG(!props.has(in_name_arg), -1, vformat("Request for nonexistent project setting: '%s'.", in_name_arg));
	return props[in_name_arg].order;
}

void ProjectSettings::set_order(const String &in_name_arg, int in_order_arg) {
	RETURN_IF_MSG(!props.has(in_name_arg), vformat("Request for nonexistent project setting: '%s'.", in_name_arg));
	props[in_name_arg].order = in_order_arg;
}

void ProjectSettings::set_builtin_order(const String &in_name_arg) {
	RETURN_IF_MSG(!props.has(in_name_arg), vformat("Request for nonexistent project setting: '%s'.", in_name_arg));
	if (props[in_name_arg].order >= NO_BUILTIN_ORDER_BASE) {
		props[in_name_arg].order = last_builtin_order++;
	}
}

bool ProjectSettings::is_builtin_setting(const String &in_name_arg) const {
	// Return true because a false negative is worse than a false positive.
	RETURN_VALUE_IF_MSG(!props.has(in_name_arg), true, vformat("Request for nonexistent project setting: '%s'.", in_name_arg));
	return props[in_name_arg].order < NO_BUILTIN_ORDER_BASE;
}

void ProjectSettings::clear(const String &in_name_arg) {
	RETURN_IF_MSG(!props.has(in_name_arg), vformat("Request for nonexistent project setting: '%s'.", in_name_arg));
	props.erase(in_name_arg);
	_queue_changed(in_name_arg);
}

Error ProjectSettings::save() {
	Error error = save_custom(get_resource_path().path_join("project.orblit"));
	if (error == OK) {
		last_save_time = FileAccess::get_modified_time(get_resource_path().path_join("project.orblit"));
	}
	return error;
}

Error ProjectSettings::_save_settings_binary(const String &in_file, const RBMap<String, List<String>> &in_props, const CustomMap &in_custom, const String &in_custom_features) {
	Error err;
	Ref<FileAccess> file = FileAccess::open(in_file, FileAccess::WRITE, &err);
	RETURN_VALUE_IF_MSG(err != OK, err, vformat("Couldn't save project.binary at '%s'.", in_file));

	uint8_t hdr[4] = { 'E', 'C', 'F', 'G' };
	file->store_buffer(hdr, 4);

	int count = 0;

	for (const KeyValue<String, List<String>> &E : in_props) {
		count += E.value.size();
	}

	if (!in_custom_features.is_empty()) {
		// Store how many properties are saved, add one for custom features, which must always go first.
		file->store_32(uint32_t(count + 1));
		String key = CoreStringName(_custom_features);
		file->store_pascal_string(key);

		int len;
		err = encode_variant(in_custom_features, nullptr, len, false);
		RETURN_VALUE_IF(err != OK, err);

		Vector<uint8_t> buff;
		buff.resize(len);

		err = encode_variant(in_custom_features, buff.ptrw(), len, false);
		RETURN_VALUE_IF(err != OK, err);
		file->store_32(uint32_t(len));
		file->store_buffer(buff.ptr(), buff.size());

	} else {
		// Store how many properties are saved.
		file->store_32(uint32_t(count));
	}

	for (const KeyValue<String, List<String>> &E : in_props) {
		for (const String &key : E.value) {
			String k = key;
			if (!E.key.is_empty()) {
				k = E.key + "/" + k;
			}
			Variant value;
			if (in_custom.has(k)) {
				value = in_custom[k];
			} else {
				value = get(k);
			}

			file->store_pascal_string(k);

			int len;
			err = encode_variant(value, nullptr, len, true);
			RETURN_VALUE_IF_MSG(err != OK, ERR_INVALID_DATA, "Error when trying to encode Variant.");

			Vector<uint8_t> buff;
			buff.resize(len);

			err = encode_variant(value, buff.ptrw(), len, true);
			RETURN_VALUE_IF_MSG(err != OK, ERR_INVALID_DATA, "Error when trying to encode Variant.");
			file->store_32(uint32_t(len));
			file->store_buffer(buff.ptr(), buff.size());
		}
	}

	return OK;
}

Error ProjectSettings::_save_settings_text(const String &in_file, const RBMap<String, List<String>> &in_props, const CustomMap &in_custom, const String &in_custom_features) {
	Error err;
	Ref<FileAccess> file = FileAccess::open(in_file, FileAccess::WRITE, &err);

	RETURN_VALUE_IF_MSG(err != OK, err, vformat("Couldn't save project.orblit - %s.", in_file));

	file->store_line("; Engine configuration file.");
	file->store_line("; It's best edited using the editor UI and not directly,");
	file->store_line("; since the parameters that go here are not all obvious.");
	file->store_line(";");
	file->store_line("; Format:");
	file->store_line(";   [section] ; section goes between []");
	file->store_line(";   param=value ; assign values to parameters");
	file->store_line("");

	file->store_string("config_version=" + itos(CONFIG_VERSION) + "\n");
	if (!in_custom_features.is_empty()) {
		file->store_string("custom_features=\"" + in_custom_features + "\"\n");
	}
	file->store_string("\n");

	for (const KeyValue<String, List<String>> &E : in_props) {
		if (E.key != in_props.begin()->key) {
			file->store_string("\n");
		}

		if (!E.key.is_empty()) {
			file->store_string("[" + E.key + "]\n\n");
		}
		for (const String &F : E.value) {
			String key = F;
			if (!E.key.is_empty()) {
				key = E.key + "/" + key;
			}
			Variant value;
			if (in_custom.has(key)) {
				value = in_custom[key];
			} else {
				value = get(key);
			}

			String vstr;
			VariantWriter::write_to_string(value, vstr, true);
			file->store_string(F.property_name_encode() + "=" + vstr + "\n");
		}
	}

	return OK;
}

Error ProjectSettings::_save_custom_bnd(const String &in_file) { // add other params as dictionary and array?
	return save_custom(in_file);
}

#ifdef TOOLS_ENABLED
bool _csproj_exists(const String &in_root_dir) {
	Ref<DirAccess> dir = DirAccess::open(in_root_dir);
	RETURN_VALUE_IF(dir.is_null(), false);

	dir->list_dir_begin();
	String file_name = dir->_get_next();
	while (file_name != "") {
		if (!dir->current_is_dir() && file_name.get_extension() == "csproj") {
			return true;
		}
		file_name = dir->_get_next();
	}

	return false;
}
#endif // TOOLS_ENABLED

Error ProjectSettings::save_custom(const String &in_path, const CustomMap &in_custom, const Vector<String> &in_custom_features, bool in_merge_with_current) {
	RETURN_VALUE_IF_MSG(in_path.is_empty(), ERR_INVALID_PARAMETER, "Project settings save path cannot be empty.");

#ifdef TOOLS_ENABLED
	PackedStringArray project_features = get_setting("application/config/features");
	// If there is no feature list currently present, force one to generate.
	if (project_features.is_empty()) {
		project_features = ProjectSettings::get_required_features();
	}
	// Check the rendering API.
	const String rendering_api = has_setting("rendering/renderer/rendering_method") ? (String)get_setting("rendering/renderer/rendering_method") : String();
	if (!rendering_api.is_empty()) {
		// Add the rendering API as a project feature if it doesn't already exist.
		if (!project_features.has(rendering_api)) {
			project_features.append(rendering_api);
		}
	}
	// Check for the existence of a csproj file.
	if (_csproj_exists(get_resource_path())) {
		// If there is a csproj file, add the C# feature if it doesn't already exist.
		if (!project_features.has("C#")) {
			project_features.append("C#");
		}
	} else {
		// If there isn't a csproj file, remove the C# feature if it exists.
		if (project_features.has("C#")) {
			project_features.remove_at(project_features.find("C#"));
		}
	}
	project_features = _trim_to_supported_features(project_features);
	set_setting("application/config/features", project_features);
#endif // TOOLS_ENABLED

	RBSet<_VCSort> vclist;

	if (in_merge_with_current) {
		for (const KeyValue<StringName, VariantContainer> &G : props) {
			const VariantContainer *v = &G.value;

			if (v->hide_from_editor) {
				continue;
			}

			if (in_custom.has(G.key)) {
				continue;
			}

			_VCSort vc;
			vc.name = G.key; //*k;
			vc.order = v->order;
			vc.type = v->variant.get_type();
			vc.flags = PROPERTY_USAGE_EDITOR | PROPERTY_USAGE_STORAGE;
			if (v->variant == v->initial) {
				continue;
			}

			vclist.insert(vc);
		}
	}

	for (const KeyValue<String, Variant> &E : in_custom) {
		// Lookup global prop to store in the same order
		RBMap<StringName, VariantContainer>::Iterator global_prop = props.find(E.key);

		_VCSort vc;
		vc.name = E.key;
		vc.order = global_prop ? global_prop->value.order : 0xFFFFFFF;
		vc.type = E.value.get_type();
		vc.flags = PROPERTY_USAGE_STORAGE;
		vclist.insert(vc);
	}

	RBMap<String, List<String>> save_props;

	for (const _VCSort &E : vclist) {
		String category = E.name;
		String name = E.name;

		int div = category.find_char('/');

		if (div < 0) {
			category = "";
		} else {
			category = category.substr(0, div);
			name = name.substr(div + 1);
		}
		save_props[category].push_back(name);
	}

	String save_features;

	for (int i = 0; i < in_custom_features.size(); i++) {
		if (i > 0) {
			save_features += ",";
		}

		String f = in_custom_features[i].strip_edges().remove_char('\"');
		save_features += f;
	}

	if (in_path.ends_with(".orblit") || in_path.ends_with("override.cfg")) {
		return _save_settings_text(in_path, save_props, in_custom, save_features);
	} else if (in_path.ends_with(".binary")) {
		return _save_settings_binary(in_path, save_props, in_custom, save_features);
	} else {
		RETURN_VALUE_AFTER_ERROR_MSG(ERR_FILE_UNRECOGNIZED, vformat("Unknown config file format: '%s'.", in_path));
	}
}

Variant _GLOBAL_DEF(const String &in_var_arg, const Variant &in_default, bool in_restart_if_changed, bool in_ignore_value_in_docs, bool in_basic, bool in_internal) {
	Variant ret;
	if (!ProjectSettings::get_singleton()->has_setting(in_var_arg)) {
		ProjectSettings::get_singleton()->set(in_var_arg, in_default);
	}
	ret = GET_PROJECT_SETTING(in_var_arg);

	ProjectSettings::get_singleton()->set_initial_value(in_var_arg, in_default);
	ProjectSettings::get_singleton()->set_builtin_order(in_var_arg);
	ProjectSettings::get_singleton()->set_as_basic(in_var_arg, in_basic);
	ProjectSettings::get_singleton()->set_restart_if_changed(in_var_arg, in_restart_if_changed);
	ProjectSettings::get_singleton()->set_ignore_value_in_docs(in_var_arg, in_ignore_value_in_docs);
	ProjectSettings::get_singleton()->set_as_internal(in_var_arg, in_internal);
	return ret;
}

Variant _GLOBAL_DEF(const PropertyInfo &in_info, const Variant &in_default, bool in_restart_if_changed, bool in_ignore_value_in_docs, bool in_basic, bool in_internal) {
	Variant ret = _GLOBAL_DEF(in_info.name, in_default, in_restart_if_changed, in_ignore_value_in_docs, in_basic, in_internal);
	ProjectSettings::get_singleton()->set_custom_property_info(in_info);
	return ret;
}

void ProjectSettings::_add_property_info_bind(const Dictionary &in_info) {
	RETURN_IF_MSG(!in_info.has("name"), "Property info is missing \"name\" field.");
	RETURN_IF_MSG(!in_info.has("type"), "Property info is missing \"type\" field.");

	if (in_info.has("usage")) {
		PRINT_WARNING("\"usage\" is not supported in add_property_info().");
	}

	PropertyInfo pinfo;
	pinfo.name = in_info["name"];
	RETURN_IF(!props.has(pinfo.name));
	pinfo.type = Variant::Type(in_info["type"].operator int());
	RETURN_IF_BAD_INDEX(pinfo.type, Variant::VARIANT_MAX);

	if (in_info.has("hint")) {
		pinfo.hint = PropertyHint(in_info["hint"].operator int());
	}
	if (in_info.has("hint_string")) {
		pinfo.hint_string = in_info["hint_string"];
	}

	set_custom_property_info(pinfo);
}

void ProjectSettings::set_custom_property_info(const PropertyInfo &in_info) {
	const String &prop_name = in_info.name;
	RETURN_IF(!props.has(prop_name));
	custom_prop_info[prop_name] = in_info;
}

const HashMap<StringName, PropertyInfo> &ProjectSettings::get_custom_property_info() const {
	return custom_prop_info;
}

bool ProjectSettings::is_using_datapack() const {
	return using_datapack;
}

bool ProjectSettings::is_project_loaded() const {
	return project_loaded;
}

bool ProjectSettings::_property_can_revert(const StringName &in_name_arg) const {
	return props.has(in_name_arg) && !String(in_name_arg).begins_with(EDITOR_SETTING_OVERRIDE_PREFIX);
}

bool ProjectSettings::_property_get_revert(const StringName &in_name_arg, Variant &out_property) const {
	const RBMap<StringName, ProjectSettings::VariantContainer>::Element *value = props.find(in_name_arg);
	if (value) {
		out_property = value->value().initial.duplicate();
		return true;
	}
	return false;
}

void ProjectSettings::set_setting(const String &in_setting, const Variant &in_value) {
	set(in_setting, in_value);
}

Variant ProjectSettings::get_setting(const String &in_setting, const Variant &in_default_value) const {
	if (has_setting(in_setting)) {
		return get(in_setting);
	} else {
		return in_default_value;
	}
}

PackedStringArray ProjectSettings::get_changed_settings() const {
	PackedStringArray arr;
	for (const StringName &setting : changed_settings) {
		arr.push_back(setting);
	}
	return arr;
}

bool ProjectSettings::check_changed_settings_in_group(const String &in_setting_prefix) const {
	for (const StringName &setting : changed_settings) {
		if (String(setting).begins_with(in_setting_prefix)) {
			return true;
		}
	}
	return false;
}

static int _find_class_entry(const Array &in_list_arg, const Variant &in_class) {
	for (int i = 0; i < in_list_arg.size(); i++) {
		const Dictionary entry = in_list_arg[i];
		if (entry.get("class", Variant()) == in_class) {
			return i;
		}
	}
	return -1;
}

Array ProjectSettings::merge_global_class_lists(const Array &in_known, const Array &in_added) {
	Array merged = in_known.duplicate();
	for (const Variant &added : in_added) {
		const Dictionary entry = added;
		if (!entry.has("class")) {
			continue;
		}
		const int known_at = _find_class_entry(merged, entry["class"]);
		if (known_at >= 0) {
			merged[known_at] = entry;
		} else {
			merged.push_back(entry);
		}
	}
	return merged;
}

void ProjectSettings::refresh_global_class_list() {
	// Called after mounting a PCK file. The mounted list holds only that file's classes,
	// so merge it into the classes already known instead of replacing them.
	const Array known = global_class_list;
	is_global_class_list_loaded = false; // Make sure we read from the freshly mounted PCK.
	const Array mounted = get_global_class_list();
	for (int i = 0; i < mounted.size(); i++) {
		const Dictionary c = mounted[i];
		if (!c.has("class") || !c.has("language") || !c.has("path") || !c.has("base") || !c.has("is_abstract") || !c.has("is_tool")) {
			continue;
		}
		ScriptSystem::add_global_class(c["class"], c["base"], c["language"], c["path"], c["is_abstract"], c["is_tool"]);
	}
	global_class_list = merge_global_class_lists(known, mounted);
}

TypedArray<Dictionary> ProjectSettings::get_global_class_list() {
	if (is_global_class_list_loaded) {
		return global_class_list;
	}

	Ref<ConfigFile> cf;
	cf.instantiate();
	if (cf->load(get_global_class_list_path()) == OK) {
		global_class_list = cf->get_value("", "list", Array());
	} else {
#ifndef TOOLS_ENABLED
		// Script classes can't be recreated in exported project, so print an error.
		PRINT_ERROR("Could not load global script cache.");
#endif
	}

	// File read succeeded or failed. If it failed, assume everything is still okay.
	// We will later receive updated class data in store_global_class_list().
	is_global_class_list_loaded = true;

	return global_class_list;
}

String ProjectSettings::get_global_class_list_path() const {
	return get_project_data_path().path_join("global_script_class_cache.cfg");
}

void ProjectSettings::store_global_class_list(const Array &in_classes) {
	Ref<ConfigFile> cf;
	cf.instantiate();
	cf->set_value("", "list", in_classes);
	cf->save(get_global_class_list_path());

	global_class_list = in_classes;
}

bool ProjectSettings::has_custom_feature(const String &in_feature) const {
	return custom_features.has(in_feature);
}

const HashMap<StringName, ProjectSettings::AutoloadInfo> &ProjectSettings::get_autoload_list() const {
	return autoloads;
}

void ProjectSettings::add_autoload(const AutoloadInfo &in_autoload, bool in_front_insert) {
	RETURN_IF_MSG(in_autoload.name == StringName(), "Trying to add autoload with no name.");
	if (in_front_insert) {
		if (autoloads.has(in_autoload.name)) {
			autoloads.erase(in_autoload.name);
		}
		autoloads.insert(in_autoload.name, in_autoload, true);
	} else {
		autoloads[in_autoload.name] = in_autoload;
	}
}

void ProjectSettings::remove_autoload(const StringName &in_autoload) {
	RETURN_IF_MSG(!autoloads.has(in_autoload), "Trying to remove non-existent autoload.");
	autoloads.erase(in_autoload);
}

bool ProjectSettings::has_autoload(const StringName &in_autoload) const {
	return autoloads.has(in_autoload);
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

const HashMap<StringName, String> &ProjectSettings::get_global_groups_list() const {
	return global_groups;
}

void ProjectSettings::add_global_group(const StringName &in_name_arg, const String &in_description) {
	RETURN_IF_MSG(in_name_arg == StringName(), "Trying to add global group with no name.");
	global_groups[in_name_arg] = in_description;
}

void ProjectSettings::remove_global_group(const StringName &in_name_arg) {
	RETURN_IF_MSG(!global_groups.has(in_name_arg), "Trying to remove non-existent global group.");
	global_groups.erase(in_name_arg);
}

bool ProjectSettings::has_global_group(const StringName &in_name_arg) const {
	return global_groups.has(in_name_arg);
}

void ProjectSettings::remove_scene_groups_cache(const StringName &in_path) {
	scene_groups_cache.erase(in_path);
}

void ProjectSettings::add_scene_groups_cache(const StringName &in_path, const HashSet<StringName> &in_cache) {
	scene_groups_cache[in_path] = in_cache;
}

void ProjectSettings::save_scene_groups_cache() {
	Ref<ConfigFile> cf;
	cf.instantiate();
	for (const KeyValue<StringName, HashSet<StringName>> &E : scene_groups_cache) {
		if (E.value.is_empty()) {
			continue;
		}
		Array list;
		for (const StringName &group : E.value) {
			list.push_back(group);
		}
		cf->set_value(E.key, "groups", list);
	}
	cf->save(get_scene_groups_cache_path());
}

String ProjectSettings::get_scene_groups_cache_path() const {
	return get_project_data_path().path_join("scene_groups_cache.cfg");
}

void ProjectSettings::load_scene_groups_cache() {
	Ref<ConfigFile> cf;
	cf.instantiate();
	if (cf->load(get_scene_groups_cache_path()) == OK) {
		Vector<String> scene_paths = cf->get_sections();
		for (const String &E : scene_paths) {
			Array scene_groups = cf->get_value(E, "groups", Array());
			HashSet<StringName> cache;
			for (const Variant &scene_group : scene_groups) {
				cache.insert(scene_group);
			}
			add_scene_groups_cache(E, cache);
		}
	}
}

const HashMap<StringName, HashSet<StringName>> &ProjectSettings::get_scene_groups_cache() const {
	return scene_groups_cache;
}

#ifdef TOOLS_ENABLED
void ProjectSettings::get_argument_options(const StringName &in_function, int in_idx_arg, List<String> *out_options) const {
	const String pf = in_function;
	if (in_idx_arg == 0) {
		if (pf == "has_setting" || pf == "set_setting" || pf == "get_setting" || pf == "get_setting_with_override" ||
				pf == "set_order" || pf == "get_order" || pf == "set_initial_value" || pf == "set_as_basic" ||
				pf == "set_as_internal" || pf == "set_restart_if_changed" || pf == "clear") {
			for (const KeyValue<StringName, VariantContainer> &E : props) {
				if (E.value.hide_from_editor) {
					continue;
				}

				out_options->push_back(String(E.key).quote());
			}
		}
	}
	Object::get_argument_options(in_function, in_idx_arg, out_options);
}
#endif

void ProjectSettings::set_editor_setting_override(const String &in_setting, const Variant &in_value) {
	set_setting(EDITOR_SETTING_OVERRIDE_PREFIX + in_setting, in_value);
}

bool ProjectSettings::has_editor_setting_override(const String &in_setting) const {
	return has_setting(EDITOR_SETTING_OVERRIDE_PREFIX + in_setting);
}

Variant ProjectSettings::get_editor_setting_override(const String &in_setting) const {
	return get_setting(EDITOR_SETTING_OVERRIDE_PREFIX + in_setting);
}

void ProjectSettings::register_members() {
	ClassRegistry::bind_method(D_METHOD("has_setting", "name"), &ProjectSettings::has_setting);
	ClassRegistry::bind_method(D_METHOD("set_setting", "name", "value"), &ProjectSettings::set_setting);
	ClassRegistry::bind_method(D_METHOD("get_setting", "name", "default_value"), &ProjectSettings::get_setting, DEFVAL(Variant()));
	ClassRegistry::bind_method(D_METHOD("get_setting_with_override", "name"), &ProjectSettings::get_setting_with_override);
	ClassRegistry::bind_method(D_METHOD("get_global_class_list"), &ProjectSettings::get_global_class_list);
	ClassRegistry::bind_method(D_METHOD("get_setting_with_override_and_custom_features", "name", "features"), &ProjectSettings::get_setting_with_override_and_custom_features);
	ClassRegistry::bind_method(D_METHOD("set_order", "name", "position"), &ProjectSettings::set_order);
	ClassRegistry::bind_method(D_METHOD("get_order", "name"), &ProjectSettings::get_order);
	ClassRegistry::bind_method(D_METHOD("set_initial_value", "name", "value"), &ProjectSettings::set_initial_value);
	ClassRegistry::bind_method(D_METHOD("set_as_basic", "name", "basic"), &ProjectSettings::set_as_basic);
	ClassRegistry::bind_method(D_METHOD("set_as_internal", "name", "internal"), &ProjectSettings::set_as_internal);
	ClassRegistry::bind_method(D_METHOD("add_property_info", "hint"), &ProjectSettings::_add_property_info_bind);
	ClassRegistry::bind_method(D_METHOD("set_restart_if_changed", "name", "restart"), &ProjectSettings::set_restart_if_changed);
	ClassRegistry::bind_method(D_METHOD("clear", "name"), &ProjectSettings::clear);
	ClassRegistry::bind_method(D_METHOD("localize_path", "path"), &ProjectSettings::localize_path);
	ClassRegistry::bind_method(D_METHOD("globalize_path", "path"), &ProjectSettings::globalize_path);
	ClassRegistry::bind_method(D_METHOD("save"), &ProjectSettings::save);
	ClassRegistry::bind_method(D_METHOD("load_resource_pack", "pack", "replace_files", "offset"), &ProjectSettings::load_resource_pack, DEFVAL(true), DEFVAL(0));

	ClassRegistry::bind_method(D_METHOD("save_custom", "file"), &ProjectSettings::_save_custom_bnd);

	// Change tracking methods
	ClassRegistry::bind_method(D_METHOD("get_changed_settings"), &ProjectSettings::get_changed_settings);
	ClassRegistry::bind_method(D_METHOD("check_changed_settings_in_group", "setting_prefix"), &ProjectSettings::check_changed_settings_in_group);
	ADD_SIGNAL(MethodInfo("settings_changed"));
}

void ProjectSettings::_add_builtin_input_map() {
	if (InputMap::get_singleton()) {
		HashMap<String, List<Ref<InputEvent>>> builtins(InputMap::get_singleton()->get_builtins());

		for (KeyValue<String, List<Ref<InputEvent>>> &E : builtins) {
			Array events;

			// Convert list of input events into array
			for (const Ref<InputEvent> &event : E.value) {
				events.push_back(event);
			}

			Dictionary action;
			action["deadzone"] = Variant(InputMap::DEFAULT_TOGGLE_DEADZONE);
			action["events"] = events;

			String action_name = "input/" + E.key;
			DEFINE_PROJECT_SETTING(action_name, action);
			input_presets.push_back(action_name);
		}
	}
}

ProjectSettings::ProjectSettings() {
	// Initialization of engine variables should be done in the setup() method,
	// so that the values can be overridden from project.orblit or project.binary.

	CRASH_IF_MSG(singleton != nullptr, "Instantiating a new ProjectSettings singleton is not supported.");
	singleton = this;

#ifdef TOOLS_ENABLED
	// Available only at runtime in editor builds. Needs to be processed before anything else to work properly.
	if (!Engine::get_singleton()->is_editor_hint()) {
		String editor_features = OS::get_singleton()->get_environment("ORBLIT_EDITOR_CUSTOM_FEATURES");
		if (!editor_features.is_empty()) {
			PackedStringArray feature_list = editor_features.split(",");
			for (const String &s : feature_list) {
				custom_features.insert(s);
			}
		}
	}
#endif

	DEFINE_PROJECT_SETTING_BASIC("application/config/name", "");
	DEFINE_PROJECT_SETTING(PropertyInfo(Variant::DICTIONARY, "application/config/name_localized", PROPERTY_HINT_LOCALIZABLE_STRING), Dictionary());
	DEFINE_PROJECT_SETTING_BASIC(PropertyInfo(Variant::STRING, "application/config/description", PROPERTY_HINT_MULTILINE_TEXT), "");
	DEFINE_PROJECT_SETTING_BASIC("application/config/version", "");
	DEFINE_PROJECT_SETTING_INTERNAL(PropertyInfo(Variant::STRING, "application/config/tags"), PackedStringArray());
	DEFINE_PROJECT_SETTING_BASIC(PropertyInfo(Variant::STRING, "application/run/main_scene", PROPERTY_HINT_FILE, "*.oscn,*.oscnb,*.oresb"), "");
	DEFINE_PROJECT_SETTING("application/run/disable_stdout", false);
	DEFINE_PROJECT_SETTING("application/run/disable_stderr", false);
	DEFINE_PROJECT_SETTING("application/run/print_header", true);
	DEFINE_PROJECT_SETTING("application/run/enable_alt_space_menu", false);
	DEFINE_PROJECT_SETTING("application/run/use_game_mode", true);
	DEFINE_PROJECT_SETTING_RESTART("application/config/use_hidden_project_data_directory", true);
	DEFINE_PROJECT_SETTING("application/config/use_custom_user_dir", false);
	DEFINE_PROJECT_SETTING("application/config/custom_user_dir_name", "");
	DEFINE_PROJECT_SETTING("application/config/project_settings_override", "");
	DEFINE_PROJECT_SETTING("application/config/disable_project_settings_override", false);

	DEFINE_PROJECT_SETTING("application/run/main_loop_type", "Stage");
	DEFINE_PROJECT_SETTING("application/config/auto_accept_quit", true);
	DEFINE_PROJECT_SETTING("application/config/quit_on_go_back", true);

	DEFINE_PROJECT_SETTING_BASIC(PropertyInfo(Variant::INT, "accessibility/general/accessibility_support", PROPERTY_HINT_ENUM, "Auto (When Screen Reader is Running),Always Active,Disabled"), 0);
	DEFINE_PROJECT_SETTING_BASIC(PropertyInfo(Variant::INT, "accessibility/general/updates_per_second", PROPERTY_HINT_RANGE, "1,100,1"), 60);
	DEFINE_PROJECT_SETTING(PropertyInfo(Variant::STRING, "accessibility/general/accessibility_driver", PROPERTY_HINT_ENUM, "accesskit,dummy"), "accesskit");

	// The default window size is tuned to:
	// - Have a 16:9 aspect ratio,
	// - Have both dimensions divisible by 8 to better play along with video recording,
	// - Be displayable correctly in windowed mode on a 1366×768 display (tested on Windows 10 with default settings).
	DEFINE_PROJECT_SETTING_BASIC(PropertyInfo(Variant::INT, "display/window/size/viewport_width", PROPERTY_HINT_RANGE, "1,7680,1,or_greater"), 1152); // 8K resolution
	DEFINE_PROJECT_SETTING_BASIC(PropertyInfo(Variant::INT, "display/window/size/viewport_height", PROPERTY_HINT_RANGE, "1,4320,1,or_greater"), 648); // 8K resolution

	DEFINE_PROJECT_SETTING_BASIC(PropertyInfo(Variant::INT, "display/window/size/mode", PROPERTY_HINT_ENUM, "Windowed,Minimized,Maximized,Fullscreen,Exclusive Fullscreen"), 0);

	// Keep the enum values in sync with the `Window::WINDOW_INITIAL_POSITION_` enum.
	DEFINE_PROJECT_SETTING_BASIC(PropertyInfo(Variant::INT, "display/window/size/initial_position_type", PROPERTY_HINT_ENUM, "Absolute:0,Center of Primary Screen:1,Center of Other Screen:3,Center of Screen With Mouse Pointer:4,Center of Screen With Keyboard Focus:5"), 1);
	DEFINE_PROJECT_SETTING_BASIC(PropertyInfo(Variant::VECTOR2I, "display/window/size/initial_position"), Vector2i());
	// Keep the enum values in sync with the `DisplaySystem::SCREEN_` enum.
	DEFINE_PROJECT_SETTING_BASIC(PropertyInfo(Variant::INT, "display/window/size/initial_screen", PROPERTY_HINT_RANGE, "0,64,1,or_greater"), 0);

	DEFINE_PROJECT_SETTING_BASIC("display/window/size/resizable", true);
	DEFINE_PROJECT_SETTING_BASIC("display/window/size/borderless", false);
	DEFINE_PROJECT_SETTING("display/window/size/always_on_top", false);
	DEFINE_PROJECT_SETTING("display/window/size/transparent", false);
	DEFINE_PROJECT_SETTING("display/window/size/extend_to_title", false);
	DEFINE_PROJECT_SETTING("display/window/size/no_focus", false);
	DEFINE_PROJECT_SETTING("display/window/size/sharp_corners", false);
	DEFINE_PROJECT_SETTING("display/window/size/minimize_disabled", false);
	DEFINE_PROJECT_SETTING("display/window/size/maximize_disabled", false);
	DEFINE_PROJECT_SETTING("display/window/size/enable_toggle_fullscreen_shortcut", true);

	DEFINE_PROJECT_SETTING(PropertyInfo(Variant::INT, "display/window/size/window_width_override", PROPERTY_HINT_RANGE, "0,7680,1,or_greater"), 0); // 8K resolution
	DEFINE_PROJECT_SETTING(PropertyInfo(Variant::INT, "display/window/size/window_height_override", PROPERTY_HINT_RANGE, "0,4320,1,or_greater"), 0); // 8K resolution

	DEFINE_PROJECT_SETTING_BASIC("display/window/hdr/request_hdr_output", false);

	DEFINE_PROJECT_SETTING("display/window/energy_saving/keep_screen_on", true);
	DEFINE_PROJECT_SETTING("animation/warnings/check_invalid_skeleton_modifier_node_paths", true);
	DEFINE_PROJECT_SETTING("animation/warnings/check_invalid_track_paths", true);
	DEFINE_PROJECT_SETTING("animation/warnings/check_angle_interpolation_type_conflicting", true);

	DEFINE_PROJECT_SETTING_BASIC(PropertyInfo(Variant::STRING, "audio/buses/default_bus_layout", PROPERTY_HINT_FILE, "*.ores"), "res://default_bus_layout.ores");
	DEFINE_PROJECT_SETTING_BASIC(PropertyInfo(Variant::STRING_NAME, "audio/buses/gui_theme_bus", PROPERTY_HINT_AUDIO_BUS, ""), StringName("Master"));
	DEFINE_PROJECT_SETTING(PropertyInfo(Variant::INT, "audio/general/default_playback_type", PROPERTY_HINT_ENUM, "Stream,Sample"), 0);
	DEFINE_PROJECT_SETTING(PropertyInfo(Variant::INT, "audio/general/default_playback_type.web", PROPERTY_HINT_ENUM, "Stream,Sample"), 1);
	DEFINE_PROJECT_SETTING_RESTART("audio/general/text_to_speech", false);
	DEFINE_PROJECT_SETTING_RESTART(PropertyInfo(Variant::FLOAT, "audio/general/planar_panning_strength", PROPERTY_HINT_RANGE, "0,2,0.01"), 0.5f);
	DEFINE_PROJECT_SETTING_RESTART(PropertyInfo(Variant::FLOAT, "audio/general/spatial_panning_strength", PROPERTY_HINT_RANGE, "0,2,0.01"), 0.5f);

	DEFINE_PROJECT_SETTING(PropertyInfo(Variant::INT, "audio/general/ios/session_category", PROPERTY_HINT_ENUM, "Ambient,Multi Route,Play and Record,Playback,Record,Solo Ambient"), 0);
	DEFINE_PROJECT_SETTING("audio/general/ios/mix_with_others", false);

	_add_builtin_input_map();

	// Keep the enum values in sync with the `DisplaySystemEnums::ScreenOrientation` enum.
	custom_prop_info["display/window/handheld/orientation"] = PropertyInfo(Variant::INT, "display/window/handheld/orientation", PROPERTY_HINT_ENUM, "Landscape,Portrait,Reverse Landscape,Reverse Portrait,Sensor Landscape,Sensor Portrait,Sensor");
	DEFINE_PROJECT_SETTING("display/window/subwindows/embed_subwindows", true);
	// Keep the enum values in sync with the `DisplaySystemEnums::VSyncMode` enum.
	custom_prop_info["display/window/vsync/vsync_mode"] = PropertyInfo(Variant::INT, "display/window/vsync/vsync_mode", PROPERTY_HINT_ENUM, "Disabled,Enabled,Adaptive,Mailbox");

	DEFINE_PROJECT_SETTING("display/window/frame_pacing/android/enable_frame_pacing", true);
	DEFINE_PROJECT_SETTING(PropertyInfo(Variant::INT, "display/window/frame_pacing/android/swappy_mode", PROPERTY_HINT_ENUM, "pipeline_forced_on,auto_fps_pipeline_forced_on,auto_fps_auto_pipeline"), 2);

	custom_prop_info["rendering/driver/threads/thread_model"] = PropertyInfo(Variant::INT, "rendering/driver/threads/thread_model", PROPERTY_HINT_ENUM, "Safe:1,Separate");

#ifndef PHYSICS_PLANAR_DISABLED
	DEFINE_PROJECT_SETTING("physics/planar/run_on_separate_thread", false);
#endif // PHYSICS_PLANAR_DISABLED
#ifndef PHYSICS_SPATIAL_DISABLED
	DEFINE_PROJECT_SETTING("physics/spatial/run_on_separate_thread", false);
#endif // PHYSICS_SPATIAL_DISABLED

	DEFINE_PROJECT_SETTING_BASIC(PropertyInfo(Variant::STRING, "display/window/stretch/mode", PROPERTY_HINT_ENUM, "disabled,canvas_items,viewport"), "disabled");
	DEFINE_PROJECT_SETTING_BASIC(PropertyInfo(Variant::STRING, "display/window/stretch/aspect", PROPERTY_HINT_ENUM, "ignore,keep,keep_width,keep_height,expand"), "keep");
	DEFINE_PROJECT_SETTING_BASIC(PropertyInfo(Variant::FLOAT, "display/window/stretch/scale", PROPERTY_HINT_RANGE, "0.5,8.0,0.01"), 1.0);
	DEFINE_PROJECT_SETTING_BASIC(PropertyInfo(Variant::STRING, "display/window/stretch/scale_mode", PROPERTY_HINT_ENUM, "fractional,integer"), "fractional");

	DEFINE_PROJECT_SETTING(PropertyInfo(Variant::INT, "debug/settings/profiler/max_functions", PROPERTY_HINT_RANGE, "128,65535,1"), 16384);
	DEFINE_PROJECT_SETTING_RESTART(PropertyInfo(Variant::INT, "debug/settings/profiler/max_timestamp_query_elements", PROPERTY_HINT_RANGE, "256,65535,1"), 256);

	DEFINE_PROJECT_SETTING(PropertyInfo(Variant::BOOL, "compression/formats/zstd/long_distance_matching"), Compression::zstd_long_distance_matching);
	DEFINE_PROJECT_SETTING(PropertyInfo(Variant::INT, "compression/formats/zstd/compression_level", PROPERTY_HINT_RANGE, "1,22,1"), Compression::zstd_level);
	DEFINE_PROJECT_SETTING(PropertyInfo(Variant::INT, "compression/formats/zstd/window_log_size", PROPERTY_HINT_RANGE, "10,30,1"), Compression::zstd_window_log_size);
	DEFINE_PROJECT_SETTING(PropertyInfo(Variant::INT, "compression/formats/zlib/compression_level", PROPERTY_HINT_RANGE, "-1,9,1"), Compression::zlib_level);
	DEFINE_PROJECT_SETTING(PropertyInfo(Variant::INT, "compression/formats/gzip/compression_level", PROPERTY_HINT_RANGE, "-1,9,1"), Compression::gzip_level);

	DEFINE_PROJECT_SETTING("debug/settings/crash_handler/message",
			String("Please include this when reporting the bug to the project developer."));
	DEFINE_PROJECT_SETTING("debug/settings/crash_handler/message.editor",
			String("Please include this when reporting the bug on: https://github.com/ChxisB/orblit/issues"));
	DEFINE_PROJECT_SETTING_RESTART(PropertyInfo(Variant::INT, "rendering/occlusion_culling/bvh_build_quality", PROPERTY_HINT_ENUM, "Low,Medium,High"), 2);
	DEFINE_PROJECT_SETTING_RESTART("rendering/occlusion_culling/jitter_projection", true);

	DEFINE_PROJECT_SETTING_RESTART("internationalization/rendering/force_right_to_left_layout_direction", false);
	DEFINE_PROJECT_SETTING_BASIC(PropertyInfo(Variant::INT, "internationalization/rendering/root_node_layout_direction", PROPERTY_HINT_ENUM, "Based on Application Locale,Left-to-Right,Right-to-Left,Based on System Locale"), 0);
	DEFINE_PROJECT_SETTING_BASIC("internationalization/rendering/root_node_auto_translate", true);

	DEFINE_PROJECT_SETTING(PropertyInfo(Variant::INT, "gui/timers/incremental_search_max_interval_msec", PROPERTY_HINT_RANGE, "0,10000,1,or_greater"), 2000);
	DEFINE_PROJECT_SETTING(PropertyInfo(Variant::FLOAT, "gui/timers/tooltip_delay_sec", PROPERTY_HINT_RANGE, "0,5,0.01,or_greater"), 0.5);
#ifdef TOOLS_ENABLED
	DEFINE_PROJECT_SETTING("gui/timers/tooltip_delay_sec.editor_hint", 0.5);
#endif

	DEFINE_PROJECT_SETTING("gui/common/drag_threshold", 10);
	DEFINE_PROJECT_SETTING_BASIC("gui/common/snap_controls_to_pixels", true);
	DEFINE_PROJECT_SETTING(PropertyInfo(Variant::INT, "gui/common/show_focus_state_on_pointer_event", PROPERTY_HINT_ENUM, "Never,Text Input Controls,Always"), 1);
	DEFINE_PROJECT_SETTING_BASIC("gui/fonts/dynamic_fonts/use_oversampling", true);
	DEFINE_PROJECT_SETTING(PropertyInfo(Variant::INT, "gui/common/auto_focus_strategy", PROPERTY_HINT_ENUM, "Legacy,Balloon"), 0);

#ifdef RD_ENABLED
	DEFINE_PROJECT_SETTING_RESTART(PropertyInfo(Variant::INT, "rendering/rendering_device/vsync/frame_queue_size", PROPERTY_HINT_RANGE, "2,3,1"), 2);
	DEFINE_PROJECT_SETTING_RESTART(PropertyInfo(Variant::INT, "rendering/rendering_device/vsync/swapchain_image_count", PROPERTY_HINT_RANGE, "2,4,1"), 3);
	DEFINE_PROJECT_SETTING(PropertyInfo(Variant::INT, "rendering/rendering_device/staging_buffer/block_size_kb", PROPERTY_HINT_RANGE, "4,2048,1,or_greater"), 256);
	DEFINE_PROJECT_SETTING(PropertyInfo(Variant::INT, "rendering/rendering_device/staging_buffer/max_size_mb", PROPERTY_HINT_RANGE, "1,1024,1,or_greater"), 128);
	DEFINE_PROJECT_SETTING(PropertyInfo(Variant::INT, "rendering/rendering_device/staging_buffer/texture_upload_region_size_px", PROPERTY_HINT_RANGE, "1,256,1,or_greater"), 64);
	DEFINE_PROJECT_SETTING(PropertyInfo(Variant::INT, "rendering/rendering_device/staging_buffer/texture_download_region_size_px", PROPERTY_HINT_RANGE, "1,256,1,or_greater"), 64);
	DEFINE_PROJECT_SETTING_RESTART(PropertyInfo(Variant::BOOL, "rendering/rendering_device/pipeline_cache/enable"), true);
	DEFINE_PROJECT_SETTING(PropertyInfo(Variant::FLOAT, "rendering/rendering_device/pipeline_cache/save_chunk_size_mb", PROPERTY_HINT_RANGE, "0.000001,64.0,0.001,or_greater"), 3.0);
	DEFINE_PROJECT_SETTING(PropertyInfo(Variant::INT, "rendering/rendering_device/vulkan/max_descriptors_per_pool", PROPERTY_HINT_RANGE, "1,256,1,or_greater"), 64);

	DEFINE_PROJECT_SETTING_RESTART("rendering/rendering_device/d3d12/max_resource_descriptors", 65536);
	custom_prop_info["rendering/rendering_device/d3d12/max_resource_descriptors"] = PropertyInfo(Variant::INT, "rendering/rendering_device/d3d12/max_resource_descriptors", PROPERTY_HINT_RANGE, "512,1000000");
	DEFINE_PROJECT_SETTING_RESTART("rendering/rendering_device/d3d12/max_sampler_descriptors", 1024);
	custom_prop_info["rendering/rendering_device/d3d12/max_sampler_descriptors"] = PropertyInfo(Variant::INT, "rendering/rendering_device/d3d12/max_sampler_descriptors", PROPERTY_HINT_RANGE, "256,2048");

	// The default value must match the minor part of the Agility SDK version
	// installed by the scripts provided in the repository
	// (check `dist/scripts/install_d3d12_sdk_windows.py`).
	// For example, if the script installs 1.618.5, the default value must be 618.
	DEFINE_PROJECT_SETTING_RESTART(PropertyInfo(Variant::INT, "rendering/rendering_device/d3d12/agility_sdk_version", PROPERTY_HINT_RANGE, "0,10000,1,or_greater,hide_control"), 618);
#endif // RD_ENABLED

	DEFINE_PROJECT_SETTING_BASIC(PropertyInfo(Variant::INT, "rendering/textures/canvas_textures/default_texture_filter", PROPERTY_HINT_ENUM, "Nearest,Linear,Linear Mipmap,Nearest Mipmap"), 1);
	DEFINE_PROJECT_SETTING_BASIC(PropertyInfo(Variant::INT, "rendering/textures/canvas_textures/default_texture_repeat", PROPERTY_HINT_ENUM, "Disable,Enable,Mirror"), 0);

	DEFINE_PROJECT_SETTING("collada/use_ambient", false);

	// Input settings
	DEFINE_PROJECT_SETTING_BASIC("input_devices/pointing/android/enable_long_press_as_right_click", false);
	DEFINE_PROJECT_SETTING_BASIC("input_devices/pointing/android/enable_pan_and_scale_gestures", false);
	DEFINE_PROJECT_SETTING_BASIC(PropertyInfo(Variant::INT, "input_devices/pointing/android/rotary_input_scroll_axis", PROPERTY_HINT_ENUM, "Horizontal,Vertical"), 1);
	DEFINE_PROJECT_SETTING("input_devices/pointing/android/override_volume_buttons", false);
	DEFINE_PROJECT_SETTING_BASIC("input_devices/pointing/android/disable_scroll_deadzone", false);

	// These properties will not show up in the dialog. If you want to exclude whole groups, use add_hidden_prefix().
	DEFINE_PROJECT_SETTING_INTERNAL("application/config/features", PackedStringArray());
	DEFINE_PROJECT_SETTING_INTERNAL("internationalization/locale/translation_remaps", PackedStringArray());
	DEFINE_PROJECT_SETTING_INTERNAL("internationalization/locale/translations", PackedStringArray());
	DEFINE_PROJECT_SETTING_INTERNAL("internationalization/locale/translations_pot_files", PackedStringArray());
	DEFINE_PROJECT_SETTING_INTERNAL("internationalization/locale/translation_add_builtin_strings_to_pot", false);
	DEFINE_PROJECT_SETTING_INTERNAL("internationalization/locale/translation_add_project_title_to_translation_template", false);

#if !defined(NAVIGATION_PLANAR_DISABLED) || !defined(NAVIGATION_SPATIAL_DISABLED)
	DEFINE_PROJECT_SETTING("navigation/world/map_use_async_iterations", true);
	DEFINE_PROJECT_SETTING("navigation/world/region_use_async_iterations", true);

	DEFINE_PROJECT_SETTING("navigation/avoidance/thread_model/avoidance_use_multiple_threads", true);
	DEFINE_PROJECT_SETTING("navigation/avoidance/thread_model/avoidance_use_high_priority_threads", true);

	DEFINE_PROJECT_SETTING("navigation/pathfinding/max_threads", 4);

	DEFINE_PROJECT_SETTING("navigation/baking/use_crash_prevention_checks", true);
	DEFINE_PROJECT_SETTING("navigation/baking/thread_model/baking_use_multiple_threads", true);
	DEFINE_PROJECT_SETTING("navigation/baking/thread_model/baking_use_high_priority_threads", true);
#endif // !defined(NAVIGATION_PLANAR_DISABLED) || !defined(NAVIGATION_SPATIAL_DISABLED)
#ifndef NAVIGATION_PLANAR_DISABLED
	DEFINE_PROJECT_SETTING("navigation/planar/warnings/navmesh_edge_merge_errors", true);
	DEFINE_PROJECT_SETTING("navigation/planar/warnings/navmesh_cell_size_mismatch", true);
#endif // NAVIGATION_PLANAR_DISABLED
#ifndef NAVIGATION_SPATIAL_DISABLED
	DEFINE_PROJECT_SETTING("navigation/spatial/warnings/navmesh_edge_merge_errors", true);
	DEFINE_PROJECT_SETTING("navigation/spatial/warnings/navmesh_cell_size_mismatch", true);
#endif // NAVIGATION_SPATIAL_DISABLED

	ProjectSettings::get_singleton()->add_hidden_prefix("input/");
}

ProjectSettings::ProjectSettings(const String &in_path) {
	if (load_custom(in_path) == OK) {
		resource_path = in_path.get_base_dir();
		project_loaded = true;
	}
}

ProjectSettings::~ProjectSettings() {
	if (singleton == this) {
		singleton = nullptr;
	}
}
