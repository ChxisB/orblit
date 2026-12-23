/**************************************************************************/
/*  macos_export_finish.cpp                                               */

// Packs the project into the bundle, signs it, wraps it in the chosen format
// and cleans up.

#include "export_plugin.h"
#include "macos_entitlements.h"
#include "macos_export_job.h"

#include "core/config/project_settings.h"
#include "core/io/zip_io.h"
#include "core/os/os.h"
#include "editor/editor_node.h"
#include "editor/export/editor_export.h"
#include "editor/file_system/editor_paths.h"

namespace {

[[nodiscard]] bool _macos_write_text(const String &in_path, const String &in_text) {
	const Ref<FileAccess> file = FileAccess::open(in_path, FileAccess::WRITE);
	if (file.is_null()) {
		return false;
	}
	file->store_string(in_text);
	return true;
}

MacOSEntitlements _macos_entitlements_of(const EditorExportPreset &in_preset, bool in_disable_library_validation) {
	MacOSEntitlements entitlements;
	for (const String &name : macos_entitlement_option_names()) {
		entitlements.values[name] = in_preset.get("codesign/entitlements/" + name);
	}
	entitlements.values["disable_library_validation"] = in_disable_library_validation;

	// An App Store app states whose it is.
	if (int(in_preset.get("export/distribution_type")) != 2) {
		return entitlements;
	}
	const String profile = in_preset.get_or_env("codesign/provisioning_profile", ENV_MAC_CODESIGN_PROFILE);
	const String team_id = in_preset.get("codesign/apple_team_id");
	if (!profile.is_empty() && !team_id.is_empty()) {
		entitlements.team_id = team_id;
		entitlements.bundle_identifier = in_preset.get("application/bundle_identifier");
	}
	return entitlements;
}

// Says what signing the project's libraries changes or cannot do. Ad-hoc signed
// apps load them only with library validation off.
void _macos_check_library_signing(EditorExportPlatform &r_platform, const MacOSExportJob &in_job, bool &r_disable_validation) {
	if (in_job.signing.ad_hoc && !r_disable_validation) {
		r_platform.add_message(EditorExportPlatform::EXPORT_MESSAGE_INFO, TTR("Entitlements Modified"), TTR("Ad-hoc signed applications require the 'Disable Library Validation' entitlement to load dynamic libraries."));
		r_disable_validation = true;
	}
	if (int(in_job.preset->get("codesign/codesign")) == 2) {
		r_platform.add_message(EditorExportPlatform::EXPORT_MESSAGE_ERROR, TTR("Code Signing"), TTR("'rcodesign' doesn't support signing applications with embedded dynamic libraries."));
	}
}

// An App Store app carries its profile inside the bundle.
void _macos_add_provisioning_profile(const MacOSExportJob &in_job, Error &r_err) {
	if (int(in_job.preset->get("export/distribution_type")) != 2) {
		return;
	}
	const String profile = in_job.preset->get_or_env("codesign/provisioning_profile", ENV_MAC_CODESIGN_PROFILE);
	if (!profile.is_empty()) {
		r_err = DirAccess::create(DirAccess::ACCESS_FILESYSTEM)->copy(profile, in_job.app_path + "/Contents/embedded.provisionprofile");
	}
}

void _macos_clean_up_export(const MacOSExportJob &in_job, const String &in_notary_path) {
	const String &entitlements = in_job.signing.entitlements_path;
	const String &helper_entitlements = in_job.signing.helper_entitlements_path;
	if (FileAccess::exists(entitlements)) {
		print_verbose("entitlements:\n" + FileAccess::get_file_as_string(entitlements));
	}
	const String custom_entitlements = in_job.preset->get("codesign/entitlements/custom_file");
	if (FileAccess::exists(helper_entitlements)) {
		print_verbose("helper entitlements:\n" + FileAccess::get_file_as_string(helper_entitlements));
		// Without a sandbox the helpers are signed with the custom file, which is the user's to keep.
		if (helper_entitlements != custom_entitlements) {
			DirAccess::remove_file_or_error(helper_entitlements);
		}
	}
	if (custom_entitlements.is_empty()) {
		in_job.dir->remove(entitlements);
	}

	if (in_job.format != "app") {
		// The bundle was built in a temporary folder.
		if (in_job.dir->change_dir(in_job.base_path) == OK) {
			in_job.dir->erase_contents_recursive();
			in_job.dir->change_dir("..");
			in_job.dir->remove(in_job.pkg_name);
		}
	} else if (in_notary_path != in_job.path && FileAccess::exists(in_notary_path)) {
		DirAccess::remove_file_or_error(in_notary_path);
	}
}

} // namespace

// Names the entitlements files that signing uses, and writes the ones the preset
// does not bring.
void EditorExportPlatformMacOS::_write_entitlements(MacOSExportJob &r_job, bool in_has_libraries, bool in_disable_library_validation, Error &r_err) {
	const bool sandbox = r_job.preset->get("codesign/entitlements/app_sandbox/enabled");
	String &path = r_job.signing.entitlements_path;
	String &helper_path = r_job.signing.helper_entitlements_path;
	path = r_job.preset->get("codesign/entitlements/custom_file");
	// Set before `path` may change: without a sandbox, helpers get the custom file.
	helper_path = sandbox ? EditorPaths::get_singleton()->get_temp_dir().path_join(r_job.pkg_name + "_helper.entitlements") : path;
	if (!r_job.signing.enabled || !path.is_empty()) {
		return;
	}

	path = EditorPaths::get_singleton()->get_temp_dir().path_join(r_job.pkg_name + ".entitlements");
	if (!_macos_write_text(path, macos_entitlements_xml(_macos_entitlements_of(**r_job.preset, in_disable_library_validation)))) {
		add_message(EXPORT_MESSAGE_ERROR, TTR("Code Signing"), TTR("Could not create entitlements file."));
		r_err = ERR_CANT_CREATE;
	}
	const bool has_code_to_inherit = !r_job.helpers.is_empty() || in_has_libraries;
	if (r_err == OK && sandbox && has_code_to_inherit && !_macos_write_text(helper_path, macos_helper_entitlements_xml())) {
		add_message(EXPORT_MESSAGE_ERROR, TTR("Code Signing"), TTR("Could not create helper entitlements file."));
		r_err = ERR_CANT_CREATE;
	}
}

void EditorExportPlatformMacOS::_add_helpers(const MacOSExportJob &in_job, Error &r_err) {
	if (r_err != OK || in_job.helpers.is_empty()) {
		return;
	}
	const Ref<DirAccess> source = DirAccess::create(DirAccess::ACCESS_FILESYSTEM);
	for (int i = 0; i < in_job.helpers.size(); i++) {
		const String helper = in_job.helpers[i];
		const String target = in_job.app_path + "/Contents/Helpers/" + helper.get_file();
		r_err = source->copy(helper, target);
		if (r_err != OK) {
			return;
		}
		if (in_job.signing.enabled) {
			_code_sign(in_job.preset, target, in_job.signing.helper_entitlements_path, true);
		}
		_make_executable(in_job, target, "Contents/Helpers/" + helper.get_file());
	}
}

Error EditorExportPlatformMacOS::_add_library(const MacOSExportJob &in_job, const Ref<DirAccess> &in_dir, const SharedObject &in_library) {
	const String from = ProjectSettings::get_singleton()->globalize_path(in_library.path);
	if (in_library.target.is_empty()) {
		return _copy_and_sign_files(in_job, in_dir, { from, in_job.app_path + "/Contents/Frameworks/" + from.get_file(), true });
	}
	const String folder = in_job.app_path.path_join(in_library.target);
	in_job.dir->make_dir_recursive(folder);
	return _copy_and_sign_files(in_job, in_dir, { from, folder.path_join(from.get_file()), false });
}

// The libraries the project loads, then the files that export plugins name.
void EditorExportPlatformMacOS::_add_libraries(const MacOSExportJob &in_job, const Vector<SharedObject> &in_libraries, Error &r_err) {
	if (r_err != OK) {
		return;
	}
	const Ref<DirAccess> source = DirAccess::create(DirAccess::ACCESS_FILESYSTEM);
	for (const SharedObject &library : in_libraries) {
		r_err = _add_library(in_job, source, library);
		if (r_err != OK) {
			return;
		}
	}
	for (const Ref<EditorExportPlugin> &plugin : EditorExport::get_singleton()->get_export_plugins()) {
		r_err = _export_macos_plugins_for(plugin, in_job, source);
		if (r_err != OK) {
			break;
		}
	}
}

// False when the user cancels.
bool EditorExportPlatformMacOS::_sign_bundle(const MacOSExportJob &in_job, EditorProgress &r_progress, Error &r_err) {
	if (r_err != OK || !in_job.signing.enabled) {
		return true;
	}
	_macos_add_provisioning_profile(in_job, r_err);
	if (r_progress.step(TTR("Code signing bundle"), 2)) {
		return false;
	}
	_code_sign(in_job.preset, in_job.app_path, in_job.signing.entitlements_path);
	return true;
}

void EditorExportPlatformMacOS::_zip_bundle(const MacOSExportJob &in_job, const String &in_zip_path, const String &in_folder) {
	if (FileAccess::exists(in_zip_path)) {
		OS::get_singleton()->move_to_trash(in_zip_path);
	}
	Ref<FileAccess> io_file;
	zlib_filefunc_def io = zipio_create_io(&io_file);
	zipFile zip = zipOpen2(in_zip_path.utf8().get_data(), APPEND_STATUS_CREATE, nullptr, &io);
	zip_folder_recursive(zip, in_job.base_path, in_folder, in_job.pkg_name);
	zipClose(zip, nullptr);
}

// False when the user cancels. An ad-hoc identity signs the app and not the
// image around it.
bool EditorExportPlatformMacOS::_package_dmg(const MacOSExportJob &in_job, EditorProgress &r_progress, Error &r_err) {
	if (r_progress.step(TTR("Making DMG"), 3)) {
		return false;
	}
	r_err = _create_dmg(in_job.path, in_job.pkg_name, in_job.base_path);
	if (r_err != OK || !in_job.signing.enabled || in_job.signing.ad_hoc) {
		return true;
	}
	if (r_progress.step(TTR("Code signing DMG"), 3)) {
		return false;
	}
	_code_sign(in_job.preset, in_job.path, in_job.signing.entitlements_path);
	return true;
}

// Wraps the bundle in the format asked for. False when the user cancels.
bool EditorExportPlatformMacOS::_package_bundle(const MacOSExportJob &in_job, EditorProgress &r_progress, String &r_notary_path, Error &r_err) {
	if (r_err != OK) {
		return true;
	}
	if (in_job.format == "dmg") {
		return _package_dmg(in_job, r_progress, r_err);
	}
	if (in_job.format == "pkg") {
		if (r_progress.step(TTR("Making PKG installer"), 3)) {
			return false;
		}
		r_err = _create_pkg(in_job.preset, in_job.path, in_job.app_path);
	} else if (in_job.format == "zip") {
		if (r_progress.step(TTR("Making ZIP"), 3)) {
			return false;
		}
		_zip_bundle(in_job, in_job.path, "");
	} else if (int(in_job.preset->get("notarization/notarization")) > 0) {
		// The notary service takes an archive, so a bare app is zipped for it.
		r_notary_path = EditorPaths::get_singleton()->get_temp_dir().path_join(in_job.pkg_name + ".zip");
		if (r_progress.step(TTR("Making ZIP"), 3)) {
			return false;
		}
		// The app is named by the export path, which need not match the project.
		_zip_bundle(in_job, r_notary_path, in_job.app_path.get_file());
	}
	return true;
}

// False when the user cancels.
bool EditorExportPlatformMacOS::_upload_for_notary(const MacOSExportJob &in_job, EditorProgress &r_progress, const String &in_path, Error &r_err) {
	if (r_err != OK || int(in_job.preset->get("notarization/notarization")) <= 0) {
		return true;
	}
	if (in_job.format == "pkg") {
		add_message(EXPORT_MESSAGE_INFO, TTR("Notarization"), TTR("Notarization requires the app to be archived first, select the DMG or ZIP export format instead."));
		return true;
	}
	if (r_progress.step(TTR("Sending archive for notarization"), 4)) {
		return false;
	}
	r_err = _notarize(in_job.preset, in_path);
	return true;
}

// A cancel leaves the files where they are. Any other failure still cleans up.
Error EditorExportPlatformMacOS::_finish_export(MacOSExportJob &r_job, EditorProgress &r_progress) {
	if (r_progress.step(TTR("Making PKG"), 1)) {
		return ERR_SKIP;
	}
	r_job.signing.enabled = int(r_job.preset->get("codesign/codesign")) > 0;
	r_job.signing.ad_hoc = _signs_ad_hoc(**r_job.preset);

	Vector<SharedObject> libraries;
	Error err = save_pack(r_job.preset, r_job.debug, r_job.app_path + "/Contents/Resources/" + r_job.pkg_name + ".opack", &libraries);

	bool disable_validation = r_job.preset->get("codesign/entitlements/disable_library_validation");
	if (!libraries.is_empty() && r_job.signing.enabled) {
		_macos_check_library_signing(*this, r_job, disable_validation);
	}
	_write_entitlements(r_job, !libraries.is_empty(), disable_validation, err);
	_add_helpers(r_job, err);
	_add_libraries(r_job, libraries, err);

	String notary_path = r_job.path;
	const bool canceled = !_sign_bundle(r_job, r_progress, err) ||
			!_package_bundle(r_job, r_progress, notary_path, err) ||
			!_upload_for_notary(r_job, r_progress, notary_path, err);
	if (canceled) {
		return ERR_SKIP;
	}
	_macos_clean_up_export(r_job, notary_path);
	return err;
}
