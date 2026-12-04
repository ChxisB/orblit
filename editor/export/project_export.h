/**************************************************************************/
/*  project_export.h                                                      */

#pragma once

#include "core/containers/rb_set.h"
#include "editor/export/editor_export_preset.h"
#include "scene/ui/dialogs.h"

class CheckBox;
class CheckButton;
class HSplitContainer;
class EditorFileDialog;
class EditorFileSystemDirectory;
class EditorInspector;
class EditorPropertyPath;
class ItemList;
class LinkButton;
class MenuButton;
class OptionButton;
class PlatformTemplateDownload;
class PopupMenu;
class ProgressBar;
class ProjectExportDialog;
class RichTextLabel;
class SpinBox;
class TabContainer;
class Tree;
class TreeItem;

class ProjectExportTextureFormatError : public HBoxContainer {
	ORBLIT_CLASS(ProjectExportTextureFormatError, HBoxContainer);

	ProjectExportDialog *export_dialog = nullptr;
	Label *texture_format_error_label = nullptr;
	LinkButton *fix_texture_format_button = nullptr;
	String setting_identifier;
	void _on_fix_texture_format_pressed();

protected:
	static void register_members();
	void _notification(int in_what);

public:
	void show_for_texture_format(const String &in_friendly_name, const String &in_setting_identifier);
	ProjectExportTextureFormatError(ProjectExportDialog *in_export_dialog);
};

class ProjectExportDialog : public ConfirmationDialog {
	ORBLIT_CLASS(ProjectExportDialog, ConfirmationDialog);

	HSplitContainer *main_split = nullptr;
	TabContainer *sections = nullptr;

	MenuButton *add_preset = nullptr;
	Button *duplicate_preset = nullptr;
	Button *delete_preset = nullptr;
	ItemList *presets = nullptr;

	VBoxContainer *settings_vb = nullptr;
	LineEdit *name = nullptr;
	LineEdit *options_filter = nullptr;
	EditorPropertyPath *export_path = nullptr;
	EditorInspector *parameters = nullptr;
	CheckButton *runnable = nullptr;
	CheckButton *advanced_options = nullptr;

	Label *empty_label = nullptr;

	bool updating = false;

	RichTextLabel *result_dialog_log = nullptr;
	AcceptDialog *result_dialog = nullptr;
	ConfirmationDialog *delete_confirm = nullptr;

	OptionButton *export_filter = nullptr;
	LineEdit *include_filters = nullptr;
	LineEdit *exclude_filters = nullptr;
	Tree *include_files = nullptr;
	Label *server_strip_message = nullptr;
	PopupMenu *file_mode_popup = nullptr;

	Label *include_label = nullptr;
	MarginContainer *include_margin = nullptr;

	Button *export_button = nullptr;
	Button *export_all_button = nullptr;
	AcceptDialog *export_all_dialog = nullptr;

	RBSet<String> feature_set;

	CheckButton *patch_delta_encoding = nullptr;
	SpinBox *patch_delta_zstd_level = nullptr;
	SpinBox *patch_delta_min_reduction = nullptr;
	LineEdit *patch_delta_include_filter = nullptr;
	LineEdit *patch_delta_exclude_filter = nullptr;
	Tree *patches = nullptr;
	int patch_index = -1;
	EditorFileDialog *patch_dialog = nullptr;
	ConfirmationDialog *patch_erase = nullptr;
	Button *patch_add_btn = nullptr;

	LineEdit *custom_features = nullptr;
	RichTextLabel *custom_feature_display = nullptr;

	LineEdit *script_key = nullptr;
	Button *show_script_key = nullptr;
	Label *script_key_error = nullptr;

	ProjectExportTextureFormatError *export_texture_format_error = nullptr;
	Label *export_error = nullptr;
	Label *export_error2 = nullptr;
	Label *export_warning = nullptr;
	HBoxContainer *export_templates_error = nullptr;
	Button *download_templates = nullptr;
	ProgressBar *download_templates_progress = nullptr;
	LinkButton *manage_templates = nullptr;
	PlatformTemplateDownload *template_download = nullptr;
	ConfirmationDialog *go_online_confirm = nullptr;

#ifndef ANDROID_ENABLED
	HBoxContainer *android_sdk_error_container = nullptr;
	LinkButton *setup_android_java_sdk = nullptr;
	void _update_android_sdk_error_container();
#endif

	String default_filename;

	bool exporting = false;

	void _advanced_options_pressed();
	void _options_filter_changed(const String &in_filter);
	void _runnable_pressed();
	void _update_parameters(const String &in_edited_property);
	void _name_changed(const String &in_string_arg);
	void _name_editing_finished();
	void _export_path_changed(const StringName &in_property, const Variant &in_value, const String &in_field, bool in_changing);
	void _add_preset(int in_platform);
	void _edit_preset(int in_index);
	void _duplicate_preset();
	void _delete_preset();
	void _delete_preset_confirm();
	void _update_export_all();

	void _force_update_current_preset_parameters();
	void _update_current_preset();
	void _update_presets();

	void _export_type_changed(int in_which);
	void _filter_changed(const String &in_filter);
	String _get_resource_export_header(EditorExportPreset::ExportFilter in_filter) const;
	void _fill_resource_tree();
	void _setup_item_for_file_mode(TreeItem *in_item, EditorExportPreset::FileExportMode in_mode);
	bool _fill_tree(EditorFileSystemDirectory *in_dir_arg, TreeItem *in_item, Ref<EditorExportPreset> &current, EditorExportPreset::ExportFilter in_export_filter);
	void _propagate_file_export_mode(TreeItem *in_item, EditorExportPreset::FileExportMode in_inherited_export_mode);
	void _tree_changed();
	void _check_propagated_to_item(Object *in_obj, int column);
	void _tree_popup_edited(bool in_arrow_clicked);
	void _set_file_export_mode(int in_id_arg);

	bool updating_patch_delta_filters = false;
	void _patch_delta_encoding_changed(bool in_pressed);
	void _patch_delta_include_filter_changed(const String &in_filter);
	void _patch_delta_exclude_filter_changed(const String &in_filter);
	void _patch_delta_zstd_level_changed(double in_value);
	void _patch_delta_min_reduction_changed(double in_value);
	void _patch_tree_button_clicked(Object *in_item, int in_column, int in_id_arg, int in_mouse_button_index);
	void _patch_tree_item_edited();
	void _patch_file_selected(const String &in_path);
	void _patch_delete_confirmed();
	void _patch_add_pack_pressed();

	Variant get_drag_data_fw(const Point2 &in_point, Control *in_from);
	bool can_drop_data_fw(const Point2 &in_point, const Variant &in_data_arg, Control *in_from) const;
	void drop_data_fw(const Point2 &in_point, const Variant &in_data_arg, Control *in_from);

	EditorFileDialog *export_pck_zip = nullptr;
	EditorFileDialog *export_project = nullptr;

	CheckButton *enc_pck = nullptr;
	CheckButton *enc_directory = nullptr;
	LineEdit *enc_in_filters = nullptr;
	LineEdit *enc_ex_filters = nullptr;
	LineEdit *seed_input = nullptr;

	void _open_export_template_manager();
	void _download_templates();
	void _go_online_and_download();
	void _end_template_download();
	void _cancel_template_download();
	void _template_download_failed(const String &in_reason);

	void _export_pck_zip();
	void _export_pck_zip_selected(const String &in_path);

	void _export_project();
	void _export_project_to_path(const String &in_path);
	void _export_all_dialog();
	void _export_all_dialog_action(const String &in_str);
	void _export_all(bool in_debug);

	void _update_feature_list();
	void _custom_features_changed(const String &in_text);

	bool updating_script_key = false;
	bool updating_enc_filters = false;
	bool updating_seed = false;
	void _enc_pck_changed(bool in_pressed);
	void _enc_directory_changed(bool in_pressed);
	void _enc_filters_changed(const String &in_text);
	void _seed_input_changed(const String &in_text);
	void _script_encryption_key_changed(const String &in_key);
	void _script_encryption_key_visibility_changed(bool in_visible);
	bool _validate_script_encryption_key(const String &in_key);

	void _open_key_help_link();

	void _tab_changed(int);

protected:
	void _notification(int in_what);
	static void register_members();
	virtual void shortcut_input(const Ref<InputEvent> &in_event) override;

public:
	void popup_export();

	void set_export_path(const String &in_value);
	String get_export_path();

	Ref<EditorExportPreset> get_current_preset() const;

	bool is_exporting() const { return exporting; }

	ProjectExportDialog();
};
