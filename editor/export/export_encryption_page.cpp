/**************************************************************************/
/*  export_encryption_page.cpp                                            */

#include "export_encryption_page.h"

#include "core/object/callable_mp.h"
#include "core/os/os.h"
#include "core/version.h"
#include "editor/editor_node.h"
#include "editor/editor_string_names.h"
#include "editor/export/export_dialog_host.h"
#include "editor/export/export_preset_rules.h"
#include "editor/export/export_widgets.h"
#include "scene/ui/box_container.h"
#include "scene/ui/check_button.h"
#include "scene/ui/label.h"
#include "scene/ui/line_edit.h"
#include "scene/ui/link_button.h"

ExportEncryptionPage::ExportEncryptionPage(ExportDialogHost *in_host) {
	host = in_host;
	set_name(TTRC("Encryption"));
	VBoxContainer *column = export_widgets::add_scroll_column(this);

	_build_toggles(column);
	_build_filters(column);
	_build_key(column);
	_build_seed(column);
	_build_note(column);
}

void ExportEncryptionPage::_build_toggles(VBoxContainer *in_column) {
	encrypt_pack = export_widgets::make_check_button(TTRC("Encrypt Exported PCK"));
	encrypt_pack->connect(SCENE_NAME(toggled), member_callable(this, &ExportEncryptionPage::_encrypt_pack_toggled));
	in_column->add_child(encrypt_pack);

	encrypt_directory = export_widgets::make_check_button(TTRC("Encrypt Index (File Names and Info)"));
	encrypt_directory->connect(SCENE_NAME(toggled), member_callable(this, &ExportEncryptionPage::_encrypt_directory_toggled));
	in_column->add_child(encrypt_directory);
}

void ExportEncryptionPage::_build_filters(VBoxContainer *in_column) {
	include_filters = export_widgets::make_named_line_edit(TTRC("Include Filters"));
	include_filters->connect(SCENE_NAME(text_changed), member_callable(this, &ExportEncryptionPage::_filters_changed));
	in_column->add_margin_child(TTRC("Filters to include files/folders\n(comma-separated, e.g: *.oscn, *.ores, scenes/*)"), include_filters);

	exclude_filters = export_widgets::make_named_line_edit(TTRC("Exclude Filters"));
	exclude_filters->connect(SCENE_NAME(text_changed), member_callable(this, &ExportEncryptionPage::_filters_changed));
	in_column->add_margin_child(TTRC("Filters to exclude files/folders\n(comma-separated, e.g: *.ctex, *.import, music/*)"), exclude_filters);
}

void ExportEncryptionPage::_build_key(VBoxContainer *in_column) {
	key_edit = export_widgets::make_named_line_edit(TTRC("Encryption Key (256-bits as hexadecimal):"));
	key_edit->set_h_size_flags(Control::SIZE_EXPAND_FILL);
	key_edit->set_secret(true);
	key_edit->connect(SCENE_NAME(text_changed), member_callable(this, &ExportEncryptionPage::_key_changed));

	show_key = heap_new(Button);
	show_key->set_toggle_mode(true);
	show_key->connect(SCENE_NAME(toggled), member_callable(this, &ExportEncryptionPage::_key_visibility_changed));

	HBoxContainer *row = heap_new(HBoxContainer);
	row->add_child(key_edit);
	row->add_child(show_key);
	in_column->add_margin_child(TTRC("Encryption Key (256-bits as hexadecimal):"), row);

	key_error = export_widgets::make_focusable_label();
	key_error->hide();
	in_column->add_child(key_error);
}

void ExportEncryptionPage::_build_seed(VBoxContainer *in_column) {
	seed_edit = export_widgets::make_named_line_edit(TTRC("Initialization vector seed"));
	seed_edit->connect(SCENE_NAME(text_changed), member_callable(this, &ExportEncryptionPage::_seed_changed));
	in_column->add_margin_child(TTRC("Initialization vector seed"), seed_edit);
}

void ExportEncryptionPage::_build_note(VBoxContainer *in_column) {
	Label *note = export_widgets::make_focusable_label();
	note->set_text(TTRC("Note: Encryption key needs to be stored in the binary,\nyou need to build the export templates from source."));
	in_column->add_child(note);

	LinkButton *more = heap_new(LinkButton);
	more->set_text(TTRC("More Info..."));
	more->connect(SCENE_NAME(pressed), member_callable(this, &ExportEncryptionPage::_open_key_help));
	in_column->add_child(more);
}

void ExportEncryptionPage::_notification(int in_what) {
	switch (in_what) {
		case NOTIFICATION_THEME_CHANGED: {
			_key_visibility_changed(show_key->is_pressed());
			key_error->add_theme_color_override(SCENE_NAME(font_color), EditorNode::get_singleton()->get_editor_theme()->get_color(CACHED_NAME("error_color"), EditorStringName(Editor)));
		} break;

		case NOTIFICATION_TRANSLATION_CHANGED: {
			key_error->set_text(String::utf8("•  ") + TTR("Invalid Encryption Key (must be 64 hexadecimal characters long)"));
		} break;
	}
}

void ExportEncryptionPage::show_preset(const Ref<EditorExportPreset> &in_preset) {
	_show_values(in_preset);
	_show_availability(in_preset);
}

void ExportEncryptionPage::_show_values(const Ref<EditorExportPreset> &in_preset) {
	if (!typing_filters) {
		include_filters->set_text(in_preset->get_enc_in_filters_str());
		exclude_filters->set_text(in_preset->get_enc_ex_filters_str());
	}
	encrypt_pack->set_pressed(in_preset->get_enc_pck());
	encrypt_directory->set_pressed(in_preset->get_enc_directory());
	if (!typing_seed) {
		seed_edit->set_text(itos(in_preset->get_seed()));
	}
	if (!typing_key) {
		key_edit->set_text(in_preset->get_script_encryption_key());
	}
}

void ExportEncryptionPage::_show_availability(const Ref<EditorExportPreset> &in_preset) {
	const bool encrypted = in_preset->get_enc_pck();
	encrypt_directory->set_disabled(!encrypted);
	include_filters->set_editable(encrypted);
	exclude_filters->set_editable(encrypted);
	key_edit->set_editable(encrypted);
	show_key->set_disabled(!encrypted);
	seed_edit->set_editable(encrypted);
	key_error->set_visible(encrypted && !export_preset_rules::is_valid_encryption_key(in_preset->get_script_encryption_key()));
}

void ExportEncryptionPage::hide_key() {
	show_key->set_pressed(false);
}

void ExportEncryptionPage::_reload_keeping(bool &in_typing) {
	const ExportScopedFlag typing(in_typing);
	host->reload_current_preset();
}

void ExportEncryptionPage::_encrypt_pack_toggled(bool in_pressed) {
	if (host->is_filling()) {
		return;
	}
	const Ref<EditorExportPreset> current = host->get_current_preset();
	RETURN_IF(current.is_null());

	current->set_enc_pck(in_pressed);
	if (!in_pressed) {
		hide_key();
	}
	host->reload_current_preset();
}

void ExportEncryptionPage::_encrypt_directory_toggled(bool in_pressed) {
	if (host->is_filling()) {
		return;
	}
	const Ref<EditorExportPreset> current = host->get_current_preset();
	RETURN_IF(current.is_null());

	current->set_enc_directory(in_pressed);
	host->reload_current_preset();
}

void ExportEncryptionPage::_filters_changed(const String &in_text) {
	if (host->is_filling()) {
		return;
	}
	const Ref<EditorExportPreset> current = host->get_current_preset();
	RETURN_IF(current.is_null());

	current->set_enc_in_filters_str(include_filters->get_text());
	current->set_enc_ex_filters_str(exclude_filters->get_text());
	_reload_keeping(typing_filters);
}

void ExportEncryptionPage::_key_changed(const String &in_key) {
	if (host->is_filling()) {
		return;
	}
	const Ref<EditorExportPreset> current = host->get_current_preset();
	RETURN_IF(current.is_null());

	current->set_script_encryption_key(in_key);
	_reload_keeping(typing_key);
}

void ExportEncryptionPage::_seed_changed(const String &in_text) {
	if (host->is_filling()) {
		return;
	}
	const Ref<EditorExportPreset> current = host->get_current_preset();
	RETURN_IF(current.is_null());

	current->set_seed(seed_edit->get_text().to_int());
	_reload_keeping(typing_seed);
}

void ExportEncryptionPage::_key_visibility_changed(bool in_visible) {
	show_key->set_button_icon(get_editor_theme_icon(in_visible ? CACHED_NAME("GuiVisibilityVisible") : CACHED_NAME("GuiVisibilityHidden")));
	show_key->set_tooltip_text(in_visible ? TTRC("Hide encryption key") : TTRC("Show encryption key"));
	key_edit->set_secret(!in_visible);
}

void ExportEncryptionPage::_open_key_help() {
	OS::get_singleton()->shell_open(vformat("%s/engine_details/development/compiling/compiling_with_script_encryption_key.html", ORBLIT_VERSION_DOCS_URL));
}
