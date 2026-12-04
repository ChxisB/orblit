/**************************************************************************/
/*  editor_export_platform_pc.h                                           */

#pragma once

#include "editor/export/editor_export_platform.h"

class ImageTexture;

class EditorExportPlatformPC : public EditorExportPlatform {
	ORBLIT_CLASS(EditorExportPlatformPC, EditorExportPlatform);

private:
	Ref<ImageTexture> logo;
	String name;
	String os_name;

	int chmod_flags = -1;

	Error _unzip_debugsymbols(Ref<DirAccess> &in_da, const String &in_path, const String &in_symbols_path, const String &in_zip_path);
	bool _copy_debugsymbols(Ref<DirAccess> &in_da, const String &in_path, const String &in_symbols_path, Error &out_err);

public:
	virtual void get_preset_features(const Ref<EditorExportPreset> &in_preset, List<String> *out_features) const override;
	virtual void get_export_options(List<ExportOption> *out_options) const override;
	virtual String get_export_option_warning(const EditorExportPreset *in_preset, const StringName &in_name_arg) const override;

	virtual String get_name() const override;
	virtual String get_os_name() const override;
	virtual Ref<Texture2D> get_logo() const override;

	virtual bool has_valid_export_configuration(const Ref<EditorExportPreset> &in_preset, String &out_error_arg, bool &out_missing_templates, bool in_debug = false) const override;
	virtual bool has_valid_project_configuration(const Ref<EditorExportPreset> &in_preset, String &out_error_arg) const override;
	virtual Error export_project(const Ref<EditorExportPreset> &in_preset, bool in_debug, const String &in_path, BitField<EditorExportPlatform::DebugFlags> in_flags_arg = 0, bool in_notify = true) override;
	virtual Error sign_shared_object(const Ref<EditorExportPreset> &in_preset, bool in_debug, const String &in_path);
	virtual String get_template_file_name(const String &in_target, const String &in_arch) const = 0;

	virtual Error prepare_template(const Ref<EditorExportPreset> &in_preset, bool in_debug, const String &in_path, BitField<EditorExportPlatform::DebugFlags> in_flags_arg);
	virtual Error modify_template(const Ref<EditorExportPreset> &in_preset, bool in_debug, const String &in_path, BitField<EditorExportPlatform::DebugFlags> in_flags_arg) { return OK; }
	virtual Error export_project_data(const Ref<EditorExportPreset> &in_preset, bool in_debug, const String &in_path, BitField<EditorExportPlatform::DebugFlags> in_flags_arg);

	void set_name(const String &in_name_arg);
	void set_os_name(const String &in_name_arg);

	void set_logo(const Ref<Texture2D> &in_logo);

	void add_platform_feature(const String &in_feature);
	virtual void get_platform_features(List<String> *out_features) const override;
	virtual void resolve_platform_feature_priorities(const Ref<EditorExportPreset> &in_preset, HashSet<String> &in_features) override;

	int get_chmod_flags() const;
	void set_chmod_flags(int in_flags_arg);

	virtual Error fixup_embedded_pck(const String &in_path, int64_t in_embedded_start, int64_t in_embedded_size) {
		return Error::OK;
	}
	virtual Error fixup_debug_symbol_link(const String &in_path, const String &in_symbol_path) {
		return Error::OK;
	}
};
