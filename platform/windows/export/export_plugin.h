/**************************************************************************/
/*  export_plugin.h                                                       */

#pragma once

#include "core/os/process_id.h"
#include "editor/export/editor_export_platform_pc.h"

// Optional environment variables for defining confidential information. If any
// of these is set, they will override the values set in the credentials file.
const String ENV_WIN_CODESIGN_ID_TYPE = "ORBLIT_WINDOWS_CODESIGN_IDENTITY_TYPE";
const String ENV_WIN_CODESIGN_ID = "ORBLIT_WINDOWS_CODESIGN_IDENTITY";
const String ENV_WIN_CODESIGN_PASS = "ORBLIT_WINDOWS_CODESIGN_PASSWORD";

class EditorExportPlatformWindows : public EditorExportPlatformPC {
	ORBLIT_CLASS(EditorExportPlatformWindows, EditorExportPlatformPC);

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

	Error _process_icon(const Ref<EditorExportPreset> &in_preset, const String &in_src_path, const String &in_dst_path);
	Error _add_data(const Ref<EditorExportPreset> &in_preset, const String &in_path, bool in_console_icon);
	Error _code_sign(const Ref<EditorExportPreset> &in_preset, const String &in_path);

	String _get_exe_arch(const String &in_path) const;

public:
	virtual Error export_project(const Ref<EditorExportPreset> &in_preset, bool in_debug, const String &in_path, BitField<EditorExportPlatform::DebugFlags> in_flags_arg = 0, bool in_notify = true) override;
	virtual Error modify_template(const Ref<EditorExportPreset> &in_preset, bool in_debug, const String &in_path, BitField<EditorExportPlatform::DebugFlags> in_flags_arg) override;
	virtual Error sign_shared_object(const Ref<EditorExportPreset> &in_preset, bool in_debug, const String &in_path) override;
	virtual List<String> get_binary_extensions(const Ref<EditorExportPreset> &in_preset) const override;
	virtual void get_export_options(List<ExportOption> *out_options) const override;
	virtual bool has_valid_export_configuration(const Ref<EditorExportPreset> &in_preset, String &out_error_arg, bool &out_missing_templates, bool in_debug = false) const override;
	virtual bool has_valid_project_configuration(const Ref<EditorExportPreset> &in_preset, String &out_error_arg) const override;
	virtual bool get_export_option_visibility(const EditorExportPreset *in_preset, const String &in_option) const override;
	virtual String get_export_option_warning(const EditorExportPreset *in_preset, const StringName &in_name_arg) const override;

	virtual String get_template_file_name(const String &in_target, const String &in_arch) const override;
	virtual Error fixup_debug_symbol_link(const String &in_path, const String &in_symbol_file) override;
	virtual Error fixup_embedded_pck(const String &in_path, int64_t in_embedded_start, int64_t in_embedded_size) override;

	virtual void get_platform_features(List<String> *out_features) const override;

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
