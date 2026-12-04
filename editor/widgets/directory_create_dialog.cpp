/**************************************************************************/
/*  directory_create_dialog.cpp                                           */

#include "directory_create_dialog.h"

#include "core/io/dir_access.h"
#include "core/object/callable_mp.h"
#include "editor/editor_node.h"
#include "editor/themes/editor_scale.h"
#include "editor/widgets/editor_validation_panel.h"
#include "scene/ui/box_container.h"
#include "scene/ui/label.h"
#include "scene/ui/line_edit.h"

String DirectoryCreateDialog::_sanitize_input(const String &in_path) const {
	String path = in_path.strip_edges();
	if (mode == MODE_DIRECTORY) {
		path = path.trim_suffix("/");
	}
	return path;
}

String DirectoryCreateDialog::_validate_path(const String &in_path) const {
	if (in_path.is_empty()) {
		return TTR("Name cannot be empty.");
	}
	if (mode == MODE_FILE && in_path.ends_with("/")) {
		return TTR("File name can't end with /.");
	}

	const PackedStringArray splits = in_path.split("/");
	for (int i = 0; i < splits.size(); i++) {
		const String &part = splits[i];
		bool is_file = mode == MODE_FILE && i == splits.size() - 1;

		if (part.is_empty()) {
			if (is_file) {
				return TTR("File name cannot be empty.");
			} else {
				return TTR("Folder name cannot be empty.");
			}
		}
		if (part.contains_char('\\') || part.contains_char(':') || part.contains_char('*') ||
				part.contains_char('|') || part.contains_char('>') || part.ends_with(".") || part.ends_with(" ")) {
			if (is_file) {
				return TTR("File name contains invalid characters.");
			} else {
				return TTR("Folder name contains invalid characters.");
			}
		}
		if (part[0] == '.') {
			if (is_file) {
				return TTR("File name begins with a dot.");
			} else {
				return TTR("Folder name begins with a dot.");
			}
		}
	}

	Ref<DirAccess> da = DirAccess::create(DirAccess::ACCESS_RESOURCES);
	da->change_dir(base_dir);
	if (da->file_exists(in_path)) {
		return TTR("File with that name already exists.");
	}
	if (da->dir_exists(in_path)) {
		return TTR("Folder with that name already exists.");
	}

	return String();
}

void DirectoryCreateDialog::_on_dir_path_changed() {
	const String path = _sanitize_input(dir_path->get_text());
	const String error = _validate_path(path);

	if (error.is_empty()) {
		if (path.contains_char('/')) {
			if (mode == MODE_DIRECTORY) {
				validation_panel->set_message(EditorValidationPanel::MSG_ID_DEFAULT, TTRC("Using slashes in folder names will create subfolders recursively."), EditorValidationPanel::MSG_OK);
			} else {
				validation_panel->set_message(EditorValidationPanel::MSG_ID_DEFAULT, TTRC("Using slashes in path will create the file in subfolder, creating new subfolders if necessary."), EditorValidationPanel::MSG_OK);
			}
		} else if (mode == MODE_FILE) {
			validation_panel->set_message(EditorValidationPanel::MSG_ID_DEFAULT, TTRC("File name is valid."), EditorValidationPanel::MSG_OK);
		}
	} else {
		validation_panel->set_message(EditorValidationPanel::MSG_ID_DEFAULT, error, EditorValidationPanel::MSG_ERROR);
	}
}

void DirectoryCreateDialog::ok_pressed() {
	const String path = _sanitize_input(dir_path->get_text());

	// The OK button should be disabled if the path is invalid, but just in case.
	const String error = _validate_path(path);
	RETURN_IF_MSG(!error.is_empty(), error);

	accept_callback.call(base_dir.path_join(path));
	hide();
}

void DirectoryCreateDialog::_post_popup() {
	ConfirmationDialog::_post_popup();
	dir_path->grab_focus();
}

void DirectoryCreateDialog::config(const String &in_base_dir, const Callable &in_accept_callback, int in_mode, const String &in_title, const String &in_default_name) {
	set_title(in_title);
	base_dir = in_base_dir;
	base_path_label->set_text(vformat(TTR("Base path: %s"), base_dir));
	accept_callback = in_accept_callback;
	mode = in_mode;

	dir_path->set_text(in_default_name);
	validation_panel->update();

	if (in_mode == MODE_FILE) {
		int extension_pos = in_default_name.rfind_char('.');
		if (extension_pos > -1) {
			dir_path->select(0, extension_pos);
			return;
		}
	}
	dir_path->select_all();
}

DirectoryCreateDialog::DirectoryCreateDialog() {
	set_min_size(Size2i(480, 0) * EDSCALE);

	VBoxContainer *vb = heap_new(VBoxContainer);
	add_child(vb);

	base_path_label = heap_new(Label);
	base_path_label->set_focus_mode(Control::FOCUS_ACCESSIBILITY);
	base_path_label->set_text_overrun_behavior(TextSystem::OVERRUN_TRIM_WORD_ELLIPSIS);
	vb->add_child(base_path_label);

	Label *name_label = heap_new(Label);
	name_label->set_text(TTR("Name:"));
	name_label->set_theme_type_variation("HeaderSmall");
	vb->add_child(name_label);

	dir_path = heap_new(LineEdit);
	dir_path->set_accessibility_name(TTRC("Name:"));
	vb->add_child(dir_path);
	register_text_enter(dir_path);

	Control *spacing = heap_new(Control);
	spacing->set_custom_minimum_size(Size2(0, 10 * EDSCALE));
	vb->add_child(spacing);

	validation_panel = heap_new(EditorValidationPanel);
	vb->add_child(validation_panel);
	validation_panel->add_line(EditorValidationPanel::MSG_ID_DEFAULT, TTRC("Folder name is valid."));
	validation_panel->set_update_callback(member_callable(this, &DirectoryCreateDialog::_on_dir_path_changed));
	validation_panel->set_accept_button(get_ok_button());

	dir_path->connect(SCENE_NAME(text_changed), member_callable(validation_panel, &EditorValidationPanel::update).unbind(1));
}
