/**************************************************************************/
/*  code_file_dialog.cpp                                                  */

#include "code_file_dialog.h"

#include "core/config/project_settings.h"
#include "core/io/dir_access.h"
#include "core/io/file_access.h"
#include "core/object/callable_mp.h"
#include "editor/editor_node.h"
#include "editor/editor_string_names.h"
#include "editor/themes/editor_scale.h"
#include "editor/widgets/editor_file_dialog.h"
#include "editor/widgets/editor_validation_panel.h"
#include "scene/ui/grid_container.h"
#include "scene/ui/line_edit.h"

#include <iterator>

namespace {

// Orblit has no text script language, so a code file is C or C++ for a native extension.
struct CodeFileKind {
	const char *label;
	const char *extension;
	bool is_source;
};

const CodeFileKind code_file_kinds[] = {
	{ TTRC("C++ Source (.cpp)"), "cpp", true },
	{ TTRC("C++ Header (.h)"), "h", false },
	{ TTRC("C++ Header (.hpp)"), "hpp", false },
	{ TTRC("C Source (.c)"), "c", true },
};

int find_code_file_kind(const String &in_extension) {
	for (int i = 0; i < int(std::size(code_file_kinds)); i++) {
		if (in_extension == code_file_kinds[i].extension) {
			return i;
		}
	}
	return -1;
}

} // namespace

String CodeFileDialog::get_header_path(const String &in_source_path) {
	return in_source_path.get_basename() + ".h";
}

String CodeFileDialog::get_starter_text(const String &in_path, bool in_with_header) {
	const int kind = find_code_file_kind(in_path.get_extension());
	if (kind >= 0 && !code_file_kinds[kind].is_source) {
		return "#pragma once\n\n";
	}
	if (in_with_header) {
		return "#include \"" + get_header_path(in_path).get_file() + "\"\n\n";
	}
	return String();
}

String CodeFileDialog::check_path(const String &in_path, bool in_with_header) {
	const String raw = in_path.strip_edges();
	if (raw.is_empty()) {
		return TTRC("Path is empty.");
	}
	if (raw.get_file().get_basename().is_empty()) {
		return TTRC("Filename is empty.");
	}
	if (!raw.get_file().get_basename().is_valid_filename()) {
		return TTRC("Filename is invalid.");
	}
	if (raw.get_file().begins_with(".")) {
		return TTRC("Name begins with a dot.");
	}

	const String path = ProjectSettings::get_singleton()->localize_path(raw);
	if (!path.begins_with("res://")) {
		return TTRC("Path is not local.");
	}
	if (find_code_file_kind(path.get_extension()) < 0) {
		return TTRC("Use .cpp, .h, .hpp or .c.");
	}

	Ref<DirAccess> da = DirAccess::create(DirAccess::ACCESS_RESOURCES);
	if (da->dir_exists(path)) {
		return TTRC("A directory with the same name exists.");
	}
	if (da->file_exists(path)) {
		return TTRC("A file with the same name exists.");
	}
	if (in_with_header && da->file_exists(get_header_path(path))) {
		return TTRC("A header with the same name exists.");
	}
	return String();
}

String CodeFileDialog::_get_path() const {
	return ProjectSettings::get_singleton()->localize_path(file_path->get_text().strip_edges());
}

bool CodeFileDialog::_wants_header() const {
	const int kind = find_code_file_kind(_get_path().get_extension());
	return kind >= 0 && code_file_kinds[kind].is_source && header_check->is_pressed();
}

void CodeFileDialog::_type_changed(int in_index) {
	file_path->set_text(file_path->get_text().get_basename() + "." + code_file_kinds[in_index].extension);
	_path_changed(file_path->get_text());
}

void CodeFileDialog::_path_changed(const String &in_path) {
	// The path is the source of truth, so a typed extension moves the menu with it.
	const int kind = find_code_file_kind(in_path.strip_edges().get_extension());
	type_menu->select(kind);

	const bool is_source = kind >= 0 && code_file_kinds[kind].is_source;
	header_label->set_visible(is_source);
	header_check->set_visible(is_source);
	validation_panel->update();
}

// Selecting the name lets the user type over it as soon as the dialog opens.
void CodeFileDialog::_path_hbox_sorted() {
	if (!is_visible()) {
		return;
	}
	const String text = file_path->get_text();
	file_path->select(text.rfind_char('/') + 1, text.get_basename().length());
	file_path->set_caret_column(text.length());
	file_path->set_caret_column(text.rfind_char('/') + 1);
}

void CodeFileDialog::_browse() {
	file_browse->clear_filters();
	for (const CodeFileKind &kind : code_file_kinds) {
		file_browse->add_filter(String("*.") + kind.extension, TTR(kind.label));
	}
	file_browse->set_current_path(file_path->get_text());
	file_browse->popup_file_dialog();
}

void CodeFileDialog::_path_selected(const String &in_file) {
	file_path->set_text(ProjectSettings::get_singleton()->localize_path(in_file));
	_path_changed(file_path->get_text());
}

void CodeFileDialog::_update_dialog() {
	const bool with_header = _wants_header();
	const String path = _get_path();
	const String error = check_path(path, with_header);
	if (!error.is_empty()) {
		validation_panel->set_message(MSG_ID_PATH, error, EditorValidationPanel::MSG_ERROR);
		validation_panel->set_message(MSG_ID_FILES, String(), EditorValidationPanel::MSG_INFO);
		return;
	}
	if (with_header) {
		validation_panel->set_message(MSG_ID_FILES, vformat(TTR("Will create %s and %s."), path.get_file(), get_header_path(path).get_file()), EditorValidationPanel::MSG_OK);
	}
}

bool CodeFileDialog::_write(const String &in_path) {
	Error err;
	Ref<FileAccess> file = FileAccess::open(in_path, FileAccess::WRITE, &err);
	if (err != OK) {
		EditorNode::get_singleton()->show_warning(TTR("Error writing file:") + "\n" + in_path, TTR("Error!"));
		return false;
	}
	file->store_string(get_starter_text(in_path, _wants_header()));
	return true;
}

void CodeFileDialog::ok_pressed() {
	const String path = _get_path();
	// The header goes first, so the source is the last one to open and the one that shows.
	PackedStringArray created;
	if (_wants_header()) {
		const String header = get_header_path(path);
		if (!_write(header)) {
			return;
		}
		created.push_back(header);
	}
	if (!_write(path)) {
		return;
	}
	created.push_back(path);
	emit_signal("files_created", created);
	hide();
}

void CodeFileDialog::config(const String &in_directory) {
	file_path->set_text(in_directory.path_join("new_script.cpp"));
	file_path->deselect();
	header_check->set_pressed(true);
	_path_changed(file_path->get_text());
}

void CodeFileDialog::_notification(int in_what) {
	if (in_what == NOTIFICATION_THEME_CHANGED) {
		path_button->set_button_icon(get_editor_theme_icon(CACHED_NAME("Folder")));
	}
}

void CodeFileDialog::register_members() {
	ADD_SIGNAL(MethodInfo("files_created", PropertyInfo(Variant::PACKED_STRING_ARRAY, "paths")));
}

CodeFileDialog::CodeFileDialog() {
	GridContainer *grid = heap_new(GridContainer);
	grid->set_columns(2);

	validation_panel = heap_new(EditorValidationPanel);
	validation_panel->add_line(MSG_ID_PATH, TTRC("Script path/name is valid."));
	validation_panel->add_line(MSG_ID_FILES, TTRC("Will create a new file."));
	validation_panel->set_update_callback(member_callable(this, &CodeFileDialog::_update_dialog));
	validation_panel->set_accept_button(get_ok_button());

	Control *spacing = heap_new(Control);
	spacing->set_custom_minimum_size(Size2(0, 10 * EDSCALE));

	VBoxContainer *vb = heap_new(VBoxContainer);
	vb->add_child(grid);
	vb->add_child(spacing);
	vb->add_child(validation_panel);
	add_child(vb);

	type_menu = heap_new(OptionButton);
	type_menu->set_custom_minimum_size(Size2(350, 0) * EDSCALE);
	type_menu->set_h_size_flags(Control::SIZE_EXPAND_FILL);
	type_menu->set_accessibility_name(TTRC("Type:"));
	for (int i = 0; i < int(std::size(code_file_kinds)); i++) {
		type_menu->add_item(TTR(code_file_kinds[i].label), i);
	}
	type_menu->connect(SCENE_NAME(item_selected), member_callable(this, &CodeFileDialog::_type_changed));
	grid->add_child(heap_new(Label(TTR("Type:"))));
	grid->add_child(type_menu);

	HBoxContainer *hb = heap_new(HBoxContainer);
	hb->connect(SCENE_NAME(sort_children), member_callable(this, &CodeFileDialog::_path_hbox_sorted));
	file_path = heap_new(LineEdit);
	file_path->set_accessibility_name(TTRC("Path:"));
	file_path->set_h_size_flags(Control::SIZE_EXPAND_FILL);
	file_path->connect(SCENE_NAME(text_changed), member_callable(this, &CodeFileDialog::_path_changed));
	hb->add_child(file_path);
	register_text_enter(file_path);
	path_button = heap_new(Button);
	path_button->set_accessibility_name(TTRC("Select File"));
	path_button->connect(SCENE_NAME(pressed), member_callable(this, &CodeFileDialog::_browse));
	hb->add_child(path_button);
	grid->add_child(heap_new(Label(TTR("Path:"))));
	grid->add_child(hb);

	header_label = heap_new(Label(TTR("Header:")));
	header_check = heap_new(CheckBox);
	header_check->set_text(TTR("Create matching header"));
	header_check->set_accessibility_name(TTRC("Header:"));
	header_check->set_pressed(true);
	header_check->connect(SCENE_NAME(pressed), member_callable(validation_panel, &EditorValidationPanel::update));
	grid->add_child(header_label);
	grid->add_child(header_check);

	file_browse = heap_new(EditorFileDialog);
	file_browse->set_file_mode(EditorFileDialog::FILE_MODE_SAVE_FILE);
	file_browse->set_title(TTR("Choose Location"));
	file_browse->set_customization_flag_enabled(FileDialog::CUSTOMIZATION_OVERWRITE_WARNING, false);
	file_browse->connect("file_selected", member_callable(this, &CodeFileDialog::_path_selected));
	add_child(file_browse);

	set_ok_button_text(TTR("Create"));
	set_hide_on_ok(false);
	set_title(TTR("New Script..."));
}
