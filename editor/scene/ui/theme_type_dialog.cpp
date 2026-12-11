/**************************************************************************/
/*  theme_type_dialog.cpp                                                 */

#include "core/object/callable_mp.h"
#include "core/object/class_registry.h"
#include "editor/scene/ui/theme_editor_plugin.h"
#include "editor/widgets/filter_line_edit.h"
#include "scene/theme/theme_db.h"
#include "scene/ui/item_list.h"
#include "scene/ui/label.h"

Vector<StringName> ThemeTypeDialog::_list_matching_types(const String &in_filter) const {
	List<StringName> known_types;
	ThemeDB::get_singleton()->get_default_theme()->get_type_list(&known_types);
	if (include_own_types) {
		edited_theme->get_type_list(&known_types);
	}
	known_types.sort_custom<StringName::AlphCompare>();

	// The default theme and the edited theme can share a type. The list shows it once.
	Vector<StringName> matches;
	for (const StringName &type : known_types) {
		if (in_filter.is_subsequence_ofn(String(type)) && !matches.has(type)) {
			matches.append(type);
		}
	}
	return matches;
}

void ThemeTypeDialog::_update_add_type_options(const String &in_filter) {
	add_type_options->clear();
	for (const StringName &type : _list_matching_types(in_filter)) {
		add_type_options->add_item(type, get_theme_type_icon(type, get_editor_theme_icon(CACHED_NAME("NodeDisabled"))));
	}
}

void ThemeTypeDialog::_dialog_about_to_show() {
	_update_add_type_options();
	add_type_filter->set_text("");
	add_type_filter->grab_focus();
}

void ThemeTypeDialog::ok_pressed() {
	_add_type_selected(add_type_filter->get_text().strip_edges());
}

void ThemeTypeDialog::_add_type_filter_cbk(const String &in_value) {
	_update_add_type_options(in_value);
}

void ThemeTypeDialog::_add_type_options_cbk(int in_index) {
	const String picked_name = add_type_options->get_item_text(in_index);
	add_type_filter->set_text(picked_name);
	add_type_filter->set_caret_column(picked_name.length());
}

void ThemeTypeDialog::_add_type_dialog_entered(const String &in_value) {
	_add_type_selected(Theme::validate_type_name(in_value));
}

void ThemeTypeDialog::_add_type_dialog_activated(int in_index) {
	_add_type_selected(add_type_options->get_item_text(in_index));
}

void ThemeTypeDialog::_add_type_selected(const String &in_type_name) {
	pre_submitted_value = in_type_name;

	// An empty name is allowed, but only after the user confirms it.
	if (!in_type_name.is_empty()) {
		_add_type_confirmed();
		return;
	}
	add_type_confirmation->popup_centered();
}

// The signal carries the name that _add_type_selected stored.
void ThemeTypeDialog::_add_type_confirmed() {
	emit_signal(CACHED_NAME("type_selected"), pre_submitted_value);
	hide();
}

void ThemeTypeDialog::_notification(int in_what) {
	if (in_what == NOTIFICATION_POSTINITIALIZE) {
		connect("about_to_popup", member_callable(this, &ThemeTypeDialog::_dialog_about_to_show));
	} else if (in_what == NOTIFICATION_THEME_CHANGED) {
		_update_add_type_options();
	} else if (in_what == NOTIFICATION_VISIBILITY_CHANGED && is_visible()) {
		add_type_filter->grab_focus();
	}
}

void ThemeTypeDialog::register_members() {
	ADD_SIGNAL(MethodInfo("type_selected", PropertyInfo(Variant::STRING, "type_name")));
}

void ThemeTypeDialog::set_edited_theme(const Ref<Theme> &in_theme) {
	edited_theme = in_theme;
}

void ThemeTypeDialog::set_include_own_types(bool in_enable) {
	include_own_types = in_enable;
}

ThemeTypeDialog::ThemeTypeDialog() {
	set_hide_on_ok(false);

	add_type_confirmation = heap_new(ConfirmationDialog);
	add_type_confirmation->set_title(TTRC("Type name is empty!"));
	add_type_confirmation->set_text(TTRC("Are you sure you want to create an empty type?"));
	add_type_confirmation->set_flag(Window::FLAG_RESIZE_DISABLED, true);
	add_type_confirmation->connect(SCENE_NAME(confirmed), member_callable(this, &ThemeTypeDialog::_add_type_confirmed));

	VBoxContainer *content = heap_new(VBoxContainer);
	add_child(content);
	add_child(add_type_confirmation);

	Label *filter_caption = heap_new(Label);
	filter_caption->set_text(TTRC("Filter the list of types or create a new custom type:"));
	content->add_child(filter_caption);

	add_type_filter = heap_new(FilterLineEdit);
	content->add_child(add_type_filter);
	add_type_filter->connect(SCENE_NAME(text_changed), member_callable(this, &ThemeTypeDialog::_add_type_filter_cbk));
	add_type_filter->connect(SCENE_NAME(text_submitted), member_callable(this, &ThemeTypeDialog::_add_type_dialog_entered));

	Label *options_caption = heap_new(Label);
	options_caption->set_text(TTRC("Available Node-based types:"));
	content->add_child(options_caption);

	MarginContainer *options_frame = heap_new(MarginContainer);
	options_frame->set_v_size_flags(Control::SIZE_EXPAND_FILL);
	options_frame->set_theme_type_variation("NoBorderHorizontalWindow");
	content->add_child(options_frame);

	add_type_options = heap_new(ItemList);
	// Arrow keys typed in the filter move through the list.
	add_type_filter->set_forward_control(add_type_options);
	add_type_options->set_scroll_hint_mode(ItemList::SCROLL_HINT_MODE_BOTH);
	add_type_options->set_auto_translate_mode(AUTO_TRANSLATE_MODE_DISABLED);
	options_frame->add_child(add_type_options);
	add_type_options->connect(SCENE_NAME(item_selected), member_callable(this, &ThemeTypeDialog::_add_type_options_cbk));
	add_type_options->connect("item_activated", member_callable(this, &ThemeTypeDialog::_add_type_dialog_activated));
}
