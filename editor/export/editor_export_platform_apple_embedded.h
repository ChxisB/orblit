/**************************************************************************/
/*  editor_export_platform_apple_embedded.h                               */

#pragma once

#include "core/config/project_settings.h"
#include "core/containers/safe_refcount.h"
#include "core/io/dir_access.h"
#include "editor/export/apple_embedded_devices.h"
#include "editor/export/apple_embedded_signing.h"
#include "editor/export/apple_embedded_types.h"
#include "editor/export/editor_export_platform.h"
#include "editor/export/plugin_config_apple_embedded.h"
#include "scene/resources/image_texture.h"

#ifdef MACOS_ENABLED
#include <functional>
#endif

struct EditorProgress;

// Exports a project as an Xcode project for one of Apple's embedded platforms.
// On macOS it also builds it and runs it on a connected device. Subclasses name
// the platform.
class EditorExportPlatformAppleEmbedded : public EditorExportPlatform {
	ORBLIT_CLASS(EditorExportPlatformAppleEmbedded, EditorExportPlatform);

protected:
	// The names subclasses use for the data an export passes around.
	using AppleEmbeddedConfigData = AppleProjectConfig;
	using CodeSigningDetails = AppleCodeSigning;
	using IconInfo = AppleIcon;
	using UsageDescription = AppleUsageText;

private:
	// The state one export carries from stage to stage.
	struct AppleExport;

	// Where an export puts the files it adds, and the list it names them in.
	struct AppleAssetSink {
		const Ref<EditorExportPreset> &preset;
		const String &out_dir;
		Vector<AppleExportedAsset> &assets;
	};

	Ref<ImageTexture> logo;
	Ref<ImageTexture> run_icon;

	// The poll thread fills these and the editor reads them.
	mutable SafeFlag plugins_changed;
	SafeFlag devices_changed;
	Vector<AppleDevice> devices;
	Mutex device_lock;
	Mutex plugins_lock;
	mutable Vector<PluginConfigAppleEmbedded> plugins;

#ifdef MACOS_ENABLED
	Thread check_for_changes_thread;
	SafeFlag quit_request;
	SafeFlag has_runnable_preset;

	struct AppleLaunch {
		const Ref<EditorExportPreset> &preset;
		const AppleDevice &device;
		const String &app_path;
		const Vector<String> &arguments;
	};

	static bool _check_xcode_install();
	static void _check_for_changes_poll_thread(void *ud);
	void _update_preset_status();
	void _refresh_plugin_list();
	void _refresh_device_list(const String &in_device_types);
	Error _launch_with_ios_deploy(const AppleLaunch &in_launch, EditorProgress &r_progress);
	Error _launch_with_devicectl(const AppleLaunch &in_launch, EditorProgress &r_progress);

	int _run_xcodebuild(const List<String> &in_arguments, const char *in_success_mark, bool &out_succeeded);
	Error _build_with_xcode(const AppleExport &in_export, EditorProgress &r_progress);
	Error _export_ipa(const AppleExport &in_export, const String &in_archive_path, EditorProgress &r_progress);

protected:
	void _start_remote_device_poller_thread();
	// Waits for the thread, so a subclass can be destroyed after it.
	void _stop_remote_device_poller_thread();

	int _execute(const String &in_path, const List<String> &in_arguments, std::function<void(const String &)> in_on_data);

private:
#endif

	// What enabled plugins and export plugins add to the project.
	Error _export_apple_embedded_plugins(const AppleAssetSink &in_sink, AppleProjectConfig &r_config, const Vector<String> &in_module_libs, bool in_debug);

	// Frameworks, libraries and resources that go next to the project.
	Error _copy_asset(const AppleAssetSink &in_sink, const String &in_asset, AppleAssetRole in_role, const String *in_file_name);
	Error _export_additional_assets(const AppleAssetSink &in_sink, const Vector<String> &in_assets, AppleAssetRole in_role);
	Error _export_additional_assets(const AppleAssetSink &in_sink, const Vector<SharedObject> &in_libraries);
	void _add_assets_to_project(const String &in_out_dir, Vector<uint8_t> &r_project_data, const Vector<AppleExportedAsset> &in_assets);
	void _check_xcframework_content(const String &in_path, int &out_total_libs, int &out_static_libs, int &out_dylibs, int &out_frameworks) const;
	Error _convert_to_framework(const String &in_source, const String &in_destination, const String &in_id_arg) const;
	Error _convert_xcframework(const String &in_source, const String &in_destination, const String &in_id_arg) const;
	Error _convert_xcframework_library(const Dictionary &in_library, const String &in_source, const String &in_destination, const String &in_id_arg) const;

	Error _write_icon(const Ref<EditorExportPreset> &in_preset, const AppleIcon &in_icon, const AppleIconSource &in_source, const String &in_target);

	// The stages of one export, in the order they run.
	Error _export_project_helper(const Ref<EditorExportPreset> &in_preset, bool in_debug, const String &in_path, BitField<EditorExportPlatform::DebugFlags> in_flags_arg, bool in_notify, bool in_oneclick);
	Error _find_project_template(AppleExport &r_export);
	Error _clear_previous_export(const AppleExport &in_export);
	void _configure_project(AppleExport &r_export);
	Error _unpack_template(AppleExport &r_export);
	Error _unpack_template_entry(AppleExport &r_export, const String &in_name, Vector<uint8_t> in_data);
	Error _write_template_file(DirAccess &in_dir, const String &in_path, const Vector<uint8_t> &in_data);
	Error _write_project(AppleExport &r_export);
	void _write_info_plist_strings(const AppleExport &in_export);
	Error _copy_static_libs(const AppleExport &in_export);
	Error _write_icon_set(const AppleExport &in_export);
	Error _write_launch_screen(const AppleExport &in_export);
	Error _write_project_file(AppleExport &r_export);

	void _fix_config_file(const Ref<EditorExportPreset> &in_preset, Vector<uint8_t> &r_file, const AppleEmbeddedConfigData &in_config, bool in_debug);

	Vector<String> _get_preset_architectures(const Ref<EditorExportPreset> &in_preset) const;
	bool is_package_name_valid(const String &in_package, String *out_error_arg = nullptr) const;

	// Cleared only when it is reported, so a change arriving in between is kept.
	static bool _take_flag(SafeFlag &r_flag) {
		const bool was_set = r_flag.is_set();
		if (was_set) {
			r_flag.clear();
		}
		return was_set;
	}

protected:
	virtual String _process_config_file_line(const Ref<EditorExportPreset> &in_preset, const String &in_line, const AppleEmbeddedConfigData &in_config, bool in_debug, const CodeSigningDetails &in_code_signing);

	String launch_screen_image_file_name;

	void _blend_and_rotate(Ref<Image> &in_dst, Ref<Image> &in_src, bool in_rot);

	virtual Error _export_loading_screen_file(const Ref<EditorExportPreset> &in_preset, const String &in_dest_dir) { return OK; }
	virtual Error _export_icons(const Ref<EditorExportPreset> &in_preset, const String &in_iconset_dir);

	// The folder under Images.xcassets. visionOS has layered icons elsewhere.
	virtual String _get_iconset_dir_name() const { return "AppIcon.appiconset"; }

	// Names the folder in the project that holds the platform's plugins.
	virtual String get_platform_name() const = 0;
	// The SDK that Xcode builds with, such as "iphoneos".
	virtual String get_sdk_name() const = 0;
	// The device kinds that devicectl has to list for this platform.
	virtual const Vector<String> get_device_types() const = 0;
	// The oldest OS version written into framework plists.
	virtual String get_minimum_deployment_target() const = 0;

	virtual void get_preset_features(const Ref<EditorExportPreset> &in_preset, List<String> *out_features) const override;
	virtual void get_export_options(List<ExportOption> *out_options) const override;
	virtual bool get_export_option_visibility(const EditorExportPreset *in_preset, const String &in_option) const override;
	virtual String get_export_option_warning(const EditorExportPreset *in_preset, const StringName &in_name_arg) const override;

	virtual Vector<IconInfo> get_icon_infos() const = 0;

	virtual void get_usage_descriptions(List<UsageDescription> *out_descriptions) const;
	virtual void get_required_device_capabilities(const Ref<EditorExportPreset> &in_preset, Vector<String> &out_capabilities) const;

	void _notification(int in_what);

	virtual void get_platform_features(List<String> *out_features) const override {
		out_features->push_back("mobile");
		out_features->push_back("apple_embedded");
	}

	void _initialize(const char *in_platform_logo_svg, const char *in_run_icon_svg);

public:
	// The platform's images in the export dialog and on the run button.
	virtual Ref<Texture2D> get_logo() const override { return logo; }
	virtual Ref<Texture2D> get_run_icon() const override { return run_icon; }

	// The run button's menu lists one option for each connected device.
	virtual int get_options_count() const override;
	virtual String get_options_tooltip() const override;
	virtual Ref<Texture2D> get_option_icon(int in_index) const override;
	virtual String get_option_label(int in_index) const override;
	virtual String get_option_tooltip(int in_index) const override;
	virtual Error run(const Ref<EditorExportPreset> &in_preset, int in_device_arg, BitField<EditorExportPlatform::DebugFlags> in_debug_flags) override;

	virtual bool poll_export() override { return _take_flag(devices_changed); }
	virtual bool should_update_export_options() override { return _take_flag(plugins_changed); }

	virtual List<String> get_binary_extensions(const Ref<EditorExportPreset> &in_preset) const override {
		List<String> extensions;
		if (in_preset.is_valid()) {
			const bool project_only = in_preset->get("application/export_project_only");
			extensions.push_back(project_only ? "xcodeproj" : "ipa");
		}
		return extensions;
	}

	virtual Error export_project(const Ref<EditorExportPreset> &in_preset, bool in_debug, const String &in_path, BitField<EditorExportPlatform::DebugFlags> in_flags_arg = 0, bool in_notify = true) override;
	// For subclasses that have more to set up before the export starts.
	virtual Error customize_exported_project(const Ref<EditorExportPreset> &in_preset, bool in_debug, const String &in_path, BitField<EditorExportPlatform::DebugFlags> in_flags_arg = 0) { return OK; }

	virtual bool has_valid_export_configuration(const Ref<EditorExportPreset> &in_preset, String &out_error_arg, bool &out_missing_templates, bool in_debug = false) const override;
	virtual bool has_valid_project_configuration(const Ref<EditorExportPreset> &in_preset, String &out_error_arg) const override;

	virtual void resolve_platform_feature_priorities(const Ref<EditorExportPreset> &in_preset, HashSet<String> &in_features) override {}

	~EditorExportPlatformAppleEmbedded();

	// The .gdip files in a directory, and in its subfolders when asked.
	static Vector<String> list_plugin_config_files(const String &in_path, bool in_check_directories);
	static Vector<PluginConfigAppleEmbedded> get_plugins(const String &in_platform_name);
	static Vector<PluginConfigAppleEmbedded> get_enabled_plugins(const String &in_platform_name, const Ref<EditorExportPreset> &in_preset);
};
