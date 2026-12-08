/**************************************************************************/
/*  code_file_dialog.h                                                    */

#pragma once

#include "scene/ui/check_box.h"
#include "scene/ui/dialogs.h"
#include "scene/ui/option_button.h"

class Button;
class EditorFileDialog;
class EditorValidationPanel;
class Label;
class LineEdit;

// Asks for the name of a new C or C++ file. A source file can bring a header with the same name.
class CodeFileDialog final : public ConfirmationDialog {
	ORBLIT_CLASS(CodeFileDialog, ConfirmationDialog);

	enum {
		MSG_ID_PATH,
		MSG_ID_FILES,
	};

	OptionButton *type_menu = nullptr;
	LineEdit *file_path = nullptr;
	Button *path_button = nullptr;
	CheckBox *header_check = nullptr;
	Label *header_label = nullptr;
	EditorFileDialog *file_browse = nullptr;
	EditorValidationPanel *validation_panel = nullptr;

	String _get_path() const;
	bool _wants_header() const;
	void _type_changed(int in_index);
	void _path_changed(const String &in_path);
	void _path_hbox_sorted();
	void _browse();
	void _path_selected(const String &in_file);
	void _update_dialog();
	bool _write(const String &in_path);
	void ok_pressed() override;

protected:
	void _notification(int in_what);
	static void register_members();

public:
	// Empty when the path can be created. Otherwise the reason it cannot.
	static String check_path(const String &in_path, bool in_with_header);
	static String get_header_path(const String &in_source_path);
	// The text a new file starts with, so a source includes the header made beside it.
	static String get_starter_text(const String &in_path, bool in_with_header);

	void config(const String &in_directory);

	CodeFileDialog();
};
