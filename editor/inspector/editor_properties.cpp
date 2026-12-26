/**************************************************************************/
/*  editor_properties.cpp                                                 */

#include "editor_properties.h"

#include "core/config/project_settings.h"
#include "core/input/input_map.h"
#include "core/io/marshalls.h"
#include "core/io/resource_loader.h"
#include "core/object/callable_mp.h"
#include "core/object/class_registry.h"
#include "editor/editor_node.h"
#include "editor/editor_string_names.h"
#include "editor/inspector/editor_properties_vector.h"
#include "editor/inspector/editor_property_array.h"
#include "editor/inspector/editor_property_dictionary.h"
#include "editor/inspector/editor_property_localizable_string.h"
#include "editor/inspector/editor_property_rules.h"
#include "editor/script/syntax_highlighters.h"
#include "editor/settings/editor_settings.h"
#include "editor/themes/editor_scale.h"
#include "editor/translations/editor_locale_dialog.h"
#include "editor/widgets/create_dialog.h"
#include "editor/widgets/editor_color_capsule.h"
#include "editor/widgets/editor_file_dialog.h"
#include "editor/widgets/editor_variant_type_selectors.h"
#include "scene/resources/font.h"
#include "scene/ui/box_container.h"
#include "scene/ui/check_box.h"
#include "scene/ui/check_button.h"
#include "scene/ui/color_picker.h"
#include "scene/ui/dialogs.h"
#include "scene/ui/label.h"
#include "scene/ui/line_edit.h"
#include "scene/ui/option_button.h"
#include "scene/ui/text_edit.h"
#include "systems/audio/audio_system.h"

namespace {

// A flat inspector button with its accessibility name. Not every button is flat.
OptionButton *props_new_option_button() {
	OptionButton *button = heap_new(OptionButton);
	button->set_theme_type_variation(CACHED_NAME("EditorInspectorButton"));
	button->set_auto_translate_mode(Entity::AUTO_TRANSLATE_MODE_DISABLED);
	button->set_fit_to_longest_item(false);
	button->set_clip_text(true);
	button->set_flat(true);
	// Long lists get a search field, short ones stay a plain drop down.
	button->set_search_bar_enabled(true);
	button->set_search_bar_min_item_count(10);
	return button;
}

Button *props_new_button(const char *in_accessibility_name, bool in_flat) {
	Button *button = heap_new(Button);
	button->set_theme_type_variation(CACHED_NAME("EditorInspectorButton"));
	button->set_flat(in_flat);
	if (in_accessibility_name) {
		button->set_accessibility_name(in_accessibility_name);
	}
	return button;
}

struct PropsFont {
	Ref<Font> font;
	int size = 0;
};

PropsFont props_theme_font(const Control *in_owner, const StringName &in_font_name, const StringName &in_size_name, const StringName &in_type) {
	PropsFont picked;
	picked.font = in_owner->get_theme_font(in_font_name, in_type);
	picked.size = in_owner->get_theme_font_size(in_size_name, in_type);
	return picked;
}

PropsFont props_source_font(const Control *in_owner) {
	return props_theme_font(in_owner, CACHED_NAME("source"), CACHED_NAME("source_size"), EditorStringName(EditorFonts));
}

TextEdit::LineWrappingMode props_wrap_mode(bool in_wrap) {
	return in_wrap ? TextEdit::LineWrappingMode::LINE_WRAPPING_BOUNDARY : TextEdit::LineWrappingMode::LINE_WRAPPING_NONE;
}

void props_style_text_edit(TextEdit *in_edit, const PropsFont &in_font, bool in_wrap) {
	in_edit->add_theme_font_override(SCENE_NAME(font), in_font.font);
	in_edit->add_theme_font_size_override(SCENE_NAME(font_size), in_font.size);
	in_edit->set_line_wrapping_mode(props_wrap_mode(in_wrap));
}

} //namespace

// EditorPropertyNil

EditorPropertyNil::EditorPropertyNil() {
	Label *placeholder = heap_new(Label);
	placeholder->set_text("<null>");
	add_child(placeholder);
}

void EditorPropertyNil::update_property() {
}

// EditorPropertyVariant

EditorPropertyVariant::EditorPropertyVariant() {
	content = heap_new(HBoxContainer);
	add_child(content);

	edit_button = props_new_button(TTRC("Edit"), true);
	edit_button->connect(SCENE_NAME(pressed), member_callable(this, &EditorPropertyVariant::_popup_edit_menu));
	content->add_child(edit_button);
}

void EditorPropertyVariant::_change_type(int in_to_type) {
	new_type = Variant::Type(in_to_type);

	Variant default_value;
	Callable::CallError call_error;
	Variant::construct(new_type, default_value, nullptr, 0, call_error);
	emit_changed(get_edited_property(), default_value);
}

void EditorPropertyVariant::_popup_edit_menu() {
	if (change_type == nullptr) {
		change_type = heap_new(EditorVariantTypePopupMenu(false));
		change_type->connect(SCENE_NAME(id_pressed), member_callable(this, &EditorPropertyVariant::_change_type));
		content->add_child(change_type);
	}

	// The menu hangs off the right edge of the edit button.
	const Vector2 menu_width(change_type->get_contents_minimum_size().x, 0);
	change_type->set_position(edit_button->get_screen_rect().get_end() - menu_width);
	change_type->popup();
}

void EditorPropertyVariant::_object_id_selected(const StringName &in_property, ObjectID in_id_arg) {
	emit_signal(CACHED_NAME("object_id_selected"), in_property, in_id_arg);
}

void EditorPropertyVariant::_set_read_only(bool in_read_only) {
	edit_button->set_disabled(in_read_only);
	if (sub_property) {
		sub_property->set_read_only(in_read_only);
	}
}

void EditorPropertyVariant::_notification(int in_what) {
	if (in_what == NOTIFICATION_THEME_CHANGED) {
		edit_button->set_button_icon(get_editor_theme_icon(CACHED_NAME("Edit")));
	}
}

EditorProperty *EditorPropertyVariant::_create_sub_property(const Variant &in_value) {
	if (current_type != Variant::OBJECT) {
		return EditorInspector::instantiate_property_editor(nullptr, current_type, "", PROPERTY_HINT_NONE, "", PROPERTY_USAGE_NONE);
	}

	if (Object::cast_to<EncodedObjectAsID>(in_value.get_validated_object())) {
		EditorPropertyObjectID *id_editor = heap_new(EditorPropertyObjectID);
		id_editor->setup("Object");
		return id_editor;
	}
	return EditorInspector::instantiate_property_editor(nullptr, current_type, "", PROPERTY_HINT_RESOURCE_TYPE, Resource::get_static_class_name(), PROPERTY_USAGE_NONE);
}

bool EditorPropertyVariant::_rebuild_sub_property(const Variant &in_value) {
	if (sub_property) {
		heap_delete(sub_property);
		sub_property = nullptr;
	}

	sub_property = _create_sub_property(in_value);
	RETURN_VALUE_IF_NULL(sub_property, false);

	// Foldable types have no bottom editor, so this only matters for the others.
	set_bottom_editor(sub_property->get_bottom_editor() ? content : nullptr);

	sub_property->set_object_and_property(get_edited_object(), get_edited_property());
	sub_property->set_use_folding(is_using_folding());
	sub_property->set_read_only(is_read_only());
	sub_property->set_selectable(false);
	sub_property->set_name_split_ratio(0);
	sub_property->set_h_size_flags(SIZE_EXPAND_FILL);
	sub_property->connect(CACHED_NAME("property_changed"), member_callable((EditorProperty *)this, &EditorProperty::emit_changed));
	sub_property->connect(CACHED_NAME("object_id_selected"), member_callable(this, &EditorPropertyVariant::_object_id_selected));
	// The type picker button stays on the right, so the value editor goes first.
	content->add_child(sub_property);
	content->move_child(sub_property, 0);
	sub_property->update_property();
	return true;
}

void EditorPropertyVariant::update_property() {
	if (new_type == Variant::VARIANT_MAX) {
		new_type = get_edited_property_value().get_type();
	}

	if (new_type == current_type) {
		if (sub_property) {
			sub_property->update_property();
		}
	} else {
		current_type = new_type;
		if (!_rebuild_sub_property(get_edited_property_value())) {
			return;
		}
	}
	new_type = Variant::VARIANT_MAX;
}

// EditorPropertyText

EditorPropertyText::EditorPropertyText() {
	HBoxContainer *row = heap_new(HBoxContainer);
	add_child(row);

	text = heap_new(LineEdit);
	text->set_h_size_flags(SIZE_EXPAND_FILL);
	text->set_auto_translate_mode(AUTO_TRANSLATE_MODE_DISABLED); // The placeholder must stay untranslated.
	text->connect(SCENE_NAME(text_changed), member_callable(this, &EditorPropertyText::_text_changed));
	text->connect(SCENE_NAME(text_submitted), member_callable(this, &EditorPropertyText::_text_submitted));
	row->add_child(text);
	add_focusable(text);
}

void EditorPropertyText::_notification(int in_what) {
	if (in_what == NOTIFICATION_THEME_CHANGED) {
		_update_theme();
	}
}

void EditorPropertyText::_set_read_only(bool in_read_only) {
	text->set_editable(!in_read_only);
}

void EditorPropertyText::_update_theme() {
	const PropsFont picked = monospaced ? props_source_font(this) : props_theme_font(this, SCENE_NAME(font), SCENE_NAME(font_size), CACHED_NAME("LineEdit"));
	text->add_theme_font_override(SCENE_NAME(font), picked.font);
	text->add_theme_font_size_override(SCENE_NAME(font_size), picked.size);
}

void EditorPropertyText::_update_tooltip(const String &in_shown) {
	// A narrow inspector trims the text, so the tooltip carries all of it.
	text->set_tooltip_text(get_tooltip_string(text->is_secret() ? text->get_placeholder() : in_shown));
}

void EditorPropertyText::_text_submitted(const String &in_string_arg) {
	if (!updating && text->has_focus()) {
		_text_changed(in_string_arg);
	}
}

void EditorPropertyText::_text_changed(const String &in_string_arg) {
	if (updating) {
		return;
	}
	_update_tooltip(text->get_text());
	emit_changed(get_edited_property(), string_name ? Variant(StringName(in_string_arg)) : Variant(in_string_arg));
}

void EditorPropertyText::update_property() {
	const String current = get_edited_property_value();
	updating = true;
	if (text->get_text() != current) {
		const int caret = text->get_caret_column();
		text->set_text(current);
		text->set_caret_column(caret);
		_update_tooltip(current);
	}
	updating = false;
	text->set_editable(!is_read_only());
}

void EditorPropertyText::set_string_name(bool in_enabled) {
	string_name = in_enabled;
	if (!in_enabled) {
		return;
	}
	Label *prefix = heap_new(Label("&"));
	prefix->set_mouse_filter(MOUSE_FILTER_STOP);
	prefix->set_tooltip_text("StringName");
	Entity *row = text->get_parent();
	row->add_child(prefix);
	row->move_child(prefix, 0);
}

void EditorPropertyText::set_secret(bool in_enabled) {
	text->set_secret(in_enabled);
}

void EditorPropertyText::set_placeholder(const String &in_string_arg) {
	text->set_placeholder(in_string_arg);
}

void EditorPropertyText::set_monospaced(bool in_monospaced) {
	if (in_monospaced != monospaced) {
		monospaced = in_monospaced;
		_update_theme();
	}
}

// EditorPropertyMultilineText

EditorPropertyMultilineText::EditorPropertyMultilineText(bool in_expression) :
		expression(in_expression) {
	HBoxContainer *row = heap_new(HBoxContainer);
	row->add_theme_constant_override("separation", 0);
	add_child(row);
	set_bottom_editor(row);

	text = heap_new(TextEdit);
	text->connect(SCENE_NAME(text_changed), member_callable(this, &EditorPropertyMultilineText::_text_changed));
	text->set_line_wrapping_mode(TextEdit::LineWrappingMode::LINE_WRAPPING_BOUNDARY);
	text->set_h_size_flags(SIZE_EXPAND_FILL);
	add_focusable(text);
	row->add_child(text);

	open_big_text = props_new_button(TTRC("Open Text Edit Dialog"), true);
	open_big_text->connect(SCENE_NAME(pressed), member_callable(this, &EditorPropertyMultilineText::_open_big_text));
	row->add_child(open_big_text);

	if (expression) {
		Ref<EditorStandardSyntaxHighlighter> highlighter;
		highlighter.instantiate();
		text->set_syntax_highlighter(highlighter);
	}
}

void EditorPropertyMultilineText::_set_read_only(bool in_read_only) {
	text->set_editable(!in_read_only);
	open_big_text->set_disabled(in_read_only);
}

void EditorPropertyMultilineText::_big_text_changed() {
	const String edited = big_text->get_text();
	text->set_text(edited);
	// A narrow inspector trims the text, so the tooltip carries all of it.
	text->set_tooltip_text(get_tooltip_string(edited));
	emit_changed(get_edited_property(), edited, "", true);
}

void EditorPropertyMultilineText::_text_changed() {
	const String typed = text->get_text();
	text->set_tooltip_text(get_tooltip_string(typed));
	emit_changed(get_edited_property(), typed, "", true);
}

void EditorPropertyMultilineText::_create_big_text_dialog() {
	big_text = heap_new(TextEdit);
	big_text->set_line_wrapping_mode(props_wrap_mode(wrap_lines));
	big_text->connect(SCENE_NAME(text_changed), member_callable(this, &EditorPropertyMultilineText::_big_text_changed));
	if (expression) {
		big_text->set_syntax_highlighter(text->get_syntax_highlighter());
	}

	big_text_dialog = heap_new(AcceptDialog);
	big_text_dialog->set_title(TTR("Edit Text:"));
	big_text_dialog->add_child(big_text);
	add_child(big_text_dialog);
}

void EditorPropertyMultilineText::_open_big_text() {
	if (!big_text_dialog) {
		_create_big_text_dialog();
	}

	big_text->set_text(text->get_text());
	_update_theme();
	big_text_dialog->popup_centered_clamped(Size2(1000, 900) * EDSCALE, 0.8);
	big_text->grab_focus();
}

void EditorPropertyMultilineText::update_property() {
	const String current = get_edited_property_value();
	if (text->get_text() == current) {
		return;
	}
	text->set_text(current);
	text->set_tooltip_text(get_tooltip_string(current));
	if (big_text && big_text->is_visible_in_stage()) {
		big_text->set_text(current);
	}
}

void EditorPropertyMultilineText::_update_theme() {
	open_big_text->set_button_icon(get_editor_theme_icon(CACHED_NAME("DistractionFree")));

	PropsFont picked;
	if (expression) {
		picked = props_theme_font(this, CACHED_NAME("expression"), CACHED_NAME("expression_size"), EditorStringName(EditorFonts));
	} else if (monospaced) {
		picked = props_source_font(this);
	} else {
		picked = props_theme_font(this, SCENE_NAME(font), SCENE_NAME(font_size), CACHED_NAME("TextEdit"));
	}

	props_style_text_edit(text, picked, wrap_lines);
	if (big_text) {
		props_style_text_edit(big_text, picked, wrap_lines);
	}
	text->set_custom_minimum_size(Vector2(0, picked.font->get_height(picked.size) * 6));
}

void EditorPropertyMultilineText::_notification(int in_what) {
	if (in_what == NOTIFICATION_THEME_CHANGED) {
		_update_theme();
	}
}

void EditorPropertyMultilineText::set_monospaced(bool in_monospaced) {
	if (in_monospaced != monospaced) {
		monospaced = in_monospaced;
		_update_theme();
	}
}

bool EditorPropertyMultilineText::get_monospaced() {
	return monospaced;
}

void EditorPropertyMultilineText::set_wrap_lines(bool in_wrap_lines) {
	if (in_wrap_lines != wrap_lines) {
		wrap_lines = in_wrap_lines;
		_update_theme();
	}
}

bool EditorPropertyMultilineText::get_wrap_lines() {
	return wrap_lines;
}

// EditorPropertyTextEnum

EditorPropertyTextEnum::EditorPropertyTextEnum() {
	HBoxContainer *row = heap_new(HBoxContainer);
	add_child(row);

	default_layout = heap_new(HBoxContainer);
	default_layout->set_h_size_flags(SIZE_EXPAND_FILL);
	row->add_child(default_layout);

	edit_custom_layout = heap_new(HBoxContainer);
	edit_custom_layout->set_h_size_flags(SIZE_EXPAND_FILL);
	edit_custom_layout->hide();
	row->add_child(edit_custom_layout);

	_build_choice_row();
	_build_custom_row();
}

void EditorPropertyTextEnum::_build_choice_row() {
	option_button = props_new_option_button();
	option_button->set_accessibility_name(TTRC("Enum Options"));
	option_button->set_h_size_flags(SIZE_EXPAND_FILL);
	option_button->connect(SCENE_NAME(item_selected), member_callable(this, &EditorPropertyTextEnum::_option_selected));
	default_layout->add_child(option_button);
	add_focusable(option_button);

	// The edit button only appears in loose mode, where any text may be typed.
	edit_button = props_new_button(TTRC("Edit"), true);
	edit_button->hide();
	edit_button->connect(SCENE_NAME(pressed), member_callable(this, &EditorPropertyTextEnum::_edit_custom_value));
	default_layout->add_child(edit_button);
	add_focusable(edit_button);
}

void EditorPropertyTextEnum::_build_custom_row() {
	custom_value_edit = heap_new(LineEdit);
	custom_value_edit->set_accessibility_name(TTRC("Custom Value"));
	custom_value_edit->set_h_size_flags(SIZE_EXPAND_FILL);
	custom_value_edit->connect(SCENE_NAME(text_submitted), member_callable(this, &EditorPropertyTextEnum::_custom_value_submitted));
	edit_custom_layout->add_child(custom_value_edit);
	add_focusable(custom_value_edit);

	accept_button = props_new_button(TTRC("Accept Custom Value Edit"), true);
	accept_button->connect(SCENE_NAME(pressed), member_callable(this, &EditorPropertyTextEnum::_custom_value_accepted));
	edit_custom_layout->add_child(accept_button);
	add_focusable(accept_button);

	cancel_button = props_new_button(TTRC("Cancel Custom Value Edit"), true);
	cancel_button->connect(SCENE_NAME(pressed), member_callable(this, &EditorPropertyTextEnum::_custom_value_canceled));
	edit_custom_layout->add_child(cancel_button);
	add_focusable(cancel_button);
}

void EditorPropertyTextEnum::_set_read_only(bool in_read_only) {
	option_button->set_disabled(in_read_only);
	edit_button->set_disabled(in_read_only);
}

void EditorPropertyTextEnum::_emit_changed_value(const String &in_string_arg) {
	emit_changed(get_edited_property(), string_name ? Variant(StringName(in_string_arg)) : Variant(in_string_arg));
}

void EditorPropertyTextEnum::_option_selected(int in_which) {
	_emit_changed_value(option_button->get_item_metadata(in_which));
}

void EditorPropertyTextEnum::_show_custom_row(bool in_show) {
	default_layout->set_visible(!in_show);
	edit_custom_layout->set_visible(in_show);
}

void EditorPropertyTextEnum::_edit_custom_value() {
	_show_custom_row(true);
	custom_value_edit->grab_focus(true);
}

void EditorPropertyTextEnum::_custom_value_submitted(const String &in_value) {
	_show_custom_row(false);
	_emit_changed_value(in_value.strip_edges());
}

void EditorPropertyTextEnum::_custom_value_accepted() {
	_custom_value_submitted(custom_value_edit->get_text().strip_edges());
}

void EditorPropertyTextEnum::_custom_value_canceled() {
	custom_value_edit->set_text(get_edited_property_value());
	_show_custom_row(false);
}

void EditorPropertyTextEnum::_add_option(const String &in_label, int in_id, const String &in_value) {
	option_button->add_item(in_label, in_id);
	option_button->set_item_metadata(-1, in_value);
}

void EditorPropertyTextEnum::_refill_loose_options(const String &in_current, bool in_is_listed) {
	option_button->clear();

	// A typed value that is not in the list goes on top, selected.
	if (!in_is_listed && !in_current.is_empty()) {
		_add_option(in_current, options.size() + 1001, in_current);
		option_button->select(0);
		option_button->add_separator();
	}

	// The empty entry lets the user clear the property.
	_add_option("", options.size() + 1000, String());
	for (int i = 0; i < options.size(); i++) {
		_add_option(option_names[i], i, options[i]);
		if (options[i] == in_current) {
			option_button->select(option_button->get_item_count() - 1);
		}
	}
}

void EditorPropertyTextEnum::update_property() {
	const String current = get_edited_property_value();
	const int listed_at = options.find(current);

	if (loose_mode) {
		custom_value_edit->set_text(current);
		_refill_loose_options(current, listed_at >= 0);
		return;
	}

	option_button->select(listed_at);
	if (listed_at < 0) {
		option_button->set_text(current);
	}
}

void EditorPropertyTextEnum::setup(const Vector<String> &in_options, const Vector<String> &in_option_names, bool in_string_name, bool in_loose_mode) {
	RETURN_IF(!in_option_names.is_empty() && in_option_names.size() != in_options.size());

	string_name = in_string_name;
	loose_mode = in_loose_mode;
	options = in_options;
	option_names = in_option_names.is_empty() ? in_options : in_option_names;

	if (loose_mode) {
		_add_option("", options.size() + 1000, String());
	}
	for (int i = 0; i < options.size(); i++) {
		_add_option(option_names[i], i, options[i]);
	}
	if (loose_mode) {
		edit_button->show();
	}
}

void EditorPropertyTextEnum::_notification(int in_what) {
	if (in_what != NOTIFICATION_THEME_CHANGED) {
		return;
	}
	edit_button->set_button_icon(get_editor_theme_icon(CACHED_NAME("Edit")));
	accept_button->set_button_icon(get_editor_theme_icon(CACHED_NAME("ImportCheck")));
	cancel_button->set_button_icon(get_editor_theme_icon(CACHED_NAME("ImportFail")));
}

// EditorPropertyLocale

EditorPropertyLocale::EditorPropertyLocale() {
	HBoxContainer *row = heap_new(HBoxContainer);
	add_child(row);

	locale = heap_new(LineEdit);
	locale->set_accessibility_name(TTRC("Locale"));
	locale->set_h_size_flags(SIZE_EXPAND_FILL);
	locale->connect(SCENE_NAME(text_submitted), member_callable(this, &EditorPropertyLocale::_locale_selected));
	locale->connect(SCENE_NAME(focus_exited), member_callable(this, &EditorPropertyLocale::_locale_focus_exited));
	row->add_child(locale);
	add_focusable(locale);

	locale_edit = props_new_button(TTRC("Edit"), false);
	locale_edit->set_clip_text(true);
	locale_edit->connect(SCENE_NAME(pressed), member_callable(this, &EditorPropertyLocale::_locale_pressed));
	row->add_child(locale_edit);
}

void EditorPropertyLocale::_locale_selected(const String &in_locale) {
	emit_changed(get_edited_property(), in_locale);
	update_property();
}

void EditorPropertyLocale::_locale_pressed() {
	if (!dialog) {
		dialog = heap_new(EditorLocaleDialog);
		dialog->connect("locale_selected", member_callable(this, &EditorPropertyLocale::_locale_selected));
		add_child(dialog);
	}

	dialog->set_locale(get_edited_property_value());
	dialog->popup_locale_dialog();
}

void EditorPropertyLocale::_locale_focus_exited() {
	_locale_selected(locale->get_text());
}

void EditorPropertyLocale::update_property() {
	const String code = get_edited_property_value();
	locale->set_text(code);
	locale->set_tooltip_text(code);
}

void EditorPropertyLocale::setup(const String &in_hint_text) {
}

void EditorPropertyLocale::_notification(int in_what) {
	if (in_what == NOTIFICATION_THEME_CHANGED) {
		locale_edit->set_button_icon(get_editor_theme_icon(CACHED_NAME("Translation")));
	}
}

// EditorPropertyPath

EditorPropertyPath::EditorPropertyPath() {
	HBoxContainer *row = heap_new(HBoxContainer);
	add_child(row);

	path = heap_new(LineEdit);
	path->set_accessibility_name(TTRC("Path"));
	path->set_structured_text_bidi_override(TextSystem::STRUCTURED_TEXT_FILE);
	path->set_h_size_flags(SIZE_EXPAND_FILL);
	path->connect(SCENE_NAME(text_submitted), member_callable(this, &EditorPropertyPath::_path_selected));
	path->connect(SCENE_NAME(focus_exited), member_callable(this, &EditorPropertyPath::_path_focus_exited));
	SET_DRAG_FORWARDING_CDU(path, EditorPropertyPath);
	row->add_child(path);
	add_focusable(path);

	toggle_uid = props_new_button(TTRC("Toggle Display UID"), false);
	toggle_uid->set_tooltip_text(TTRC("Toggles displaying between path and UID.\nThe UID is the actual value of this property."));
	toggle_uid->set_pressed(false);
	toggle_uid->connect(SCENE_NAME(pressed), member_callable(this, &EditorPropertyPath::_toggle_uid_display));
	row->add_child(toggle_uid);
	add_focusable(toggle_uid);

	path_edit = props_new_button(TTRC("Edit"), false);
	path_edit->connect(SCENE_NAME(pressed), member_callable(this, &EditorPropertyPath::_path_pressed));
	row->add_child(path_edit);
}

void EditorPropertyPath::_set_read_only(bool in_read_only) {
	path->set_editable(!in_read_only);
	path_edit->set_disabled(in_read_only);
}

void EditorPropertyPath::_path_selected(const String &in_path) {
	String stored = in_path;
	if (enable_uid) {
		const ResourceUID::ID uid = ResourceLoader::get_resource_uid(stored);
		if (uid != ResourceUID::INVALID_ID) {
			stored = ResourceUID::get_singleton()->id_to_text(uid);
		}
	}
	emit_changed(get_edited_property(), stored);
	update_property();
}

String EditorPropertyPath::_get_path_text(bool in_allow_uid) {
	const String stored = get_edited_property_value();
	if (!in_allow_uid && stored.begins_with("uid://")) {
		return ResourceUID::uid_to_path(stored);
	}
	return stored;
}

void EditorPropertyPath::_prepare_dialog(const String &in_current_path) {
	dialog->clear_filters();
	dialog->set_access(global ? EditorFileDialog::ACCESS_FILESYSTEM : EditorFileDialog::ACCESS_RESOURCES);

	if (folder) {
		dialog->set_file_mode(EditorFileDialog::FILE_MODE_OPEN_DIR);
		dialog->set_current_dir(in_current_path);
		return;
	}

	dialog->set_file_mode(save_mode ? EditorFileDialog::FILE_MODE_SAVE_FILE : EditorFileDialog::FILE_MODE_OPEN_FILE);
	for (const String &extension : extensions) {
		const String filter = extension.strip_edges();
		if (!filter.is_empty()) {
			dialog->add_filter(filter);
		}
	}
	dialog->set_current_path(in_current_path);
}

void EditorPropertyPath::_path_pressed() {
	if (!dialog) {
		dialog = heap_new(EditorFileDialog);
		dialog->connect("file_selected", member_callable(this, &EditorPropertyPath::_path_selected));
		dialog->connect("dir_selected", member_callable(this, &EditorPropertyPath::_path_selected));
		add_child(dialog);
	}

	_prepare_dialog(_get_path_text());
	dialog->popup_file_dialog();
}

void EditorPropertyPath::update_property() {
	const String shown = _get_path_text(display_uid);
	path->set_text(shown);
	path->set_tooltip_text(shown);

	const String stored = get_edited_property_value();
	toggle_uid->set_visible(stored.begins_with("uid://"));
}

void EditorPropertyPath::setup(const Vector<String> &in_extensions, bool in_folder, bool in_global, bool in_enable_uid) {
	extensions = in_extensions;
	folder = in_folder;
	global = in_global;
	enable_uid = in_enable_uid;
}

void EditorPropertyPath::set_save_mode() {
	save_mode = true;
}

void EditorPropertyPath::_notification(int in_what) {
	if (in_what == NOTIFICATION_THEME_CHANGED) {
		path_edit->set_button_icon(get_editor_theme_icon(folder ? CACHED_NAME("FolderBrowse") : CACHED_NAME("FileBrowse")));
		_update_uid_icon();
	}
}

void EditorPropertyPath::_path_focus_exited() {
	_path_selected(path->get_text());
}

void EditorPropertyPath::_toggle_uid_display() {
	display_uid = !display_uid;
	update_property();
	_update_uid_icon();
}

void EditorPropertyPath::_update_uid_icon() {
	toggle_uid->set_button_icon(get_editor_theme_icon(display_uid ? CACHED_NAME("UID") : CACHED_NAME("EntityPath")));
}

void EditorPropertyPath::_drop_data_fw(const Point2 &in_point, const Variant &in_data_arg, Control *in_from) {
	const Dictionary drag_data = in_data_arg;
	const Vector<String> dropped = drag_data["files"];
	_path_selected(dropped[0]);
}

bool EditorPropertyPath::_can_drop_data_fw(const Point2 &in_point, const Variant &in_data_arg, Control *in_from) const {
	const Dictionary drag_data = in_data_arg;
	if (!EditorPropertyRules::accepts_path_drag_type(drag_data.get("type", ""), folder)) {
		return false;
	}
	const Vector<String> dropped = drag_data["files"];
	return EditorPropertyRules::can_drop_paths(dropped, folder, extensions);
}

// EditorPropertyClassName

EditorPropertyClassName::EditorPropertyClassName() {
	property = props_new_button(nullptr, false);
	property->set_clip_text(true);
	property->set_text(selected_type);
	property->connect(SCENE_NAME(pressed), member_callable(this, &EditorPropertyClassName::_property_selected));
	add_child(property);
	add_focusable(property);

	dialog = heap_new(CreateDialog);
	dialog->set_base_type(base_type);
	dialog->connect("create", member_callable(this, &EditorPropertyClassName::_dialog_created));
	add_child(dialog);
}

void EditorPropertyClassName::_set_read_only(bool in_read_only) {
	property->set_disabled(in_read_only);
}

void EditorPropertyClassName::setup(const String &in_base_type, const String &in_selected_type) {
	base_type = in_base_type;
	selected_type = in_selected_type;
	dialog->set_base_type(base_type);
	property->set_text(selected_type);
}

void EditorPropertyClassName::update_property() {
	selected_type = get_edited_property_value();
	property->set_text(selected_type);
}

void EditorPropertyClassName::_property_selected() {
	dialog->popup_create(true, true, get_edited_property_value(), get_edited_property());
}

void EditorPropertyClassName::_dialog_created() {
	selected_type = dialog->get_selected_type();
	emit_changed(get_edited_property(), selected_type);
	update_property();
}

// EditorPropertyCheck

EditorPropertyCheck::EditorPropertyCheck() {
	toggle = heap_new(CheckButton);
	toggle->set_h_size_flags(SIZE_SHRINK_BEGIN);
	toggle->set_accessibility_name(TTR("On"));
	toggle->connect(SCENE_NAME(pressed), member_callable(this, &EditorPropertyCheck::_toggle_pressed));
	add_child(toggle);
	add_focusable(toggle);
}

void EditorPropertyCheck::_set_read_only(bool in_read_only) {
	toggle->set_disabled(in_read_only);
}

void EditorPropertyCheck::_toggle_pressed() {
	emit_changed(get_edited_property(), toggle->is_pressed());
}

void EditorPropertyCheck::update_property() {
	const bool is_checked = get_edited_property_value();
	toggle->set_pressed(is_checked);
	toggle->set_disabled(is_read_only());
}

// EditorPropertyEnum

EditorPropertyEnum::EditorPropertyEnum() {
	options = props_new_option_button();
	options->connect(SCENE_NAME(item_selected), member_callable(this, &EditorPropertyEnum::_option_selected));
	add_child(options);
	add_focusable(options);
}

void EditorPropertyEnum::_set_read_only(bool in_read_only) {
	options->set_disabled(in_read_only);
}

void EditorPropertyEnum::_option_selected(int in_which) {
	const int64_t chosen = options->get_item_metadata(in_which);
	emit_changed(get_edited_property(), chosen);
}

void EditorPropertyEnum::update_property() {
	const Variant current = get_edited_property_value();
	if (current.get_type() == Variant::NIL) {
		options->select(-1);
		options->set_text("<null>");
		return;
	}

	const int64_t wanted = current;
	for (int i = 0; i < options->get_item_count(); i++) {
		if (wanted == (int64_t)options->get_item_metadata(i)) {
			options->select(i);
			return;
		}
	}
	// The value has no entry of its own, so its number is shown.
	options->select(-1);
	options->set_text(itos(wanted));
}

void EditorPropertyEnum::setup(const Vector<String> &in_options) {
	options->clear();
	for (const EditorPropertyRules::EnumChoice &choice : EditorPropertyRules::group_enum_options(in_options)) {
		options->add_item(choice.label);
		options->set_item_metadata(-1, choice.value);
	}
}

void EditorPropertyEnum::set_option_button_clip(bool in_enable) {
	options->set_clip_text(in_enable);
}

OptionButton *EditorPropertyEnum::get_option_button() {
	return options;
}

// EditorPropertyFlags

EditorPropertyFlags::EditorPropertyFlags() {
	vbox = heap_new(VBoxContainer);
	vbox->set_auto_translate_mode(AUTO_TRANSLATE_MODE_DISABLED);
	add_child(vbox);
}

void EditorPropertyFlags::_set_read_only(bool in_read_only) {
	for (CheckBox *check : flags) {
		check->set_disabled(in_read_only);
	}
}

void EditorPropertyFlags::_flag_toggled(int in_index) {
	uint32_t mask = get_edited_property_value();
	if (flags[in_index]->is_pressed()) {
		mask |= flag_values[in_index];
	} else {
		mask &= ~flag_values[in_index];
	}
	emit_changed(get_edited_property(), mask);
}

void EditorPropertyFlags::update_property() {
	const uint32_t mask = get_edited_property_value();
	for (int i = 0; i < flags.size(); i++) {
		flags[i]->set_pressed((mask & flag_values[i]) == flag_values[i]);
	}
}

void EditorPropertyFlags::setup(const Vector<String> &in_options) {
	RETURN_IF(flags.size());

	for (const EditorPropertyRules::FlagOption &option : EditorPropertyRules::parse_flag_options(in_options)) {
		const int flag_index = flags.size();
		flag_values.push_back(option.value);

		CheckBox *checkbox = heap_new(CheckBox);
		checkbox->set_text(option.name);
		checkbox->set_clip_text(true);
		checkbox->connect(SCENE_NAME(pressed), member_callable(this, &EditorPropertyFlags::_flag_toggled).bind(flag_index));
		add_focusable(checkbox);
		vbox->add_child(checkbox);
		flags.push_back(checkbox);

		// The label follows the first checkbox that exists, not the first option.
		if (flag_index == 0) {
			set_label_reference(checkbox);
		}
	}
}

// EditorPropertyObjectID

EditorPropertyObjectID::EditorPropertyObjectID() {
	edit = props_new_button(TTRC("Edit"), false);
	edit->set_text_overrun_behavior(TextSystem::OVERRUN_TRIM_ELLIPSIS);
	edit->connect(SCENE_NAME(pressed), member_callable(this, &EditorPropertyObjectID::_edit_pressed));
	add_child(edit);
	add_focusable(edit);
}

ObjectID EditorPropertyObjectID::_get_object_id() const {
	const Variant stored = get_edited_property_value();
	if (stored.get_type() == Variant::OBJECT) {
		const EncodedObjectAsID *wrapper = Object::cast_to<EncodedObjectAsID>(stored.get_validated_object());
		if (wrapper) {
			return wrapper->get_object_id();
		}
	}
	return stored;
}

void EditorPropertyObjectID::_edit_pressed() {
	emit_signal(CACHED_NAME("object_id_selected"), get_edited_property(), _get_object_id());
}

void EditorPropertyObjectID::_set_read_only(bool in_read_only) {
	edit->set_disabled(in_read_only);
}

void EditorPropertyObjectID::update_property() {
	const String type = base_type.is_empty() ? String("Object") : base_type;
	const ObjectID id = _get_object_id();

	if (!id.is_valid()) {
		edit->set_button_icon(Ref<Texture2D>());
		edit->set_disabled(true);
		edit->set_tooltip_text("");
		edit->set_text(TTR("<empty>"));
		return;
	}

	const String caption = type + ": " + itos(id);
	edit->set_text(caption);
	edit->set_tooltip_text(caption);
	edit->set_disabled(false);
	edit->set_button_icon(EditorNode::get_singleton()->get_class_icon(type));
}

void EditorPropertyObjectID::_notification(int in_what) {
	if (in_what == NOTIFICATION_THEME_CHANGED) {
		edit->add_theme_constant_override("icon_max_width", get_theme_constant(CACHED_NAME("class_icon_size"), EditorStringName(Editor)));
	}
}

void EditorPropertyObjectID::setup(const String &in_base_type) {
	base_type = in_base_type;
}

// EditorPropertySignal

EditorPropertySignal::EditorPropertySignal() {
	edit = props_new_button(TTRC("Edit"), false);
	edit->connect(SCENE_NAME(pressed), member_callable(this, &EditorPropertySignal::_edit_pressed));
	add_child(edit);
	add_focusable(edit);
}

void EditorPropertySignal::_edit_pressed() {
	const Signal signal = get_edited_property_value();
	emit_signal(CACHED_NAME("object_id_selected"), get_edited_property(), signal.get_object_id());
}

void EditorPropertySignal::update_property() {
	const Signal signal = get_edited_property_value();
	edit->set_text("Signal: " + signal.get_name());
	edit->set_disabled(false);
	edit->set_button_icon(get_editor_theme_icon(CACHED_NAME("Signals")));
}

// EditorPropertyCallable

EditorPropertyCallable::EditorPropertyCallable() {
	edit = props_new_button(TTRC("Edit"), false);
	add_child(edit);
	add_focusable(edit);
}

void EditorPropertyCallable::update_property() {
	edit->set_text("Callable");
	edit->set_disabled(true);
	edit->set_button_icon(get_editor_theme_icon(CACHED_NAME("Callable")));
}

// EditorPropertyColor

EditorPropertyColor::EditorPropertyColor() {
	picker = heap_new(EditorColorCapsule);
	picker->set_flat(true);
	picker->set_theme_type_variation(CACHED_NAME("EditorInspectorButton"));
	picker->connect("color_changed", member_callable(this, &EditorPropertyColor::_color_changed));
	picker->connect("picker_created", member_callable(this, &EditorPropertyColor::_picker_created), CONNECT_ONE_SHOT);
	add_child(picker);
}

void EditorPropertyColor::_set_read_only(bool in_read_only) {
	picker->set_disabled(in_read_only);
}

void EditorPropertyColor::_color_changed(const Color &in_color) {
	if (!live_changes_enabled) {
		return;
	}

	// The picker reports the color it was given again, which is no change.
	if (((Color)get_edited_property_value()).is_equal_approx(in_color)) {
		return;
	}

	// A live preview skips the undo history. The final color is committed when the popup closes.
	get_edited_object()->set(get_edited_property(), in_color);
}

void EditorPropertyColor::_picker_created() {
	picker->get_popup()->connect("about_to_popup", member_callable(this, &EditorPropertyColor::_popup_opening));
	picker->connect("popup_closed", member_callable(this, &EditorPropertyColor::_popup_closed), CONNECT_DEFERRED);
}

void EditorPropertyColor::_popup_opening() {
	last_color = picker->get_pick_color();
	was_checked = !is_checkable() || is_checked();
	if (EditorNode *editor_node = EditorNode::get_singleton()) {
		editor_node->setup_color_picker(picker->get_picker());
	}
}

void EditorPropertyColor::_popup_closed() {
	// Undo the live preview first. An unchecked property goes back to unset.
	get_edited_object()->set(get_edited_property(), was_checked ? Variant(last_color) : Variant());

	const Color picked = picker->get_pick_color();
	if (!picked.is_equal_approx(last_color)) {
		emit_changed(get_edited_property(), picked, "", false);
	}
}

void EditorPropertyColor::update_property() {
	picker->set_pick_color(get_edited_property_display_value());
	picker->set_tooltip_text(EditorPropertyRules::format_color_tooltip(picker->get_pick_color(), picker->is_editing_alpha()));
}

void EditorPropertyColor::setup(bool in_show_alpha) {
	picker->set_edit_alpha(in_show_alpha);
}

void EditorPropertyColor::set_live_changes_enabled(bool in_enabled) {
	live_changes_enabled = in_enabled;
}

// EditorInspectorDefaultPlugin

bool EditorInspectorDefaultPlugin::can_handle(Object *in_object) {
	return true; // This plugin is the fallback for every object.
}

bool EditorInspectorDefaultPlugin::parse_property(Object *in_object, const Variant::Type in_type_arg, const String &in_path, const PropertyHint in_hint, const String &in_hint_text, const BitField<PropertyUsageFlags> in_usage, const bool in_wide) {
	Control *editor = get_editor_for_property(in_object, in_type_arg, in_path, in_hint, in_hint_text, in_usage, in_wide);
	if (editor) {
		add_property_editor(in_path, editor);
	}
	return false;
}

namespace {

// Actions come from the "input/" project settings. Built-in actions are listed last, and only on request.
EditorProperty *props_new_input_action_editor(const String &in_hint_text, bool in_is_string_name) {
	// A search box would suit a long list better than this option button.
	const Vector<String> hints = in_hint_text.remove_char(' ').split(",", false);
	const bool show_builtin = hints.has("show_builtin");
	const HashMap<String, List<Ref<InputEvent>>> builtins(InputMap::get_singleton()->get_builtins());

	List<PropertyInfo> settings;
	ProjectSettings::get_singleton()->get_property_list(&settings);

	Vector<String> custom_actions;
	Vector<String> builtin_actions;
	for (const PropertyInfo &setting : settings) {
		if (!setting.name.begins_with("input/")) {
			continue;
		}
		const String action = setting.name.get_slicec('/', 1);
		if (!builtins.has(action)) {
			custom_actions.append(action);
		} else if (show_builtin) {
			builtin_actions.append(action);
		}
	}
	custom_actions.append_array(builtin_actions);

	EditorPropertyTextEnum *editor = heap_new(EditorPropertyTextEnum);
	editor->setup(custom_actions, Vector<String>(), in_is_string_name, hints.has("loose_mode"));
	return editor;
}

EditorProperty *props_new_audio_bus_editor(bool in_is_string_name) {
	Vector<String> bus_names;
	const int bus_count = AudioSystem::get_singleton()->get_bus_count();
	for (int i = 0; i < bus_count; i++) {
		bus_names.append(AudioSystem::get_singleton()->get_bus_name(i));
	}

	EditorPropertyTextEnum *editor = heap_new(EditorPropertyTextEnum);
	editor->setup(bus_names, Vector<String>(), in_is_string_name, false);
	return editor;
}

EditorProperty *props_new_enum_text_editor(const PropertyHint in_hint, const String &in_hint_text, bool in_is_string_name) {
	EditorPropertyTextEnum *editor = heap_new(EditorPropertyTextEnum);
	editor->setup(in_hint_text.split(",", false), Vector<String>(), in_is_string_name, in_hint == PROPERTY_HINT_ENUM_SUGGESTION);
	return editor;
}

EditorProperty *props_new_layers_editor(const PropertyHint in_hint) {
	static const struct {
		PropertyHint hint;
		EditorPropertyLayers::LayerType type;
	} layer_kinds[] = {
		{ PROPERTY_HINT_LAYERS_2D_RENDER, EditorPropertyLayers::LAYER_RENDER_PLANAR },
		{ PROPERTY_HINT_LAYERS_2D_PHYSICS, EditorPropertyLayers::LAYER_PHYSICS_PLANAR },
		{ PROPERTY_HINT_LAYERS_2D_NAVIGATION, EditorPropertyLayers::LAYER_NAVIGATION_PLANAR },
		{ PROPERTY_HINT_LAYERS_3D_RENDER, EditorPropertyLayers::LAYER_RENDER_SPATIAL },
		{ PROPERTY_HINT_LAYERS_3D_PHYSICS, EditorPropertyLayers::LAYER_PHYSICS_SPATIAL },
		{ PROPERTY_HINT_LAYERS_3D_NAVIGATION, EditorPropertyLayers::LAYER_NAVIGATION_SPATIAL },
		{ PROPERTY_HINT_LAYERS_AVOIDANCE, EditorPropertyLayers::LAYER_AVOIDANCE },
	};

	EditorPropertyLayers::LayerType layer_type = EditorPropertyLayers::LAYER_RENDER_PLANAR;
	for (const auto &kind : layer_kinds) {
		if (kind.hint == in_hint) {
			layer_type = kind.type;
		}
	}
	EditorPropertyLayers *editor = heap_new(EditorPropertyLayers);
	editor->setup(layer_type);
	return editor;
}

bool props_is_layers_hint(const PropertyHint in_hint) {
	return in_hint == PROPERTY_HINT_LAYERS_2D_PHYSICS || in_hint == PROPERTY_HINT_LAYERS_2D_RENDER || in_hint == PROPERTY_HINT_LAYERS_2D_NAVIGATION || in_hint == PROPERTY_HINT_LAYERS_3D_PHYSICS || in_hint == PROPERTY_HINT_LAYERS_3D_RENDER || in_hint == PROPERTY_HINT_LAYERS_3D_NAVIGATION || in_hint == PROPERTY_HINT_LAYERS_AVOIDANCE;
}

EditorProperty *props_new_int_editor(const PropertyHint in_hint, const String &in_hint_text) {
	if (in_hint == PROPERTY_HINT_ENUM) {
		EditorPropertyEnum *editor = heap_new(EditorPropertyEnum);
		editor->setup(in_hint_text.split(","));
		return editor;
	}
	if (in_hint == PROPERTY_HINT_FLAGS) {
		EditorPropertyFlags *editor = heap_new(EditorPropertyFlags);
		editor->setup(in_hint_text.split(","));
		return editor;
	}
	if (props_is_layers_hint(in_hint)) {
		return props_new_layers_editor(in_hint);
	}
	if (in_hint == PROPERTY_HINT_OBJECT_ID) {
		EditorPropertyObjectID *editor = heap_new(EditorPropertyObjectID);
		editor->setup(in_hint_text);
		return editor;
	}

	EditorPropertyInteger *editor = heap_new(EditorPropertyInteger);
	editor->setup(EditorPropertyRules::parse_range_hint(in_hint, in_hint_text, 1, true));
	return editor;
}

EditorProperty *props_new_float_editor(const PropertyHint in_hint, const String &in_hint_text, double in_default_step) {
	if (in_hint != PROPERTY_HINT_EXP_EASING) {
		EditorPropertyFloat *editor = heap_new(EditorPropertyFloat);
		editor->setup(EditorPropertyRules::parse_range_hint(in_hint, in_hint_text, in_default_step));
		return editor;
	}

	bool positive_only = false;
	bool flip = false;
	for (const String &raw : in_hint_text.split(",")) {
		const String token = raw.strip_edges();
		flip = flip || token == "attenuation";
		positive_only = positive_only || token == "positive_only";
	}
	EditorPropertyEasing *editor = heap_new(EditorPropertyEasing);
	editor->setup(positive_only, flip);
	return editor;
}

EditorProperty *props_new_path_editor(const PropertyHint in_hint, const String &in_hint_text) {
	const bool global = in_hint == PROPERTY_HINT_GLOBAL_DIR || in_hint == PROPERTY_HINT_GLOBAL_FILE || in_hint == PROPERTY_HINT_GLOBAL_SAVE_FILE;
	const bool folder = in_hint == PROPERTY_HINT_DIR || in_hint == PROPERTY_HINT_GLOBAL_DIR;
	const bool save = in_hint == PROPERTY_HINT_SAVE_FILE || in_hint == PROPERTY_HINT_GLOBAL_SAVE_FILE;

	EditorPropertyPath *editor = heap_new(EditorPropertyPath);
	editor->setup(in_hint_text.split(","), folder, global, in_hint == PROPERTY_HINT_FILE);
	if (save) {
		editor->set_save_mode();
	}
	return editor;
}

bool props_is_path_hint(const PropertyHint in_hint) {
	return in_hint == PROPERTY_HINT_DIR || in_hint == PROPERTY_HINT_FILE || in_hint == PROPERTY_HINT_SAVE_FILE || in_hint == PROPERTY_HINT_GLOBAL_SAVE_FILE || in_hint == PROPERTY_HINT_GLOBAL_DIR || in_hint == PROPERTY_HINT_GLOBAL_FILE || in_hint == PROPERTY_HINT_FILE_PATH;
}

// Placeholder and password hints turn the text editor into a hint carrying one.
void props_apply_text_hint(EditorPropertyText *in_editor, const PropertyHint in_hint, const String &in_hint_text) {
	if (in_hint == PROPERTY_HINT_PLACEHOLDER_TEXT) {
		in_editor->set_placeholder(in_hint_text);
	} else if (in_hint == PROPERTY_HINT_PASSWORD) {
		in_editor->set_secret(true);
		in_editor->set_placeholder(in_hint_text);
	}
}

EditorProperty *props_new_multiline_editor(const String &in_hint_text) {
	const Vector<String> flags = in_hint_text.split(",", false);
	EditorPropertyMultilineText *editor = heap_new(EditorPropertyMultilineText(false));
	if (flags.has("monospace")) {
		editor->set_monospaced(true);
	}
	if (flags.has("no_wrap")) {
		editor->set_wrap_lines(false);
	}
	return editor;
}

EditorProperty *props_new_string_editor(const PropertyHint in_hint, const String &in_hint_text) {
	if (in_hint == PROPERTY_HINT_ENUM || in_hint == PROPERTY_HINT_ENUM_SUGGESTION) {
		return props_new_enum_text_editor(in_hint, in_hint_text, false);
	}
	if (in_hint == PROPERTY_HINT_INPUT_NAME) {
		return props_new_input_action_editor(in_hint_text, false);
	}
	if (in_hint == PROPERTY_HINT_AUDIO_BUS) {
		return props_new_audio_bus_editor(false);
	}
	if (in_hint == PROPERTY_HINT_MULTILINE_TEXT) {
		return props_new_multiline_editor(in_hint_text);
	}
	if (in_hint == PROPERTY_HINT_EXPRESSION) {
		return heap_new(EditorPropertyMultilineText(true));
	}
	if (in_hint == PROPERTY_HINT_TYPE_STRING) {
		EditorPropertyClassName *editor = heap_new(EditorPropertyClassName);
		editor->setup(in_hint_text, in_hint_text);
		return editor;
	}
	if (in_hint == PROPERTY_HINT_LOCALE_ID) {
		EditorPropertyLocale *editor = heap_new(EditorPropertyLocale);
		editor->setup(in_hint_text);
		return editor;
	}
	if (props_is_path_hint(in_hint)) {
		return props_new_path_editor(in_hint, in_hint_text);
	}

	EditorPropertyText *editor = heap_new(EditorPropertyText);
	if (in_hint_text.split(",").has("monospace")) {
		editor->set_monospaced(true);
	}
	props_apply_text_hint(editor, in_hint, in_hint_text);
	return editor;
}

EditorProperty *props_new_string_name_editor(const PropertyHint in_hint, const String &in_hint_text) {
	if (in_hint == PROPERTY_HINT_ENUM || in_hint == PROPERTY_HINT_ENUM_SUGGESTION) {
		return props_new_enum_text_editor(in_hint, in_hint_text, true);
	}
	if (in_hint == PROPERTY_HINT_INPUT_NAME) {
		return props_new_input_action_editor(in_hint_text, true);
	}
	if (in_hint == PROPERTY_HINT_AUDIO_BUS) {
		return props_new_audio_bus_editor(true);
	}

	EditorPropertyText *editor = heap_new(EditorPropertyText);
	props_apply_text_hint(editor, in_hint, in_hint_text);
	editor->set_string_name(true);
	return editor;
}

// Editors with a single range hint, filled in the same way for every shape.
template <typename Editor>
Editor *props_with_range(Editor *in_editor, const PropertyHint in_hint, const String &in_hint_text, double in_step) {
	in_editor->setup(EditorPropertyRules::parse_range_hint(in_hint, in_hint_text, in_step));
	return in_editor;
}

template <typename Editor>
Editor *props_with_range_and_link(Editor *in_editor, const PropertyHint in_hint, const String &in_hint_text, double in_step) {
	in_editor->setup(EditorPropertyRules::parse_range_hint(in_hint, in_hint_text, in_step), in_hint == PROPERTY_HINT_LINK);
	return in_editor;
}

// Whole number vectors snap to whole steps and always show their controls.
template <typename Editor>
Editor *props_with_int_range_and_link(Editor *in_editor, const PropertyHint in_hint, const String &in_hint_text) {
	EditorPropertyRangeHint range = EditorPropertyRules::parse_range_hint(in_hint, in_hint_text, 1, true);
	range.step = Math::round(range.step);
	in_editor->setup(range, in_hint == PROPERTY_HINT_LINK, true);
	return in_editor;
}

EditorProperty *props_new_quaternion_editor(const PropertyHint in_hint, const String &in_hint_text) {
	// Quaternions hold unit length numbers, so the step is as fine as the float type allows.
#ifdef REAL_T_IS_DOUBLE
	constexpr double quaternion_step = 1e-14;
#else
	constexpr double quaternion_step = 1e-6;
#endif
	EditorPropertyQuaternion *editor = heap_new(EditorPropertyQuaternion);
	editor->setup(EditorPropertyRules::parse_range_hint(in_hint, in_hint_text, quaternion_step), in_hint == PROPERTY_HINT_HIDE_QUATERNION_EDIT);
	return editor;
}

EditorProperty *props_new_entity_path_editor(const String &in_hint_text, const BitField<PropertyUsageFlags> in_usage, const PropertyHint in_hint) {
	EditorPropertyEntityPath *editor = heap_new(EditorPropertyEntityPath);
	if (in_hint == PROPERTY_HINT_ENTITY_PATH_VALID_TYPES && !in_hint_text.is_empty()) {
		const Vector<String> types = in_hint_text.split(",", false);
		const Vector<StringName> type_names = Variant(types); // The variant converts between the two vector types.
		editor->setup(type_names, (in_usage & PROPERTY_USAGE_ENTITY_PATH_FROM_SCENE_ROOT));
	}
	return editor;
}

// A resource that inherits from a type of the setting is edited in its own inspector.
void props_open_resource_apart(EditorPropertyResource *in_editor, const String &in_hint_text) {
	const PackedStringArray apart_types = GET_EDITOR_SETTING("interface/inspector/resources_to_open_in_new_inspector");
	for (const String &apart : apart_types) {
		for (int i = 0; i < in_hint_text.get_slice_count(","); i++) {
			if (ClassRegistry::is_parent_class(in_hint_text.get_slicec(',', i), apart)) {
				in_editor->set_use_sub_inspector(false);
			}
		}
	}
}

EditorProperty *props_new_object_editor(Object *in_object, const String &in_path, const PropertyHint in_hint, const String &in_hint_text) {
	if (in_hint == PROPERTY_HINT_ENTITY_TYPE) {
		EditorPropertyEntityPath *editor = heap_new(EditorPropertyEntityPath);
		const Vector<String> types = in_hint_text.split(",", false);
		const Vector<StringName> type_names = Variant(types); // The variant converts between the two vector types.
		editor->setup(type_names, false, true);
		return editor;
	}

	const bool typed = in_hint == PROPERTY_HINT_RESOURCE_TYPE;
	EditorPropertyResource *editor = heap_new(EditorPropertyResource);
	editor->setup(in_object, in_path, typed ? in_hint_text : "Resource");
	if (typed) {
		props_open_resource_apart(editor, in_hint_text);
	}
	return editor;
}

EditorProperty *props_new_dictionary_editor(const PropertyHint in_hint, const String &in_hint_text) {
	if (in_hint == PROPERTY_HINT_LOCALIZABLE_STRING) {
		return heap_new(EditorPropertyLocalizableString);
	}
	EditorPropertyDictionary *editor = heap_new(EditorPropertyDictionary);
	editor->setup(in_hint, in_hint_text);
	return editor;
}

// The array type and all packed array types are listed together in the enum.
bool props_is_array_type(const Variant::Type in_type) {
	static_assert(Variant::PACKED_VECTOR4_ARRAY + 1 == Variant::VARIANT_MAX, "A new variant type may need an array editor.");
	return in_type >= Variant::ARRAY && in_type <= Variant::PACKED_VECTOR4_ARRAY;
}

EditorProperty *props_new_array_editor(const Variant::Type in_type, const String &in_hint_text) {
	EditorPropertyArray *editor = heap_new(EditorPropertyArray);
	editor->setup(in_type, in_hint_text);
	return editor;
}

// Vector, matrix and box shapes. Returns null for any other type.
EditorProperty *props_new_math_editor(const Variant::Type in_type, const PropertyHint in_hint, const String &in_hint_text, double in_step, bool in_wide) {
	switch (in_type) {
		case Variant::VECTOR2:
			return props_with_range_and_link(heap_new(EditorPropertyVector2(in_wide)), in_hint, in_hint_text, in_step);
		case Variant::VECTOR2I:
			return props_with_int_range_and_link(heap_new(EditorPropertyVector2i(in_wide)), in_hint, in_hint_text);
		case Variant::RECT2:
			return props_with_range(heap_new(EditorPropertyRect2(in_wide)), in_hint, in_hint_text, in_step);
		case Variant::RECT2I: {
			EditorPropertyRect2i *editor = heap_new(EditorPropertyRect2i(in_wide));
			editor->setup(EditorPropertyRules::parse_range_hint(in_hint, in_hint_text, 1, true));
			return editor;
		}
		case Variant::VECTOR3:
			return props_with_range_and_link(heap_new(EditorPropertyVector3(in_wide)), in_hint, in_hint_text, in_step);
		case Variant::VECTOR3I:
			return props_with_int_range_and_link(heap_new(EditorPropertyVector3i(in_wide)), in_hint, in_hint_text);
		case Variant::VECTOR4:
			return props_with_range_and_link(heap_new(EditorPropertyVector4), in_hint, in_hint_text, in_step);
		case Variant::VECTOR4I:
			return props_with_int_range_and_link(heap_new(EditorPropertyVector4i), in_hint, in_hint_text);
		case Variant::TRANSFORM2D:
			return props_with_range(heap_new(EditorPropertyTransform2D), in_hint, in_hint_text, in_step);
		case Variant::PLANE:
			return props_with_range(heap_new(EditorPropertyPlane(in_wide)), in_hint, in_hint_text, in_step);
		case Variant::QUATERNION:
			return props_new_quaternion_editor(in_hint, in_hint_text);
		case Variant::AABB:
			return props_with_range(heap_new(EditorPropertyAABB), in_hint, in_hint_text, in_step);
		case Variant::BASIS:
			return props_with_range(heap_new(EditorPropertyBasis), in_hint, in_hint_text, in_step);
		case Variant::TRANSFORM3D:
			return props_with_range(heap_new(EditorPropertyTransform3D), in_hint, in_hint_text, in_step);
		case Variant::PROJECTION:
			return props_with_range(heap_new(EditorPropertyProjection), in_hint, in_hint_text, in_step);
		default:
			return nullptr;
	}
}

} //namespace

EditorProperty *EditorInspectorDefaultPlugin::get_editor_for_property(Object *in_object, const Variant::Type in_type_arg, const String &in_path, const PropertyHint in_hint, const String &in_hint_text, const BitField<PropertyUsageFlags> in_usage, const bool in_wide) {
	const double default_float_step = GET_EDITOR_SETTING("interface/inspector/default_float_step");

	switch (in_type_arg) {
		case Variant::NIL:
			if (in_usage & PROPERTY_USAGE_NIL_IS_VARIANT) {
				return heap_new(EditorPropertyVariant);
			}
			return heap_new(EditorPropertyNil);
		case Variant::BOOL:
			return heap_new(EditorPropertyCheck);
		case Variant::INT:
			return props_new_int_editor(in_hint, in_hint_text);
		case Variant::FLOAT:
			return props_new_float_editor(in_hint, in_hint_text, default_float_step);
		case Variant::STRING:
			return props_new_string_editor(in_hint, in_hint_text);
		case Variant::STRING_NAME:
			return props_new_string_name_editor(in_hint, in_hint_text);
		case Variant::COLOR: {
			EditorPropertyColor *editor = heap_new(EditorPropertyColor);
			editor->setup(in_hint != PROPERTY_HINT_COLOR_NO_ALPHA);
			return editor;
		}
		case Variant::ENTITY_PATH:
			return props_new_entity_path_editor(in_hint_text, in_usage, in_hint);
		case Variant::RID:
			return heap_new(EditorPropertyRID);
		case Variant::OBJECT:
			return props_new_object_editor(in_object, in_path, in_hint, in_hint_text);
		case Variant::CALLABLE:
			return heap_new(EditorPropertyCallable);
		case Variant::SIGNAL:
			return heap_new(EditorPropertySignal);
		case Variant::DICTIONARY:
			return props_new_dictionary_editor(in_hint, in_hint_text);
		default:
			if (props_is_array_type(in_type_arg)) {
				return props_new_array_editor(in_type_arg, in_hint_text);
			}
			return props_new_math_editor(in_type_arg, in_hint, in_hint_text, default_float_step, in_wide);
	}
}
