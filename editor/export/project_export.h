/**************************************************************************/
/*  project_export.h                                                      */

#pragma once

#include "editor/export/export_dialog_host.h"
#include "scene/ui/dialogs.h"

class ExportAndroidSdkRow;
class ExportEncryptionPage;
class ExportFeaturesPage;
class ExportOptionsPage;
class ExportPatchingPage;
class ExportPresetHeader;
class ExportPresetSidebar;
class ExportResourcesPage;
class ExportRunner;
class ExportTemplatesRow;
class HSplitContainer;
class ProjectExportTextureFormatError;
class VBoxContainer;

// The Project > Export window. It lays out the preset list, the selected
// preset's pages and the export buttons, and keeps them in step.
class ProjectExportDialog : public ConfirmationDialog, private ExportDialogHost {
	ORBLIT_CLASS(ProjectExportDialog, ConfirmationDialog);

	HSplitContainer *main_split = nullptr;
	ExportPresetSidebar *sidebar = nullptr;
	VBoxContainer *settings_column = nullptr;
	ExportPresetHeader *header = nullptr;
	ExportOptionsPage *options_page = nullptr;
	ExportResourcesPage *resources_page = nullptr;
	ExportPatchingPage *patching_page = nullptr;
	ExportFeaturesPage *features_page = nullptr;
	ExportEncryptionPage *encryption_page = nullptr;
	Label *empty_label = nullptr;

	ProjectExportTextureFormatError *texture_format_error = nullptr;
	Label *export_error = nullptr;
	Label *export_warning = nullptr;
	ExportTemplatesRow *templates_row = nullptr;
#ifndef ANDROID_ENABLED
	ExportAndroidSdkRow *android_row = nullptr;
#endif

	ExportRunner *runner = nullptr;
	Button *export_button = nullptr;
	Button *export_all_button = nullptr;

	// True while the widgets are being filled from a preset.
	bool updating = false;

	void _build_split(VBoxContainer *in_column);
	void _build_settings();
	void _build_empty_label();
	void _build_problem_rows(VBoxContainer *in_column);
	void _build_buttons();

	void _presets_updated();
	void _remember_and_reset();
	void _apply_theme_colors();

	void _show_preset(const Ref<EditorExportPreset> &in_preset, int in_index);
	void _show_no_preset();
	void _show_readiness(const Ref<EditorExportPreset> &in_preset);
	void _show_texture_format_problem();

	[[nodiscard]] Ref<EditorExportPreset> find_current_preset() const override;
	[[nodiscard]] int get_current_index() const override;
	[[nodiscard]] bool is_filling() const override;
	void reload_current_preset() override;
	void reload_preset_list() override;
	void edit_preset(int in_index) override;
	void update_export_all() override;
	void delete_current_preset() override;

protected:
	void _notification(int in_what);
	static void register_members();

	virtual void shortcut_input(const Ref<InputEvent> &in_event) override;

public:
	void popup_export();

	void set_export_path(const String &in_value);
	String get_export_path();

	Ref<EditorExportPreset> get_current_preset() const override;

	bool is_exporting() const;

	ProjectExportDialog();
};
