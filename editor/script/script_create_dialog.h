/**************************************************************************/
/*  script_create_dialog.h                                                */

#pragma once

#include "core/object/script_language.h"
#include "scene/ui/check_box.h"
#include "scene/ui/dialogs.h"
#include "scene/ui/option_button.h"

class CreateDialog;
class EditorFileDialog;
class EditorValidationPanel;
class GridContainer;
class LineEdit;
class ScriptTemplateChoice;

// Attaches a script to a node: a new file, a built-in one or an existing one.
class ScriptCreateDialog : public ConfirmationDialog {
	ORBLIT_CLASS(ScriptCreateDialog, ConfirmationDialog);
	friend class TestScriptCreateDialogAccessor;

	// Lines of the validation panel, top to bottom.
	enum {
		MSG_ID_SCRIPT,
		MSG_ID_PATH,
		MSG_ID_BUILT_IN,
		MSG_ID_TEMPLATE,
	};

	// The form, in the order of its rows.
	OptionButton *language_menu = nullptr;
	LineEdit *parent_name = nullptr;
	Button *parent_search_button = nullptr;
	Button *parent_browse_button = nullptr;
	CheckBox *use_templates = nullptr;
	OptionButton *template_menu = nullptr;
	CheckBox *built_in = nullptr;
	LineEdit *file_path = nullptr;
	Button *path_button = nullptr;
	LineEdit *built_in_name = nullptr;
	// A built-in script shows the name row in place of the path row.
	Control *path_controls[2] = {};
	Control *name_controls[2] = {};
	EditorValidationPanel *validation_panel = nullptr;

	CreateDialog *select_class = nullptr;
	EditorFileDialog *file_browse = nullptr;
	AcceptDialog *alert = nullptr;

	// Set by the caller.
	String base_type = "Object";
	bool built_in_enabled = true;
	bool load_enabled = true;

	// Set by the language.
	ScriptLanguage *language = nullptr;
	bool supports_built_in = false;
	bool can_inherit_from_file = false;

	// Set by what the form holds.
	bool is_built_in = false;
	bool is_using_templates = true;
	bool is_browsing_parent = false;
	bool is_parent_name_valid = false;
	bool is_path_valid = false;
	bool is_new_script_created = true;
	bool missing_base_dir = false;
	bool re_check_path = false;
	String path_error;
	String template_inactive_message;
	Vector<ScriptLanguage::ScriptTemplate> template_list;

	void _build_language_row(GridContainer *in_grid);
	void _build_inherits_row(GridContainer *in_grid);
	void _build_template_row(GridContainer *in_grid);
	void _build_built_in_row(GridContainer *in_grid);
	void _build_path_row(GridContainer *in_grid);
	void _build_name_row(GridContainer *in_grid);
	void _build_popups();

	void _restore_language();
	void _set_language_icon(int in_index, int in_max_width);
	void _apply_theme();
	void _path_hbox_sorted();

	[[nodiscard]] bool _can_be_built_in() const;
	[[nodiscard]] ScriptLanguage *_get_selected_language() const;
	[[nodiscard]] String _adjust_file_path(const String &in_base_path) const;
	[[nodiscard]] bool _validate_parent(const String &in_parent);
	[[nodiscard]] String _validate_path(const String &in_path, bool in_file_must_exist, bool *out_path_valid = nullptr);
	[[nodiscard]] String _check_on_disk(const String &in_path, bool in_file_must_exist);
	[[nodiscard]] String _check_language(const String &in_path) const;

	void _language_changed(int in_index = 0);
	void _parent_name_changed(const String &in_parent);
	void _template_changed(int in_template = 0);
	void _built_in_pressed();
	void _use_template_pressed();
	void _path_changed(const String &in_path = String());
	void _browse_path(bool in_browse_parent, bool in_save);
	void _browse_class_in_tree();
	void _file_selected(const String &in_file);
	void _create();

	void _update_template_menu();
	void _fill_template_menu();
	void _add_template_group(ScriptLanguage::TemplateLocation in_location, const String &in_title, const Vector<String> &in_hierarchy, ScriptTemplateChoice &r_choice);
	[[nodiscard]] Vector<ScriptLanguage::ScriptTemplate> _templates_for(const String &in_class_name, ScriptLanguage::TemplateLocation in_location) const;
	void _add_template_item(ScriptLanguage::ScriptTemplate &r_template);
	[[nodiscard]] ScriptLanguage::ScriptTemplate _get_current_template() const;
	void _remember_template(const ScriptLanguage::ScriptTemplate &in_template);

	void _update_dialog();
	void _report_path_and_parent();
	void _sync_path_editing();
	void _report_built_in();
	void _sync_new_or_existing_file();
	void _sync_template_state();

	virtual void ok_pressed() override;
	void _create_new();
	void _load_exist();
	void _finish(const Ref<Resource> &in_script);
	void _show_alert(const String &in_message);

protected:
	void _notification(int in_what);
	static void register_members();

public:
	void config(const String &in_base_name, const String &in_base_path, bool in_built_in_enabled = true, bool in_load_enabled = true);
	void set_inheritance_base_type(const String &in_base);
	ScriptCreateDialog();
};
