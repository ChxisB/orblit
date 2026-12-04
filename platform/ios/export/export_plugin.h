/**************************************************************************/
/*  export_plugin.h                                                       */

#pragma once

#include "editor/export/editor_export_platform_apple_embedded.h"

class EditorExportPlatformIOS : public EditorExportPlatformAppleEmbedded {
	ORBLIT_CLASS(EditorExportPlatformIOS, EditorExportPlatformAppleEmbedded);

	static Vector<String> device_types;

	virtual String get_platform_name() const override { return "ios"; }
	virtual String get_sdk_name() const override { return "iphoneos"; }
	virtual const Vector<String> get_device_types() const override { return device_types; }

	virtual String get_minimum_deployment_target() const override { return "15.0"; }

	virtual Vector<IconInfo> get_icon_infos() const override;
	virtual void get_required_device_capabilities(const Ref<EditorExportPreset> &in_preset, Vector<String> &out_capabilities) const override;

	virtual void get_export_options(List<ExportOption> *out_options) const override;
	virtual bool has_valid_export_configuration(const Ref<EditorExportPreset> &in_preset, String &out_error_arg, bool &out_missing_templates, bool in_debug = false) const override;
	virtual bool get_export_option_visibility(const EditorExportPreset *in_preset, const String &in_option) const override;

	virtual Error _export_loading_screen_file(const Ref<EditorExportPreset> &in_preset, const String &in_dest_dir) override;
	virtual HashMap<String, Variant> get_custom_project_settings(const Ref<EditorExportPreset> &in_preset) const override;

	virtual String _process_config_file_line(const Ref<EditorExportPreset> &in_preset, const String &in_line, const AppleEmbeddedConfigData &in_config, bool in_debug, const CodeSigningDetails &in_code_signing) override;

public:
	virtual String get_name() const override { return "iOS"; }
	virtual String get_os_name() const override { return "iOS"; }

	virtual void get_platform_features(List<String> *out_features) const override {
		EditorExportPlatformAppleEmbedded::get_platform_features(out_features);
		out_features->push_back("ios");
	}

	virtual void initialize() override;
	~EditorExportPlatformIOS();
};
