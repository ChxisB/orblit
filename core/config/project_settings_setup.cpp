/**************************************************************************/
/*  project_settings_setup.cpp                                            */

#include "core/config/project_settings.h"
#include "core/io/compression.h"
#include "core/io/dir_access.h"
#include "core/io/file_access_pack.h"
#include "core/io/resource_uid.h"
#include "core/os/os.h"

static String _without_end_slash(const String &in_path) {
	return in_path.ends_with("/") ? in_path.substr(0, in_path.length() - 1) : in_path;
}

bool ProjectSettings::load_resource_pack(const String &in_pack, bool in_replace_files, int in_offset_arg) {
	return _load_resource_pack(in_pack, in_replace_files, in_offset_arg, false);
}

// All resource access goes through the mounted packs from here on.
void ProjectSettings::_use_pack_dir_access() {
	DirAccess::make_default<DirAccessPack>(DirAccess::ACCESS_RESOURCES);
	using_datapack = true;
}

bool ProjectSettings::_load_resource_pack(const String &in_pack, bool in_replace_files, int in_offset_arg, bool in_main_pack) {
	PackedData *packs = PackedData::get_singleton();
	// "res://" as a pack source is for internal use only.
	if (packs->is_disabled() || in_pack == "res://") {
		return false;
	}

	if (!in_main_pack && !using_datapack && !OS::get_singleton()->get_resource_dir().is_empty()) {
		// A game without a main pack, as in the editor or on Android, still has to list
		// the files in its own folder after a pack is mounted over it.
		packs->add_pack_source(heap_new(PackedSourceDirectory));
		packs->add_pack("res://", false, 0);
		_use_pack_dir_access();
	}

	if (packs->add_pack(in_pack, in_replace_files, in_offset_arg) != OK) {
		return false;
	}

	if (project_loaded) {
		// The pack can bring new script classes and UIDs.
		refresh_global_class_list();
		ResourceUID::get_singleton()->load_from_cache(false);
	}

	if (!using_datapack) {
		_use_pack_dir_access();
	}
	return true;
}

// Override files are optional, so a missing one is not an error.
void ProjectSettings::_load_override_files(bool in_ignore_override, const String &in_override, const String &in_second_override) {
#ifdef OVERRIDE_ENABLED
	if (in_ignore_override || bool(GET_PROJECT_SETTING("application/config/disable_project_settings_override"))) {
		return;
	}
	_load_settings_text(in_override);
	if (!in_second_override.is_empty()) {
		_load_settings_text(in_second_override);
	}
#endif // OVERRIDE_ENABLED
}

// Reads the project in the mounted resources, then its override files.
Error ProjectSettings::_load_mounted_settings(bool in_ignore_override, const String &in_override, const String &in_second_override) {
	const Error err = _load_settings_text_or_binary("res://project.orblit", "res://project.binary");
	if (err == OK) {
		_load_override_files(in_ignore_override, in_override, in_second_override);
	}
	return err;
}

Error ProjectSettings::_setup_from_main_pack(const String &in_main_pack, bool in_ignore_override) {
	const bool ok = _load_resource_pack(in_main_pack, false, 0, true);
	RETURN_VALUE_IF_MSG(!ok, ERR_CANT_OPEN, vformat("Cannot open resource pack '%s'.", in_main_pack));
	// The override file sits beside the pack.
	return _load_mounted_settings(in_ignore_override, in_main_pack.get_base_dir().path_join("override.cfg"));
}

// A game's pack is inside its executable, or in a ".opack" file named after it.
bool ProjectSettings::_mount_executable_pack(const String &in_exec_path) {
	if (_load_resource_pack(in_exec_path, false, 0, true)) {
		return true;
	}

	// Not every platform gives executables an extension, so the pack can be named
	// with or without it.
	const String filename = in_exec_path.get_file();
	const String names[2] = { filename.get_basename() + ".opack", filename + ".opack" };
	const String folders[] = {
#if defined(MACOS_ENABLED) || defined(APPLE_EMBEDDED_ENABLED)
		OS::get_singleton()->get_bundle_resource_dir(),
#endif
		in_exec_path.get_base_dir(),
		String(), // The working directory.
	};
	for (const String &folder : folders) {
		for (const String &name : names) {
			if (_load_resource_pack(folder.path_join(name), false, 0, true)) {
				return true;
			}
		}
	}
	return false;
}

// Finds the project and loads its settings. The first of these that applies wins:
// 1. The pack named by --main-pack. Failing to open it is an error.
// 2. The pack in the executable, or one named after it.
// 3. The resource folder the OS provides.
// 4. The resources of the app bundle, on Apple platforms.
// 5. The folder given by --path. With in_upwards, its parents too, so that a game
//    can be run from a subfolder.
Error ProjectSettings::_setup(const String &in_path, const String &in_main_pack, bool in_upwards, bool in_ignore_override) {
	// The OS answers with a folder only where resources live in a set place.
	const String resource_dir = OS::get_singleton()->get_resource_dir();
	if (!resource_dir.is_empty()) {
		resource_path = _without_end_slash(resource_dir.replace_char('\\', '/'));
	}

	if (!in_main_pack.is_empty()) {
		return _setup_from_main_pack(in_main_pack, in_ignore_override);
	}

	const String exec_path = OS::get_singleton()->get_executable_path();
	if (!exec_path.is_empty() && _mount_executable_pack(exec_path)) {
		return _load_mounted_settings(in_ignore_override, "res://override.cfg", exec_path.get_base_dir().path_join("override.cfg"));
	}

#ifdef ANDROID_ENABLED
	_load_resource_pack("res://assets.sparsepck", false, 0, true);
#endif

	if (!resource_dir.is_empty()) {
		return _load_mounted_settings(in_ignore_override, "res://override.cfg");
	}

#if defined(MACOS_ENABLED) || defined(APPLE_EMBEDDED_ENABLED)
	const Error bundled = _setup_from_bundle(in_ignore_override);
	if (bundled != ERR_SKIP) {
		return bundled;
	}
#endif

	return _setup_from_folder(in_path, in_upwards, in_ignore_override);
}

#if defined(MACOS_ENABLED) || defined(APPLE_EMBEDDED_ENABLED)
// Answers ERR_SKIP when the bundle holds no project, so that the search goes on.
Error ProjectSettings::_setup_from_bundle(bool in_ignore_override) {
	const String bundle = OS::get_singleton()->get_bundle_resource_dir();
	resource_path = _without_end_slash(bundle);
	if (bundle.is_empty()) {
		return ERR_SKIP;
	}
	Ref<DirAccess> d = DirAccess::create(DirAccess::ACCESS_FILESYSTEM);
	RETURN_VALUE_IF_MSG(d.is_null(), ERR_CANT_CREATE, vformat("Cannot create DirAccess for path '%s'.", resource_path));
	d->change_dir(resource_path);

	const Error err = _load_settings_text_or_binary(resource_path.path_join("project.orblit"), resource_path.path_join("project.binary"));
	// A caller that ignores overrides goes on to its own folder even when the bundle
	// has a project.
	if (err != OK || in_ignore_override) {
		return ERR_SKIP;
	}
	_load_override_files(false, resource_path.path_join("override.cfg"));
	return OK;
}
#endif

// Loads the project in in_path, or with in_upwards, in the nearest parent with one.
Error ProjectSettings::_setup_from_folder(const String &in_path, bool in_upwards, bool in_ignore_override) {
	Ref<DirAccess> d = DirAccess::create(DirAccess::ACCESS_FILESYSTEM);
	RETURN_VALUE_IF_MSG(d.is_null(), ERR_CANT_CREATE, vformat("Cannot create DirAccess for path '%s'.", in_path));
	d->change_dir(in_path);

	while (true) {
		const String folder = d->get_current_dir();
		// Set before loading, so that "res://" paths in the files resolve.
		resource_path = folder.replace_char('\\', '/');
		const Error err = _load_settings_text_or_binary(folder.path_join("project.orblit"), folder.path_join("project.binary"));
		if (err == OK) {
			_load_override_files(in_ignore_override, folder.path_join("override.cfg"));
			resource_path = _without_end_slash(resource_path);
			return OK;
		}
#ifdef OVERRIDE_PATH_ENABLED
		if (in_upwards) {
			d->change_dir("..");
			// The root is its own parent.
			if (d->get_current_dir() != folder) {
				continue;
			}
		}
#endif // OVERRIDE_PATH_ENABLED
		return err;
	}
}

// Read once here, as reading a setting for every compressed block would be slow.
static void _apply_compression_settings() {
	Compression::zstd_long_distance_matching = GET_PROJECT_SETTING("compression/formats/zstd/long_distance_matching");
	Compression::zstd_level = GET_PROJECT_SETTING("compression/formats/zstd/compression_level");
	Compression::zstd_window_log_size = GET_PROJECT_SETTING("compression/formats/zstd/window_log_size");
	Compression::zlib_level = GET_PROJECT_SETTING("compression/formats/zlib/compression_level");
	Compression::gzip_level = GET_PROJECT_SETTING("compression/formats/gzip/compression_level");
}

Error ProjectSettings::setup(const String &in_path, const String &in_main_pack, bool in_upwards, bool in_ignore_override) {
	const Error err = _setup(in_path, in_main_pack, in_upwards, in_ignore_override);
#ifdef OVERRIDE_ENABLED
	if (err == OK && !in_ignore_override && !bool(GET_PROJECT_SETTING("application/config/disable_project_settings_override"))) {
		const String named = GET_PROJECT_SETTING("application/config/project_settings_override");
		if (!named.is_empty()) {
			_load_settings_text(named);
		}
	}
#endif // OVERRIDE_ENABLED

	// The loaded project can change where its data folder is.
	const bool hidden = GET_PROJECT_SETTING("application/config/use_hidden_project_data_directory");
	project_data_dir_name = (hidden ? "." : "") + PROJECT_DATA_DIR_NAME_SUFFIX;

	_apply_compression_settings();
	load_scene_groups_cache();

	project_loaded = err == OK;
	return err;
}
