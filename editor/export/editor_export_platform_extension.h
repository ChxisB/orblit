/**************************************************************************/
/*  editor_export_platform_extension.h                                    */

#pragma once

#include "core/object/orblit_virtual.gen.h"
#include "core/variant/typed_array.h"
#include "editor/export/editor_export_platform.h"
#include "editor/export/editor_export_preset.h"

class ImageTexture;

class EditorExportPlatformExtension : public EditorExportPlatform {
	ORBLIT_CLASS(EditorExportPlatformExtension, EditorExportPlatform);

	mutable String config_error;
	mutable bool config_missing_templates = false;

protected:
	static void register_members();

public:
	virtual void get_preset_features(const Ref<EditorExportPreset> &in_preset, List<String> *out_features) const override;
	ORBLIT_VIRTUAL1RC_REQUIRED(Vector<String>, _get_preset_features, Ref<EditorExportPreset>);

	virtual bool is_executable(const String &in_path) const override;
	ORBLIT_VIRTUAL1RC(bool, _is_executable, const String &);

	virtual void get_export_options(List<ExportOption> *out_options) const override;
	ORBLIT_VIRTUAL0RC(TypedArray<Dictionary>, _get_export_options);

	virtual bool should_update_export_options() override;
	ORBLIT_VIRTUAL0R(bool, _should_update_export_options);

	virtual bool get_export_option_visibility(const EditorExportPreset *in_preset, const String &in_option) const override;
	ORBLIT_VIRTUAL2RC(bool, _get_export_option_visibility, Ref<EditorExportPreset>, const String &);

	virtual String get_export_option_warning(const EditorExportPreset *in_preset, const StringName &in_name_arg) const override;
	ORBLIT_VIRTUAL2RC(String, _get_export_option_warning, Ref<EditorExportPreset>, const StringName &);

	virtual String get_os_name() const override;
	ORBLIT_VIRTUAL0RC_REQUIRED(String, _get_os_name);

	virtual String get_name() const override;
	ORBLIT_VIRTUAL0RC_REQUIRED(String, _get_name);

	virtual Ref<Texture2D> get_logo() const override;
	ORBLIT_VIRTUAL0RC_REQUIRED(Ref<Texture2D>, _get_logo);

	virtual bool poll_export() override;
	ORBLIT_VIRTUAL0R(bool, _poll_export);

	virtual int get_options_count() const override;
	ORBLIT_VIRTUAL0RC(int, _get_options_count);

	virtual String get_options_tooltip() const override;
	ORBLIT_VIRTUAL0RC(String, _get_options_tooltip);

	virtual Ref<Texture2D> get_option_icon(int in_index) const override;
	ORBLIT_VIRTUAL1RC(Ref<Texture2D>, _get_option_icon, int);

	virtual String get_option_label(int in_device_arg) const override;
	ORBLIT_VIRTUAL1RC(String, _get_option_label, int);

	virtual String get_option_tooltip(int in_device_arg) const override;
	ORBLIT_VIRTUAL1RC(String, _get_option_tooltip, int);

	virtual String get_device_architecture(int in_device_arg) const override;
	ORBLIT_VIRTUAL1RC(String, _get_device_architecture, int);

	virtual void cleanup() override;
	ORBLIT_VIRTUAL0(_cleanup);

	virtual Error run(const Ref<EditorExportPreset> &in_preset, int in_device_arg, BitField<EditorExportPlatform::DebugFlags> in_debug_flags) override;
	ORBLIT_VIRTUAL3R(Error, _run, Ref<EditorExportPreset>, int, BitField<EditorExportPlatform::DebugFlags>);

	virtual Ref<Texture2D> get_run_icon() const override;
	ORBLIT_VIRTUAL0RC(Ref<Texture2D>, _get_run_icon);

	void set_config_error(const String &in_error_arg) const {
		config_error = in_error_arg;
	}
	String get_config_error() const {
		return config_error;
	}

	void set_config_missing_templates(bool in_missing_templates) const {
		config_missing_templates = in_missing_templates;
	}
	bool get_config_missing_templates() const {
		return config_missing_templates;
	}

	virtual bool can_export(const Ref<EditorExportPreset> &in_preset, String &out_error_arg, bool &out_missing_templates, bool in_debug = false) const override;
	ORBLIT_VIRTUAL2RC(bool, _can_export, Ref<EditorExportPreset>, bool);

	virtual bool has_valid_export_configuration(const Ref<EditorExportPreset> &in_preset, String &out_error_arg, bool &out_missing_templates, bool in_debug = false) const override;
	ORBLIT_VIRTUAL2RC_REQUIRED(bool, _has_valid_export_configuration, Ref<EditorExportPreset>, bool);

	virtual bool has_valid_project_configuration(const Ref<EditorExportPreset> &in_preset, String &out_error_arg) const override;
	ORBLIT_VIRTUAL1RC_REQUIRED(bool, _has_valid_project_configuration, Ref<EditorExportPreset>);

	virtual List<String> get_binary_extensions(const Ref<EditorExportPreset> &in_preset) const override;
	ORBLIT_VIRTUAL1RC_REQUIRED(Vector<String>, _get_binary_extensions, Ref<EditorExportPreset>);

	virtual Error export_project(const Ref<EditorExportPreset> &in_preset, bool in_debug, const String &in_path, BitField<EditorExportPlatform::DebugFlags> in_flags_arg = 0, bool in_notify = true) override;
	ORBLIT_VIRTUAL4R_REQUIRED(Error, _export_project, Ref<EditorExportPreset>, bool, const String &, BitField<EditorExportPlatform::DebugFlags>);

	virtual Error export_pack(const Ref<EditorExportPreset> &in_preset, bool in_debug, const String &in_path, BitField<EditorExportPlatform::DebugFlags> in_flags_arg = 0) override;
	ORBLIT_VIRTUAL4R(Error, _export_pack, Ref<EditorExportPreset>, bool, const String &, BitField<EditorExportPlatform::DebugFlags>);

	virtual Error export_zip(const Ref<EditorExportPreset> &in_preset, bool in_debug, const String &in_path, BitField<EditorExportPlatform::DebugFlags> in_flags_arg = 0) override;
	ORBLIT_VIRTUAL4R(Error, _export_zip, Ref<EditorExportPreset>, bool, const String &, BitField<EditorExportPlatform::DebugFlags>);

	virtual Error export_pack_patch(const Ref<EditorExportPreset> &in_preset, bool in_debug, const String &in_path, const Vector<String> &in_patches = Vector<String>(), BitField<EditorExportPlatform::DebugFlags> in_flags_arg = 0) override;
	ORBLIT_VIRTUAL5R(Error, _export_pack_patch, Ref<EditorExportPreset>, bool, const String &, const Vector<String> &, BitField<EditorExportPlatform::DebugFlags>);

	virtual Error export_zip_patch(const Ref<EditorExportPreset> &in_preset, bool in_debug, const String &in_path, const Vector<String> &in_patches = Vector<String>(), BitField<EditorExportPlatform::DebugFlags> in_flags_arg = 0) override;
	ORBLIT_VIRTUAL5R(Error, _export_zip_patch, Ref<EditorExportPreset>, bool, const String &, const Vector<String> &, BitField<EditorExportPlatform::DebugFlags>);

	virtual void get_platform_features(List<String> *out_features) const override;
	ORBLIT_VIRTUAL0RC_REQUIRED(Vector<String>, _get_platform_features);

	virtual String get_debug_protocol() const override;
	ORBLIT_VIRTUAL0RC(String, _get_debug_protocol);

	virtual void initialize() override;
	ORBLIT_VIRTUAL0(_initialize);

	EditorExportPlatformExtension();
	~EditorExportPlatformExtension();
};
