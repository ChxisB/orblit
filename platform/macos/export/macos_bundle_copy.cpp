/**************************************************************************/
/*  macos_bundle_copy.cpp                                                 */

// Places the project's own libraries, frameworks and plugins in the bundle.

#include "export_plugin.h"
#include "macos_arch.h"
#include "macos_bundle_plist.h"
#include "macos_export_job.h"

#include "core/config/project_settings.h"
#include "core/io/plist.h"
#include "editor/export/editor_export_plugin.h"
#include "editor/export/macho.h"

namespace {

// Goes into a folder and returns to the old one when the scope ends.
class MacOSDirChange final {
	Ref<DirAccess> dir;
	String previous;

public:
	MacOSDirChange(const Ref<DirAccess> &in_dir, const String &in_folder) :
			dir(in_dir),
			previous(in_dir->get_current_dir()) {
		dir->change_dir(in_folder);
	}

	~MacOSDirChange() {
		dir->change_dir(previous);
	}

	MacOSDirChange(const MacOSDirChange &) = delete;
	MacOSDirChange &operator=(const MacOSDirChange &) = delete;
};

// How one file or tree is copied into the bundle.
struct MacOSCopy {
	EditorExportPlatform &platform;
	Ref<DirAccess> source;
	String architecture;
	int chmod_flags = -1;
	bool copy_links = false;
};

// Keeps only the asked for architecture of a universal binary.
Error _macos_extract_slice(const MacOSCopy &in_copy, const String &in_from, const String &in_to) {
	const String &architecture = in_copy.architecture;
	LipO lip;
	lip.open_file(in_from);
	const int arch_idx = macos_find_arch_slice(lip, architecture);
	if (arch_idx == -1) {
		in_copy.platform.add_message(EditorExportPlatform::EXPORT_MESSAGE_ERROR, TTR("Export"), vformat(TTR("Could not find binary for architecture \"%s\" in universal binary \"%s\"."), architecture, in_from));
		return ERR_CANT_CREATE;
	}
	if (!lip.extract_arch(arch_idx, in_to)) {
		in_copy.platform.add_message(EditorExportPlatform::EXPORT_MESSAGE_ERROR, TTR("Export"), vformat(TTR("Could not open \"%s\"."), in_from));
		return ERR_CANT_CREATE;
	}
	print_verbose(vformat("Extracted binary for architecture \"%s\" from universal binary \"%s\" to \"%s\".", architecture, in_from, in_to));
	if (in_copy.chmod_flags != -1) {
		FileAccess::set_unix_permissions(in_to, in_copy.chmod_flags);
	}
	return OK;
}

// A thin binary for the wrong processor is reported and still copied.
Error _copy_and_validate_arch(const MacOSCopy &in_copy, const String &in_from, const String &in_to) {
	const bool one_arch = in_copy.architecture != "universal";
	if (one_arch && LipO::is_lipo(in_from)) {
		return _macos_extract_slice(in_copy, in_from, in_to);
	}
	if (one_arch && MachO::is_macho(in_from) && !macos_cputype_fits(MachO::get_cputype(in_from), in_copy.architecture)) {
		in_copy.platform.add_message(EditorExportPlatform::EXPORT_MESSAGE_ERROR, TTR("Export"), vformat(TTR("Mismatching binary \"%s\" architecture: found \"%s\", expected \"%s\""), in_from, MachO::arch_name(MachO::get_cputype(in_from)), in_copy.architecture));
	}
	return in_copy.source->copy(in_from, in_to, in_copy.chmod_flags);
}

// Copies the files and links of the current folder and lists its subfolders.
Error _macos_copy_entries(const MacOSCopy &in_copy, const Ref<DirAccess> &in_target_da, const String &in_to, List<String> &r_dirs) {
	const Ref<DirAccess> &in_dir_access = in_copy.source;

	in_dir_access->list_dir_begin();
	for (String n = in_dir_access->get_next(); !n.is_empty(); n = in_dir_access->get_next()) {
		if (n == "." || n == "..") {
			continue;
		}
		const String from = in_dir_access->get_current_dir().path_join(n);
		if (in_copy.copy_links && in_dir_access->is_link(from)) {
			Error err = in_target_da->create_link(in_dir_access->read_link(from), in_to + n);
			if (err) {
				PRINT_ERROR(vformat("Failed to copy symlink \"%s\".", n));
			}
		} else if (in_dir_access->current_is_dir()) {
			r_dirs.push_back(n);
		} else {
			if (!n.is_relative_path()) {
				in_dir_access->list_dir_end();
				RETURN_VALUE_AFTER_ERROR_MSG(ERR_BUG, vformat("BUG: \"%s\" is not a relative path.", n));
			}
			Error err = _copy_and_validate_arch(in_copy, from, in_to + n);
			if (err) {
				in_dir_access->list_dir_end();
				RETURN_VALUE_AFTER_ERROR_MSG(err, vformat("Failed to copy file \"%s\".", n));
			}
		}
	}
	in_dir_access->list_dir_end();
	return OK;
}

// `in_to` ends with a slash.
Error _copy_dir_and_validate_arch_impl(const MacOSCopy &in_copy, const Ref<DirAccess> &in_target_da, const String &in_to) {
	const Ref<DirAccess> &in_dir_access = in_copy.source;
	List<String> dirs;
	const Error listed = _macos_copy_entries(in_copy, in_target_da, in_to, dirs);
	if (listed != OK) {
		return listed;
	}

	for (const String &rel_path : dirs) {
		const String target_dir = in_to + rel_path;
		if (!in_target_da->dir_exists(target_dir)) {
			Error err = in_target_da->make_dir(target_dir);
			RETURN_VALUE_IF_MSG(err != OK, err, vformat("Cannot create directory '%s'.", target_dir));
		}

		Error err = in_dir_access->change_dir(rel_path);
		RETURN_VALUE_IF_MSG(err != OK, err, vformat("Cannot change current directory to '%s'.", rel_path));

		err = _copy_dir_and_validate_arch_impl(in_copy, in_target_da, target_dir + "/");
		if (err) {
			in_dir_access->change_dir("..");
			RETURN_VALUE_AFTER_ERROR_MSG(err, "Failed to copy recursively.");
		}
		err = in_dir_access->change_dir("..");
		RETURN_VALUE_IF_MSG(err != OK, err, "Failed to go back.");
	}

	return OK;
}

Error _copy_dir_and_validate_arch(const MacOSCopy &in_copy, const String &in_from, String in_to) {
	const Ref<DirAccess> &in_dir_access = in_copy.source;
	RETURN_VALUE_IF_MSG(!in_dir_access->dir_exists(in_from), ERR_FILE_NOT_FOUND, "Source directory doesn't exist.");

	const Ref<DirAccess> target_da = DirAccess::create_for_path(in_to);
	RETURN_VALUE_IF_MSG(target_da.is_null(), ERR_CANT_CREATE, vformat("Cannot create DirAccess for path '%s'.", in_to));

	if (!target_da->dir_exists(in_to)) {
		Error err = target_da->make_dir_recursive(in_to);
		RETURN_VALUE_IF_MSG(err != OK, err, vformat("Cannot create directory '%s'.", in_to));
	}

	if (!in_to.ends_with("/")) {
		in_to = in_to + "/";
	}

	const MacOSDirChange dir_change(in_dir_access, in_from);
	return _copy_dir_and_validate_arch_impl(in_copy, target_da, in_to);
}

// A framework without these keys is not loaded, so it gets a generated list.
bool _macos_has_framework_plist(const String &in_framework) {
	Ref<PList> plist;
	plist.instantiate();
	plist->load_file(in_framework.path_join("Resources").path_join("Info.plist"));

	const Ref<PListNode> root_node = plist->get_root();
	if (root_node.is_null()) {
		return false;
	}
	const Dictionary root = root_node->get_value();
	for (const char *key : { "CFBundleExecutable", "CFBundleIdentifier", "CFBundlePackageType", "CFBundleInfoDictionaryVersion", "CFBundleName", "CFBundleSupportedPlatforms" }) {
		if (!root.has(key)) {
			return false;
		}
	}
	return true;
}

Error _macos_write_framework_plist(const MacOSCopy &in_copy, const Ref<EditorExportPreset> &in_preset, const MacOSBundleFile &in_file) {
	const MacOSFrameworkPlist framework = {
		in_file.from.get_basename().get_file(),
		in_preset->get("application/bundle_identifier"),
		in_copy.architecture,
		in_preset->get("application/min_macos_version_arm64"),
		in_preset->get("application/min_macos_version_x86_64"),
	};
	const String resources = in_file.to.path_join("Resources");
	const Error err = in_copy.source->make_dir_recursive(resources);
	const Ref<FileAccess> f = FileAccess::open(resources.path_join("Info.plist"), FileAccess::WRITE);
	if (f.is_valid()) {
		f->store_string(macos_framework_info_plist(framework));
	}
	return err;
}

Error _macos_copy_framework(const MacOSCopy &in_copy, const Ref<EditorExportPreset> &in_preset, const MacOSBundleFile &in_file) {
#ifndef UNIX_ENABLED
	in_copy.platform.add_message(EditorExportPlatform::EXPORT_MESSAGE_INFO, TTR("Export"), vformat(TTR("Relative symlinks are not supported, exported \"%s\" might be broken!"), in_file.from.get_file()));
#endif
	print_verbose("export framework: " + in_file.from + " -> " + in_file.to);

	const bool has_plist = _macos_has_framework_plist(in_file.from);
	Error err = in_copy.source->make_dir_recursive(in_file.to);
	if (err == OK) {
		err = _copy_dir_and_validate_arch(in_copy, in_file.from, in_file.to);
	}
	if (err == OK && !has_plist) {
		in_copy.platform.add_message(EditorExportPlatform::EXPORT_MESSAGE_WARNING, TTR("Export"), vformat(TTR("\"%s\": Info.plist missing or invalid, new Info.plist generated."), in_file.from.get_file()));
		err = _macos_write_framework_plist(in_copy, in_preset, in_file);
	}
	return err;
}

} // namespace

// Signs what was just copied and marks it executable when it is a program.
void EditorExportPlatformMacOS::_sign_copied(const MacOSExportJob &in_job, const Ref<DirAccess> &in_dir, const MacOSBundleFile &in_file) {
	const String &helper_ent_path = in_job.signing.helper_entitlements_path;
	if (in_dir->dir_exists(in_file.from) && in_file.from.get_extension().is_empty()) {
		// A plain folder is searched for the libraries inside it.
		_code_sign_directory(in_job.preset, in_file.to, helper_ent_path, in_file.should_error_on_non_code);
		return;
	}
	if (macos_is_signable_extension(in_file.to.get_extension())) {
		_code_sign_library(in_job.preset, in_file.to, helper_ent_path);
	}
	if (in_dir->file_exists(in_file.to) && is_executable(in_file.to)) {
		FileAccess::set_unix_permissions(in_file.to, 0755);
	}
}

Error EditorExportPlatformMacOS::_copy_and_sign_files(const MacOSExportJob &in_job, const Ref<DirAccess> &in_dir, const MacOSBundleFile &in_file) {
	const MacOSCopy copy = { *this, in_dir, in_job.architecture, -1, true };
	Error err = OK;
	if (in_dir->dir_exists(in_file.from)) {
		err = _macos_copy_framework(copy, in_job.preset, in_file);
	} else {
		print_verbose("export dylib: " + in_file.from + " -> " + in_file.to);
		err = _copy_and_validate_arch(copy, in_file.from, in_file.to);
	}
	if (err == OK && in_job.signing.enabled) {
		_sign_copied(in_job, in_dir, in_file);
	}
	return err;
}

Error EditorExportPlatformMacOS::_export_macos_plugins_for(const Ref<EditorExportPlugin> &in_plugin, const MacOSExportJob &in_job, const Ref<DirAccess> &in_dir) {
	for (const String &plugin_file : in_plugin->get_macos_plugin_files()) {
		const String src_path = ProjectSettings::get_singleton()->globalize_path(plugin_file);
		const Error err = _copy_and_sign_files(in_job, in_dir, { src_path, in_job.app_path + "/Contents/PlugIns/" + src_path.get_file(), false });
		if (err != OK) {
			return err;
		}
	}
	return OK;
}
