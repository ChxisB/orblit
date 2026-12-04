/**************************************************************************/
/*  editor_export_platform_apple_embedded.h                               */

#pragma once

#include "core/config/project_settings.h"
#include "core/containers/safe_refcount.h"
#include "core/io/dir_access.h"
#include "editor/export/editor_export_platform.h"
#include "editor/export/plugin_config_apple_embedded.h"
#include "scene/resources/image_texture.h"

#include <sys/stat.h>

#ifdef MACOS_ENABLED
#include <functional>
#endif

// Optional environment variables for defining confidential information. If any
// of these is set, they will override the values set in the credentials file.
const String ENV_APPLE_PLATFORM_PROFILE_UUID_DEBUG = "ORBLIT_APPLE_PLATFORM_PROVISIONING_PROFILE_UUID_DEBUG";
const String ENV_APPLE_PLATFORM_PROFILE_UUID_RELEASE = "ORBLIT_APPLE_PLATFORM_PROVISIONING_PROFILE_UUID_RELEASE";
const String ENV_APPLE_PLATFORM_PROFILE_SPECIFIER_DEBUG = "ORBLIT_APPLE_PLATFORM_PROFILE_SPECIFIER_DEBUG";
const String ENV_APPLE_PLATFORM_PROFILE_SPECIFIER_RELEASE = "ORBLIT_APPLE_PLATFORM_PROFILE_SPECIFIER_RELEASE";

static const String storyboard_image_scale_mode[] = {
	"center",
	"scaleAspectFit",
	"scaleAspectFill",
	"scaleToFill",
};

class EditorExportPlatformAppleEmbedded : public EditorExportPlatform {
	ORBLIT_CLASS(EditorExportPlatformAppleEmbedded, EditorExportPlatform);

	Ref<ImageTexture> logo;
	Ref<ImageTexture> run_icon;

	// Plugins
	mutable SafeFlag plugins_changed;
	SafeFlag devices_changed;

	struct Device {
		String id;
		String name;
		bool wifi = false;
		bool use_ios_deploy = false;
	};

	Vector<Device> devices;
	Mutex device_lock;

	Mutex plugins_lock;
	mutable Vector<PluginConfigAppleEmbedded> plugins;
#ifdef MACOS_ENABLED
	Thread check_for_changes_thread;
	SafeFlag quit_request;
	SafeFlag has_runnable_preset;

	static bool _check_xcode_install();
	static void _check_for_changes_poll_thread(void *ud);
	void _update_preset_status();

protected:
	void _start_remote_device_poller_thread() {
		check_for_changes_thread.start(_check_for_changes_poll_thread, this);
	}

	void _stop_remote_device_poller_thread() {
		quit_request.set();
		if (check_for_changes_thread.is_started()) {
			check_for_changes_thread.wait_to_finish();
		}
	}

	int _execute(const String &in_path, const List<String> &in_arguments, std::function<void(const String &)> in_on_data);

private:
#endif

	typedef Error (*FileHandler)(String in_file, void *in_userdata);
	static Error _walk_dir_recursive(Ref<DirAccess> &in_da, FileHandler in_handler, void *in_userdata);
	static Error _codesign(String in_file, void *in_userdata);

	struct ExportArchitecture {
		String name;
		bool is_default = false;

		ExportArchitecture() {}

		ExportArchitecture(String in_name_arg, bool in_is_default) {
			name = in_name_arg;
			is_default = in_is_default;
		}
	};

	struct AppleEmbeddedExportAsset {
		String exported_path;
		bool is_framework = false; // framework is anything linked to the binary, otherwise it's a resource
		bool should_embed = false;
	};

	String _get_additional_plist_content();
	String _get_linker_flags();
	String _get_cpp_code();

protected:
	struct AppleEmbeddedConfigData {
		String pkg_name;
		String binary_name;
		String plist_content;
		String architectures;
		String linker_flags;
		String cpp_code;
		String modules_buildfile;
		String modules_fileref;
		String modules_buildphase;
		String modules_buildgrp;
		String spm_packages;
		String spm_package_refs;
		String spm_package_products;
		Vector<String> capabilities;
		bool has_accesskit = false;
		bool has_moltenvk = false;
	};

	struct CodeSigningDetails {
		String debug_signing_identity;
		String release_signing_identity;
		String debug_provisioning_profile_uuid;
		String release_provisioning_profile_uuid;
		String debug_provisioning_profile_specifier;
		String release_provisioning_profile_specifier;
		bool debug_manual_signing = false;
		bool release_manual_signing = false;

		CodeSigningDetails(const Ref<EditorExportPreset> &in_preset) {
			debug_signing_identity = in_preset->get("application/code_sign_identity_debug").operator String().is_empty() ? "Apple Development" : in_preset->get("application/code_sign_identity_debug");
			release_signing_identity = in_preset->get("application/code_sign_identity_release").operator String().is_empty() ? "Apple Distribution" : in_preset->get("application/code_sign_identity_release");

			debug_provisioning_profile_uuid = in_preset->get_or_env("application/provisioning_profile_uuid_debug", ENV_APPLE_PLATFORM_PROFILE_UUID_DEBUG).operator String();
			release_provisioning_profile_uuid = in_preset->get_or_env("application/provisioning_profile_uuid_release", ENV_APPLE_PLATFORM_PROFILE_UUID_DEBUG).operator String();

			debug_manual_signing = !debug_provisioning_profile_uuid.is_empty() || (debug_signing_identity != "Apple Development" && debug_signing_identity != "Apple Distribution");
			release_manual_signing = !release_provisioning_profile_uuid.is_empty() || (release_signing_identity != "Apple Development" && release_signing_identity != "Apple Distribution");

			debug_provisioning_profile_specifier = in_preset->get_or_env("application/provisioning_profile_specifier_debug", ENV_APPLE_PLATFORM_PROFILE_SPECIFIER_DEBUG).operator String();
			debug_manual_signing |= !debug_provisioning_profile_specifier.is_empty();

			release_provisioning_profile_specifier = in_preset->get_or_env("application/provisioning_profile_specifier_release", ENV_APPLE_PLATFORM_PROFILE_SPECIFIER_RELEASE).operator String();
			release_manual_signing |= !release_provisioning_profile_specifier.is_empty();
		}
	};

	struct IconInfo {
		const char *preset_key;
		const char *idiom;
		const char *export_name;
		const char *actual_size_side;
		const char *scale;
		const char *unscaled_size;
		bool force_opaque;
	};

	struct UsageDescription {
		String preset_key;
		String plist_key;
		String placeholder;
	};

private:
	void _fix_config_file(const Ref<EditorExportPreset> &in_preset, Vector<uint8_t> &pfile, const AppleEmbeddedConfigData &in_config, bool in_debug);

	Vector<ExportArchitecture> _get_supported_architectures() const;
	Vector<String> _get_preset_architectures(const Ref<EditorExportPreset> &in_preset) const;

	void _check_xcframework_content(const String &in_path, int &out_total_libs, int &out_static_libs, int &out_dylibs, int &out_frameworks) const;
	Error _convert_to_framework(const String &in_source, const String &in_destination, const String &in_id_arg) const;

	void _add_assets_to_project(const String &in_out_dir, const Ref<EditorExportPreset> &in_preset, Vector<uint8_t> &in_project_data, const Vector<AppleEmbeddedExportAsset> &in_additional_assets);
	Error _export_additional_assets(const Ref<EditorExportPreset> &in_preset, const String &in_out_dir, const Vector<String> &in_assets, bool in_is_framework, bool in_should_embed, Vector<AppleEmbeddedExportAsset> &out_exported_assets);
	Error _copy_asset(const Ref<EditorExportPreset> &in_preset, const String &in_out_dir, const String &in_asset, const String *in_custom_file_name, bool in_is_framework, bool in_should_embed, Vector<AppleEmbeddedExportAsset> &out_exported_assets);
	Error _export_additional_assets(const Ref<EditorExportPreset> &in_preset, const String &in_out_dir, const Vector<SharedObject> &in_libraries, Vector<AppleEmbeddedExportAsset> &out_exported_assets);
	Error _export_apple_embedded_plugins(const Ref<EditorExportPreset> &in_preset, AppleEmbeddedConfigData &in_config_data, const String &in_dest_dir, const Vector<String> &in_module_libs, Vector<AppleEmbeddedExportAsset> &out_exported_assets, bool in_debug);

	Error _export_project_helper(const Ref<EditorExportPreset> &in_preset, bool in_debug, const String &in_path, BitField<EditorExportPlatform::DebugFlags> in_flags_arg, bool in_notify, bool in_oneclick);

	bool is_package_name_valid(const String &in_package, String *out_error_arg = nullptr) const;

protected:
	virtual String _process_config_file_line(const Ref<EditorExportPreset> &in_preset, const String &in_line, const AppleEmbeddedConfigData &in_config, bool in_debug, const CodeSigningDetails &in_code_signing);

	String launch_screen_image_file_name;

	void _blend_and_rotate(Ref<Image> &in_dst, Ref<Image> &in_src, bool in_rot);

	virtual Error _export_loading_screen_file(const Ref<EditorExportPreset> &in_preset, const String &in_dest_dir) { return OK; }
	virtual Error _export_icons(const Ref<EditorExportPreset> &in_preset, const String &in_iconset_dir);

	// Asset-catalog dir name under Images.xcassets. visionOS overrides for layered icons.
	virtual String _get_iconset_dir_name() const { return "AppIcon.appiconset"; }

	virtual String get_platform_name() const = 0;
	virtual String get_sdk_name() const = 0;
	virtual const Vector<String> get_device_types() const = 0;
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
	virtual Ref<Texture2D> get_logo() const override { return logo; }
	virtual Ref<Texture2D> get_run_icon() const override { return run_icon; }

	virtual int get_options_count() const override;
	virtual String get_options_tooltip() const override;
	virtual Ref<Texture2D> get_option_icon(int in_index) const override;
	virtual String get_option_label(int in_index) const override;
	virtual String get_option_tooltip(int in_index) const override;
	virtual Error run(const Ref<EditorExportPreset> &in_preset, int in_device_arg, BitField<EditorExportPlatform::DebugFlags> in_debug_flags) override;

	virtual bool poll_export() override {
		bool dc = devices_changed.is_set();
		if (dc) {
			// don't clear unless we're reporting true, to avoid race
			devices_changed.clear();
		}
		return dc;
	}

	virtual bool should_update_export_options() override {
		bool export_options_changed = plugins_changed.is_set();
		if (export_options_changed) {
			// don't clear unless we're reporting true, to avoid race
			plugins_changed.clear();
		}
		return export_options_changed;
	}

	virtual List<String> get_binary_extensions(const Ref<EditorExportPreset> &in_preset) const override {
		List<String> list;
		if (in_preset.is_valid()) {
			bool project_only = in_preset->get("application/export_project_only");
			if (project_only) {
				list.push_back("xcodeproj");
			} else {
				list.push_back("ipa");
			}
		}
		return list;
	}

	virtual Error export_project(const Ref<EditorExportPreset> &in_preset, bool in_debug, const String &in_path, BitField<EditorExportPlatform::DebugFlags> in_flags_arg = 0, bool in_notify = true) override;
	virtual Error customize_exported_project(const Ref<EditorExportPreset> &in_preset, bool in_debug, const String &in_path, BitField<EditorExportPlatform::DebugFlags> in_flags_arg = 0) { return OK; } // For inherited platforms to perform additional customization

	virtual bool has_valid_export_configuration(const Ref<EditorExportPreset> &in_preset, String &out_error_arg, bool &out_missing_templates, bool in_debug = false) const override;
	virtual bool has_valid_project_configuration(const Ref<EditorExportPreset> &in_preset, String &out_error_arg) const override;

	virtual void resolve_platform_feature_priorities(const Ref<EditorExportPreset> &in_preset, HashSet<String> &in_features) override {
	}

	~EditorExportPlatformAppleEmbedded();

	/// List the gdip files in the directory specified by the in_path parameter.
	static Vector<String> list_plugin_config_files(const String &in_path, bool in_check_directories) {
		Vector<String> dir_files;
		Ref<DirAccess> da = DirAccess::open(in_path);
		if (da.is_valid()) {
			da->list_dir_begin();
			while (true) {
				String file = da->get_next();
				if (file.is_empty()) {
					break;
				}

				if (file == "." || file == "..") {
					continue;
				}

				if (da->current_is_hidden()) {
					continue;
				}

				if (da->current_is_dir()) {
					if (in_check_directories) {
						Vector<String> directory_files = list_plugin_config_files(in_path.path_join(file), false);
						for (int i = 0; i < directory_files.size(); ++i) {
							dir_files.push_back(file.path_join(directory_files[i]));
						}
					}

					continue;
				}

				if (file.ends_with(PluginConfigAppleEmbedded::PLUGIN_CONFIG_EXT)) {
					dir_files.push_back(file);
				}
			}
			da->list_dir_end();
		}

		return dir_files;
	}

	static Vector<PluginConfigAppleEmbedded> get_plugins(const String &in_platform_name) {
		Vector<PluginConfigAppleEmbedded> loaded_plugins;

		String plugins_dir = ProjectSettings::get_singleton()->get_resource_path().path_join(in_platform_name + "/plugins");

		if (DirAccess::exists(plugins_dir)) {
			Vector<String> plugins_filenames = list_plugin_config_files(plugins_dir, true);

			if (!plugins_filenames.is_empty()) {
				Ref<ConfigFile> config_file;
				config_file.instantiate();
				for (int i = 0; i < plugins_filenames.size(); i++) {
					PluginConfigAppleEmbedded config = PluginConfigAppleEmbedded::load_plugin_config(config_file, plugins_dir.path_join(plugins_filenames[i]));
					if (config.valid_config) {
						loaded_plugins.push_back(config);
					} else {
						print_error("Invalid plugin config file " + plugins_filenames[i]);
					}
				}
			}
		}

		return loaded_plugins;
	}

	static Vector<PluginConfigAppleEmbedded> get_enabled_plugins(const String &in_platform_name, const Ref<EditorExportPreset> &in_presets) {
		Vector<PluginConfigAppleEmbedded> enabled_plugins;
		Vector<PluginConfigAppleEmbedded> all_plugins = get_plugins(in_platform_name);
		for (int i = 0; i < all_plugins.size(); i++) {
			PluginConfigAppleEmbedded plugin = all_plugins[i];
			bool enabled = in_presets->get("plugins/" + plugin.name);
			if (enabled) {
				enabled_plugins.push_back(plugin);
			}
		}

		return enabled_plugins;
	}
};
