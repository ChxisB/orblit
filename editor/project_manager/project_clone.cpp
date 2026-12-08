/**************************************************************************/
/*  project_clone.cpp                                                     */

#include "project_clone.h"

#include "core/io/dir_access.h"
#include "core/object/callable_mp.h"
#include "core/os/os.h"
#include "editor/editor_string_names.h"
#include "editor/settings/editor_settings.h"
#include "editor/themes/editor_scale.h"
#include "editor/widgets/editor_file_dialog.h"
#include "scene/ui/box_container.h"
#include "scene/ui/button.h"
#include "scene/ui/label.h"
#include "scene/ui/line_edit.h"

String ProjectClone::name_from_url(const String &in_url) {
	String text = in_url.strip_edges();
	while (text.ends_with("/") || text.ends_with("\\")) {
		text = text.substr(0, text.length() - 1);
	}
	text = text.trim_suffix(".git");
	// Both "host/user/repo" and "git@host:user/repo" end in the name after the last separator.
	// A Windows path uses a backslash.
	const int cut = MAX(MAX(text.rfind_char('/'), text.rfind_char(':')), text.rfind_char('\\'));
	return text.substr(cut + 1);
}

bool ProjectClone::is_valid_url(const String &in_url) {
	// A leading dash would pass for an option to git.
	if (in_url.is_empty() || in_url.begins_with("-") || in_url.split_spaces().size() != 1 || in_url.strip_edges() != in_url) {
		return false;
	}
	if (!in_url.contains_char('/') && !in_url.contains_char(':')) {
		return false;
	}
	return !name_from_url(in_url).is_empty();
}

List<String> ProjectClone::make_args(const String &in_url, const String &in_target) {
	List<String> args;
	args.push_back("clone");
	// The separator keeps a hostile address from being read as an option.
	args.push_back("--");
	args.push_back(in_url);
	args.push_back(in_target);
	return args;
}

void ProjectClone::_set_message(const String &in_text, bool in_error_arg) {
	message->set_text(in_text);
	if (in_error_arg) {
		message->add_theme_color_override(SCENE_NAME(font_color), get_theme_color(CACHED_NAME("error_color"), EditorStringName(Editor)));
	} else {
		message->remove_theme_color_override(SCENE_NAME(font_color));
	}
}

void ProjectClone::_update() {
	if (cloning) {
		return;
	}
	const String typed = url->get_text().strip_edges();
	const String parent_dir = folder->get_text();
	String problem;
	if (typed.is_empty()) {
		problem = "";
	} else if (!is_valid_url(typed)) {
		problem = TTR("This does not look like a Git address.");
	} else if (!DirAccess::dir_exists_absolute(parent_dir)) {
		problem = TTR("The folder does not exist.");
	} else if (DirAccess::dir_exists_absolute(parent_dir.path_join(name_from_url(typed)))) {
		problem = vformat(TTR("A folder named \"%s\" is already there."), name_from_url(typed));
	}

	_set_message(problem, true);
	get_ok_button()->set_disabled(typed.is_empty() || !problem.is_empty());
}

void ProjectClone::_browse() {
	if (DirAccess::dir_exists_absolute(folder->get_text())) {
		file_dialog->set_current_dir(folder->get_text());
	}
	file_dialog->popup_file_dialog();
}

void ProjectClone::_folder_chosen(const String &in_dir_arg) {
	folder->set_text(in_dir_arg);
	_update();
}

void ProjectClone::_clone_thread(void *in_self) {
	ProjectClone *self = static_cast<ProjectClone *>(in_self);
	if (OS::get_singleton()->execute("git", make_args(self->clone_url, self->target), &self->git_output, &self->exit_code, true) != OK) {
		self->exit_code = -1;
	}
	member_callable(self, &ProjectClone::_finished).call_deferred();
}

void ProjectClone::_finished() {
	thread.wait_to_finish();
	cloning = false;
	url->set_editable(true);
	folder->set_editable(true);
	// A dialog closed mid-clone must not open a project or show a message the user cannot see.
	if (abandoned) {
		return;
	}
	if (exit_code == 0) {
		hide();
		emit_signal(CACHED_NAME("project_cloned"), target);
		return;
	}

	String last_line;
	for (const String &line : git_output.strip_edges().split("\n")) {
		if (!line.strip_edges().is_empty()) {
			last_line = line.strip_edges();
		}
	}
	_set_message(exit_code < 0 ? TTR("Git could not run. Install Git and try again.") : vformat(TTR("Git stopped: %s"), last_line), true);
	// The fields did not change while cloning, so the button was valid before it. _update would clear the message.
	get_ok_button()->set_disabled(false);
}

void ProjectClone::cancel_pressed() {
	abandoned = cloning;
}

void ProjectClone::ok_pressed() {
	cloning = true;
	abandoned = false;
	clone_url = url->get_text().strip_edges();
	target = folder->get_text().path_join(name_from_url(clone_url));
	git_output.clear();
	url->set_editable(false);
	folder->set_editable(false);
	get_ok_button()->set_disabled(true);
	_set_message(TTR("Cloning. This can take a minute."), false);
	thread.start(_clone_thread, this);
}

void ProjectClone::show_dialog() {
	if (cloning) {
		// A clone is still running. Showing the dialog again follows it to its end.
		abandoned = false;
		popup_centered(Size2(520, 0) * EDSCALE);
		return;
	}
	url->clear();
	folder->set_text(GET_EDITOR_SETTING("filesystem/directories/default_project_path"));
	_set_message("", false);
	_update();
	popup_centered(Size2(520, 0) * EDSCALE);
	url->grab_focus();
}

void ProjectClone::register_members() {
	ADD_SIGNAL(MethodInfo("project_cloned", PropertyInfo(Variant::STRING, "path")));
}

ProjectClone::~ProjectClone() {
	// Quitting mid-clone waits for git, so the thread never outlives the dialog.
	if (thread.is_started()) {
		thread.wait_to_finish();
	}
}

ProjectClone::ProjectClone() {
	set_title(TTRC("Clone a project"));
	set_ok_button_text(TTRC("Clone"));
	set_hide_on_ok(false);

	VBoxContainer *column = heap_new(VBoxContainer);
	add_child(column);

	Label *url_label = heap_new(Label);
	url_label->set_theme_type_variation("FieldLabel");
	url_label->set_text(TTRC("Git address"));
	column->add_child(url_label);

	url = heap_new(LineEdit);
	url->set_placeholder(TTRC("https://github.com/user/project.git"));
	url->set_accessibility_name(TTRC("Git address"));
	url->connect(SCENE_NAME(text_changed), member_callable(this, &ProjectClone::_update).unbind(1));
	column->add_child(url);

	Label *folder_label = heap_new(Label);
	folder_label->set_theme_type_variation("FieldLabel");
	folder_label->set_text(TTRC("Clone into"));
	column->add_child(folder_label);

	HBoxContainer *row = heap_new(HBoxContainer);
	column->add_child(row);

	folder = heap_new(LineEdit);
	folder->set_h_size_flags(Control::SIZE_EXPAND_FILL);
	folder->set_accessibility_name(TTRC("Clone into"));
	folder->connect(SCENE_NAME(text_changed), member_callable(this, &ProjectClone::_update).unbind(1));
	row->add_child(folder);

	Button *browse = heap_new(Button);
	browse->set_text(TTRC("Browse"));
	browse->connect(SCENE_NAME(pressed), member_callable(this, &ProjectClone::_browse));
	row->add_child(browse);

	message = heap_new(Label);
	message->set_theme_type_variation("ProjectFormMessage");
	message->set_focus_mode(Control::FOCUS_ACCESSIBILITY);
	message->set_accessibility_live(AccessibilitySystemEnums::LIVE_POLITE);
	message->set_custom_minimum_size(Size2(200, 0) * EDSCALE);
	message->set_autowrap_mode(TextSystem::AUTOWRAP_WORD_SMART);
	column->add_child(message);

	file_dialog = heap_new(EditorFileDialog);
	file_dialog->set_access(EditorFileDialog::ACCESS_FILESYSTEM);
	file_dialog->set_file_mode(EditorFileDialog::FILE_MODE_OPEN_DIR);
	file_dialog->connect("dir_selected", member_callable(this, &ProjectClone::_folder_chosen));
	add_child(file_dialog);
}
