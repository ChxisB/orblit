/**************************************************************************/
/*  export_plugin.h                                                       */

#pragma once

#include "macos_export_job.h"

#include "core/os/process_id.h"
#include "editor/export/editor_export_platform.h"
#include "scene/resources/image_texture.h"

class MacOSZipReader;

// Secrets can come from the environment instead of the export files. A variable
// that is set wins over the preset.
inline constexpr const char *ENV_MAC_CODESIGN_CERT_FILE = "ORBLIT_MACOS_CODESIGN_CERTIFICATE_FILE";
inline constexpr const char *ENV_MAC_CODESIGN_CERT_PASS = "ORBLIT_MACOS_CODESIGN_CERTIFICATE_PASSWORD";
inline constexpr const char *ENV_MAC_CODESIGN_PROFILE = "ORBLIT_MACOS_CODESIGN_PROVISIONING_PROFILE";
inline constexpr const char *ENV_MAC_NOTARIZATION_UUID = "ORBLIT_MACOS_NOTARIZATION_API_UUID";
inline constexpr const char *ENV_MAC_NOTARIZATION_KEY = "ORBLIT_MACOS_NOTARIZATION_API_KEY";
inline constexpr const char *ENV_MAC_NOTARIZATION_KEY_ID = "ORBLIT_MACOS_NOTARIZATION_API_KEY_ID";
inline constexpr const char *ENV_MAC_NOTARIZATION_APPLE_ID = "ORBLIT_MACOS_NOTARIZATION_APPLE_ID_NAME";
inline constexpr const char *ENV_MAC_NOTARIZATION_APPLE_PASS = "ORBLIT_MACOS_NOTARIZATION_APPLE_ID_PASSWORD";

// Exports a project as a macOS app, on its own or inside a zip, disk image or
// installer.
class EditorExportPlatformMacOS : public EditorExportPlatform {
	ORBLIT_CLASS(EditorExportPlatformMacOS, EditorExportPlatform);

public:
	String get_name() const override { return "macOS"; }
	String get_os_name() const override { return "macOS"; }
	Ref<Texture2D> get_logo() const override { return logo; }
	// Loads the icons the editor shows.
	void initialize() override;

	// What an export can be. (export_plugin.cpp, macos_packaging.cpp)
	List<String> get_binary_extensions(const Ref<EditorExportPreset> &in_preset) const override;
	bool is_executable(const String &in_path) const override;
	void get_platform_features(List<String> *out_features) const override {
		for (const char *feature : { "pc", "s3tc", "macos" }) {
			out_features->push_back(feature);
		}
	}
	// No feature outranks another here.
	void resolve_platform_feature_priorities(const Ref<EditorExportPreset> &in_preset, HashSet<String> &in_features) override {}

	bool has_valid_export_configuration(const Ref<EditorExportPreset> &in_preset, String &out_error_arg, bool &out_missing_templates, bool in_debug = false) const override;
	bool has_valid_project_configuration(const Ref<EditorExportPreset> &in_preset, String &out_error_arg) const override;
	Error export_project(const Ref<EditorExportPreset> &in_preset, bool in_debug, const String &in_path, BitField<EditorExportPlatform::DebugFlags> in_flags_arg = 0, bool in_notify = true) override;

	// The run menu, for running on another Mac. (macos_remote_run.cpp)
	Ref<Texture2D> get_run_icon() const override { return run_icon; }
	bool poll_export() override;
	int get_options_count() const override { return menu_options; }
	Ref<Texture2D> get_option_icon(int in_index) const override {
		return in_index == 1 ? Ref<Texture2D>(stop_icon) : EditorExportPlatform::get_option_icon(in_index);
	}
	String get_option_label(int in_index) const override {
		return in_index == 0 ? TTR("Run on remote macOS system") : TTR("Stop and uninstall");
	}
	String get_option_tooltip(int in_index) const override {
		return in_index == 0 ? TTR("Run exported project on remote macOS system") : TTR("Stop and uninstall running project from the remote system");
	}
	Error run(const Ref<EditorExportPreset> &in_preset, int in_device, BitField<EditorExportPlatform::DebugFlags> in_flags) override;
	void cleanup() override;

protected:
	void get_preset_features(const Ref<EditorExportPreset> &in_preset, List<String> *out_features) const override;
	void get_export_options(List<ExportOption> *out_options) const override;
	bool get_export_option_visibility(const EditorExportPreset *in_preset, const String &in_option) const override;
	String get_export_option_warning(const EditorExportPreset *in_preset, const StringName &in_name_arg) const override;

private:
	// The command that stops a remote run and removes its files.
	struct SSHCleanupCommand {
		String host;
		String port;
		Vector<String> ssh_args;
		String cmd_args;
	};

	Ref<ImageTexture> logo;
	Ref<ImageTexture> run_icon;
	Ref<ImageTexture> stop_icon;

	ProcessID ssh_pid = 0;
	Vector<SSHCleanupCommand> cleanup_commands;
	int menu_options = 0;

	// The export, step by step. (export_plugin.cpp, macos_export_setup.cpp)
	Error _build_bundle(MacOSExportJob &r_job, EditorProgress &r_progress);
	Error _find_template(MacOSExportJob &r_job);
	Error _plan_export(MacOSExportJob &r_job);
	Error _prepare_bundle(MacOSExportJob &r_job);

	// Filling the bundle from the template. (macos_template_unpack.cpp)
	void _unpack_template(const MacOSExportJob &in_job, MacOSZipReader &r_zip, Error &r_err);
	void _unpack_file(MacOSUnpack &r_unpack, MacOSTemplateFile &r_file, Error &r_err);
	void _replace_icon(const Ref<EditorExportPreset> &in_preset, Vector<uint8_t> &r_data, Error &r_err) const;
	void _fill_placeholders(const MacOSExportJob &in_job, const String &in_file, Vector<uint8_t> &r_data);
	void _place_file(MacOSUnpack &r_unpack, MacOSTemplateFile &r_file, Error &r_err);
	Error _place_link(const MacOSExportJob &in_job, const String &in_file, const Vector<uint8_t> &in_data);
	void _write_binary_slice(const MacOSExportJob &in_job, const MacOSTemplateFile &in_file, Error &r_err);
	void _write_file(const MacOSExportJob &in_job, const MacOSTemplateFile &in_file, Error &r_err);
	void _join_universal_binaries(const MacOSUnpack &in_unpack, Error &r_err);
	void _make_executable(const MacOSExportJob &in_job, const String &in_path, const String &in_shown_name);

	// Finishing the bundle and wrapping it. (macos_export_finish.cpp)
	Error _finish_export(MacOSExportJob &r_job, EditorProgress &r_progress);
	void _write_entitlements(MacOSExportJob &r_job, bool in_has_libraries, bool in_disable_library_validation, Error &r_err);
	void _add_helpers(const MacOSExportJob &in_job, Error &r_err);
	void _add_libraries(const MacOSExportJob &in_job, const Vector<SharedObject> &in_libraries, Error &r_err);
	Error _add_library(const MacOSExportJob &in_job, const Ref<DirAccess> &in_dir, const SharedObject &in_library);
	bool _sign_bundle(const MacOSExportJob &in_job, EditorProgress &r_progress, Error &r_err);
	bool _package_bundle(const MacOSExportJob &in_job, EditorProgress &r_progress, String &r_notary_path, Error &r_err);
	bool _package_dmg(const MacOSExportJob &in_job, EditorProgress &r_progress, Error &r_err);
	void _zip_bundle(const MacOSExportJob &in_job, const String &in_zip_path, const String &in_folder);
	bool _upload_for_notary(const MacOSExportJob &in_job, EditorProgress &r_progress, const String &in_path, Error &r_err);

	// Frameworks, libraries and plugin files. (macos_bundle_copy.cpp)
	void _sign_copied(const MacOSExportJob &in_job, const Ref<DirAccess> &in_dir, const MacOSBundleFile &in_file);
	Error _copy_and_sign_files(const MacOSExportJob &in_job, const Ref<DirAccess> &in_dir, const MacOSBundleFile &in_file);
	Error _export_macos_plugins_for(const Ref<EditorExportPlugin> &in_plugin, const MacOSExportJob &in_job, const Ref<DirAccess> &in_dir);

	// Containers and the console script. (macos_packaging.cpp)
	Error _create_pkg(const Ref<EditorExportPreset> &in_preset, const String &in_pkg_path, const String &in_app_path);
	Error _create_dmg(const String &in_dmg_path, const String &in_pkg_name, const String &in_app_path);
	Error _export_debug_script(const Ref<EditorExportPreset> &in_preset, const String &in_app_name, const String &in_pkg_name, const String &in_path);
	void _add_console_wrapper(const MacOSExportJob &in_job, Error &r_err);
	bool is_shebang(const String &in_path) const;

	// Signing and notarization. (macos_signing.cpp)
	static bool _signs_ad_hoc(const EditorExportPreset &in_preset);
	void _code_sign(const Ref<EditorExportPreset> &in_preset, const String &in_path, const String &in_ent_path, bool in_set_id = false);
	void _code_sign_library(const Ref<EditorExportPreset> &in_preset, const String &in_path, const String &in_helper_ent_path);
	void _code_sign_directory(const Ref<EditorExportPreset> &in_preset, const String &in_path, const String &in_helper_ent_path, bool in_should_error = true);
	Error _notarize(const Ref<EditorExportPreset> &in_preset, const String &in_path);

	bool is_package_name_valid(const String &in_package, String *out_error_arg = nullptr) const;

	// Running on another Mac over SSH. (macos_remote_run.cpp)
	static MacOSRemote _remote_of(const Ref<EditorExportPreset> &in_preset);
	Error _start_remote(const Ref<EditorExportPreset> &in_preset, const String &in_base_path, BitField<EditorExportPlatform::DebugFlags> in_flags, EditorProgress &r_progress);
	Error _upload_script(const MacOSRemote &in_remote, const String &in_script, const String &in_remote_dir) const;
};
