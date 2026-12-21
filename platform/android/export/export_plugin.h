/**************************************************************************/
/*  export_plugin.h                                                       */

#pragma once

#include "gradle_export_util.h"

#include "core/io/image.h"
#include "core/io/zip_io.h"
#include "editor/export/editor_export_platform.h"

class AndroidEditorGradleRunner;
class AndroidGradleExport;
class AndroidTemplateExport;
class ImageTexture;
struct AndroidLauncherImages;

// Environment variables that replace the keystore values of a preset. They keep
// confidential values out of the credentials file.
const String ENV_ANDROID_KEYSTORE_RELEASE_PASS = "ORBLIT_ANDROID_KEYSTORE_RELEASE_PASSWORD";
const String ENV_ANDROID_KEYSTORE_RELEASE_USER = "ORBLIT_ANDROID_KEYSTORE_RELEASE_USER";
const String ENV_ANDROID_KEYSTORE_RELEASE_PATH = "ORBLIT_ANDROID_KEYSTORE_RELEASE_PATH";
const String ENV_ANDROID_KEYSTORE_DEBUG_PASS = "ORBLIT_ANDROID_KEYSTORE_DEBUG_PASSWORD";
const String ENV_ANDROID_KEYSTORE_DEBUG_USER = "ORBLIT_ANDROID_KEYSTORE_DEBUG_USER";
const String ENV_ANDROID_KEYSTORE_DEBUG_PATH = "ORBLIT_ANDROID_KEYSTORE_DEBUG_PATH";

class EditorExportPlatformAndroid : public EditorExportPlatform {
	ORBLIT_CLASS(EditorExportPlatformAndroid, EditorExportPlatform);

	friend class AndroidGradleExport;
	friend class AndroidTemplateExport;

	struct ExportJob;

	struct ABI {
		String abi;
		String arch;

		ABI() = default;
		ABI(const String &in_abi, const String &in_arch) :
				abi(in_abi), arch(in_arch) {}

		bool operator==(const ABI &in_other) const { return abi == in_other.abi; }
	};

	struct Device {
		int api_level = 0;
		String id;
		String name;
		String architecture;
		String description;
	};

	struct FeatureInfo {
		String name;
		bool required;
		String version;
	};

	struct APKExportData {
		EditorProgress *ep = nullptr;
		zipFile apk;
		EditorExportPlatform::PackData pd;
	};

	Ref<ImageTexture> logo;
	Ref<ImageTexture> run_icon;

	String last_plugin_names;
	String last_gradle_build_dir;
	uint64_t last_gradle_build_time = 0;

#ifdef ANDROID_ENABLED
	AndroidEditorGradleRunner *android_editor_gradle_runner = nullptr;
#else
	// Written by the polling thread and read by the editor, under the lock.
	Mutex device_lock;
	Vector<Device> devices;
	SafeFlag devices_changed;
	bool use_scrcpy = false;

	SafeFlag has_runnable_preset;
	SafeFlag quit_request;
	Thread check_for_changes_thread;

	void _update_preset_status();
	void _stop_check_for_changes_poll_thread();
	void _start_check_for_changes_poll_thread();
	static void _check_for_changes_poll_thread(void *ud);
	void _refresh_devices();
	Device _describe_device(const String &in_adb, const String &in_serial) const;
#endif

	// Names and validation.
	String get_project_name(const Ref<EditorExportPreset> &in_preset, const String &in_name_arg) const;
	String get_package_name(const Ref<EditorExportPreset> &in_preset, const String &in_package) const;
	String get_valid_basename(const Ref<EditorExportPreset> &in_preset) const;
	bool is_package_name_valid(const Ref<EditorExportPreset> &in_preset, const String &in_package, String *out_error_arg = nullptr) const;
	bool is_project_name_valid(const Ref<EditorExportPreset> &in_preset) const;
	bool _has_valid_apk_templates(const Ref<EditorExportPreset> &in_preset, String &io_errors, bool &out_missing_templates) const;
	bool _has_valid_gradle_template(const Ref<EditorExportPreset> &in_preset, String &io_errors, bool &out_missing_templates) const;
	String _get_configuration_advice(const Ref<EditorExportPreset> &in_preset) const;

	// Architectures and the files that go into a package.
	static Vector<ABI> get_abis();
	static Vector<ABI> get_enabled_abis(const Ref<EditorExportPreset> &in_preset);
	static Vector<String> _abis_of_shared_object(const SharedObject &in_so);
	static Error store_in_apk(APKExportData *ed, const String &in_path, const Vector<uint8_t> &in_data_arg, int compression_method = Z_DEFLATED);
	static Error save_apk_so(const Ref<EditorExportPreset> &in_preset, void *in_userdata, const SharedObject &in_so);
	static Error save_apk_file(const Ref<EditorExportPreset> &in_preset, void *in_userdata, const SaveFileInfo &in_info, const Vector<uint8_t> &in_data_arg);
	static Error ignore_apk_file(const Ref<EditorExportPreset> &in_preset, void *in_userdata, const SaveFileInfo &in_info, const Vector<uint8_t> &in_data_arg);
	static Error copy_gradle_so(const Ref<EditorExportPreset> &in_preset, void *in_userdata, const SharedObject &in_so);

	// Manifest and resources.
	bool _uses_vulkan(const Ref<EditorExportPreset> &in_preset) const;
	bool _is_transparency_allowed(const Ref<EditorExportPreset> &in_preset) const;
	bool _has_read_write_storage_permission(const Vector<String> &in_permissions);
	bool _has_manage_external_storage_permission(const Vector<String> &in_permissions);
	void _get_manifest_info(const Ref<EditorExportPreset> &in_preset, bool in_give_internet, Vector<String> &out_permissions, Vector<FeatureInfo> &out_features, Vector<MetadataInfo> &out_metadata);
	void _write_tmp_manifest(const Ref<EditorExportPreset> &in_preset, const String &in_export_src_dir, bool in_give_internet, int in_export_format, bool in_debug);
	void _fix_themes_xml(const Ref<EditorExportPreset> &in_preset, const String &in_export_src_dir);
	void _fix_manifest(const Ref<EditorExportPreset> &in_preset, Vector<uint8_t> &in_manifest, bool in_give_internet);
	void _fix_resources(const Ref<EditorExportPreset> &in_preset, Vector<uint8_t> &out_manifest_arg);

	// Launcher and splash images.
	AndroidLauncherImages load_icon_refs(const Ref<EditorExportPreset> &in_preset);
	void _copy_icons_to_gradle_project(const String &in_export_src_dir, const AndroidLauncherImages &in_images);

	// The two ways to build a package.
	static String _make_sparse_pack_salt(const Ref<EditorExportPreset> &in_preset);
	Error _generate_sparse_pck_metadata(const Ref<EditorExportPreset> &in_preset, PackData &in_pack_data, Vector<uint8_t> &out_data_arg);
	String get_assets_directory(const Ref<EditorExportPreset> &in_preset, int in_export_format) const;
	void _clear_tmp_src_dirs(const Ref<EditorExportPreset> &in_preset);
	void _log_export_settings(const ExportJob &in_job);
	Error _check_export_target(const ExportJob &in_job);
	Error _export_gradle_project(ExportJob &io_job);
	Error _export_template_apk(ExportJob &io_job);

protected:
	void _notification(int in_what);

public:
	virtual String get_os_name() const override;
	virtual Ref<Texture2D> get_run_icon() const override;
	virtual String get_name() const override;
	virtual Ref<Texture2D> get_logo() const override;
	virtual bool should_update_export_options() override;
	virtual void get_platform_features(List<String> *out_features) const override;
	virtual void resolve_platform_feature_priorities(const Ref<EditorExportPreset> &in_preset, HashSet<String> &in_features) override;
	virtual void initialize() override;

	virtual void get_export_options(List<ExportOption> *out_options) const override;
	virtual bool get_export_option_visibility(const EditorExportPreset *in_preset, const String &in_option) const override;
	virtual String get_export_option_warning(const EditorExportPreset *in_preset, const StringName &in_name_arg) const override;
	virtual void get_preset_features(const Ref<EditorExportPreset> &in_preset, List<String> *out_features) const override;
	virtual List<String> get_binary_extensions(const Ref<EditorExportPreset> &in_preset) const override;

	virtual bool has_valid_export_configuration(const Ref<EditorExportPreset> &in_preset, String &out_error_arg, bool &out_missing_templates, bool in_debug = false) const override;
	virtual bool has_valid_project_configuration(const Ref<EditorExportPreset> &in_preset, String &out_error_arg) const override;
	static bool has_valid_username_and_password(const Ref<EditorExportPreset> &in_preset, String &out_error_arg);

#ifndef ANDROID_ENABLED
	virtual bool poll_export() override;
	virtual int get_options_count() const override;
	virtual Ref<Texture2D> get_option_icon(int in_index) const override;
	virtual bool is_option_runnable(int in_index) const override { return in_index != 0; }
	virtual String get_options_tooltip() const override;
	virtual String get_option_label(int in_index) const override;
	virtual String get_option_tooltip(int in_index) const override;
	virtual String get_device_architecture(int in_index) const override;
	virtual Error run(const Ref<EditorExportPreset> &in_preset, int in_device_arg, BitField<EditorExportPlatform::DebugFlags> in_debug_flags) override;
#endif

	virtual Error export_project(const Ref<EditorExportPreset> &in_preset, bool in_debug, const String &in_path, BitField<EditorExportPlatform::DebugFlags> in_flags_arg = 0, bool in_notify = true) override;
	Error export_project_helper(const Ref<EditorExportPreset> &in_preset, bool in_debug, const String &in_path, int export_format, bool should_sign, BitField<EditorExportPlatform::DebugFlags> in_flags_arg);

	void get_command_line_flags(const Ref<EditorExportPreset> &in_preset, const String &in_path, BitField<EditorExportPlatform::DebugFlags> in_flags_arg, Vector<uint8_t> &out_command_line_flags);
	Error sign_apk(const Ref<EditorExportPreset> &in_preset, bool in_debug, const String &export_path, EditorProgress &ep);

	String _get_deprecated_plugins_names(const Ref<EditorExportPreset> &in_preset) const;
	String _get_plugins_names(const Ref<EditorExportPreset> &in_preset) const;
	String _resolve_export_plugin_android_library_path(const String &in_android_library_path) const;
	bool _is_clean_build_required(const Ref<EditorExportPreset> &in_preset);
	void _clear_assets_directory(const Ref<EditorExportPreset> &in_preset);
	void _remove_copied_libs(String in_native_extension_libs_path);

	static String join_list(const List<String> &in_parts, const String &in_separator);
	static String join_abis(const Vector<ABI> &in_parts, const String &in_separator, bool in_use_arch);

	~EditorExportPlatformAndroid();
};
