/**************************************************************************/
/*  export_plugin.h                                                       */

#pragma once

#include "core/os/process_id.h"
#include "editor/export/editor_export_platform_pc.h"
#include "scene/resources/image_texture.h"

class EditorExportPlatformLinuxBSD : public EditorExportPlatformPC {
	ORBLIT_CLASS(EditorExportPlatformLinuxBSD, EditorExportPlatformPC);

	HashMap<String, String> extensions;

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

	bool is_elf(const String &in_path) const;
	bool is_shebang(const String &in_path) const;

	Error _export_debug_script(const Ref<EditorExportPreset> &in_preset, const String &in_app_name, const String &in_pkg_name, const String &in_path);
	String _get_exe_arch(const String &in_path) const;

public:
	virtual void get_export_options(List<ExportOption> *out_options) const override;
	virtual List<String> get_binary_extensions(const Ref<EditorExportPreset> &in_preset) const override;
	virtual bool get_export_option_visibility(const EditorExportPreset *in_preset, const String &in_option) const override;
	virtual bool has_valid_export_configuration(const Ref<EditorExportPreset> &in_preset, String &out_error_arg, bool &out_missing_templates, bool in_debug = false) const override;
	virtual Error export_project(const Ref<EditorExportPreset> &in_preset, bool in_debug, const String &in_path, BitField<EditorExportPlatform::DebugFlags> in_flags_arg = 0, bool in_notify = true) override;
	virtual String get_template_file_name(const String &in_target, const String &in_arch) const override;
	virtual Error fixup_debug_symbol_link(const String &in_path, const String &in_symbol_file) override;
	virtual Error fixup_embedded_pck(const String &in_path, int64_t in_embedded_start, int64_t in_embedded_size) override;
	virtual bool is_executable(const String &in_path) const override;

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
