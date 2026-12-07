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
class LineEdit;

class ScriptCreateDialog : public ConfirmationDialog {
	ORBLIT_CLASS(ScriptCreateDialog, ConfirmationDialog);
	friend class TestScriptCreateDialogAccessor;

	enum {
		MSG_ID_SCRIPT,
		MSG_ID_PATH,
		MSG_ID_BUILT_IN,
		MSG_ID_TEMPLATE,
	};

	EditorValidationPanel *validation_panel = nullptr;
	LineEdit *parent_name = nullptr;
	Button *parent_browse_button = nullptr;
	Button *parent_search_button = nullptr;
	OptionButton *language_menu = nullptr;
	OptionButton *template_menu = nullptr;
	LineEdit *file_path = nullptr;
	LineEdit *built_in_name = nullptr;
	Button *path_button = nullptr;
	EditorFileDialog *file_browse = nullptr;
	CheckBox *built_in = nullptr;
	CheckBox *use_templates = nullptr;
	AcceptDialog *alert = nullptr;
	CreateDialog *select_class = nullptr;

	bool is_browsing_parent = false;
	String path_error;
	String template_inactive_message;
	bool is_new_script_created = true;
	bool is_path_valid = false;
	bool supports_built_in = false;
	bool can_inherit_from_file = false;
	bool is_parent_name_valid = false;
	bool is_built_in = false;
	bool is_using_templates = true;
	bool built_in_enabled = true;
	bool load_enabled = true;
	bool re_check_path = false;
	bool missing_base_dir = false;

	Control *path_controls[2];
	Control *name_controls[2];

	Vector<ScriptLanguage::ScriptTemplate> template_list;
	ScriptLanguage *language = nullptr;

	String base_type;

	void _path_hbox_sorted();
	bool _can_be_built_in();
	ScriptLanguage *_get_selected_language() const;
	void _path_changed(const String &in_path = String());
	void _language_changed(int l = 0);
	void _built_in_pressed();
	void _use_template_pressed();
	bool _validate_parent(const String &in_string_arg);
	String _validate_path(const String &in_path, bool in_file_must_exist, bool *out_path_valid = nullptr);
	void _parent_name_changed(const String &in_parent);
	void _template_changed(int in_template = 0);
	void _browse_path(bool browse_parent, bool in_save);
	void _file_selected(const String &in_file);
	void _create();
	void _browse_class_in_tree();
	virtual void ok_pressed() override;
	void _create_new();
	void _load_exist();
	void _update_template_menu();
	void _update_dialog();
	ScriptLanguage::ScriptTemplate _get_current_template() const;
	Vector<ScriptLanguage::ScriptTemplate> _get_user_templates(const ScriptLanguage *in_language, const StringName &in_object, const String &in_dir_arg, const ScriptLanguage::TemplateLocation &in_origin) const;
	ScriptLanguage::ScriptTemplate _parse_template(const ScriptLanguage *in_language, const String &in_path, const String &in_filename, const ScriptLanguage::TemplateLocation &in_origin, const String &in_inherits) const;
	String _get_script_origin_label(const ScriptLanguage::TemplateLocation &in_origin) const;
	String _adjust_file_path(const String &in_base_path) const;

protected:
	void _notification(int in_what);
	static void register_members();

public:
	// Picks the language by name, before config reads it. A name that is not there changes nothing.
	void select_language(const String &in_name_arg);
	void config(const String &in_base_name, const String &in_base_path, bool in_built_in_enabled = true, bool in_load_enabled = true);
	void set_inheritance_base_type(const String &in_base);
	ScriptCreateDialog();
};
