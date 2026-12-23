/**************************************************************************/
/*  export_plugin.h                                                       */

#pragma once

#include "core/io/dir_access.h"
#include "core/io/image.h"
#include "core/os/process_id.h"
#include "editor/export/editor_export_platform.h"
#include "scene/resources/image_texture.h"

#include <sys/stat.h>

// Optional environment variables for defining confidential information. If any
// of these is set, they will override the values set in the credentials file.
const String ENV_MAC_CODESIGN_CERT_FILE = "ORBLIT_MACOS_CODESIGN_CERTIFICATE_FILE";
const String ENV_MAC_CODESIGN_CERT_PASS = "ORBLIT_MACOS_CODESIGN_CERTIFICATE_PASSWORD";
const String ENV_MAC_CODESIGN_PROFILE = "ORBLIT_MACOS_CODESIGN_PROVISIONING_PROFILE";
const String ENV_MAC_NOTARIZATION_UUID = "ORBLIT_MACOS_NOTARIZATION_API_UUID";
const String ENV_MAC_NOTARIZATION_KEY = "ORBLIT_MACOS_NOTARIZATION_API_KEY";
const String ENV_MAC_NOTARIZATION_KEY_ID = "ORBLIT_MACOS_NOTARIZATION_API_KEY_ID";
const String ENV_MAC_NOTARIZATION_APPLE_ID = "ORBLIT_MACOS_NOTARIZATION_APPLE_ID_NAME";
const String ENV_MAC_NOTARIZATION_APPLE_PASS = "ORBLIT_MACOS_NOTARIZATION_APPLE_ID_PASSWORD";

class EditorExportPlatformMacOS : public EditorExportPlatform {
	ORBLIT_CLASS(EditorExportPlatformMacOS, EditorExportPlatform);

	int version_code = 0;

	Ref<ImageTexture> logo;

	struct SSHCleanupCommand {
		String host;
		String port;
		Vector<String> ssh_args;
		String cmd_args;
		bool wait = false;

		SSHCleanupCommand() {}
		SSHCleanupCommand(const String &in_host, const String &in_port_arg, const Vector<String> &in_ssh_arg, const String &in_cmd_args, bool in_wait = false) {
			host = in_host;
			port = in_port_arg;
			ssh_args = in_ssh_arg;
			cmd_args = in_cmd_args;
			wait = in_wait;
		}
	};

	Ref<ImageTexture> run_icon;
	Ref<ImageTexture> stop_icon;

	Vector<SSHCleanupCommand> cleanup_commands;
	ProcessID ssh_pid = 0;
	int menu_options = 0;

	void _fix_privacy_manifest(const Ref<EditorExportPreset> &in_preset, Vector<uint8_t> &plist);
	void _fix_plist(const Ref<EditorExportPreset> &in_preset, Vector<uint8_t> &plist, const String &in_binary, bool in_lg_icon_exported, const String &in_lg_icon);
	void _make_icon(const Ref<EditorExportPreset> &in_preset, const Ref<Image> &in_icon, Vector<uint8_t> &in_data_arg);

	Error _unzip_debugsymbols(Ref<DirAccess> &in_da, const String &in_path, const String &in_zip_path, const String &in_app_name, bool in_debug);
	Error _copy_debugsymbols_recursively(Ref<DirAccess> &in_da, const String &in_path, const String &in_src_path, const String &in_app_name, bool in_debug);
	bool _copy_debugsymbols(Ref<DirAccess> &in_da, const String &in_path, const String &in_symbols_path, const String &in_app_name, bool in_debug, Error &out_err);

	Error _export_liquid_glass_icon(const Ref<EditorExportPreset> &in_preset, const String &in_app_path, const String &in_icon_path);
	Error _notarize(const Ref<EditorExportPreset> &in_preset, const String &in_path);
	Error _copy_dir_and_validate_arch(const Ref<EditorExportPreset> &in_preset, const Ref<DirAccess> &in_dir_access, const String &in_from, String in_to, int in_chmod_flags, bool in_copy_links);
	Error _copy_dir_and_validate_arch_impl(const Ref<EditorExportPreset> &in_preset, const Ref<DirAccess> &in_dir_access, Ref<DirAccess> &in_target_da, const String &in_to, int in_chmod_flags, bool in_copy_links);
	Error _copy_and_validate_arch(const Ref<EditorExportPreset> &in_preset, const Ref<DirAccess> &in_dir_access, const String &in_from, const String &in_to, int in_chmod_flags = -1);
	void _code_sign(const Ref<EditorExportPreset> &in_preset, const String &in_path, const String &in_ent_path, bool in_warn = true, bool in_set_id = false);
	void _code_sign_directory(const Ref<EditorExportPreset> &in_preset, const String &in_path, const String &in_ent_path, const String &in_helper_ent_path, bool in_should_error_on_non_code = true);
	Error _copy_and_sign_files(Ref<DirAccess> &dir_access, const String &in_src_path, const String &in_in_app_path,
			bool in_sign_enabled, const Ref<EditorExportPreset> &in_preset, const String &in_ent_path, const String &in_helper_ent_path,
			bool in_should_error_on_non_code_sign, bool in_sandbox);
	Error _export_macos_plugins_for(Ref<EditorExportPlugin> in_editor_export_plugin, const String &in_app_path_name,
			Ref<DirAccess> &dir_access, bool in_sign_enabled, const Ref<EditorExportPreset> &in_preset,
			const String &in_ent_path, const String &in_helper_ent_path, bool in_sandbox);
	Error _create_dmg(const String &in_dmg_path, const String &in_pkg_name, const String &in_app_path_name);
	Error _create_pkg(const Ref<EditorExportPreset> &in_preset, const String &in_pkg_path, const String &in_app_path_name);
	Error _export_debug_script(const Ref<EditorExportPreset> &in_preset, const String &in_app_name, const String &in_pkg_name, const String &in_path);

	bool use_codesign() const { return true; }

	bool is_package_name_valid(const String &in_package, String *out_error_arg = nullptr) const {
		String pname = in_package;

		if (pname.length() == 0) {
			if (out_error_arg) {
				*out_error_arg = TTR("Identifier is missing.");
			}
			return false;
		}

		for (int i = 0; i < pname.length(); i++) {
			char32_t c = pname[i];
			if (!(is_ascii_alphanumeric_char(c) || c == '-' || c == '.')) {
				if (out_error_arg) {
					*out_error_arg = vformat(TTR("The character '%s' is not allowed in Identifier."), String::chr(c));
				}
				return false;
			}
		}

		return true;
	}
	bool is_shebang(const String &in_path) const;

protected:
	virtual void get_preset_features(const Ref<EditorExportPreset> &in_preset, List<String> *out_features) const override;
	virtual void get_export_options(List<ExportOption> *out_options) const override;
	virtual bool get_export_option_visibility(const EditorExportPreset *in_preset, const String &in_option) const override;
	virtual String get_export_option_warning(const EditorExportPreset *in_preset, const StringName &in_name_arg) const override;

public:
	virtual String get_name() const override {
		return "macOS";
	}
	virtual String get_os_name() const override {
		return "macOS";
	}
	virtual Ref<Texture2D> get_logo() const override {
		return logo;
	}

	virtual bool is_executable(const String &in_path) const override;
	virtual List<String> get_binary_extensions(const Ref<EditorExportPreset> &in_preset) const override;
	virtual Error export_project(const Ref<EditorExportPreset> &in_preset, bool in_debug, const String &in_path, BitField<EditorExportPlatform::DebugFlags> in_flags_arg = 0, bool in_notify = true) override;

	virtual bool has_valid_export_configuration(const Ref<EditorExportPreset> &in_preset, String &out_error_arg, bool &out_missing_templates, bool in_debug = false) const override;
	virtual bool has_valid_project_configuration(const Ref<EditorExportPreset> &in_preset, String &out_error_arg) const override;

	virtual void get_platform_features(List<String> *out_features) const override {
		out_features->push_back("pc");
		out_features->push_back("s3tc");
		out_features->push_back("macos");
	}

	virtual void resolve_platform_feature_priorities(const Ref<EditorExportPreset> &in_preset, HashSet<String> &in_features) override {
	}

	virtual Ref<Texture2D> get_run_icon() const override;
	virtual bool poll_export() override;
	virtual Ref<Texture2D> get_option_icon(int in_index) const override;
	virtual int get_options_count() const override;
	virtual String get_option_label(int in_index) const override;
	virtual String get_option_tooltip(int in_index) const override;
	virtual Error run(const Ref<EditorExportPreset> &in_preset, int in_device_arg, BitField<EditorExportPlatform::DebugFlags> in_debug_flags) override;
	virtual void cleanup() override;

	virtual void initialize() override;
};
