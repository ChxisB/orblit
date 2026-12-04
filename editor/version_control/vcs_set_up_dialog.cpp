/**************************************************************************/
/*  vcs_set_up_dialog.cpp                                                 */

#include "vcs_set_up_dialog.h"

#include "core/object/callable_mp.h"
#include "core/os/os.h"
#include "editor/editor_node.h"
#include "editor/editor_string_names.h"
#include "editor/settings/editor_settings.h"
#include "editor/version_control/vcs_widgets.h"
#include "editor/widgets/editor_file_dialog.h"
#include "scene/scene_string_names.h"
#include "scene/ui/separator.h"

// Where the key pickers start.
static String vcs_home_dir() {
	OS *os = OS::get_singleton();
	return os->has_environment("HOME") ? os->get_environment("HOME") : os->get_system_dir(OS::SYSTEM_DIR_DOCUMENTS);
}

VCSSetUpDialog::VCSSetUpDialog() {
	set_title(TTR("Local Settings"));
	set_min_size(Size2(600, 100));
	add_cancel_button("Cancel");
	set_hide_on_ok(true);
	get_ok_button()->set_text(TTR("Apply"));

	VBoxContainer *content = heap_new(VBoxContainer);
	content->set_alignment(BoxContainer::ALIGNMENT_CENTER);
	add_child(content);

	_build_provider_rows(content);
	content->add_child(heap_new(HSeparator));
	_build_login(content);

	for (LineEdit *field : { username, password, public_key_path, private_key_path, passphrase }) {
		field->connect(SCENE_NAME(text_changed), member_callable(this, &VCSSetUpDialog::_update_warning).unbind(1));
	}
	_update_warning();
}

void VCSSetUpDialog::_build_provider_rows(Entity *in_parent) {
	HBoxContainer *provider_row = vcs_widgets::add_row(in_parent);
	vcs_widgets::add_caption(provider_row, TTR("VCS Provider"));
	provider_select = heap_new(OptionButton);
	provider_select->set_h_size_flags(Control::SIZE_EXPAND_FILL);
	provider_row->add_child(provider_select);

	HBoxContainer *connect_row = vcs_widgets::add_row(in_parent);
	vcs_widgets::add_caption(connect_row, TTR("Connect to VCS"));
	connect_toggle = heap_new(CheckButton);
	connect_toggle->set_h_size_flags(Control::SIZE_EXPAND_FILL);
	connect_toggle->set_pressed_no_signal(false);
	connect_row->add_child(connect_toggle);
}

void VCSSetUpDialog::_build_login(Entity *in_parent) {
	VBoxContainer *login = heap_new(VBoxContainer);
	login->set_alignment(BoxContainer::ALIGNMENT_CENTER);
	in_parent->add_child(login);

	Label *heading = vcs_widgets::add_caption(login, TTR("Remote Login"));
	heading->set_horizontal_alignment(HORIZONTAL_ALIGNMENT_CENTER);

	username = vcs_widgets::add_field(login, TTR("Username"));
	username->set_text(GET_EDITOR_SETTING("version_control/username"));
	password = vcs_widgets::add_field(login, TTR("Password"));
	password->set_secret(true);

	public_key_path = _add_key_row(login,
			{ TTR("SSH Public Key Path"), "version_control/ssh_public_key_path", TTRC("SSH Public Key Path"),
					TTR("Select SSH public key path"), TTRC("Select SSH public key path") });
	private_key_path = _add_key_row(login,
			{ TTR("SSH Private Key Path"), "version_control/ssh_private_key_path", TTRC("SSH Private Key Path"),
					TTR("Select SSH private key path"), "" });

	passphrase = vcs_widgets::add_field(login, TTR("SSH Passphrase"));
	passphrase->set_secret(true);
	passphrase->set_accessibility_name(TTRC("SSH Passphrase"));

	warning = vcs_widgets::add_caption(login, "");
	warning->set_focus_mode(Control::FOCUS_ACCESSIBILITY);
	warning->set_horizontal_alignment(HORIZONTAL_ALIGNMENT_CENTER);
}

LineEdit *VCSSetUpDialog::_add_key_row(Entity *in_parent, const KeyRow &in_row) {
	HBoxContainer *row = vcs_widgets::add_row(in_parent);
	vcs_widgets::add_caption(row, in_row.caption);
	HBoxContainer *entry = vcs_widgets::add_row(row);

	LineEdit *path = heap_new(LineEdit);
	path->set_h_size_flags(Control::SIZE_EXPAND_FILL);
	path->set_accessibility_name(in_row.field_name);
	path->set_text(GET_EDITOR_SETTING(in_row.setting));
	entry->add_child(path);

	FileDialog *picker = heap_new(EditorFileDialog);
	picker->set_access(FileDialog::ACCESS_FILESYSTEM);
	picker->set_file_mode(FileDialog::FILE_MODE_OPEN_FILE);
	picker->set_show_hidden_files(true);
	picker->set_current_dir(vcs_home_dir());
	picker->connect(CACHED_NAME("file_selected"), member_callable(path, &LineEdit::set_text));
	entry->add_child(picker);

	Button *browse = heap_new(Button);
	browse->connect(SCENE_NAME(pressed), member_callable(this, &VCSSetUpDialog::_browse).bind(picker));
	browse->set_tooltip_text(in_row.browse_tooltip);
	if (!in_row.browse_name.is_empty()) {
		browse->set_accessibility_name(in_row.browse_name);
	}
	entry->add_child(browse);
	browse_buttons.push_back(browse);

	return path;
}

void VCSSetUpDialog::_browse(Object *in_picker) {
	FileDialog *file_dialog = Object::cast_to<FileDialog>(in_picker);
	RETURN_IF_NULL(file_dialog);

	file_dialog->popup_centered_ratio();
}

void VCSSetUpDialog::_update_warning() {
	if (!credentials().is_blank()) {
		warning->set_text("");
		return;
	}
	const Color color = EditorNode::get_singleton()->get_editor_theme()->get_color(CACHED_NAME("warning_color"), EditorStringName(Editor));
	warning->add_theme_color_override(SCENE_NAME(font_color), color);
	warning->set_text(TTR("Remote settings are empty. VCS features that use the network may not work."));
}

String VCSSetUpDialog::selected_provider() const {
	return provider_select->get_item_text(provider_select->get_selected_id());
}

vcs_rules::Credentials VCSSetUpDialog::credentials() const {
	return {
		username->get_text(),
		password->get_text(),
		public_key_path->get_text(),
		private_key_path->get_text(),
		passphrase->get_text(),
	};
}

void VCSSetUpDialog::set_providers(const List<StringName> &in_names) {
	provider_select->clear();
	for (const StringName &name : in_names) {
		provider_select->add_item(name);
	}
}

void VCSSetUpDialog::set_vcs_active(bool in_active) {
	get_ok_button()->set_disabled(!in_active);
	provider_select->set_disabled(in_active);
	connect_toggle->set_pressed_no_signal(in_active);
}

void VCSSetUpDialog::refresh_icons() {
	const Ref<Texture> folder = EditorNode::get_singleton()->get_gui_base()->get_editor_theme_icon("Folder");
	for (Button *browse : browse_buttons) {
		browse->set_button_icon(folder);
	}
}
