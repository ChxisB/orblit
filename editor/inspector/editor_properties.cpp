/**************************************************************************/
/*  editor_properties.cpp                                                 */

#include "editor_properties.h"

#include "core/config/project_settings.h"
#include "core/input/input_map.h"
#include "core/io/marshalls.h"
#include "core/io/resource_loader.h"
#include "core/object/callable_mp.h"
#include "core/object/class_registry.h"
#include "core/string/translation_system.h"
#include "editor/docks/editor_dock_manager.h"
#include "editor/docks/inspector_dock.h"
#include "editor/docks/stage_dock.h"
#include "editor/editor_node.h"
#include "editor/editor_string_names.h"
#include "editor/inspector/editor_properties_array_dict.h"
#include "editor/inspector/editor_properties_vector.h"
#include "editor/inspector/editor_resource_picker.h"
#include "editor/inspector/property_selector.h"
#include "editor/scene/stage_editor.h"
#include "editor/script/syntax_highlighters.h"
#include "editor/settings/editor_settings.h"
#include "editor/settings/project_settings_editor.h"
#include "editor/themes/editor_scale.h"
#include "editor/widgets/create_dialog.h"
#include "editor/widgets/editor_color_capsule.h"
#include "editor/widgets/editor_file_dialog.h"
#include "editor/widgets/editor_spin_slider.h"
#include "editor/widgets/editor_variant_type_selectors.h"
#include "scene/planar/gpu_particles_planar.h"
#include "scene/resources/font.h"
#include "scene/resources/mesh.h"
#include "scene/resources/sky.h"
#include "scene/spatial/fog_volume.h"
#include "scene/spatial/gpu_particles_spatial.h"
#include "scene/stage/stage.h"
#include "scene/stage/window.h"
#include "scene/ui/check_button.h"
#include "scene/ui/color_picker.h"
#include "scene/ui/flow_container.h"
#include "scene/ui/grid_container.h"
#include "scene/ui/text_edit.h"
#include "systems/audio/audio_system.h"
#include "systems/display/display_system.h"

#include "modules/modules_enabled.gen.h"

#ifdef MODULE_VISUAL_SHADER_ENABLED
#include "modules/rendering/visual_shader/vs_nodes/visual_shader_nodes.h"
#endif // MODULE_VISUAL_SHADER_ENABLED

///////////////////// NIL /////////////////////////

void EditorPropertyNil::update_property() {
}

EditorPropertyNil::EditorPropertyNil() {
	Label *prop_label = heap_new(Label);
	prop_label->set_text("<null>");
	add_child(prop_label);
}

//////////////////// VARIANT ///////////////////////

void EditorPropertyVariant::_change_type(int in_to_type) {
	new_type = Variant::Type(in_to_type);

	Variant zero;
	Callable::CallError ce;
	Variant::construct(new_type, zero, nullptr, 0, ce);
	emit_changed(get_edited_property(), zero);
}

void EditorPropertyVariant::_popup_edit_menu() {
	if (change_type == nullptr) {
		change_type = heap_new(EditorVariantTypePopupMenu(false));
		change_type->connect(SCENE_NAME(id_pressed), member_callable(this, &EditorPropertyVariant::_change_type));
		content->add_child(change_type);
	}

	Rect2 rect = edit_button->get_screen_rect();
	change_type->set_position(rect.get_end() - Vector2(change_type->get_contents_minimum_size().x, 0));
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

void EditorPropertyVariant::update_property() {
	const Variant &value = get_edited_property_value();
	if (new_type == Variant::VARIANT_MAX) {
		new_type = value.get_type();
	}

	if (new_type != current_type) {
		current_type = new_type;

		if (sub_property) {
			heap_delete(sub_property);
			sub_property = nullptr;
		}

		if (current_type == Variant::OBJECT) {
			Object *obj = value.get_validated_object();
			if (Object::cast_to<EncodedObjectAsID>(obj)) {
				EditorPropertyObjectID *editor = heap_new(EditorPropertyObjectID);
				editor->setup("Object");
				sub_property = editor;
			} else {
				sub_property = EditorInspector::instantiate_property_editor(nullptr, current_type, "", PROPERTY_HINT_RESOURCE_TYPE, Resource::get_static_class_name(), PROPERTY_USAGE_NONE);
			}
		} else {
			sub_property = EditorInspector::instantiate_property_editor(nullptr, current_type, "", PROPERTY_HINT_NONE, "", PROPERTY_USAGE_NONE);
		}
		RETURN_IF_NULL(sub_property);

		// Doesn't affect foldable property types, since they don't start with a bottom editor.
		set_bottom_editor(sub_property->get_bottom_editor() ? content : nullptr);

		sub_property->set_object_and_property(get_edited_object(), get_edited_property());
		sub_property->set_name_split_ratio(0);
		sub_property->set_selectable(false);
		sub_property->set_use_folding(is_using_folding());
		sub_property->set_read_only(is_read_only());
		sub_property->set_h_size_flags(SIZE_EXPAND_FILL);
		sub_property->connect(CACHED_NAME("property_changed"), member_callable((EditorProperty *)this, &EditorProperty::emit_changed));
		sub_property->connect(CACHED_NAME("object_id_selected"), member_callable(this, &EditorPropertyVariant::_object_id_selected));
		content->add_child(sub_property);
		content->move_child(sub_property, 0);
		sub_property->update_property();
	} else if (sub_property) {
		sub_property->update_property();
	}
	new_type = Variant::VARIANT_MAX;
}

EditorPropertyVariant::EditorPropertyVariant() {
	content = heap_new(HBoxContainer);
	add_child(content);

	edit_button = heap_new(Button);
	edit_button->set_flat(true);
	edit_button->set_theme_type_variation(CACHED_NAME("EditorInspectorButton"));
	edit_button->set_accessibility_name(TTRC("Edit"));
	edit_button->connect(SCENE_NAME(pressed), member_callable(this, &EditorPropertyVariant::_popup_edit_menu));
	content->add_child(edit_button);
}

///////////////////// TEXT /////////////////////////

void EditorPropertyText::_notification(int in_what) {
	switch (in_what) {
		case NOTIFICATION_THEME_CHANGED: {
			_update_theme();
		} break;
	}
}

void EditorPropertyText::_set_read_only(bool in_read_only) {
	text->set_editable(!in_read_only);
}

void EditorPropertyText::_update_theme() {
	Ref<Font> font;
	int font_size;

	if (monospaced) {
		font = get_theme_font(CACHED_NAME("source"), EditorStringName(EditorFonts));
		font_size = get_theme_font_size(CACHED_NAME("source_size"), EditorStringName(EditorFonts));
	} else {
		font = get_theme_font(SCENE_NAME(font), CACHED_NAME("LineEdit"));
		font_size = get_theme_font_size(SCENE_NAME(font_size), CACHED_NAME("LineEdit"));
	}

	text->add_theme_font_override(SCENE_NAME(font), font);
	text->add_theme_font_size_override(SCENE_NAME(font_size), font_size);
}

void EditorPropertyText::_text_submitted(const String &in_string_arg) {
	if (updating) {
		return;
	}

	if (text->has_focus()) {
		_text_changed(in_string_arg);
	}
}

void EditorPropertyText::_text_changed(const String &in_string_arg) {
	if (updating) {
		return;
	}

	// Set tooltip so that the full text is displayed in a tooltip if hovered.
	// This is useful when using a narrow inspector, as the text can be trimmed otherwise.
	if (text->is_secret()) {
		text->set_tooltip_text(get_tooltip_string(text->get_placeholder()));
	} else {
		text->set_tooltip_text(get_tooltip_string(text->get_text()));
	}

	if (string_name) {
		emit_changed(get_edited_property(), StringName(in_string_arg));
	} else {
		emit_changed(get_edited_property(), in_string_arg);
	}
}

void EditorPropertyText::update_property() {
	String s = get_edited_property_value();
	updating = true;
	if (text->get_text() != s) {
		int caret = text->get_caret_column();
		text->set_text(s);
		if (text->is_secret()) {
			text->set_tooltip_text(get_tooltip_string(text->get_placeholder()));
		} else {
			text->set_tooltip_text(get_tooltip_string(s));
		}
		text->set_caret_column(caret);
	}
	text->set_editable(!is_read_only());
	updating = false;
}

void EditorPropertyText::set_string_name(bool in_enabled) {
	string_name = in_enabled;
	if (in_enabled) {
		Label *prefix = heap_new(Label("&"));
		prefix->set_tooltip_text("StringName");
		prefix->set_mouse_filter(MOUSE_FILTER_STOP);
		text->get_parent()->add_child(prefix);
		text->get_parent()->move_child(prefix, 0);
	}
}

void EditorPropertyText::set_secret(bool in_enabled) {
	text->set_secret(in_enabled);
}

void EditorPropertyText::set_placeholder(const String &in_string_arg) {
	text->set_placeholder(in_string_arg);
}

void EditorPropertyText::set_monospaced(bool in_monospaced) {
	if (in_monospaced == monospaced) {
		return;
	}
	monospaced = in_monospaced;
	_update_theme();
}

EditorPropertyText::EditorPropertyText() {
	HBoxContainer *hb = heap_new(HBoxContainer);
	add_child(hb);

	text = heap_new(LineEdit);
	text->set_h_size_flags(SIZE_EXPAND_FILL);
	text->set_auto_translate_mode(AUTO_TRANSLATE_MODE_DISABLED); // Prevents translating placeholder.
	hb->add_child(text);
	add_focusable(text);
	text->connect(SCENE_NAME(text_changed), member_callable(this, &EditorPropertyText::_text_changed));
	text->connect(SCENE_NAME(text_submitted), member_callable(this, &EditorPropertyText::_text_submitted));
}

///////////////////// MULTILINE TEXT /////////////////////////

void EditorPropertyMultilineText::_set_read_only(bool in_read_only) {
	text->set_editable(!in_read_only);
	open_big_text->set_disabled(in_read_only);
}

void EditorPropertyMultilineText::_big_text_changed() {
	text->set_text(big_text->get_text());
	// Set tooltip so that the full text is displayed in a tooltip if hovered.
	// This is useful when using a narrow inspector, as the text can be trimmed otherwise.
	text->set_tooltip_text(get_tooltip_string(big_text->get_text()));
	emit_changed(get_edited_property(), big_text->get_text(), "", true);
}

void EditorPropertyMultilineText::_text_changed() {
	text->set_tooltip_text(get_tooltip_string(text->get_text()));
	emit_changed(get_edited_property(), text->get_text(), "", true);
}

void EditorPropertyMultilineText::_open_big_text() {
	if (!big_text_dialog) {
		big_text = heap_new(TextEdit);
		if (expression) {
			big_text->set_syntax_highlighter(text->get_syntax_highlighter());
		}
		big_text->connect(SCENE_NAME(text_changed), member_callable(this, &EditorPropertyMultilineText::_big_text_changed));
		big_text->set_line_wrapping_mode(wrap_lines
						? TextEdit::LineWrappingMode::LINE_WRAPPING_BOUNDARY
						: TextEdit::LineWrappingMode::LINE_WRAPPING_NONE);
		big_text_dialog = heap_new(AcceptDialog);
		big_text_dialog->add_child(big_text);
		big_text_dialog->set_title(TTR("Edit Text:"));
		add_child(big_text_dialog);
	}

	big_text_dialog->popup_centered_clamped(Size2(1000, 900) * EDSCALE, 0.8);
	big_text->set_text(text->get_text());
	big_text->grab_focus();

	_update_theme();
}

void EditorPropertyMultilineText::update_property() {
	String t = get_edited_property_value();
	if (text->get_text() != t) {
		text->set_text(t);
		text->set_tooltip_text(get_tooltip_string(t));
		if (big_text && big_text->is_visible_in_stage()) {
			big_text->set_text(t);
		}
	}
}

void EditorPropertyMultilineText::_update_theme() {
	Ref<Texture2D> df = get_editor_theme_icon(CACHED_NAME("DistractionFree"));
	open_big_text->set_button_icon(df);

	Ref<Font> font;
	int font_size;
	if (expression) {
		font = get_theme_font(CACHED_NAME("expression"), EditorStringName(EditorFonts));
		font_size = get_theme_font_size(CACHED_NAME("expression_size"), EditorStringName(EditorFonts));
	} else {
		// Non expression.
		if (monospaced) {
			font = get_theme_font(CACHED_NAME("source"), EditorStringName(EditorFonts));
			font_size = get_theme_font_size(CACHED_NAME("source_size"), EditorStringName(EditorFonts));
		} else {
			font = get_theme_font(SCENE_NAME(font), CACHED_NAME("TextEdit"));
			font_size = get_theme_font_size(SCENE_NAME(font_size), CACHED_NAME("TextEdit"));
		}
	}
	text->add_theme_font_override(SCENE_NAME(font), font);
	text->add_theme_font_size_override(SCENE_NAME(font_size), font_size);
	text->set_line_wrapping_mode(wrap_lines
					? TextEdit::LineWrappingMode::LINE_WRAPPING_BOUNDARY
					: TextEdit::LineWrappingMode::LINE_WRAPPING_NONE);
	if (big_text) {
		big_text->add_theme_font_override(SCENE_NAME(font), font);
		big_text->add_theme_font_size_override(SCENE_NAME(font_size), font_size);
		big_text->set_line_wrapping_mode(wrap_lines
						? TextEdit::LineWrappingMode::LINE_WRAPPING_BOUNDARY
						: TextEdit::LineWrappingMode::LINE_WRAPPING_NONE);
	}

	text->set_custom_minimum_size(Vector2(0, font->get_height(font_size) * 6));
}

void EditorPropertyMultilineText::_notification(int in_what) {
	switch (in_what) {
		case NOTIFICATION_THEME_CHANGED: {
			_update_theme();
		} break;
	}
}

void EditorPropertyMultilineText::EditorPropertyMultilineText::set_monospaced(bool in_monospaced) {
	if (in_monospaced == monospaced) {
		return;
	}
	monospaced = in_monospaced;
	_update_theme();
}

bool EditorPropertyMultilineText::EditorPropertyMultilineText::get_monospaced() {
	return monospaced;
}

void EditorPropertyMultilineText::EditorPropertyMultilineText::set_wrap_lines(bool in_wrap_lines) {
	if (in_wrap_lines == wrap_lines) {
		return;
	}
	wrap_lines = in_wrap_lines;
	_update_theme();
}

bool EditorPropertyMultilineText::EditorPropertyMultilineText::get_wrap_lines() {
	return wrap_lines;
}

EditorPropertyMultilineText::EditorPropertyMultilineText(bool in_expression) :
		expression(in_expression) {
	HBoxContainer *hb = heap_new(HBoxContainer);
	hb->add_theme_constant_override("separation", 0);
	add_child(hb);
	set_bottom_editor(hb);
	text = heap_new(TextEdit);
	text->connect(SCENE_NAME(text_changed), member_callable(this, &EditorPropertyMultilineText::_text_changed));
	text->set_line_wrapping_mode(TextEdit::LineWrappingMode::LINE_WRAPPING_BOUNDARY);
	add_focusable(text);
	hb->add_child(text);
	text->set_h_size_flags(SIZE_EXPAND_FILL);
	open_big_text = heap_new(Button);
	open_big_text->set_accessibility_name(TTRC("Open Text Edit Dialog"));
	open_big_text->set_flat(true);
	open_big_text->set_theme_type_variation(CACHED_NAME("EditorInspectorButton"));
	open_big_text->connect(SCENE_NAME(pressed), member_callable(this, &EditorPropertyMultilineText::_open_big_text));
	hb->add_child(open_big_text);
	big_text_dialog = nullptr;
	big_text = nullptr;

	if (expression) {
		Ref<EditorStandardSyntaxHighlighter> highlighter;
		highlighter.instantiate();
		text->set_syntax_highlighter(highlighter);
	}
}

///////////////////// TEXT ENUM /////////////////////////

void EditorPropertyTextEnum::_set_read_only(bool in_read_only) {
	option_button->set_disabled(in_read_only);
	edit_button->set_disabled(in_read_only);
}

void EditorPropertyTextEnum::_emit_changed_value(const String &in_string_arg) {
	if (string_name) {
		emit_changed(get_edited_property(), StringName(in_string_arg));
	} else {
		emit_changed(get_edited_property(), in_string_arg);
	}
}

void EditorPropertyTextEnum::_option_selected(int in_which) {
	_emit_changed_value(option_button->get_item_metadata(in_which));
}

void EditorPropertyTextEnum::_edit_custom_value() {
	default_layout->hide();
	edit_custom_layout->show();
	custom_value_edit->grab_focus(true);
}

void EditorPropertyTextEnum::_custom_value_submitted(const String &in_value) {
	edit_custom_layout->hide();
	default_layout->show();

	_emit_changed_value(in_value.strip_edges());
}

void EditorPropertyTextEnum::_custom_value_accepted() {
	String new_value = custom_value_edit->get_text().strip_edges();
	_custom_value_submitted(new_value);
}

void EditorPropertyTextEnum::_custom_value_canceled() {
	custom_value_edit->set_text(get_edited_property_value());

	edit_custom_layout->hide();
	default_layout->show();
}

void EditorPropertyTextEnum::update_property() {
	String current_value = get_edited_property_value();
	int default_option = options.find(current_value);

	// The list can change in the loose mode.
	if (loose_mode) {
		custom_value_edit->set_text(current_value);
		option_button->clear();

		// Manually entered value.
		if (default_option < 0 && !current_value.is_empty()) {
			option_button->add_item(current_value, options.size() + 1001);
			option_button->set_item_metadata(-1, current_value);
			option_button->select(0);

			option_button->add_separator();
		}

		// Add an explicit empty value for clearing the property.
		option_button->add_item("", options.size() + 1000);
		option_button->set_item_metadata(-1, String());

		for (int i = 0; i < options.size(); i++) {
			option_button->add_item(option_names[i], i);
			option_button->set_item_metadata(-1, options[i]);
			if (options[i] == current_value) {
				option_button->select(option_button->get_item_count() - 1);
			}
		}
	} else {
		option_button->select(default_option);
		if (default_option < 0) {
			option_button->set_text(current_value);
		}
	}
}

void EditorPropertyTextEnum::setup(const Vector<String> &in_options, const Vector<String> &in_option_names, bool in_string_name, bool in_loose_mode) {
	RETURN_IF(!in_option_names.is_empty() && in_option_names.size() != in_options.size());

	string_name = in_string_name;
	loose_mode = in_loose_mode;

	options = in_options;
	if (in_option_names.is_empty()) {
		option_names = in_options;
	} else {
		option_names = in_option_names;
	}

	if (loose_mode) {
		// Add an explicit empty value for clearing the property in the loose mode.
		option_button->add_item("", options.size() + 1000);
		option_button->set_item_metadata(-1, String());
	}

	for (int i = 0; i < options.size(); i++) {
		option_button->add_item(option_names[i], i);
		option_button->set_item_metadata(-1, options[i]);
	}

	if (loose_mode) {
		edit_button->show();
	}
}

void EditorPropertyTextEnum::_notification(int in_what) {
	switch (in_what) {
		case NOTIFICATION_THEME_CHANGED: {
			edit_button->set_button_icon(get_editor_theme_icon(CACHED_NAME("Edit")));
			accept_button->set_button_icon(get_editor_theme_icon(CACHED_NAME("ImportCheck")));
			cancel_button->set_button_icon(get_editor_theme_icon(CACHED_NAME("ImportFail")));
		} break;
	}
}

EditorPropertyTextEnum::EditorPropertyTextEnum() {
	HBoxContainer *hb = heap_new(HBoxContainer);
	add_child(hb);

	default_layout = heap_new(HBoxContainer);
	default_layout->set_h_size_flags(SIZE_EXPAND_FILL);
	hb->add_child(default_layout);

	edit_custom_layout = heap_new(HBoxContainer);
	edit_custom_layout->set_h_size_flags(SIZE_EXPAND_FILL);
	edit_custom_layout->hide();
	hb->add_child(edit_custom_layout);

	option_button = heap_new(OptionButton);
	option_button->set_accessibility_name(TTRC("Enum Options"));
	option_button->set_h_size_flags(SIZE_EXPAND_FILL);
	option_button->set_clip_text(true);
	option_button->set_fit_to_longest_item(false);
	option_button->set_flat(true);
	option_button->set_search_bar_enabled(true);
	option_button->set_search_bar_min_item_count(10);
	option_button->set_theme_type_variation(CACHED_NAME("EditorInspectorButton"));
	option_button->set_auto_translate_mode(AUTO_TRANSLATE_MODE_DISABLED);
	default_layout->add_child(option_button);
	option_button->connect(SCENE_NAME(item_selected), member_callable(this, &EditorPropertyTextEnum::_option_selected));

	edit_button = heap_new(Button);
	edit_button->set_accessibility_name(TTRC("Edit"));
	edit_button->set_flat(true);
	edit_button->set_theme_type_variation(CACHED_NAME("EditorInspectorButton"));
	edit_button->hide();
	default_layout->add_child(edit_button);
	edit_button->connect(SCENE_NAME(pressed), member_callable(this, &EditorPropertyTextEnum::_edit_custom_value));

	custom_value_edit = heap_new(LineEdit);
	custom_value_edit->set_accessibility_name(TTRC("Custom Value"));
	custom_value_edit->set_h_size_flags(SIZE_EXPAND_FILL);
	edit_custom_layout->add_child(custom_value_edit);
	custom_value_edit->connect(SCENE_NAME(text_submitted), member_callable(this, &EditorPropertyTextEnum::_custom_value_submitted));

	accept_button = heap_new(Button);
	accept_button->set_accessibility_name(TTRC("Accept Custom Value Edit"));
	accept_button->set_flat(true);
	accept_button->set_theme_type_variation(CACHED_NAME("EditorInspectorButton"));
	edit_custom_layout->add_child(accept_button);
	accept_button->connect(SCENE_NAME(pressed), member_callable(this, &EditorPropertyTextEnum::_custom_value_accepted));

	cancel_button = heap_new(Button);
	cancel_button->set_accessibility_name(TTRC("Cancel Custom Value Edit"));
	cancel_button->set_flat(true);
	cancel_button->set_theme_type_variation(CACHED_NAME("EditorInspectorButton"));
	edit_custom_layout->add_child(cancel_button);
	cancel_button->connect(SCENE_NAME(pressed), member_callable(this, &EditorPropertyTextEnum::_custom_value_canceled));

	add_focusable(option_button);
	add_focusable(edit_button);
	add_focusable(custom_value_edit);
	add_focusable(accept_button);
	add_focusable(cancel_button);
}

//////////////////// LOCALE ////////////////////////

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

	String locale_code = get_edited_property_value();
	dialog->set_locale(locale_code);
	dialog->popup_locale_dialog();
}

void EditorPropertyLocale::update_property() {
	String locale_code = get_edited_property_value();
	locale->set_text(locale_code);
	locale->set_tooltip_text(locale_code);
}

void EditorPropertyLocale::setup(const String &in_hint_text) {
}

void EditorPropertyLocale::_notification(int in_what) {
	switch (in_what) {
		case NOTIFICATION_THEME_CHANGED: {
			locale_edit->set_button_icon(get_editor_theme_icon(CACHED_NAME("Translation")));
		} break;
	}
}

void EditorPropertyLocale::_locale_focus_exited() {
	_locale_selected(locale->get_text());
}

EditorPropertyLocale::EditorPropertyLocale() {
	HBoxContainer *locale_hb = heap_new(HBoxContainer);
	add_child(locale_hb);
	locale = heap_new(LineEdit);
	locale->set_accessibility_name(TTRC("Locale"));
	locale_hb->add_child(locale);
	locale->connect(SCENE_NAME(text_submitted), member_callable(this, &EditorPropertyLocale::_locale_selected));
	locale->connect(SCENE_NAME(focus_exited), member_callable(this, &EditorPropertyLocale::_locale_focus_exited));
	locale->set_h_size_flags(SIZE_EXPAND_FILL);

	locale_edit = heap_new(Button);
	locale_edit->set_accessibility_name(TTRC("Edit"));
	locale_edit->set_clip_text(true);
	locale_edit->set_theme_type_variation(CACHED_NAME("EditorInspectorButton"));
	locale_hb->add_child(locale_edit);
	add_focusable(locale);
	dialog = nullptr;
	locale_edit->connect(SCENE_NAME(pressed), member_callable(this, &EditorPropertyLocale::_locale_pressed));
}

///////////////////// PATH /////////////////////////

void EditorPropertyPath::_set_read_only(bool in_read_only) {
	path->set_editable(!in_read_only);
	path_edit->set_disabled(in_read_only);
}

void EditorPropertyPath::_path_selected(const String &in_path) {
	String full_path = in_path;

	if (enable_uid) {
		const ResourceUID::ID id = ResourceLoader::get_resource_uid(full_path);
		if (id != ResourceUID::INVALID_ID) {
			full_path = ResourceUID::get_singleton()->id_to_text(id);
		}
	}

	emit_changed(get_edited_property(), full_path);
	update_property();
}

String EditorPropertyPath::_get_path_text(bool in_allow_uid) {
	String full_path = get_edited_property_value();
	if (!in_allow_uid && full_path.begins_with("uid://")) {
		full_path = ResourceUID::uid_to_path(full_path);
	}

	return full_path;
}

void EditorPropertyPath::_path_pressed() {
	if (!dialog) {
		dialog = heap_new(EditorFileDialog);
		dialog->connect("file_selected", member_callable(this, &EditorPropertyPath::_path_selected));
		dialog->connect("dir_selected", member_callable(this, &EditorPropertyPath::_path_selected));
		add_child(dialog);
	}

	String full_path = _get_path_text();

	dialog->clear_filters();

	if (global) {
		dialog->set_access(EditorFileDialog::ACCESS_FILESYSTEM);
	} else {
		dialog->set_access(EditorFileDialog::ACCESS_RESOURCES);
	}

	if (folder) {
		dialog->set_file_mode(EditorFileDialog::FILE_MODE_OPEN_DIR);
		dialog->set_current_dir(full_path);
	} else {
		dialog->set_file_mode(save_mode ? EditorFileDialog::FILE_MODE_SAVE_FILE : EditorFileDialog::FILE_MODE_OPEN_FILE);
		for (int i = 0; i < extensions.size(); i++) {
			String e = extensions[i].strip_edges();
			if (!e.is_empty()) {
				dialog->add_filter(extensions[i].strip_edges());
			}
		}
		dialog->set_current_path(full_path);
	}

	dialog->popup_file_dialog();
}

void EditorPropertyPath::update_property() {
	String full_path = _get_path_text(display_uid);
	path->set_text(full_path);
	path->set_tooltip_text(full_path);

	toggle_uid->set_visible(get_edited_property_value().operator String().begins_with("uid://"));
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
	switch (in_what) {
		case NOTIFICATION_THEME_CHANGED: {
			if (folder) {
				path_edit->set_button_icon(get_editor_theme_icon(CACHED_NAME("FolderBrowse")));
			} else {
				path_edit->set_button_icon(get_editor_theme_icon(CACHED_NAME("FileBrowse")));
			}
			_update_uid_icon();
		} break;
	}
}

void EditorPropertyPath::_path_focus_exited() {
	_path_selected(path->get_text());
}

void EditorPropertyPath::_toggle_uid_display() {
	display_uid = !display_uid;
	_update_uid_icon();
	update_property();
}

void EditorPropertyPath::_update_uid_icon() {
	toggle_uid->set_button_icon(get_editor_theme_icon(display_uid ? CACHED_NAME("UID") : CACHED_NAME("EntityPath")));
}

void EditorPropertyPath::_drop_data_fw(const Point2 &in_point, const Variant &in_data_arg, Control *in_from) {
	const Dictionary drag_data = in_data_arg;
	const Vector<String> filesPaths = drag_data["files"];

	_path_selected(filesPaths[0]);
}

bool EditorPropertyPath::_can_drop_data_fw(const Point2 &in_point, const Variant &in_data_arg, Control *in_from) const {
	const Dictionary drag_data = in_data_arg;
	const String type = drag_data.get("type", "");
	if (folder) {
		if (type != "files_and_dirs") {
			return false;
		}
	} else {
		if (type != "files") {
			return false;
		}
	}
	const Vector<String> filesPaths = drag_data["files"];
	if (folder) {
		if (filesPaths.size() > 1) {
			for (const String &p : filesPaths) {
				if (!p.ends_with("/")) {
					return false;
				}
			}
		}
		return true;
	} else {
		if (filesPaths.is_empty()) {
			return false;
		}

		for (const String &extension : extensions) {
			if (filesPaths[0].ends_with(extension.substr(1))) {
				return true;
			}
		}
	}

	return false;
}

EditorPropertyPath::EditorPropertyPath() {
	HBoxContainer *path_hb = heap_new(HBoxContainer);
	add_child(path_hb);
	path = heap_new(LineEdit);
	path->set_accessibility_name(TTRC("Path"));
	SET_DRAG_FORWARDING_CDU(path, EditorPropertyPath);
	path->set_structured_text_bidi_override(TextSystem::STRUCTURED_TEXT_FILE);
	path_hb->add_child(path);
	path->connect(SCENE_NAME(text_submitted), member_callable(this, &EditorPropertyPath::_path_selected));
	path->connect(SCENE_NAME(focus_exited), member_callable(this, &EditorPropertyPath::_path_focus_exited));
	path->set_h_size_flags(SIZE_EXPAND_FILL);

	toggle_uid = heap_new(Button);
	toggle_uid->set_accessibility_name(TTRC("Toggle Display UID"));
	toggle_uid->set_tooltip_text(TTRC("Toggles displaying between path and UID.\nThe UID is the actual value of this property."));
	toggle_uid->set_pressed(false);
	toggle_uid->set_theme_type_variation(CACHED_NAME("EditorInspectorButton"));
	path_hb->add_child(toggle_uid);
	add_focusable(toggle_uid);
	toggle_uid->connect(SCENE_NAME(pressed), member_callable(this, &EditorPropertyPath::_toggle_uid_display));

	path_edit = heap_new(Button);
	path_edit->set_theme_type_variation(CACHED_NAME("EditorInspectorButton"));
	path_edit->set_accessibility_name(TTRC("Edit"));
	path_hb->add_child(path_edit);
	add_focusable(path);
	path_edit->connect(SCENE_NAME(pressed), member_callable(this, &EditorPropertyPath::_path_pressed));
}

///////////////////// CLASS NAME /////////////////////////

void EditorPropertyClassName::_set_read_only(bool in_read_only) {
	property->set_disabled(in_read_only);
}

void EditorPropertyClassName::setup(const String &in_base_type, const String &in_selected_type) {
	base_type = in_base_type;
	dialog->set_base_type(base_type);
	selected_type = in_selected_type;
	property->set_text(selected_type);
}

void EditorPropertyClassName::update_property() {
	String s = get_edited_property_value();
	property->set_text(s);
	selected_type = s;
}

void EditorPropertyClassName::_property_selected() {
	dialog->popup_create(true, true, get_edited_property_value(), get_edited_property());
}

void EditorPropertyClassName::_dialog_created() {
	selected_type = dialog->get_selected_type();
	emit_changed(get_edited_property(), selected_type);
	update_property();
}

EditorPropertyClassName::EditorPropertyClassName() {
	property = heap_new(Button);
	property->set_clip_text(true);
	property->set_theme_type_variation(CACHED_NAME("EditorInspectorButton"));
	add_child(property);
	add_focusable(property);
	property->set_text(selected_type);
	property->connect(SCENE_NAME(pressed), member_callable(this, &EditorPropertyClassName::_property_selected));
	dialog = heap_new(CreateDialog);
	dialog->set_base_type(base_type);
	dialog->connect("create", member_callable(this, &EditorPropertyClassName::_dialog_created));
	add_child(dialog);
}

///////////////////// CHECK /////////////////////////

void EditorPropertyCheck::_set_read_only(bool in_read_only) {
	toggle->set_disabled(in_read_only);
}

void EditorPropertyCheck::_toggle_pressed() {
	emit_changed(get_edited_property(), toggle->is_pressed());
}

void EditorPropertyCheck::update_property() {
	bool c = get_edited_property_value();
	toggle->set_pressed(c);
	toggle->set_disabled(is_read_only());
}

EditorPropertyCheck::EditorPropertyCheck() {
	toggle = heap_new(CheckButton);
	toggle->set_h_size_flags(SIZE_SHRINK_BEGIN);
	toggle->set_accessibility_name(TTR("On"));
	add_child(toggle);
	add_focusable(toggle);
	toggle->connect(SCENE_NAME(pressed), member_callable(this, &EditorPropertyCheck::_toggle_pressed));
}

///////////////////// ENUM /////////////////////////

void EditorPropertyEnum::_set_read_only(bool in_read_only) {
	options->set_disabled(in_read_only);
}

void EditorPropertyEnum::_option_selected(int in_which) {
	int64_t val = options->get_item_metadata(in_which);
	emit_changed(get_edited_property(), val);
}

void EditorPropertyEnum::update_property() {
	Variant current = get_edited_property_value();
	if (current.get_type() == Variant::NIL) {
		options->select(-1);
		options->set_text("<null>");
		return;
	}

	int64_t which = current;
	for (int i = 0; i < options->get_item_count(); i++) {
		if (which == (int64_t)options->get_item_metadata(i)) {
			options->select(i);
			return;
		}
	}
	options->select(-1);
	options->set_text(itos(which));
}

void EditorPropertyEnum::setup(const Vector<String> &in_options) {
	options->clear();
	HashMap<int64_t, Vector<String>> items;
	int64_t current_val = 0;
	for (const String &option : in_options) {
		if (option.get_slice_count(":") != 1) {
			current_val = option.get_slicec(':', 1).to_int();
		}
		items[current_val].push_back(option.get_slicec(':', 0));
		current_val += 1;
	}

	for (const KeyValue<int64_t, Vector<String>> &K : items) {
		options->add_item(String(", ").join(K.value));
		options->set_item_metadata(-1, K.key);
	}
}

void EditorPropertyEnum::set_option_button_clip(bool in_enable) {
	options->set_clip_text(in_enable);
}

OptionButton *EditorPropertyEnum::get_option_button() {
	return options;
}

EditorPropertyEnum::EditorPropertyEnum() {
	options = heap_new(OptionButton);
	options->set_clip_text(true);
	options->set_fit_to_longest_item(false);
	options->set_flat(true);
	options->set_theme_type_variation(CACHED_NAME("EditorInspectorButton"));
	options->set_auto_translate_mode(AUTO_TRANSLATE_MODE_DISABLED);
	options->set_search_bar_enabled(true);
	options->set_search_bar_min_item_count(10);
	add_child(options);
	add_focusable(options);
	options->connect(SCENE_NAME(item_selected), member_callable(this, &EditorPropertyEnum::_option_selected));
}

///////////////////// FLAGS /////////////////////////

void EditorPropertyFlags::_set_read_only(bool in_read_only) {
	for (CheckBox *check : flags) {
		check->set_disabled(in_read_only);
	}
}

void EditorPropertyFlags::_flag_toggled(int in_index) {
	uint32_t value = get_edited_property_value();
	if (flags[in_index]->is_pressed()) {
		value |= flag_values[in_index];
	} else {
		value &= ~flag_values[in_index];
	}

	emit_changed(get_edited_property(), value);
}

void EditorPropertyFlags::update_property() {
	uint32_t value = get_edited_property_value();

	for (int i = 0; i < flags.size(); i++) {
		flags[i]->set_pressed((value & flag_values[i]) == flag_values[i]);
	}
}

void EditorPropertyFlags::setup(const Vector<String> &in_options) {
	RETURN_IF(flags.size());

	bool first = true;
	uint32_t current_val;
	for (int i = 0; i < in_options.size(); i++) {
		// An empty option is not considered a "flag".
		String option = in_options[i].strip_edges();
		if (option.is_empty()) {
			continue;
		}
		const int flag_index = flags.size(); // Index of the next element (added by the code below).

		// Value for a flag can be explicitly overridden.
		Vector<String> text_split = option.split(":");
		if (text_split.size() != 1) {
			current_val = text_split[1].to_int();
			// Skip entries like "None:0" (it's not an actual flag).
			if (current_val == 0) {
				continue;
			}
		} else {
			current_val = 1u << i;
		}
		flag_values.push_back(current_val);

		// Create a CheckBox for the current flag.
		CheckBox *cb = heap_new(CheckBox);
		cb->set_text(text_split[0]);
		cb->set_clip_text(true);
		cb->connect(SCENE_NAME(pressed), member_callable(this, &EditorPropertyFlags::_flag_toggled).bind(flag_index));
		add_focusable(cb);
		vbox->add_child(cb);
		flags.push_back(cb);

		// Can't use `i == 0` because we want to find the first none-empty option.
		if (first) {
			set_label_reference(cb);
			first = false;
		}
	}
}

EditorPropertyFlags::EditorPropertyFlags() {
	vbox = heap_new(VBoxContainer);
	vbox->set_auto_translate_mode(AUTO_TRANSLATE_MODE_DISABLED);
	add_child(vbox);
}

///////////////////// LAYERS /////////////////////////

static constexpr int LAYER_DOT = 32;
static constexpr int LAYER_DOT_GAP = 8;
static constexpr int LAYER_CHIP_DISC = 20;
static constexpr int LAYER_CHIP_GAP = 4;
// The row names this many layers and counts the rest.
static constexpr int LAYER_CHIPS = 4;

struct LayerDisc {
	Point2 center;
	real_t radius = 0;
	int number = 0;
	bool on = false;
	bool lit = false;
};

static void _draw_layer_disc(Control *in_canvas, const LayerDisc &in_disc) {
	const StringName type = CACHED_NAME("EditorLayerDisc");
	Color fill = in_canvas->get_theme_color(in_disc.on ? CACHED_NAME("on_fill") : CACHED_NAME("off_fill"), type);
	if (in_disc.lit) {
		fill = fill.lightened(0.15);
	}
	in_canvas->draw_circle(in_disc.center, in_disc.radius, fill, true, -1.0, true);

	const Ref<Font> font = in_canvas->get_theme_font(SCENE_NAME(font), CACHED_NAME("Button"));
	const int font_size = in_canvas->get_theme_font_size(SCENE_NAME(font_size), CACHED_NAME("Button"));
	const Point2 at(in_disc.center.x - in_disc.radius, in_disc.center.y + (font->get_ascent(font_size) - font->get_descent(font_size)) / 2);
	const Color color = in_canvas->get_theme_color(in_disc.on ? CACHED_NAME("on_text") : CACHED_NAME("off_text"), type);
	in_canvas->draw_string(font, at.round(), itos(in_disc.number), HORIZONTAL_ALIGNMENT_CENTER, in_disc.radius * 2, font_size, color);
}

// A layer that is on: its number on a disc, then its name.
class EditorLayerChip final : public Button {
	ORBLIT_CLASS(EditorLayerChip, Button);

	int number = 0;

protected:
	void _notification(int in_what) {
		if (in_what == NOTIFICATION_DRAW) {
			const real_t radius = EDSCALE_RND(LAYER_CHIP_DISC) / 2.0;
			const real_t from_edge = get_theme_stylebox(CoreStringName(normal))->get_margin(SIDE_LEFT) + radius;
			_draw_layer_disc(this, { Point2(is_layout_rtl() ? get_size().x - from_edge : from_edge, get_size().y / 2), radius, number, true });
		}
	}

public:
	// The disc takes its room beside the name, which is aligned away from it.
	virtual Size2 get_minimum_size() const override {
		Size2 size = Button::get_minimum_size();
		size.x += EDSCALE_RND(LAYER_CHIP_DISC + LAYER_CHIP_GAP);
		size.y = MAX(size.y, EDSCALE_RND(LAYER_CHIP_DISC + LAYER_CHIP_GAP * 2));
		return size;
	}

	EditorLayerChip(int in_layer, const String &in_name) :
			number(in_layer + 1) {
		set_text(in_name);
		set_text_alignment(HORIZONTAL_ALIGNMENT_RIGHT);
		set_theme_type_variation(CACHED_NAME("LayerChip"));
		set_auto_translate_mode(AUTO_TRANSLATE_MODE_DISABLED);
	}
};

// Discs run in rows of two groups.
int EditorPropertyLayersGrid::_get_dots_per_row() const {
	return MAX(1, layer_group_size * 2);
}

Rect2 EditorPropertyLayersGrid::get_dot_rect(int in_layer) const {
	const real_t side = EDSCALE_RND(LAYER_DOT);
	const real_t step = side + EDSCALE_RND(LAYER_DOT_GAP);
	real_t x = (in_layer % _get_dots_per_row()) * step;
	if (is_layout_rtl()) {
		x = get_size().x - x - side;
	}
	return Rect2(x, (in_layer / _get_dots_per_row()) * step, side, side);
}

uint32_t EditorPropertyLayersGrid::_get_dot_at(const Point2 &in_position) const {
	for (uint32_t i = 0; i < layer_count; i++) {
		if (get_dot_rect(i).has_point(in_position)) {
			return i;
		}
	}
	return HOVERED_INDEX_NONE;
}

void EditorPropertyLayersGrid::_rename_pressed(int in_menu) {
	emit_signal(CACHED_NAME("rename_requested"), renamed_layer_index);
}

EditorPropertyLayersGrid::EditorPropertyLayersGrid() {
	layer_rename = heap_new(PopupMenu);
	layer_rename->add_item(TTR("Rename Layer"), 0);
	add_child(layer_rename);
	layer_rename->connect(SCENE_NAME(id_pressed), member_callable(this, &EditorPropertyLayersGrid::_rename_pressed));
	set_focus_mode(FOCUS_ALL);
}

void EditorPropertyLayersGrid::set_read_only(bool in_read_only) {
	read_only = in_read_only;
	set_modulate(Color(1, 1, 1, read_only ? 0.5 : 1.0));
}

Size2 EditorPropertyLayersGrid::get_minimum_size() const {
	if (layer_count == 0) {
		return Size2();
	}
	const int rows = (layer_count + _get_dots_per_row() - 1) / _get_dots_per_row();
	const real_t gap = EDSCALE_RND(LAYER_DOT_GAP);
	return Size2(_get_dots_per_row(), rows) * (EDSCALE_RND(LAYER_DOT) + gap) - Size2(gap, gap);
}

String EditorPropertyLayersGrid::get_tooltip(const Point2 &in_pos_arg) const {
	const uint32_t layer = _get_dot_at(in_pos_arg);
	return layer < uint32_t(tooltips.size()) ? tooltips[layer] : String();
}

void EditorPropertyLayersGrid::_update_hovered(const Point2 &in_position) {
	const uint32_t layer = _get_dot_at(in_position);
	if (layer != hovered_index) {
		hovered_index = layer;
		if (layer != HOVERED_INDEX_NONE) {
			cursor_index = layer;
		}
		queue_redraw();
	}
}

void EditorPropertyLayersGrid::_on_hover_exit() {
	if (hovered_index != HOVERED_INDEX_NONE) {
		hovered_index = HOVERED_INDEX_NONE;
		queue_redraw();
	}
	dragging = false;
}

void EditorPropertyLayersGrid::_update_flag(bool in_replace_arg) {
	if (hovered_index == HOVERED_INDEX_NONE) {
		return;
	}
	// We base our choice on the hovered flag, so that it always matches the hovered flag.
	if (!in_replace_arg) {
		value ^= 1u << hovered_index;
	} else if (value == 1u << hovered_index) {
		// Turning off the only flag turns on all the others. This allows for quicker toggling.
		value = ~value;
	} else {
		// Replace all flags with the hovered flag ("solo mode").
		value = 1u << hovered_index;
	}
	emit_signal(CACHED_NAME("flag_changed"), value);
	queue_redraw();
}

// How far an arrow press moves the cursor. Zero for any other event.
int EditorPropertyLayersGrid::_get_key_step(const Ref<InputEvent> &in_event) const {
	const int forward = is_layout_rtl() ? -1 : 1;
	if (in_event->is_action_pressed(CACHED_NAME("ui_right"), true)) {
		return forward;
	}
	if (in_event->is_action_pressed(CACHED_NAME("ui_left"), true)) {
		return -forward;
	}
	if (in_event->is_action_pressed(CACHED_NAME("ui_down"), true)) {
		return _get_dots_per_row();
	}
	return in_event->is_action_pressed(CACHED_NAME("ui_up"), true) ? -_get_dots_per_row() : 0;
}

// Arrows move the cursor and accept toggles the disc under it. An arrow that
// would leave the discs is left to move the focus on.
bool EditorPropertyLayersGrid::_key_input(const Ref<InputEvent> &in_event) {
	const bool accept = in_event->is_action_pressed(CACHED_NAME("ui_accept"));
	const int step = _get_key_step(in_event);
	const int to = int(cursor_index) + step;
	if ((!accept && step == 0) || to < 0 || to >= int(layer_count)) {
		return false;
	}
	cursor_index = to;
	hovered_index = to;
	if (accept) {
		const Ref<InputEventWithModifiers> held = in_event;
		_update_flag(held.is_valid() && held->is_command_or_control_pressed());
	}
	_describe_cursor();
	queue_redraw();
	return true;
}

// A screen reader reads the layer under the cursor and whether it is on.
void EditorPropertyLayersGrid::_describe_cursor() {
	if (cursor_index >= uint32_t(tooltips.size())) {
		return;
	}
	const bool on = value & (1u << cursor_index);
	set_accessibility_name(vformat(on ? TTR("%s, on") : TTR("%s, off"), tooltips[cursor_index].get_slicec('\n', 0)));
}

void EditorPropertyLayersGrid::gui_input(const Ref<InputEvent> &in_ev) {
	if (read_only) {
		return;
	}
	if (_key_input(in_ev)) {
		accept_event();
		return;
	}
	const Ref<InputEventMouseMotion> mm = in_ev;
	if (mm.is_valid()) {
		_update_hovered(mm->get_position());
		if (dragging && hovered_index != HOVERED_INDEX_NONE && dragging_value_to_set != bool(value & (1u << hovered_index))) {
			value ^= 1u << hovered_index;
			emit_signal(CACHED_NAME("flag_changed"), value);
			queue_redraw();
		}
		return;
	}

	const Ref<InputEventMouseButton> mb = in_ev;
	if (mb.is_valid() && mb->get_button_index() == MouseButton::LEFT && mb->is_pressed()) {
		_update_hovered(mb->get_position());
		bool replace_mode = mb->is_command_or_control_pressed();
		_update_flag(replace_mode);
		if (!replace_mode && hovered_index != HOVERED_INDEX_NONE) {
			dragging = true;
			dragging_value_to_set = bool(value & (1u << hovered_index));
		}
	}
	if (mb.is_valid() && mb->get_button_index() == MouseButton::LEFT && !mb->is_pressed()) {
		dragging = false;
	}
	if (mb.is_valid() && mb->get_button_index() == MouseButton::RIGHT && mb->is_pressed()) {
		_update_hovered(mb->get_position());
		if (hovered_index != HOVERED_INDEX_NONE) {
			renamed_layer_index = hovered_index;
			layer_rename->set_position(get_screen_position() + mb->get_position());
			layer_rename->reset_size();
			layer_rename->popup();
		}
	}
}

void EditorPropertyLayersGrid::_notification(int in_what) {
	switch (in_what) {
		case NOTIFICATION_DRAW: {
			for (uint32_t i = 0; i < layer_count; i++) {
				const Rect2 rect = get_dot_rect(i);
				_draw_layer_disc(this, { rect.get_center(), rect.size.x / 2, int(i + 1), bool(value & (1u << i)), i == hovered_index });
				if (i == cursor_index && has_focus(true)) {
					draw_arc(rect.get_center(), rect.size.x / 2 + EDSCALE_RND(2), 0, Math::TAU, 32, get_theme_color(CACHED_NAME("accent_color"), EditorStringName(Editor)), EDSCALE_RND(2), true);
				}
			}
		} break;

		// A keyboard user needs to see where they start.
		case NOTIFICATION_FOCUS_ENTER: {
			if (has_focus(true)) {
				_describe_cursor();
			}
		} break;

		case NOTIFICATION_MOUSE_EXIT: {
			_on_hover_exit();
		} break;
	}
}

void EditorPropertyLayersGrid::set_flag(uint32_t p_flag) {
	value = p_flag;
	queue_redraw();
}

void EditorPropertyLayersGrid::register_members() {
	ADD_SIGNAL(MethodInfo("flag_changed", PropertyInfo(Variant::INT, "flag")));
	ADD_SIGNAL(MethodInfo("rename_requested", PropertyInfo(Variant::INT, "layer_id")));
}

// The first layer is the one everything starts on.
static String _get_unnamed_layer(int in_index) {
	return in_index == 0 ? String(TTR("Default")) : vformat(TTR("Layer %d"), in_index + 1);
}

void EditorPropertyLayers::_notification(int in_what) {
	switch (in_what) {
		case NOTIFICATION_THEME_CHANGED: {
			add_button->set_button_icon(get_editor_theme_icon(CACHED_NAME("Add")));
		} break;
	}
}

void EditorPropertyLayers::_set_read_only(bool in_read_only) {
	add_button->set_disabled(in_read_only);
	grid->set_read_only(in_read_only);
	_show_value(grid->value);
}

void EditorPropertyLayers::_grid_changed(uint32_t in_grid) {
	_show_value(in_grid);
	emit_changed(get_edited_property(), in_grid);
}

void EditorPropertyLayers::update_property() {
	_show_value(get_edited_property_value());
}

void EditorPropertyLayers::_show_value(uint32_t in_value) {
	grid->set_flag(in_value);
	_show_chips(in_value);

	Vector<String> on;
	for (int i = 0; i < names.size(); i++) {
		if (in_value & (1u << i)) {
			on.push_back(vformat("%d %s", i + 1, names[i]));
		}
	}
	summary->set_text(vformat(TTR("On: %s"), on.is_empty() ? TTR("none") : String(U" · ").join(on)));
}

// The first layers that are on, then a count of the rest, then the button that adds one.
void EditorPropertyLayers::_show_chips(uint32_t in_value) {
	while (chips->get_child_count() > 1) {
		Entity *old = chips->get_child(0);
		chips->remove_child(old);
		old->queue_destroy();
	}

	int on = 0;
	for (int i = 0; i < names.size(); i++) {
		if (!(in_value & (1u << i))) {
			continue;
		}
		on++;
		if (on <= LAYER_CHIPS) {
			_add_chip(heap_new(EditorLayerChip(i, names[i])), grid->tooltips[i]);
		}
	}
	if (on > LAYER_CHIPS) {
		Button *rest = heap_new(Button);
		rest->set_text(vformat("+%d", on - LAYER_CHIPS));
		_add_chip(rest, TTR("Show every layer"));
	}
}

void EditorPropertyLayers::_add_chip(Button *in_chip, const String &in_tooltip) {
	in_chip->set_tooltip_text(in_tooltip);
	in_chip->set_disabled(is_read_only());
	in_chip->connect(SCENE_NAME(pressed), member_callable(this, &EditorPropertyLayers::_open_picker));
	chips->add_child(in_chip);
	chips->move_child(add_button, -1);
}

// The picker hangs under the row and lines up with its end.
void EditorPropertyLayers::_open_picker() {
	picker_title->set_text(get_label());
	picker->reset_size();
	const Rect2 row = chips->get_screen_rect();
	picker->set_position(Point2(row.get_end().x - picker->get_contents_minimum_size().x, row.get_end().y));
	// Keyboard users land on the discs. A click leaves the focus ring hidden.
	const Control *opener = get_viewport()->gui_get_focus_owner();
	picker->popup();
	grid->grab_focus(opener == nullptr || !opener->has_focus(true));
}

// All and None leave any bits past the listed layers as they are.
void EditorPropertyLayers::_set_listed_layers(bool in_on) {
	const uint32_t listed = names.size() >= 32 ? UINT32_MAX : (1u << names.size()) - 1;
	_grid_changed(in_on ? grid->value | listed : grid->value & ~listed);
}

void EditorPropertyLayers::_edit_names() {
	picker->hide();
	ProjectSettingsEditor::get_singleton()->popup_project_settings(true);
	ProjectSettingsEditor::get_singleton()->set_general_page(basename);
}

void EditorPropertyLayers::_rename_requested(int in_layer) {
	RETURN_IF_BAD_INDEX(in_layer, names.size());
	renamed_layer_index = in_layer;
	picker->hide();
	rename_dialog->set_title(vformat(TTR("Renaming Layer %d:"), in_layer + 1));
	rename_dialog_text->set_text(names[in_layer]);
	// Leaving it blank gives the layer this name back.
	rename_dialog_text->set_placeholder(_get_unnamed_layer(in_layer));
	rename_dialog_text->select(0, names[in_layer].length());
	rename_dialog->popup_centered(Size2(300, 80) * EDSCALE);
	rename_dialog_text->grab_focus();
}

void EditorPropertyLayers::_rename_confirmed() {
	const String new_name = rename_dialog_text->get_text().strip_edges();
	if (new_name.contains_char('/') || new_name.contains_char('\\') || new_name.contains_char(':')) {
		EditorNode::get_singleton()->show_warning(TTR("Name contains invalid characters."));
		return;
	}
	set_layer_name(renamed_layer_index, new_name);
}

struct LayerKind {
	const char *basename;
	int group_size;
	int count;
	const char *hint;
};

// In the order of LayerType.
static constexpr LayerKind LAYER_KINDS[] = {
	{ "layer_names/planar_physics", 4, 32, TTRC("Things only touch where one looks for a layer the other is on.") },
	{ "layer_names/planar_render", 5, 20, TTRC("Cameras and lights only use things on layers they share.") },
	{ "layer_names/planar_navigation", 4, 32, TTRC("A path only uses regions on layers it shares.") },
	{ "layer_names/spatial_physics", 4, 32, TTRC("Things only touch where one looks for a layer the other is on.") },
	{ "layer_names/spatial_render", 5, 20, TTRC("Cameras and lights only use things on layers they share.") },
	{ "layer_names/spatial_navigation", 4, 32, TTRC("A path only uses regions on layers it shares.") },
	{ "layer_names/avoidance", 4, 32, TTRC("Agents only steer round agents on layers they avoid.") },
};

void EditorPropertyLayers::setup(LayerType in_layer_type) {
	layer_type = in_layer_type;
	const LayerKind &kind = LAYER_KINDS[in_layer_type];
	basename = kind.basename;

	names.clear();
	Vector<String> tooltips;
	for (int i = 0; i < kind.count; i++) {
		const String setting = basename + vformat("/layer_%d", i + 1);
		String name;
		if (ProjectSettings::get_singleton()->has_setting(setting)) {
			name = GET_PROJECT_SETTING(setting);
		}
		if (name.is_empty()) {
			name = _get_unnamed_layer(i);
		}
		names.push_back(name);
		tooltips.push_back(name + "\n" + vformat(TTR("Bit %d, value %d"), i, 1u << i));
	}

	grid->tooltips = tooltips;
	grid->layer_group_size = kind.group_size;
	grid->layer_count = kind.count;
	grid->update_minimum_size();

	// Text that wraps takes its width from the discs.
	const Size2 width(grid->get_minimum_size().x, 0);
	picker_hint->set_custom_minimum_size(width);
	summary->set_custom_minimum_size(width);
	picker_hint->set_text(TTR(kind.hint));
	_show_value(grid->value);
}

void EditorPropertyLayers::set_layer_name(int in_index, const String &in_name_arg) {
	const String property_name = basename + vformat("/layer_%d", in_index + 1);
	if (ProjectSettings::get_singleton()->has_setting(property_name)) {
		ProjectSettings::get_singleton()->set(property_name, in_name_arg);
		ProjectSettings::get_singleton()->save();
	}
}

void EditorPropertyLayers::set_note(const String &in_note) {
	note->set_text(in_note);
	note->set_visible(!in_note.is_empty());
}

void EditorPropertyLayers::_refresh_names() {
	setup(layer_type);
}

static Label *_add_layer_note(Control *in_column) {
	Label *note = heap_new(Label);
	note->set_theme_type_variation(CACHED_NAME("EditorLayerNote"));
	note->set_autowrap_mode(TextSystem::AUTOWRAP_WORD_SMART);
	in_column->add_child(note);
	return note;
}

static void _add_layer_action(Control *in_row, const String &in_text, const Callable &in_pressed) {
	Button *action = heap_new(Button);
	action->set_text(in_text);
	action->connect(SCENE_NAME(pressed), in_pressed);
	in_row->add_child(action);
}

void EditorPropertyLayers::_build_picker() {
	picker = heap_new(PopupPanel);
	picker->set_auto_translate_mode(AUTO_TRANSLATE_MODE_DISABLED);
	add_child(picker);

	VBoxContainer *column = heap_new(VBoxContainer);
	column->add_theme_constant_override("separation", EDSCALE_RND(8));
	picker->add_child(column);

	picker_title = heap_new(Label);
	picker_title->set_theme_type_variation(CACHED_NAME("HeaderSmall"));
	column->add_child(picker_title);
	picker_hint = _add_layer_note(column);

	grid = heap_new(EditorPropertyLayersGrid);
	grid->connect("flag_changed", member_callable(this, &EditorPropertyLayers::_grid_changed));
	grid->connect("rename_requested", member_callable(this, &EditorPropertyLayers::_rename_requested));
	column->add_child(grid);

	summary = _add_layer_note(column);
	_build_picker_actions(column);
}

void EditorPropertyLayers::_build_picker_actions(Control *in_column) {
	HBoxContainer *actions = heap_new(HBoxContainer);
	in_column->add_child(actions);
	_add_layer_action(actions, TTR("All"), member_callable(this, &EditorPropertyLayers::_set_listed_layers).bind(true));
	_add_layer_action(actions, TTR("None"), member_callable(this, &EditorPropertyLayers::_set_listed_layers).bind(false));

	Control *gap = heap_new(Control);
	gap->set_h_size_flags(SIZE_EXPAND_FILL);
	actions->add_child(gap);
	_add_layer_action(actions, TTR("Edit names"), member_callable(this, &EditorPropertyLayers::_edit_names));
}

void EditorPropertyLayers::_build_rename_dialog() {
	rename_dialog = heap_new(ConfirmationDialog);
	VBoxContainer *column = heap_new(VBoxContainer);
	rename_dialog->add_child(column);
	rename_dialog_text = heap_new(LineEdit);
	column->add_margin_child(TTR("Name:"), rename_dialog_text);
	rename_dialog->set_ok_button_text(TTR("Rename"));
	add_child(rename_dialog);
	rename_dialog->register_text_enter(rename_dialog_text);
	rename_dialog->connect(SCENE_NAME(confirmed), member_callable(this, &EditorPropertyLayers::_rename_confirmed));
}

EditorPropertyLayers::EditorPropertyLayers() {
	VBoxContainer *column = heap_new(VBoxContainer);
	add_child(column);
	set_bottom_editor(column);
	chips = heap_new(HFlowContainer);
	column->add_child(chips);
	note = _add_layer_note(column);
	note->hide();
	// The chips are their own shapes, so they sit straight on the card.
	set_draw_background(false);

	add_button = heap_new(Button);
	add_button->set_accessibility_name(TTRC("Add layer"));
	add_button->set_tooltip_text(TTRC("Choose layers"));
	add_button->connect(SCENE_NAME(pressed), member_callable(this, &EditorPropertyLayers::_open_picker));
	chips->add_child(add_button);
	add_focusable(add_button);

	_build_picker();
	_build_rename_dialog();
	ProjectSettings::get_singleton()->connect("settings_changed", member_callable(this, &EditorPropertyLayers::_refresh_names));
}

///////////////////// INT /////////////////////////

void EditorPropertyInteger::_set_read_only(bool in_read_only) {
	spin->set_read_only(in_read_only);
}

void EditorPropertyInteger::_value_changed(int64_t val) {
	emit_changed(get_edited_property(), val);
}

void EditorPropertyInteger::set_deferred_drag_mode_enabled(bool in_enabled) {
	EditorProperty::set_deferred_drag_mode_enabled(in_enabled);

	spin->set_deferred_drag_mode_enabled(in_enabled);
}

void EditorPropertyInteger::update_property() {
	int64_t val = get_edited_property_display_value();
	spin->set_value_no_signal(val);
#ifdef DEBUG_ENABLED
	// If spin (currently EditorSplinSlider : Range) is changed so that it can use int64_t, then the below warning wouldn't be a problem.
	if (val != (int64_t)(double)(val)) {
		PRINT_WARNING("Cannot reliably represent '" + itos(val) + "' in the inspector, value is too large.");
	}
#endif
}

void EditorPropertyInteger::setup(const EditorPropertyRangeHint &in_range_hint) {
	spin->set_min(in_range_hint.min);
	spin->set_max(in_range_hint.max);
	spin->set_step(Math::round(in_range_hint.step));
	if (in_range_hint.hide_control) {
		spin->set_control_state(EditorSpinSlider::CONTROL_STATE_HIDE);
	} else {
		spin->set_control_state(in_range_hint.prefer_slider ? EditorSpinSlider::CONTROL_STATE_PREFER_SLIDER : EditorSpinSlider::CONTROL_STATE_DEFAULT);
	}
	spin->set_allow_greater(in_range_hint.or_greater);
	spin->set_allow_lesser(in_range_hint.or_less);
	spin->set_suffix(in_range_hint.suffix);
}

EditorPropertyInteger::EditorPropertyInteger() {
	spin = heap_new(EditorSpinSlider);
	spin->set_flat(true);
	spin->set_editing_integer(true);
	add_child(spin);
	add_focusable(spin);
	spin->connect(SCENE_NAME(value_changed), member_callable(this, &EditorPropertyInteger::_value_changed));
}

///////////////////// OBJECT ID /////////////////////////

ObjectID EditorPropertyObjectID::_get_object_id() const {
	const Variant value = get_edited_property_value();
	if (value.get_type() == Variant::OBJECT) {
		Object *obj = value.get_validated_object();
		EncodedObjectAsID *obj_as_id = Object::cast_to<EncodedObjectAsID>(obj);
		if (obj_as_id) {
			return obj_as_id->get_object_id();
		}
	}
	return value;
}

void EditorPropertyObjectID::_edit_pressed() {
	emit_signal(CACHED_NAME("object_id_selected"), get_edited_property(), _get_object_id());
}

void EditorPropertyObjectID::_set_read_only(bool in_read_only) {
	edit->set_disabled(in_read_only);
}

void EditorPropertyObjectID::update_property() {
	String type = base_type;
	if (type.is_empty()) {
		type = "Object";
	}

	const ObjectID id = _get_object_id();
	if (id.is_valid()) {
		edit->set_text(type + ": " + itos(id));
		edit->set_tooltip_text(type + ": " + itos(id));
		edit->set_disabled(false);
		edit->set_button_icon(EditorNode::get_singleton()->get_class_icon(type));
	} else {
		edit->set_text(TTR("<empty>"));
		edit->set_tooltip_text("");
		edit->set_disabled(true);
		edit->set_button_icon(Ref<Texture2D>());
	}
}

void EditorPropertyObjectID::_notification(int in_what) {
	switch (in_what) {
		case NOTIFICATION_THEME_CHANGED: {
			edit->add_theme_constant_override("icon_max_width", get_theme_constant(CACHED_NAME("class_icon_size"), EditorStringName(Editor)));
		} break;
	}
}

void EditorPropertyObjectID::setup(const String &in_base_type) {
	base_type = in_base_type;
}

EditorPropertyObjectID::EditorPropertyObjectID() {
	edit = heap_new(Button);
	edit->set_theme_type_variation(CACHED_NAME("EditorInspectorButton"));
	edit->set_accessibility_name(TTRC("Edit"));
	add_child(edit);
	add_focusable(edit);
	edit->set_text_overrun_behavior(TextSystem::OVERRUN_TRIM_ELLIPSIS);
	edit->connect(SCENE_NAME(pressed), member_callable(this, &EditorPropertyObjectID::_edit_pressed));
}

///////////////////// SIGNAL /////////////////////////

void EditorPropertySignal::_edit_pressed() {
	Signal signal = get_edited_property_value();
	emit_signal(CACHED_NAME("object_id_selected"), get_edited_property(), signal.get_object_id());
}

void EditorPropertySignal::update_property() {
	Signal signal = get_edited_property_value();

	edit->set_text("Signal: " + signal.get_name());
	edit->set_disabled(false);
	edit->set_button_icon(get_editor_theme_icon(CACHED_NAME("Signals")));
}

EditorPropertySignal::EditorPropertySignal() {
	edit = heap_new(Button);
	edit->set_theme_type_variation(CACHED_NAME("EditorInspectorButton"));
	edit->set_accessibility_name(TTRC("Edit"));
	add_child(edit);
	add_focusable(edit);
	edit->connect(SCENE_NAME(pressed), member_callable(this, &EditorPropertySignal::_edit_pressed));
}

///////////////////// CALLABLE /////////////////////////

void EditorPropertyCallable::update_property() {
	Callable callable = get_edited_property_value();

	edit->set_text("Callable");
	edit->set_disabled(true);
	edit->set_button_icon(get_editor_theme_icon(CACHED_NAME("Callable")));
}

EditorPropertyCallable::EditorPropertyCallable() {
	edit = heap_new(Button);
	edit->set_theme_type_variation(CACHED_NAME("EditorInspectorButton"));
	edit->set_accessibility_name(TTRC("Edit"));
	add_child(edit);
	add_focusable(edit);
}

///////////////////// FLOAT /////////////////////////

void EditorPropertyFloat::_set_read_only(bool in_read_only) {
	spin->set_read_only(in_read_only);
}

void EditorPropertyFloat::_value_changed(double val) {
	if (radians_as_degrees) {
		val = Math::deg_to_rad(val);
	}
	emit_changed(get_edited_property(), val);
}

void EditorPropertyFloat::set_deferred_drag_mode_enabled(bool in_enabled) {
	EditorProperty::set_deferred_drag_mode_enabled(in_enabled);

	spin->set_deferred_drag_mode_enabled(in_enabled);
}

void EditorPropertyFloat::update_property() {
	double val = get_edited_property_value();
	if (radians_as_degrees) {
		val = Math::rad_to_deg(val);
	}
	spin->set_value_no_signal(val);
}

void EditorPropertyFloat::setup(const EditorPropertyRangeHint &in_range_hint) {
	radians_as_degrees = in_range_hint.radians_as_degrees;
	spin->set_min(in_range_hint.min);
	spin->set_max(in_range_hint.max);
	spin->set_step(in_range_hint.step);
	if (in_range_hint.hide_control) {
		spin->set_control_state(EditorSpinSlider::CONTROL_STATE_HIDE);
	}
	spin->set_exp_ratio(in_range_hint.exp_range);
	spin->set_allow_greater(in_range_hint.or_greater);
	spin->set_allow_lesser(in_range_hint.or_less);
	spin->set_suffix(in_range_hint.suffix);
}

EditorPropertyFloat::EditorPropertyFloat() {
	spin = heap_new(EditorSpinSlider);
	spin->set_flat(true);
	add_child(spin);
	add_focusable(spin);
	spin->connect(SCENE_NAME(value_changed), member_callable(this, &EditorPropertyFloat::_value_changed));
}

///////////////////// EASING /////////////////////////

void EditorPropertyEasing::_set_read_only(bool in_read_only) {
	spin->set_read_only(in_read_only);
}

void EditorPropertyEasing::_drag_easing(const Ref<InputEvent> &in_ev) {
	if (is_read_only()) {
		return;
	}
	const Ref<InputEventMouseButton> mb = in_ev;
	if (mb.is_valid()) {
		if (mb->is_double_click() && mb->get_button_index() == MouseButton::LEFT) {
			_setup_spin();
		}

		if (mb->is_pressed() && mb->get_button_index() == MouseButton::RIGHT) {
			preset->set_position(easing_draw->get_screen_position() + mb->get_position());
			preset->reset_size();
			preset->popup();

			// Ensure the easing doesn't appear as being dragged
			dragging = false;
			easing_draw->queue_redraw();
		}

		if (mb->get_button_index() == MouseButton::LEFT) {
			dragging = mb->is_pressed();
			// Update to display the correct dragging color
			easing_draw->queue_redraw();
		}
	}

	const Ref<InputEventMouseMotion> mm = in_ev;

	if (dragging && mm.is_valid() && (mm->get_button_mask().has_flag(MouseButtonMask::LEFT))) {
		float rel = mm->get_relative().x;
		if (rel == 0) {
			return;
		}

		if (flip) {
			rel = -rel;
		}

		float val = get_edited_property_value();
		bool sg = val < 0;
		val = Math::abs(val);

		val = Math::log(val) / Math::log((float)2.0);
		// Logarithmic space.
		val += rel * 0.05;

		val = Math::pow(2.0f, val);
		if (sg) {
			val = -val;
		}

		// 0 is a singularity, but both positive and negative values
		// are otherwise allowed. Enforce 0+ as workaround.
		if (Math::is_zero_approx(val)) {
			val = 0.00001;
		}

		// Limit to a reasonable value to prevent the curve going into infinity,
		// which can cause crashes and other issues.
		val = CLAMP(val, -1'000'000, 1'000'000);

		emit_changed(get_edited_property(), val);
	}
}

void EditorPropertyEasing::_draw_easing() {
	RID ci = easing_draw->get_canvas_item();

	Size2 s = easing_draw->get_size();

	const int point_count = 48;

	const float exp = get_edited_property_value();

	const Ref<Font> f = get_theme_font(SCENE_NAME(font), CACHED_NAME("Label"));
	int font_size = get_theme_font_size(SCENE_NAME(font_size), CACHED_NAME("Label"));
	const Color font_color = get_theme_color(is_read_only() ? CACHED_NAME("font_uneditable_color") : SCENE_NAME(font_color), CACHED_NAME("LineEdit"));
	Color line_color;
	if (dragging) {
		line_color = get_theme_color(CACHED_NAME("accent_color"), EditorStringName(Editor));
	} else {
		line_color = get_theme_color(is_read_only() ? CACHED_NAME("font_uneditable_color") : SCENE_NAME(font_color), CACHED_NAME("LineEdit")) * Color(1, 1, 1, 0.9);
	}

	Vector<Point2> points;
	for (int i = 0; i <= point_count; i++) {
		float ifl = i / float(point_count);

		const float h = 1.0 - Math::ease(ifl, exp);

		if (flip) {
			ifl = 1.0 - ifl;
		}

		points.push_back(Point2(ifl * s.width, h * s.height));
	}

	easing_draw->draw_polyline(points, line_color, 1.0, true);
	// Draw more decimals for small numbers since higher precision is usually required for fine adjustments.
	int decimals;
	if (Math::abs(exp) < 0.1 - CMP_EPSILON) {
		decimals = 4;
	} else if (Math::abs(exp) < 1 - CMP_EPSILON) {
		decimals = 3;
	} else if (Math::abs(exp) < 10 - CMP_EPSILON) {
		decimals = 2;
	} else {
		decimals = 1;
	}

	const String &formatted = TranslationSystem::get_singleton()->format_number(rtos(exp).pad_decimals(decimals), _get_locale());
	f->draw_string(ci, Point2(10, 10 + f->get_ascent(font_size)), formatted, HORIZONTAL_ALIGNMENT_LEFT, -1, font_size, font_color);
}

void EditorPropertyEasing::update_property() {
	float val = get_edited_property_value();
	spin->set_value_no_signal(val);

	easing_draw->queue_redraw();
}

void EditorPropertyEasing::_set_preset(int in_preset) {
	static const float preset_value[EASING_MAX] = { 0.0, 1.0, 2.0, 0.5, -2.0, -0.5 };

	emit_changed(get_edited_property(), preset_value[in_preset]);
}

void EditorPropertyEasing::_setup_spin() {
	spin->setup_and_show();
	spin->get_line_edit()->set_text(TranslationSystem::get_singleton()->format_number(rtos(get_edited_property_value()), _get_locale()));
	spin->show();
}

void EditorPropertyEasing::_spin_value_changed(double in_value) {
	// Limit to a reasonable value to prevent the curve going into infinity,
	// which can cause crashes and other issues.
	in_value = CLAMP(in_value, -1'000'000, 1'000'000);

	if (positive_only) {
		// Force a positive or zero value if a negative value was manually entered by double-clicking.
		in_value = MAX(0.0, in_value);
	}

	emit_changed(get_edited_property(), in_value);
	_spin_focus_exited();
}

void EditorPropertyEasing::_spin_focus_exited() {
	spin->hide();
	// Ensure the easing doesn't appear as being dragged
	dragging = false;
	easing_draw->queue_redraw();
}

void EditorPropertyEasing::setup(bool in_positive_only, bool in_flip) {
	flip = in_flip;
	positive_only = in_positive_only;

	// Names need translation context, so they are set in NOTIFICATION_TRANSLATION_CHANGED.
	preset->add_item("", EASING_LINEAR);
	preset->add_item("", EASING_IN);
	preset->add_item("", EASING_OUT);
	preset->add_item("", EASING_ZERO);
	if (!positive_only) {
		preset->add_item("", EASING_IN_OUT);
		preset->add_item("", EASING_OUT_IN);
	}
}

void EditorPropertyEasing::_notification(int in_what) {
	switch (in_what) {
		case NOTIFICATION_THEME_CHANGED: {
			preset->set_item_icon(preset->get_item_index(EASING_LINEAR), get_editor_theme_icon(CACHED_NAME("CurveLinear")));
			preset->set_item_icon(preset->get_item_index(EASING_IN), get_editor_theme_icon(CACHED_NAME("CurveIn")));
			preset->set_item_icon(preset->get_item_index(EASING_OUT), get_editor_theme_icon(CACHED_NAME("CurveOut")));
			preset->set_item_icon(preset->get_item_index(EASING_ZERO), get_editor_theme_icon(CACHED_NAME("CurveConstant")));
			if (!positive_only) {
				preset->set_item_icon(preset->get_item_index(EASING_IN_OUT), get_editor_theme_icon(CACHED_NAME("CurveInOut")));
				preset->set_item_icon(preset->get_item_index(EASING_OUT_IN), get_editor_theme_icon(CACHED_NAME("CurveOutIn")));
			}
			easing_draw->set_custom_minimum_size(Size2(0, get_theme_font(SCENE_NAME(font), CACHED_NAME("Label"))->get_height(get_theme_font_size(SCENE_NAME(font_size), CACHED_NAME("Label"))) * 2));
		} break;

		case NOTIFICATION_TRANSLATION_CHANGED: {
			preset->set_item_text(preset->get_item_index(EASING_LINEAR), TTR("Linear", "Ease Type"));
			preset->set_item_text(preset->get_item_index(EASING_IN), TTR("Ease In", "Ease Type"));
			preset->set_item_text(preset->get_item_index(EASING_OUT), TTR("Ease Out", "Ease Type"));
			preset->set_item_text(preset->get_item_index(EASING_ZERO), TTR("Zero", "Ease Type"));
			if (!positive_only) {
				preset->set_item_text(preset->get_item_index(EASING_IN_OUT), TTR("Ease In-Out", "Ease Type"));
				preset->set_item_text(preset->get_item_index(EASING_OUT_IN), TTR("Ease Out-In", "Ease Type"));
			}
		} break;
	}
}

EditorPropertyEasing::EditorPropertyEasing() {
	easing_draw = heap_new(Control);
	easing_draw->connect(SCENE_NAME(draw), member_callable(this, &EditorPropertyEasing::_draw_easing));
	easing_draw->connect(SCENE_NAME(gui_input), member_callable(this, &EditorPropertyEasing::_drag_easing));
	easing_draw->set_default_cursor_shape(Control::CURSOR_MOVE);
	add_child(easing_draw);

	preset = heap_new(PopupMenu);
	preset->set_auto_translate_mode(AUTO_TRANSLATE_MODE_DISABLED);
	add_child(preset);
	preset->connect(SCENE_NAME(id_pressed), member_callable(this, &EditorPropertyEasing::_set_preset));

	spin = heap_new(EditorSpinSlider);
	spin->set_flat(true);
	spin->set_min(-100);
	spin->set_max(100);
	spin->set_step(0);
	spin->set_control_state(EditorSpinSlider::CONTROL_STATE_HIDE);
	spin->set_allow_lesser(true);
	spin->set_allow_greater(true);
	spin->connect(SCENE_NAME(value_changed), member_callable(this, &EditorPropertyEasing::_spin_value_changed));
	spin->get_line_edit()->connect(SCENE_NAME(focus_exited), member_callable(this, &EditorPropertyEasing::_spin_focus_exited));
	spin->hide();
	add_child(spin);
}

///////////////////// RECT2 /////////////////////////

void EditorPropertyRect2::_set_read_only(bool in_read_only) {
	for (int i = 0; i < 4; i++) {
		spin[i]->set_read_only(in_read_only);
	}
}

void EditorPropertyRect2::_value_changed(double val, const String &in_name_arg) {
	Rect2 r2;
	r2.position.x = spin[0]->get_value();
	r2.position.y = spin[1]->get_value();
	r2.size.x = spin[2]->get_value();
	r2.size.y = spin[3]->get_value();
	emit_changed(get_edited_property(), r2, in_name_arg);
}

void EditorPropertyRect2::update_property() {
	Rect2 val = get_edited_property_value();
	spin[0]->set_value_no_signal(val.position.x);
	spin[1]->set_value_no_signal(val.position.y);
	spin[2]->set_value_no_signal(val.size.x);
	spin[3]->set_value_no_signal(val.size.y);
}

void EditorPropertyRect2::_notification(int in_what) {
	switch (in_what) {
		case NOTIFICATION_THEME_CHANGED: {
			const Color *colors = _get_property_colors();
			for (int i = 0; i < 4; i++) {
				spin[i]->add_theme_color_override("label_color", colors[i % 2]);
			}
		} break;
	}
}

void EditorPropertyRect2::setup(const EditorPropertyRangeHint &in_range_hint) {
	for (int i = 0; i < 4; i++) {
		spin[i]->set_min(in_range_hint.min);
		spin[i]->set_max(in_range_hint.max);
		spin[i]->set_step(in_range_hint.step);
		if (in_range_hint.hide_control) {
			spin[i]->set_control_state(EditorSpinSlider::CONTROL_STATE_HIDE);
		}
		spin[i]->set_allow_greater(true);
		spin[i]->set_allow_lesser(true);
		spin[i]->set_suffix(in_range_hint.suffix);
	}
}

EditorPropertyRect2::EditorPropertyRect2(bool in_force_wide) {
	bool horizontal = in_force_wide || bool(GET_EDITOR_SETTING("interface/inspector/horizontal_vector_types_editing"));
	bool grid = false;
	BoxContainer *bc;

	if (in_force_wide) {
		bc = heap_new(HBoxContainer);
		add_child(bc);
	} else if (horizontal) {
		bc = heap_new(VBoxContainer);
		add_child(bc);
		set_bottom_editor(bc);

		bc->add_child(heap_new(HBoxContainer));
		bc->add_child(heap_new(HBoxContainer));
		grid = true;
	} else {
		bc = heap_new(VBoxContainer);
		add_child(bc);
	}

	static const char *desc[4] = { "x", "y", "w", "h" };
	for (int i = 0; i < 4; i++) {
		spin[i] = heap_new(EditorSpinSlider);
		spin[i]->set_label(desc[i]);
		spin[i]->set_accessibility_name(desc[i]);
		spin[i]->set_flat(true);

		if (grid) {
			bc->get_child(i / 2)->add_child(spin[i]);
		} else {
			bc->add_child(spin[i]);
		}

		add_focusable(spin[i]);
		spin[i]->connect(SCENE_NAME(value_changed), member_callable(this, &EditorPropertyRect2::_value_changed).bind(desc[i]));
		if (horizontal) {
			spin[i]->set_h_size_flags(SIZE_EXPAND_FILL);
		}
	}

	if (!horizontal) {
		set_label_reference(spin[0]); //show text and buttons around this
	}
}

///////////////////// RECT2i /////////////////////////

void EditorPropertyRect2i::_set_read_only(bool in_read_only) {
	for (int i = 0; i < 4; i++) {
		spin[i]->set_read_only(in_read_only);
	}
}

void EditorPropertyRect2i::_value_changed(double val, const String &in_name_arg) {
	Rect2i r2;
	r2.position.x = spin[0]->get_value();
	r2.position.y = spin[1]->get_value();
	r2.size.x = spin[2]->get_value();
	r2.size.y = spin[3]->get_value();
	emit_changed(get_edited_property(), r2, in_name_arg);
}

void EditorPropertyRect2i::update_property() {
	Rect2i val = get_edited_property_value();
	spin[0]->set_value_no_signal(val.position.x);
	spin[1]->set_value_no_signal(val.position.y);
	spin[2]->set_value_no_signal(val.size.x);
	spin[3]->set_value_no_signal(val.size.y);
}

void EditorPropertyRect2i::_notification(int in_what) {
	switch (in_what) {
		case NOTIFICATION_THEME_CHANGED: {
			const Color *colors = _get_property_colors();
			for (int i = 0; i < 4; i++) {
				spin[i]->add_theme_color_override("label_color", colors[i % 2]);
			}
		} break;
	}
}

void EditorPropertyRect2i::setup(const EditorPropertyRangeHint &in_range_hint) {
	for (int i = 0; i < 4; i++) {
		spin[i]->set_min(in_range_hint.min);
		spin[i]->set_max(in_range_hint.max);
		spin[i]->set_step(1);
		spin[i]->set_allow_greater(true);
		spin[i]->set_allow_lesser(true);
		spin[i]->set_suffix(in_range_hint.suffix);
		spin[i]->set_editing_integer(true);
	}
}

EditorPropertyRect2i::EditorPropertyRect2i(bool in_force_wide) {
	bool horizontal = in_force_wide || bool(GET_EDITOR_SETTING("interface/inspector/horizontal_vector_types_editing"));
	bool grid = false;
	BoxContainer *bc;

	if (in_force_wide) {
		bc = heap_new(HBoxContainer);
		add_child(bc);
	} else if (horizontal) {
		bc = heap_new(VBoxContainer);
		add_child(bc);
		set_bottom_editor(bc);

		bc->add_child(heap_new(HBoxContainer));
		bc->add_child(heap_new(HBoxContainer));
		grid = true;
	} else {
		bc = heap_new(VBoxContainer);
		add_child(bc);
	}

	static const char *desc[4] = { "x", "y", "w", "h" };
	for (int i = 0; i < 4; i++) {
		spin[i] = heap_new(EditorSpinSlider);
		spin[i]->set_label(desc[i]);
		spin[i]->set_accessibility_name(desc[i]);
		spin[i]->set_flat(true);

		if (grid) {
			bc->get_child(i / 2)->add_child(spin[i]);
		} else {
			bc->add_child(spin[i]);
		}

		add_focusable(spin[i]);
		spin[i]->connect(SCENE_NAME(value_changed), member_callable(this, &EditorPropertyRect2i::_value_changed).bind(desc[i]));
		if (horizontal) {
			spin[i]->set_h_size_flags(SIZE_EXPAND_FILL);
		}
	}

	if (!horizontal) {
		set_label_reference(spin[0]); //show text and buttons around this
	}
}

///////////////////// PLANE /////////////////////////

void EditorPropertyPlane::_set_read_only(bool in_read_only) {
	for (int i = 0; i < 4; i++) {
		spin[i]->set_read_only(in_read_only);
	}
}

void EditorPropertyPlane::_value_changed(double val, const String &in_name_arg) {
	Plane p;
	p.normal.x = spin[0]->get_value();
	p.normal.y = spin[1]->get_value();
	p.normal.z = spin[2]->get_value();
	p.d = spin[3]->get_value();
	emit_changed(get_edited_property(), p, in_name_arg);
}

void EditorPropertyPlane::update_property() {
	Plane val = get_edited_property_value();
	spin[0]->set_value_no_signal(val.normal.x);
	spin[1]->set_value_no_signal(val.normal.y);
	spin[2]->set_value_no_signal(val.normal.z);
	spin[3]->set_value_no_signal(val.d);
}

void EditorPropertyPlane::_notification(int in_what) {
	switch (in_what) {
		case NOTIFICATION_THEME_CHANGED: {
			const Color *colors = _get_property_colors();
			for (int i = 0; i < 4; i++) {
				spin[i]->add_theme_color_override("label_color", colors[i]);
			}
		} break;
	}
}

void EditorPropertyPlane::setup(const EditorPropertyRangeHint &in_range_hint) {
	for (int i = 0; i < 4; i++) {
		spin[i]->set_min(in_range_hint.min);
		spin[i]->set_max(in_range_hint.max);
		spin[i]->set_step(in_range_hint.step);
		if (in_range_hint.hide_control) {
			spin[i]->set_control_state(EditorSpinSlider::CONTROL_STATE_HIDE);
		}
		spin[i]->set_allow_greater(true);
		spin[i]->set_allow_lesser(true);
	}
	spin[3]->set_suffix(in_range_hint.suffix);
}

EditorPropertyPlane::EditorPropertyPlane(bool in_force_wide) {
	bool horizontal = in_force_wide || bool(GET_EDITOR_SETTING("interface/inspector/horizontal_vector_types_editing"));

	BoxContainer *bc;

	if (in_force_wide) {
		bc = heap_new(HBoxContainer);
		add_child(bc);
	} else if (horizontal) {
		bc = heap_new(HBoxContainer);
		add_child(bc);
		set_bottom_editor(bc);
	} else {
		bc = heap_new(VBoxContainer);
		add_child(bc);
	}

	static const char *desc[4] = { "x", "y", "z", "d" };
	for (int i = 0; i < 4; i++) {
		spin[i] = heap_new(EditorSpinSlider);
		spin[i]->set_flat(true);
		spin[i]->set_label(desc[i]);
		spin[i]->set_accessibility_name(desc[i]);
		bc->add_child(spin[i]);
		add_focusable(spin[i]);
		spin[i]->connect(SCENE_NAME(value_changed), member_callable(this, &EditorPropertyPlane::_value_changed).bind(desc[i]));
		if (horizontal) {
			spin[i]->set_h_size_flags(SIZE_EXPAND_FILL);
		}
	}

	if (!horizontal) {
		set_label_reference(spin[0]); //show text and buttons around this
	}
}

///////////////////// QUATERNION /////////////////////////

void EditorPropertyQuaternion::_set_read_only(bool in_read_only) {
	for (int i = 0; i < 4; i++) {
		spin[i]->set_read_only(in_read_only);
	}
	for (int i = 0; i < 3; i++) {
		euler[i]->set_read_only(in_read_only);
	}
}

void EditorPropertyQuaternion::_edit_custom_value() {
	if (edit_button->is_pressed()) {
		edit_custom_bc->show();
		for (int i = 0; i < 3; i++) {
			euler[i]->grab_focus();
		}
	} else {
		edit_custom_bc->hide();
		for (int i = 0; i < 4; i++) {
			spin[i]->grab_focus();
		}
	}
	update_property();
}

void EditorPropertyQuaternion::_custom_value_changed(double val) {
	edit_euler.x = euler[0]->get_value();
	edit_euler.y = euler[1]->get_value();
	edit_euler.z = euler[2]->get_value();

	Vector3 v;
	v.x = Math::deg_to_rad(edit_euler.x);
	v.y = Math::deg_to_rad(edit_euler.y);
	v.z = Math::deg_to_rad(edit_euler.z);

	Quaternion temp_q = Quaternion::from_euler(v);
	spin[0]->set_value_no_signal(temp_q.x);
	spin[1]->set_value_no_signal(temp_q.y);
	spin[2]->set_value_no_signal(temp_q.z);
	spin[3]->set_value_no_signal(temp_q.w);
	_value_changed(-1, "");
}

void EditorPropertyQuaternion::_value_changed(double val, const String &in_name_arg) {
	Quaternion p;
	p.x = spin[0]->get_value();
	p.y = spin[1]->get_value();
	p.z = spin[2]->get_value();
	p.w = spin[3]->get_value();

	emit_changed(get_edited_property(), p, in_name_arg);
}

bool EditorPropertyQuaternion::is_grabbing_euler() {
	bool is_grabbing = false;
	for (int i = 0; i < 3; i++) {
		is_grabbing |= euler[i]->is_grabbing();
	}
	return is_grabbing;
}

void EditorPropertyQuaternion::update_property() {
	Quaternion val = get_edited_property_value();
	spin[0]->set_value_no_signal(val.x);
	spin[1]->set_value_no_signal(val.y);
	spin[2]->set_value_no_signal(val.z);
	spin[3]->set_value_no_signal(val.w);
	if (!is_grabbing_euler()) {
		Vector3 v = val.normalized().get_euler();
		edit_euler.x = Math::rad_to_deg(v.x);
		edit_euler.y = Math::rad_to_deg(v.y);
		edit_euler.z = Math::rad_to_deg(v.z);
		euler[0]->set_value_no_signal(edit_euler.x);
		euler[1]->set_value_no_signal(edit_euler.y);
		euler[2]->set_value_no_signal(edit_euler.z);
	}
}

void EditorPropertyQuaternion::_warning_pressed() {
	warning_dialog->popup_centered();
}

void EditorPropertyQuaternion::_notification(int in_what) {
	switch (in_what) {
		case NOTIFICATION_THEME_CHANGED: {
			const Color *colors = _get_property_colors();
			for (int i = 0; i < 4; i++) {
				spin[i]->add_theme_color_override("label_color", colors[i]);
			}
			for (int i = 0; i < 3; i++) {
				euler[i]->add_theme_color_override("label_color", colors[i]);
			}
			edit_button->set_button_icon(get_editor_theme_icon(CACHED_NAME("Edit")));
			euler_label->add_theme_color_override(SCENE_NAME(font_color), get_theme_color(CACHED_NAME("property_color"), CACHED_NAME("EditorProperty")));
			warning->set_button_icon(get_editor_theme_icon(CACHED_NAME("NodeWarning")));
			warning->add_theme_color_override(SCENE_NAME(font_color), get_theme_color(CACHED_NAME("warning_color"), EditorStringName(Editor)));
		} break;
	}
}

void EditorPropertyQuaternion::setup(const EditorPropertyRangeHint &in_range_hint, bool in_hide_editor) {
	for (int i = 0; i < 4; i++) {
		spin[i]->set_min(in_range_hint.min);
		spin[i]->set_max(in_range_hint.max);
		spin[i]->set_step(in_range_hint.step);
		if (in_range_hint.hide_control) {
			spin[i]->set_control_state(EditorSpinSlider::CONTROL_STATE_HIDE);
		}
		spin[i]->set_allow_greater(true);
		spin[i]->set_allow_lesser(true);
		// Quaternion is inherently unitless, however someone may want to use it as
		// a generic way to store 4 values, so we'll still respect the suffix.
		spin[i]->set_suffix(in_range_hint.suffix);
	}

	for (int i = 0; i < 3; i++) {
		euler[i]->set_min(-360);
		euler[i]->set_max(360);
		euler[i]->set_step(0.1);
		euler[i]->set_allow_greater(true);
		euler[i]->set_allow_lesser(true);
		euler[i]->set_suffix(U"\u00B0");
	}

	if (in_hide_editor) {
		edit_button->hide();
	}
}

EditorPropertyQuaternion::EditorPropertyQuaternion() {
	bool horizontal = GET_EDITOR_SETTING("interface/inspector/horizontal_vector_types_editing");

	VBoxContainer *bc = heap_new(VBoxContainer);
	edit_custom_bc = heap_new(VBoxContainer);
	BoxContainer *edit_custom_layout;
	if (horizontal) {
		default_layout = heap_new(HBoxContainer);
		edit_custom_layout = heap_new(HBoxContainer);
		set_bottom_editor(bc);
	} else {
		default_layout = heap_new(VBoxContainer);
		edit_custom_layout = heap_new(VBoxContainer);
	}
	edit_custom_bc->hide();
	add_child(bc);
	edit_custom_bc->set_h_size_flags(SIZE_EXPAND_FILL);
	default_layout->set_h_size_flags(SIZE_EXPAND_FILL);
	edit_custom_layout->set_h_size_flags(SIZE_EXPAND_FILL);
	bc->add_child(default_layout);
	bc->add_child(edit_custom_bc);

	static const char *desc[4] = { "x", "y", "z", "w" };
	for (int i = 0; i < 4; i++) {
		spin[i] = heap_new(EditorSpinSlider);
		spin[i]->set_flat(true);
		spin[i]->set_label(desc[i]);
		spin[i]->set_accessibility_name(desc[i]);
		default_layout->add_child(spin[i]);
		add_focusable(spin[i]);
		spin[i]->connect(SCENE_NAME(value_changed), member_callable(this, &EditorPropertyQuaternion::_value_changed).bind(desc[i]));
		if (horizontal) {
			spin[i]->set_h_size_flags(SIZE_EXPAND_FILL);
		}
	}

	warning = heap_new(Button);
	warning->set_text(TTR("Temporary Euler may be changed implicitly!"));
	warning->set_clip_text(true);
	warning->set_theme_type_variation(CACHED_NAME("EditorInspectorButton"));
	warning->connect(SCENE_NAME(pressed), member_callable(this, &EditorPropertyQuaternion::_warning_pressed));
	warning_dialog = heap_new(AcceptDialog);
	warning_dialog->set_flag(Window::FLAG_RESIZE_DISABLED, true);
	add_child(warning_dialog);
	warning_dialog->set_text(TTR("Temporary Euler will not be stored in the object with the original value. Instead, it will be stored as Quaternion with irreversible conversion.\nThis is due to the fact that the result of Euler->Quaternion can be determined uniquely, but the result of Quaternion->Euler can be multi-existent."));

	euler_label = heap_new(Label);
	euler_label->set_text(TTR("Temporary Euler"));

	edit_custom_bc->add_child(warning);
	edit_custom_bc->add_child(edit_custom_layout);
	edit_custom_layout->add_child(euler_label);

	for (int i = 0; i < 3; i++) {
		euler[i] = heap_new(EditorSpinSlider);
		euler[i]->set_flat(true);
		euler[i]->set_label(desc[i]);
		euler[i]->set_accessibility_name(vformat(TTR("Temporary Euler %s"), desc[i]));
		edit_custom_layout->add_child(euler[i]);
		add_focusable(euler[i]);
		euler[i]->connect(SCENE_NAME(value_changed), member_callable(this, &EditorPropertyQuaternion::_custom_value_changed));
		if (horizontal) {
			euler[i]->set_h_size_flags(SIZE_EXPAND_FILL);
		}
	}

	edit_button = heap_new(Button);
	edit_button->set_accessibility_name(TTRC("Edit"));
	edit_button->set_flat(true);
	edit_button->set_toggle_mode(true);
	edit_button->set_theme_type_variation(CACHED_NAME("EditorInspectorButton"));
	default_layout->add_child(edit_button);
	edit_button->connect(SCENE_NAME(pressed), member_callable(this, &EditorPropertyQuaternion::_edit_custom_value));

	add_focusable(edit_button);

	if (!horizontal) {
		set_label_reference(spin[0]); //show text and buttons around this
	}
}

///////////////////// AABB /////////////////////////

void EditorPropertyAABB::_set_read_only(bool in_read_only) {
	for (int i = 0; i < 6; i++) {
		spin[i]->set_read_only(in_read_only);
	}
}

void EditorPropertyAABB::_value_changed(double val, const String &in_name_arg) {
	AABB p;
	p.position.x = spin[0]->get_value();
	p.position.y = spin[1]->get_value();
	p.position.z = spin[2]->get_value();
	p.size.x = spin[3]->get_value();
	p.size.y = spin[4]->get_value();
	p.size.z = spin[5]->get_value();
	emit_changed(get_edited_property(), p, in_name_arg);
}

void EditorPropertyAABB::update_property() {
	AABB val = get_edited_property_value();
	spin[0]->set_value_no_signal(val.position.x);
	spin[1]->set_value_no_signal(val.position.y);
	spin[2]->set_value_no_signal(val.position.z);
	spin[3]->set_value_no_signal(val.size.x);
	spin[4]->set_value_no_signal(val.size.y);
	spin[5]->set_value_no_signal(val.size.z);
}

void EditorPropertyAABB::_notification(int in_what) {
	switch (in_what) {
		case NOTIFICATION_THEME_CHANGED: {
			const Color *colors = _get_property_colors();
			for (int i = 0; i < 6; i++) {
				spin[i]->add_theme_color_override("label_color", colors[i % 3]);
			}
		} break;
	}
}

void EditorPropertyAABB::setup(const EditorPropertyRangeHint &in_range_hint) {
	for (int i = 0; i < 6; i++) {
		spin[i]->set_min(in_range_hint.min);
		spin[i]->set_max(in_range_hint.max);
		spin[i]->set_step(in_range_hint.step);
		if (in_range_hint.hide_control) {
			spin[i]->set_control_state(EditorSpinSlider::CONTROL_STATE_HIDE);
		}
		spin[i]->set_allow_greater(true);
		spin[i]->set_allow_lesser(true);
		spin[i]->set_suffix(in_range_hint.suffix);
	}
}

EditorPropertyAABB::EditorPropertyAABB() {
	GridContainer *g = heap_new(GridContainer);
	g->set_columns(3);
	add_child(g);

	static const char *desc[6] = { "x", "y", "z", "w", "h", "d" };
	for (int i = 0; i < 6; i++) {
		spin[i] = heap_new(EditorSpinSlider);
		spin[i]->set_label(desc[i]);
		spin[i]->set_accessibility_name(desc[i]);
		spin[i]->set_flat(true);

		g->add_child(spin[i]);
		spin[i]->set_h_size_flags(SIZE_EXPAND_FILL);
		add_focusable(spin[i]);
		spin[i]->connect(SCENE_NAME(value_changed), member_callable(this, &EditorPropertyAABB::_value_changed).bind(desc[i]));
	}
	set_bottom_editor(g);
}

///////////////////// TRANSFORM2D /////////////////////////

void EditorPropertyTransform2D::_set_read_only(bool in_read_only) {
	for (int i = 0; i < 6; i++) {
		spin[i]->set_read_only(in_read_only);
	}
}

void EditorPropertyTransform2D::_value_changed(double val, const String &in_name_arg) {
	Transform2D p;
	p[0][0] = spin[0]->get_value();
	p[1][0] = spin[1]->get_value();
	p[2][0] = spin[2]->get_value();
	p[0][1] = spin[3]->get_value();
	p[1][1] = spin[4]->get_value();
	p[2][1] = spin[5]->get_value();

	emit_changed(get_edited_property(), p, in_name_arg);
}

void EditorPropertyTransform2D::update_property() {
	Transform2D val = get_edited_property_value();
	spin[0]->set_value_no_signal(val[0][0]);
	spin[1]->set_value_no_signal(val[1][0]);
	spin[2]->set_value_no_signal(val[2][0]);
	spin[3]->set_value_no_signal(val[0][1]);
	spin[4]->set_value_no_signal(val[1][1]);
	spin[5]->set_value_no_signal(val[2][1]);
}

void EditorPropertyTransform2D::_notification(int in_what) {
	switch (in_what) {
		case NOTIFICATION_THEME_CHANGED: {
			const Color *colors = _get_property_colors();
			for (int i = 0; i < 6; i++) {
				// For Transform2D, use the 4th color (cyan) for the origin vector.
				if (i % 3 == 2) {
					spin[i]->add_theme_color_override("label_color", colors[3]);
				} else {
					spin[i]->add_theme_color_override("label_color", colors[i % 3]);
				}
			}
		} break;
	}
}

void EditorPropertyTransform2D::setup(const EditorPropertyRangeHint &in_range_hint) {
	for (int i = 0; i < 6; i++) {
		spin[i]->set_min(in_range_hint.min);
		spin[i]->set_max(in_range_hint.max);
		spin[i]->set_step(in_range_hint.step);
		if (in_range_hint.hide_control) {
			spin[i]->set_control_state(EditorSpinSlider::CONTROL_STATE_HIDE);
		}
		spin[i]->set_allow_greater(true);
		spin[i]->set_allow_lesser(true);
		if (i % 3 == 2) {
			spin[i]->set_suffix(in_range_hint.suffix);
		}
	}
}

EditorPropertyTransform2D::EditorPropertyTransform2D(bool in_include_origin) {
	GridContainer *g = heap_new(GridContainer);
	g->set_columns(in_include_origin ? 3 : 2);
	add_child(g);

	static const char *desc[6] = { "xx", "xy", "xo", "yx", "yy", "yo" };
	for (int i = 0; i < 6; i++) {
		spin[i] = heap_new(EditorSpinSlider);
		spin[i]->set_label(desc[i]);
		spin[i]->set_accessibility_name(desc[i]);
		spin[i]->set_flat(true);
		if (in_include_origin || i % 3 != 2) {
			g->add_child(spin[i]);
		}
		spin[i]->set_h_size_flags(SIZE_EXPAND_FILL);
		add_focusable(spin[i]);
		spin[i]->connect(SCENE_NAME(value_changed), member_callable(this, &EditorPropertyTransform2D::_value_changed).bind(desc[i]));
	}
	set_bottom_editor(g);
}

///////////////////// BASIS /////////////////////////

void EditorPropertyBasis::_set_read_only(bool in_read_only) {
	for (int i = 0; i < 9; i++) {
		spin[i]->set_read_only(in_read_only);
	}
}

void EditorPropertyBasis::_value_changed(double val, const String &in_name_arg) {
	Basis p;
	p[0][0] = spin[0]->get_value();
	p[0][1] = spin[1]->get_value();
	p[0][2] = spin[2]->get_value();
	p[1][0] = spin[3]->get_value();
	p[1][1] = spin[4]->get_value();
	p[1][2] = spin[5]->get_value();
	p[2][0] = spin[6]->get_value();
	p[2][1] = spin[7]->get_value();
	p[2][2] = spin[8]->get_value();

	emit_changed(get_edited_property(), p, in_name_arg);
}

void EditorPropertyBasis::update_property() {
	Basis val = get_edited_property_value();
	spin[0]->set_value_no_signal(val[0][0]);
	spin[1]->set_value_no_signal(val[0][1]);
	spin[2]->set_value_no_signal(val[0][2]);
	spin[3]->set_value_no_signal(val[1][0]);
	spin[4]->set_value_no_signal(val[1][1]);
	spin[5]->set_value_no_signal(val[1][2]);
	spin[6]->set_value_no_signal(val[2][0]);
	spin[7]->set_value_no_signal(val[2][1]);
	spin[8]->set_value_no_signal(val[2][2]);
}

void EditorPropertyBasis::_notification(int in_what) {
	switch (in_what) {
		case NOTIFICATION_THEME_CHANGED: {
			const Color *colors = _get_property_colors();
			for (int i = 0; i < 9; i++) {
				spin[i]->add_theme_color_override("label_color", colors[i % 3]);
			}
		} break;
	}
}

void EditorPropertyBasis::setup(const EditorPropertyRangeHint &in_range_hint) {
	for (int i = 0; i < 9; i++) {
		spin[i]->set_min(in_range_hint.min);
		spin[i]->set_max(in_range_hint.max);
		spin[i]->set_step(in_range_hint.step);
		if (in_range_hint.hide_control) {
			spin[i]->set_control_state(EditorSpinSlider::CONTROL_STATE_HIDE);
		}
		spin[i]->set_allow_greater(true);
		spin[i]->set_allow_lesser(true);
		// Basis is inherently unitless, however someone may want to use it as
		// a generic way to store 9 values, so we'll still respect the suffix.
		spin[i]->set_suffix(in_range_hint.suffix);
	}
}

EditorPropertyBasis::EditorPropertyBasis() {
	GridContainer *g = heap_new(GridContainer);
	g->set_columns(3);
	add_child(g);

	static const char *desc[9] = { "xx", "xy", "xz", "yx", "yy", "yz", "zx", "zy", "zz" };
	for (int i = 0; i < 9; i++) {
		spin[i] = heap_new(EditorSpinSlider);
		spin[i]->set_label(desc[i]);
		spin[i]->set_accessibility_name(desc[i]);
		spin[i]->set_flat(true);
		g->add_child(spin[i]);
		spin[i]->set_h_size_flags(SIZE_EXPAND_FILL);
		add_focusable(spin[i]);
		spin[i]->connect(SCENE_NAME(value_changed), member_callable(this, &EditorPropertyBasis::_value_changed).bind(desc[i]));
	}
	set_bottom_editor(g);
}

///////////////////// TRANSFORM3D /////////////////////////

void EditorPropertyTransform3D::_set_read_only(bool in_read_only) {
	for (int i = 0; i < 12; i++) {
		spin[i]->set_read_only(in_read_only);
	}
}

void EditorPropertyTransform3D::_value_changed(double val, const String &in_name_arg) {
	Transform3D p;
	p.basis[0][0] = spin[0]->get_value();
	p.basis[0][1] = spin[1]->get_value();
	p.basis[0][2] = spin[2]->get_value();
	p.origin[0] = spin[3]->get_value();
	p.basis[1][0] = spin[4]->get_value();
	p.basis[1][1] = spin[5]->get_value();
	p.basis[1][2] = spin[6]->get_value();
	p.origin[1] = spin[7]->get_value();
	p.basis[2][0] = spin[8]->get_value();
	p.basis[2][1] = spin[9]->get_value();
	p.basis[2][2] = spin[10]->get_value();
	p.origin[2] = spin[11]->get_value();

	emit_changed(get_edited_property(), p, in_name_arg);
}

void EditorPropertyTransform3D::update_property() {
	update_using_transform(get_edited_property_value());
}

void EditorPropertyTransform3D::update_using_transform(Transform3D in_transform) {
	spin[0]->set_value_no_signal(in_transform.basis[0][0]);
	spin[1]->set_value_no_signal(in_transform.basis[0][1]);
	spin[2]->set_value_no_signal(in_transform.basis[0][2]);
	spin[3]->set_value_no_signal(in_transform.origin[0]);
	spin[4]->set_value_no_signal(in_transform.basis[1][0]);
	spin[5]->set_value_no_signal(in_transform.basis[1][1]);
	spin[6]->set_value_no_signal(in_transform.basis[1][2]);
	spin[7]->set_value_no_signal(in_transform.origin[1]);
	spin[8]->set_value_no_signal(in_transform.basis[2][0]);
	spin[9]->set_value_no_signal(in_transform.basis[2][1]);
	spin[10]->set_value_no_signal(in_transform.basis[2][2]);
	spin[11]->set_value_no_signal(in_transform.origin[2]);
}

void EditorPropertyTransform3D::_notification(int in_what) {
	switch (in_what) {
		case NOTIFICATION_THEME_CHANGED: {
			const Color *colors = _get_property_colors();
			for (int i = 0; i < 12; i++) {
				spin[i]->add_theme_color_override("label_color", colors[i % 4]);
			}
		} break;
	}
}

void EditorPropertyTransform3D::setup(const EditorPropertyRangeHint &in_range_hint) {
	for (int i = 0; i < 12; i++) {
		spin[i]->set_min(in_range_hint.min);
		spin[i]->set_max(in_range_hint.max);
		spin[i]->set_step(in_range_hint.step);
		if (in_range_hint.hide_control) {
			spin[i]->set_control_state(EditorSpinSlider::CONTROL_STATE_HIDE);
		}
		spin[i]->set_allow_greater(true);
		spin[i]->set_allow_lesser(true);
		if (i % 4 == 3) {
			spin[i]->set_suffix(in_range_hint.suffix);
		}
	}
}

EditorPropertyTransform3D::EditorPropertyTransform3D() {
	GridContainer *g = heap_new(GridContainer);
	g->set_columns(4);
	add_child(g);

	static const char *desc[12] = { "xx", "xy", "xz", "xo", "yx", "yy", "yz", "yo", "zx", "zy", "zz", "zo" };
	for (int i = 0; i < 12; i++) {
		spin[i] = heap_new(EditorSpinSlider);
		spin[i]->set_label(desc[i]);
		spin[i]->set_accessibility_name(desc[i]);
		spin[i]->set_flat(true);
		g->add_child(spin[i]);
		spin[i]->set_h_size_flags(SIZE_EXPAND_FILL);
		add_focusable(spin[i]);
		spin[i]->connect(SCENE_NAME(value_changed), member_callable(this, &EditorPropertyTransform3D::_value_changed).bind(desc[i]));
	}
	set_bottom_editor(g);
}

///////////////////// PROJECTION /////////////////////////

void EditorPropertyProjection::_set_read_only(bool in_read_only) {
	for (int i = 0; i < 12; i++) {
		spin[i]->set_read_only(in_read_only);
	}
}

void EditorPropertyProjection::_value_changed(double val, const String &in_name_arg) {
	Projection p;
	p.columns[0][0] = spin[0]->get_value();
	p.columns[0][1] = spin[1]->get_value();
	p.columns[0][2] = spin[2]->get_value();
	p.columns[0][3] = spin[3]->get_value();
	p.columns[1][0] = spin[4]->get_value();
	p.columns[1][1] = spin[5]->get_value();
	p.columns[1][2] = spin[6]->get_value();
	p.columns[1][3] = spin[7]->get_value();
	p.columns[2][0] = spin[8]->get_value();
	p.columns[2][1] = spin[9]->get_value();
	p.columns[2][2] = spin[10]->get_value();
	p.columns[2][3] = spin[11]->get_value();
	p.columns[3][0] = spin[12]->get_value();
	p.columns[3][1] = spin[13]->get_value();
	p.columns[3][2] = spin[14]->get_value();
	p.columns[3][3] = spin[15]->get_value();

	emit_changed(get_edited_property(), p, in_name_arg);
}

void EditorPropertyProjection::update_property() {
	update_using_transform(get_edited_property_value());
}

void EditorPropertyProjection::update_using_transform(Projection in_transform) {
	spin[0]->set_value_no_signal(in_transform.columns[0][0]);
	spin[1]->set_value_no_signal(in_transform.columns[0][1]);
	spin[2]->set_value_no_signal(in_transform.columns[0][2]);
	spin[3]->set_value_no_signal(in_transform.columns[0][3]);
	spin[4]->set_value_no_signal(in_transform.columns[1][0]);
	spin[5]->set_value_no_signal(in_transform.columns[1][1]);
	spin[6]->set_value_no_signal(in_transform.columns[1][2]);
	spin[7]->set_value_no_signal(in_transform.columns[1][3]);
	spin[8]->set_value_no_signal(in_transform.columns[2][0]);
	spin[9]->set_value_no_signal(in_transform.columns[2][1]);
	spin[10]->set_value_no_signal(in_transform.columns[2][2]);
	spin[11]->set_value_no_signal(in_transform.columns[2][3]);
	spin[12]->set_value_no_signal(in_transform.columns[3][0]);
	spin[13]->set_value_no_signal(in_transform.columns[3][1]);
	spin[14]->set_value_no_signal(in_transform.columns[3][2]);
	spin[15]->set_value_no_signal(in_transform.columns[3][3]);
}

void EditorPropertyProjection::_notification(int in_what) {
	switch (in_what) {
		case NOTIFICATION_THEME_CHANGED: {
			const Color *colors = _get_property_colors();
			for (int i = 0; i < 16; i++) {
				spin[i]->add_theme_color_override("label_color", colors[i % 4]);
			}
		} break;
	}
}

void EditorPropertyProjection::setup(const EditorPropertyRangeHint &in_range_hint) {
	for (int i = 0; i < 16; i++) {
		spin[i]->set_min(in_range_hint.min);
		spin[i]->set_max(in_range_hint.max);
		spin[i]->set_step(in_range_hint.step);
		if (in_range_hint.hide_control) {
			spin[i]->set_control_state(EditorSpinSlider::CONTROL_STATE_HIDE);
		}
		spin[i]->set_allow_greater(true);
		spin[i]->set_allow_lesser(true);
		if (i % 4 == 3) {
			spin[i]->set_suffix(in_range_hint.suffix);
		}
	}
}

EditorPropertyProjection::EditorPropertyProjection() {
	GridContainer *g = heap_new(GridContainer);
	g->set_columns(4);
	add_child(g);

	static const char *desc[16] = { "xx", "xy", "xz", "xw", "yx", "yy", "yz", "yw", "zx", "zy", "zz", "zw", "wx", "wy", "wz", "ww" };
	for (int i = 0; i < 16; i++) {
		spin[i] = heap_new(EditorSpinSlider);
		spin[i]->set_label(desc[i]);
		spin[i]->set_accessibility_name(desc[i]);
		spin[i]->set_flat(true);
		g->add_child(spin[i]);
		spin[i]->set_h_size_flags(SIZE_EXPAND_FILL);
		add_focusable(spin[i]);
		spin[i]->connect(SCENE_NAME(value_changed), member_callable(this, &EditorPropertyProjection::_value_changed).bind(desc[i]));
	}
	set_bottom_editor(g);
}
////////////// COLOR PICKER //////////////////////

void EditorPropertyColor::_set_read_only(bool in_read_only) {
	picker->set_disabled(in_read_only);
}

void EditorPropertyColor::_color_changed(const Color &in_color) {
	if (!live_changes_enabled) {
		return;
	}

	// Cancel the color change if the current color is identical to the new one.
	if (((Color)get_edited_property_value()).is_equal_approx(in_color)) {
		return;
	}

	// Preview color change, bypassing undo/redo.
	get_edited_object()->set(get_edited_property(), in_color);
}

void EditorPropertyColor::_picker_created() {
	picker->get_popup()->connect("about_to_popup", member_callable(this, &EditorPropertyColor::_popup_opening));
	picker->connect("popup_closed", member_callable(this, &EditorPropertyColor::_popup_closed), CONNECT_DEFERRED);
}

void EditorPropertyColor::_popup_opening() {
	if (EditorNode::get_singleton()) {
		EditorNode::get_singleton()->setup_color_picker(picker->get_picker());
	}
	last_color = picker->get_pick_color();
	was_checked = !is_checkable() || is_checked();
}

void EditorPropertyColor::_popup_closed() {
	get_edited_object()->set(get_edited_property(), was_checked ? Variant(last_color) : Variant());
	if (!picker->get_pick_color().is_equal_approx(last_color)) {
		emit_changed(get_edited_property(), picker->get_pick_color(), "", false);
	}
}

void EditorPropertyColor::update_property() {
	picker->set_pick_color(get_edited_property_display_value());
	const Color color = picker->get_pick_color();

	// Add a tooltip to display each channel's values without having to click the ColorPickerButton
	if (picker->is_editing_alpha()) {
		picker->set_tooltip_text(vformat(
				"R: %s\nG: %s\nB: %s\nA: %s",
				rtos(color.r).pad_decimals(2),
				rtos(color.g).pad_decimals(2),
				rtos(color.b).pad_decimals(2),
				rtos(color.a).pad_decimals(2)));
	} else {
		picker->set_tooltip_text(vformat(
				"R: %s\nG: %s\nB: %s",
				rtos(color.r).pad_decimals(2),
				rtos(color.g).pad_decimals(2),
				rtos(color.b).pad_decimals(2)));
	}
}

void EditorPropertyColor::setup(bool in_show_alpha) {
	picker->set_edit_alpha(in_show_alpha);
}

void EditorPropertyColor::set_live_changes_enabled(bool in_enabled) {
	live_changes_enabled = in_enabled;
}

EditorPropertyColor::EditorPropertyColor() {
	picker = heap_new(EditorColorCapsule);
	add_child(picker);
	picker->set_flat(true);
	picker->set_theme_type_variation(CACHED_NAME("EditorInspectorButton"));
	picker->connect("color_changed", member_callable(this, &EditorPropertyColor::_color_changed));
	picker->connect("picker_created", member_callable(this, &EditorPropertyColor::_picker_created), CONNECT_ONE_SHOT);
}

////////////// NODE PATH //////////////////////

void EditorPropertyEntityPath::_set_read_only(bool in_read_only) {
	assign->set_disabled(in_read_only);
}

Variant EditorPropertyEntityPath::_get_cache_value(const StringName &in_prop, bool &out_valid) const {
	if (in_prop == get_edited_property()) {
		out_valid = true;
		return const_cast<EditorPropertyEntityPath *>(this)->get_edited_object()->get(get_edited_property(), &out_valid);
	}
	return Variant();
}

void EditorPropertyEntityPath::_node_selected(const EntityPath &in_path, bool in_absolute) {
	EntityPath path = in_path;
	Entity *base_node = get_base_node();

	if (!base_node && Object::cast_to<RefCounted>(get_edited_object())) {
		Entity *to_node = get_entity(in_path);
		RETURN_IF_NULL(to_node);
		path = get_stage()->get_edited_scene_root()->get_path_to(to_node);
	}

	if (base_node) {
		if (in_absolute) { // For AnimationTrackKeyEdit.
			path = base_node->get_path().rel_path_to(in_path);
		} else {
			path = in_path;
		}
		Entity *to_node = base_node->get_entity_or_null(path);
		RETURN_IF_NULL_EDITOR_MSG(to_node, vformat(TTR("Invalid node path \"%s\" (relative to %s)."), path, base_node->get_name()));
	}

	if (editing_node) {
		if (!base_node) {
			emit_changed(get_edited_property(), get_stage()->get_edited_scene_root()->get_entity(path));
		} else {
			emit_changed(get_edited_property(), base_node->get_entity(path));
		}
	} else {
		emit_changed(get_edited_property(), path);
	}
	update_property();
}

void EditorPropertyEntityPath::_node_assign() {
	if (!scene_tree) {
		scene_tree = heap_new(StageDialog);
		scene_tree->get_scene_tree()->set_show_enabled_subscene(true);
		scene_tree->set_valid_types(valid_types);
		add_child(scene_tree);
		scene_tree->connect("selected", member_callable(this, &EditorPropertyEntityPath::_node_selected).bind(true));
	}

	Variant val = get_edited_property_value();
	Entity *n = nullptr;
	if (val.get_type() == Variant::Type::ENTITY_PATH) {
		Entity *base_node = get_base_node();
		n = base_node == nullptr ? nullptr : base_node->get_entity_or_null(val);
	} else {
		n = Object::cast_to<Entity>(val);
	}
	scene_tree->popup_scenetree_dialog(n, get_base_node());
}

void EditorPropertyEntityPath::_assign_draw() {
	if (dropping) {
		Color color = get_theme_color(CACHED_NAME("accent_color"), EditorStringName(Editor));
		assign->draw_rect(Rect2(Point2(), assign->get_size()), color, false);
	}
}

void EditorPropertyEntityPath::_popup_menu(const Vector2i &in_pos_arg) {
	if (!menu) {
		menu = heap_new(PopupMenu);
		menu->add_item(TTRC("Clear"), ACTION_CLEAR);
		menu->add_item(TTRC("Copy as Text"), ACTION_COPY);
		menu->add_item(TTRC("Edit"), ACTION_EDIT);
		menu->add_item(TTRC("Show Node in Tree"), ACTION_SELECT);
		menu->connect(SCENE_NAME(id_pressed), member_callable(this, &EditorPropertyEntityPath::_menu_option));
		add_child(menu);
		notification(NOTIFICATION_THEME_CHANGED); // Update menu icons.
	}

	const EntityPath &np = _get_node_path();

	menu->set_item_disabled(ACTION_CLEAR, np.is_empty() || is_read_only());
	menu->set_item_disabled(ACTION_COPY, np.is_empty());
	menu->set_item_disabled(ACTION_EDIT, is_read_only());

	Entity *edited_node = Object::cast_to<Entity>(get_edited_object());
	menu->set_item_disabled(ACTION_SELECT, !edited_node || !edited_node->has_entity(np));

	menu->reset_size();

	if (in_pos_arg.x >= 0) {
		menu->set_position(in_pos_arg);
	} else {
		int ms = menu->get_contents_minimum_size().width;
		Vector2 popup_pos = menu_button->get_screen_rect().get_end() - Vector2(ms, 0);
		menu->set_position(popup_pos);
	}
	menu->popup();
}

void EditorPropertyEntityPath::_menu_option(int in_idx_arg) {
	switch (in_idx_arg) {
		case ACTION_CLEAR: {
			if (editing_node) {
				emit_changed(get_edited_property(), Variant());
			} else {
				emit_changed(get_edited_property(), EntityPath());
			}
			update_property();
		} break;

		case ACTION_COPY: {
			DisplaySystem::get_singleton()->clipboard_set(String(_get_node_path()));
		} break;

		case ACTION_EDIT: {
			assign->hide();
			menu->hide();

			const EntityPath &np = _get_node_path();
			edit->set_text(String(np));
			edit->show();
			member_callable((Control *)edit, &Control::grab_focus).call_deferred(false);
		} break;

		case ACTION_SELECT: {
			const Entity *edited_node = get_base_node();
			RETURN_IF_NULL(edited_node);

			const EntityPath &np = _get_node_path();
			Entity *target_node = edited_node->get_entity_or_null(np);
			RETURN_IF_NULL(target_node);

			StageDock::get_singleton()->make_visible();
			member_callable(StageDock::get_singleton(), &StageDock::highlight_node).call_deferred(target_node);
		} break;
	}
}

void EditorPropertyEntityPath::_accept_text() {
	_text_submitted(edit->get_text());
}

void EditorPropertyEntityPath::_text_submitted(const String &in_text) {
	EntityPath np = in_text;
	_node_selected(np, false);
	edit->hide();
	assign->show();
}

const EntityPath EditorPropertyEntityPath::_get_node_path() const {
	const Entity *base_node = const_cast<EditorPropertyEntityPath *>(this)->get_base_node();

	Variant val = get_edited_property_value();
	Entity *n = Object::cast_to<Entity>(val);
	if (n) {
		if (!n->is_inside_stage()) {
			return EntityPath();
		}
		if (base_node) {
			return base_node->get_path_to(n);
		} else {
			return get_stage()->get_edited_scene_root()->get_path_to(n);
		}
	} else {
		return val;
	}
}

void EditorPropertyEntityPath::_button_input(const Ref<InputEvent> &in_event) {
	Ref<InputEventMouseButton> mb = in_event;

	if (mb.is_valid() && mb->is_pressed() && mb->get_button_index() == MouseButton::RIGHT) {
		_popup_menu(assign->get_screen_position() + mb->get_position());
	}
}

bool EditorPropertyEntityPath::can_drop_data_fw(const Point2 &in_point, const Variant &in_data_arg, Control *in_from) const {
	return !is_read_only() && is_drop_valid(in_data_arg);
}

void EditorPropertyEntityPath::drop_data_fw(const Point2 &in_point, const Variant &in_data_arg, Control *in_from) {
	RETURN_IF(!is_drop_valid(in_data_arg));
	Dictionary data_dict = in_data_arg;
	Array nodes = data_dict["nodes"];
	Entity *node = get_stage()->get_edited_scene_root()->get_entity(nodes[0]);

	if (node) {
		_node_selected(node->get_path());
	}
}

bool EditorPropertyEntityPath::is_drop_valid(const Dictionary &in_drag_data) const {
	if (!in_drag_data.has("type") || in_drag_data["type"] != "nodes") {
		return false;
	}
	Array nodes = in_drag_data["nodes"];
	if (nodes.size() != 1) {
		return false;
	}

	Object *data_root = in_drag_data.get("scene_root", (Object *)nullptr);
	if (data_root && get_stage()->get_edited_scene_root() != data_root) {
		return false;
	}

	Entity *dropped_node = get_stage()->get_edited_scene_root()->get_entity(nodes[0]);
	RETURN_VALUE_IF_NULL(dropped_node, false);

	if (valid_types.is_empty()) {
		// No type requirements specified so any type is valid.
		return true;
	}

	for (const StringName &E : valid_types) {
		if (dropped_node->is_class(E) ||
				EditorNode::get_singleton()->is_object_of_custom_type(dropped_node, E)) {
			return true;
		} else {
			Ref<Script> dropped_node_script = dropped_node->get_script();
			while (dropped_node_script.is_valid()) {
				if (dropped_node_script->get_path() == E) {
					return true;
				}
				dropped_node_script = dropped_node_script->get_base_script();
			}
		}
	}

	return false;
}

void EditorPropertyEntityPath::update_property() {
	const Entity *base_node = get_base_node();
	const EntityPath &p = _get_node_path();
	assign->set_tooltip_text(String(p));

	if (p.is_empty()) {
		assign->set_button_icon(Ref<Texture2D>());
		assign->set_text(TTR("Assign..."));
		assign->set_flat(false);
		return;
	}
	assign->set_flat(true);

	if (!base_node || !base_node->has_entity(p)) {
		assign->set_button_icon(Ref<Texture2D>());
		assign->set_text(String(p));
		return;
	}

	const Entity *target_node = base_node->get_entity(p);
	RETURN_IF_NULL(target_node);

	String new_text = target_node->get_name();
	if (new_text.contains_char('@')) {
		assign->set_button_icon(Ref<Texture2D>());
		assign->set_text(String(p));
		return;
	}

	if (p.get_subname_count() > 0) {
		new_text += ":" + p.get_concatenated_subnames();
	}
	assign->set_text(new_text);
	assign->set_button_icon(EditorNode::get_singleton()->get_object_icon(target_node));
}

void EditorPropertyEntityPath::setup(const Vector<StringName> &in_valid_types, bool in_use_path_from_scene_root, bool in_editing_node) {
	valid_types = in_valid_types;
	editing_node = in_editing_node;
	use_path_from_scene_root = in_use_path_from_scene_root;
}

void EditorPropertyEntityPath::_notification(int in_what) {
	switch (in_what) {
		case NOTIFICATION_THEME_CHANGED: {
			menu_button->set_button_icon(get_editor_theme_icon(CACHED_NAME("GuiTabMenuHl")));
			if (menu) {
				menu->set_item_icon(ACTION_CLEAR, get_editor_theme_icon(CACHED_NAME("Clear")));
				menu->set_item_icon(ACTION_COPY, get_editor_theme_icon(CACHED_NAME("ActionCopy")));
				menu->set_item_icon(ACTION_EDIT, get_editor_theme_icon(CACHED_NAME("Edit")));
				menu->set_item_icon(ACTION_SELECT, get_editor_theme_icon(CACHED_NAME("ExternalLink")));
			}

			// Use a constant width for the icon to avoid sizing issues or blurry icons.
			assign->add_theme_constant_override("icon_max_width", get_theme_constant(CACHED_NAME("class_icon_size"), EditorStringName(Editor)));
		} break;

		case NOTIFICATION_DRAG_BEGIN: {
			if (!is_read_only() && is_drop_valid(get_viewport()->gui_get_drag_data())) {
				dropping = true;
				assign->queue_redraw();
			}
		} break;

		case NOTIFICATION_DRAG_END: {
			if (dropping) {
				dropping = false;
				assign->queue_redraw();
			}
		} break;
	}
}

Entity *EditorPropertyEntityPath::get_base_node() {
	Entity *base_node = Object::cast_to<Entity>(get_edited_object());

	// For proxy objects, specifies the node to which the path is relative.
	if (!base_node && get_edited_object()->has_meta("__base_node_relative")) {
		base_node = Object::cast_to<Entity>(get_edited_object()->get_meta("__base_node_relative"));
	}

	if (!base_node) {
		base_node = Object::cast_to<Entity>(InspectorDock::get_inspector_singleton()->get_edited_object());
	}
	if (!base_node) {
		// Try a base node within history.
		if (EditorNode::get_singleton()->get_editor_selection_history()->get_path_size() > 0) {
			Object *base = ObjectRegistry::get_instance(EditorNode::get_singleton()->get_editor_selection_history()->get_path_object(0));
			if (base) {
				base_node = Object::cast_to<Entity>(base);
			}
		}
	}

	if (!use_path_from_scene_root) {
		return base_node;
	}

	{
		Callable::CallError err;
		Object *root_node = get_edited_object()->callp(CACHED_NAME("get_root_path"), nullptr, 0, err);
		if (err.error == Callable::CallError::CALL_OK) {
			return Object::cast_to<Entity>(root_node);
		}
	}

	if (!base_node) {
		return nullptr; // Editing external resources.
	}

	if (base_node->is_instance()) {
		return base_node; // Known scene root.
	}

	base_node = base_node->get_owner();
	if (base_node) {
		return base_node; // Entity in known scene.
	}

	return get_stage()->get_edited_scene_root(); // Treat as a node in the main scene.
}

EditorPropertyEntityPath::EditorPropertyEntityPath() {
	HBoxContainer *hbc = heap_new(HBoxContainer);
	hbc->add_theme_constant_override("separation", 0);
	add_child(hbc);
	assign = heap_new(Button);
	assign->set_accessibility_name(TTRC("Assign Node"));
	assign->set_flat(true);
	assign->set_theme_type_variation(CACHED_NAME("EditorInspectorButton"));
	assign->set_h_size_flags(SIZE_EXPAND_FILL);
	assign->set_clip_text(true);
	assign->set_auto_translate_mode(AUTO_TRANSLATE_MODE_DISABLED);
	assign->set_expand_icon(true);
	assign->connect(SCENE_NAME(pressed), member_callable(this, &EditorPropertyEntityPath::_node_assign));
	assign->connect(SCENE_NAME(draw), member_callable(this, &EditorPropertyEntityPath::_assign_draw));
	assign->connect(SCENE_NAME(gui_input), member_callable(this, &EditorPropertyEntityPath::_button_input));
	SET_DRAG_FORWARDING_CD(assign, EditorPropertyEntityPath);
	hbc->add_child(assign);

	menu_button = heap_new(Button);
	menu_button->set_button_mask(MouseButtonMask::LEFT | MouseButtonMask::RIGHT);
	menu_button->connect(SCENE_NAME(pressed), member_callable(this, &EditorPropertyEntityPath::_popup_menu).bind(Vector2i(-1, -1)));
	hbc->add_child(menu_button);

	edit = heap_new(LineEdit);
	edit->set_accessibility_name(TTRC("Node Path"));
	edit->set_h_size_flags(SIZE_EXPAND_FILL);
	edit->hide();
	edit->connect(SCENE_NAME(focus_exited), member_callable(this, &EditorPropertyEntityPath::_accept_text));
	edit->connect(SCENE_NAME(text_submitted), member_callable(this, &EditorPropertyEntityPath::_text_submitted));
	hbc->add_child(edit);
}

///////////////////// RID /////////////////////////

void EditorPropertyRID::update_property() {
	RID rid = get_edited_property_value();
	if (rid.is_valid()) {
		uint64_t id = rid.get_id();
		label->set_text("RID: " + uitos(id));
	} else {
		label->set_text(TTR("Invalid RID"));
	}
}

EditorPropertyRID::EditorPropertyRID() {
	label = heap_new(Label);
	add_child(label);
}

////////////// RESOURCE //////////////////////

void EditorPropertyResource::_set_read_only(bool in_read_only) {
	resource_picker->set_editable(!in_read_only);
}

void EditorPropertyResource::_resource_selected(const Ref<Resource> &in_resource, bool in_inspect) {
	_select_resource(in_resource, in_inspect, false);
}

void EditorPropertyResource::_resource_expand_requested(const Ref<Resource> &in_resource, bool in_inspect) {
	_select_resource(in_resource, in_inspect, true);
}

void EditorPropertyResource::_select_resource(const Ref<Resource> &in_resource, bool in_inspect, bool in_force_open) {
	if (in_resource->is_built_in() && !in_resource->get_path().is_empty()) {
		String parent = in_resource->get_path().get_slice("::", 0);
		List<String> extensions;
		ResourceLoader::get_recognized_extensions_for_type("Prefab", &extensions);

		if (in_inspect) {
			if (extensions.find(parent.get_extension()) && (!EditorNode::get_singleton()->get_edited_scene() || EditorNode::get_singleton()->get_edited_scene()->get_scene_file_path() != parent)) {
				// If the resource belongs to another (non-imported) scene, edit it in that scene instead.
				if (!FileAccess::exists(parent + ".import")) {
					member_callable(EditorNode::get_singleton(), &EditorNode::edit_foreign_resource).call_deferred(in_resource);
					return;
				}
			}
		}
	}

	if (!in_inspect && use_sub_inspector) {
		bool unfold = in_force_open;
		if (!unfold) {
			unfold = !get_edited_object()->editor_is_section_unfolded(get_edited_property());
		}
		get_edited_object()->editor_set_section_unfold(get_edited_property(), unfold);
		user_opened_editor = unfold;
		update_property();
	} else if (!is_checkable() || is_checked()) {
		emit_signal(CACHED_NAME("resource_selected"), get_edited_property(), in_resource);
	}
}

void EditorPropertyResource::_resource_changed(const Ref<Resource> &in_resource) {
	Resource *r = Object::cast_to<Resource>(get_edited_object());
	if (r) {
		// Check for recursive setting of resource
		HashSet<Resource *> resources_found;
		resources_found.insert(r);
		bool found = EditorNode::find_recursive_resources(in_resource, resources_found);
		if (found) {
			member_callable(EditorNode::get_singleton(), &EditorNode::show_warning).call_deferred(TTR("Recursion detected, unable to assign resource to property."), TTR("Warning!"));
			emit_changed(get_edited_property(), Ref<Resource>());
			update_property();
			return;
		}
	}

	if (in_resource.is_valid() && in_resource->is_local_to_scene()) {
		// Attempting to configure the local scene.
		Entity *local_scene = _get_base_node();
		if (local_scene) {
			HashMap<Ref<Resource>, Ref<Resource>> remap;
			in_resource->configure_for_local_scene(local_scene, remap);
		} else {
			PRINT_WARNING("You are attempting to assign a local-to-scene resource outside the scene.");
		}
	}

	// The bool is_script applies only to an object's main script.
	// Changing the value of Script-type exported variables of the main script should not trigger saving/reloading properties.
	bool is_script = false;
	Ref<Script> s = in_resource;
	if (get_edited_object() && s.is_valid() && get_edited_property() == CoreStringName(script)) {
		is_script = true;
		InspectorDock::get_singleton()->store_script_properties(get_edited_object());
		s->call("set_instance_base_type", get_edited_object()->get_class());
	}

	// Prevent the creation of invalid ViewportTextures when possible.
	Ref<ViewportTexture> vpt = in_resource;
	if (vpt.is_valid()) {
		r = Object::cast_to<Resource>(get_edited_object());
#ifdef MODULE_VISUAL_SHADER_ENABLED
		if (Object::cast_to<VisualShaderNodeTexture>(r)) {
			EditorNode::get_singleton()->show_warning(TTR("Can't create a ViewportTexture in a Texture2D node because the texture will not be bound to a scene.\nUse a Texture2DParameter node instead and set the texture in the \"Shader Parameters\" tab."));
			emit_changed(get_edited_property(), Ref<Resource>());
			update_property();
			return;
		}
#endif // MODULE_VISUAL_SHADER_ENABLED

		if (r && r->get_path().is_resource_file()) {
			EditorNode::get_singleton()->show_warning(TTR("Can't create a ViewportTexture on resources saved as a file.\nResource needs to belong to a scene."));
			emit_changed(get_edited_property(), Ref<Resource>());
			update_property();
			return;
		}

		if (r && !r->is_local_to_scene()) {
			EditorNode::get_singleton()->show_warning(TTR("Can't create a ViewportTexture on this resource because it's not set as local to scene.\nPlease switch on the 'local to scene' property on it (and all resources containing it up to a node)."));
			emit_changed(get_edited_property(), Ref<Resource>());
			update_property();
			return;
		}
	}

	emit_changed(get_edited_property(), in_resource);
	update_property();

	if (is_script) {
		// Restore properties if script was changed.
		InspectorDock::get_singleton()->apply_script_properties(get_edited_object());
	}

	// Automatically suggest setting up the path for a ViewportTexture.
	if (vpt.is_valid() && vpt->get_viewport_path_in_scene().is_empty()) {
		if (!scene_tree) {
			scene_tree = heap_new(StageDialog);
			scene_tree->set_title(TTR("Pick a Viewport"));

			Vector<StringName> valid_types;
			valid_types.push_back("Viewport");
			scene_tree->set_valid_types(valid_types);
			scene_tree->get_scene_tree()->set_show_enabled_subscene(true);

			add_child(scene_tree);
			scene_tree->connect("selected", member_callable(this, &EditorPropertyResource::_viewport_selected));
		}
		scene_tree->popup_scenetree_dialog();
	}
}

void EditorPropertyResource::_sub_inspector_property_keyed(const String &in_property, const Variant &in_value, bool in_advance) {
	// The second parameter could be null, causing the event to fire with less arguments, so use the pointer call which preserves it.
	const Variant args[3] = { String(get_edited_property()) + ":" + in_property, in_value, in_advance };
	const Variant *argp[3] = { &args[0], &args[1], &args[2] };
	emit_signalp(CACHED_NAME("property_keyed_with_value"), argp, 3);
}

void EditorPropertyResource::_sub_inspector_resource_selected(const Ref<Resource> &in_resource, const String &in_property) {
	emit_signal(CACHED_NAME("resource_selected"), String(get_edited_property()) + ":" + in_property, in_resource);
}

void EditorPropertyResource::_sub_inspector_object_id_selected(int in_id_arg) {
	emit_signal(CACHED_NAME("object_id_selected"), get_edited_property(), in_id_arg);
}

void EditorPropertyResource::_open_editor_pressed() {
	Ref<Resource> res = get_edited_property_value();
	if (res.is_valid()) {
		EditorNode::get_singleton()->edit_item(res.ptr(), this, user_opened_editor);
	}
}

void EditorPropertyResource::_update_preferred_shader() {
	Entity *parent = get_parent();
	EditorProperty *parent_property = nullptr;

	while (parent && !parent_property) {
		parent_property = Object::cast_to<EditorProperty>(parent);
		parent = parent->get_parent();
	}

	if (parent_property) {
		EditorShaderPicker *shader_picker = Object::cast_to<EditorShaderPicker>(resource_picker);
		Object *ed_object = parent_property->get_edited_object();
		const StringName &ed_property = parent_property->get_edited_property();

		// Set preferred shader based on edited parent type.
		if ((Object::cast_to<GPUParticles2D>(ed_object) || Object::cast_to<GPUParticles3D>(ed_object)) && ed_property == CACHED_NAME("process_material")) {
			shader_picker->set_preferred_mode(Shader::MODE_PARTICLES);
		} else if (Object::cast_to<CanvasItem>(ed_object)) {
			shader_picker->set_preferred_mode(Shader::MODE_CANVAS_ITEM);
		} else if (Object::cast_to<FogVolume>(ed_object)) {
			shader_picker->set_preferred_mode(Shader::MODE_FOG);
		} else if (Object::cast_to<Entity3D>(ed_object) || Object::cast_to<Mesh>(ed_object)) {
			shader_picker->set_preferred_mode(Shader::MODE_SPATIAL);
		} else if (Object::cast_to<Sky>(ed_object)) {
			shader_picker->set_preferred_mode(Shader::MODE_SKY);
		}
	}
}

bool EditorPropertyResource::_should_stop_editing() const {
	return !resource_picker->is_toggle_pressed();
}

Entity *EditorPropertyResource::_get_base_node() {
	Entity *base_node = Object::cast_to<Entity>(get_edited_object());

	if (!base_node) {
		base_node = Object::cast_to<Entity>(InspectorDock::get_inspector_singleton()->get_edited_object());
	}

	if (!base_node) {
		// Try a base node within history.
		if (EditorNode::get_singleton()->get_editor_selection_history()->get_path_size() > 0) {
			Object *base = ObjectRegistry::get_instance(EditorNode::get_singleton()->get_editor_selection_history()->get_path_object(0));
			if (base) {
				base_node = Object::cast_to<Entity>(base);
			}
		}
	}

	if (!base_node) {
		return nullptr; // Editing external resources.
	}

	if (!base_node->get_scene_file_path().is_empty()) {
		return base_node; // Known scene root.
	}

	base_node = base_node->get_owner();
	if (base_node) {
		return base_node; // Entity in known scene.
	}

	return get_stage()->get_edited_scene_root(); // Treat as a node in the main scene.
}

void EditorPropertyResource::_viewport_selected(const EntityPath &in_path) {
	Entity *to_node = get_entity(in_path);
	if (!Object::cast_to<Viewport>(to_node)) {
		EditorNode::get_singleton()->show_warning(TTR("Selected node is not a Viewport!"));
		return;
	}

	Ref<ViewportTexture> vt = get_edited_property_value();
	RETURN_IF(vt.is_null());

	Entity *local_scene = _get_base_node();
	RETURN_IF_NULL(local_scene);
	vt->set_viewport_path_in_scene(local_scene->get_path_to(to_node));

	emit_changed(get_edited_property(), vt);
	update_property();
}

void EditorPropertyResource::setup(Object *in_object, const String &in_path, const String &in_base_type) {
	if (resource_picker) {
		heap_delete(resource_picker);
		resource_picker = nullptr;
	}

	if (in_path == "script" && in_base_type == "Script" && Object::cast_to<Entity>(in_object)) {
		EditorScriptPicker *script_picker = heap_new(EditorScriptPicker);
		script_picker->set_script_owner(Object::cast_to<Entity>(in_object));
		resource_picker = script_picker;
	} else if (in_path == "shader" && in_base_type == "Shader" && Object::cast_to<ShaderMaterial>(in_object)) {
		EditorShaderPicker *shader_picker = heap_new(EditorShaderPicker);
		shader_picker->set_edited_material(Object::cast_to<ShaderMaterial>(in_object));
		resource_picker = shader_picker;
		connect(SCENE_NAME(started), member_callable(this, &EditorPropertyResource::_update_preferred_shader));
	} else if (ClassRegistry::is_parent_class(in_base_type, "AudioStream")) {
		EditorAudioStreamPicker *astream_picker = heap_new(EditorAudioStreamPicker);
		resource_picker = astream_picker;
	} else {
		resource_picker = heap_new(EditorResourcePicker);
	}

	resource_picker->set_base_type(in_base_type);
	resource_picker->set_resource_owner(in_object);
	resource_picker->set_property_path(in_path);
	resource_picker->set_editable(true);
	resource_picker->set_h_size_flags(SIZE_EXPAND_FILL);
	add_child(resource_picker);

	resource_picker->connect("resource_selected", member_callable(this, &EditorPropertyResource::_resource_selected));
	resource_picker->connect("resource_changed", member_callable(this, &EditorPropertyResource::_resource_changed));
	resource_picker->connect("_resource_expand_requested", member_callable(this, &EditorPropertyResource::_resource_expand_requested));

	for (int i = 0; i < resource_picker->get_child_count(); i++) {
		Button *b = Object::cast_to<Button>(resource_picker->get_child(i));
		if (b) {
			add_focusable(b);
		}
	}
}

void EditorPropertyResource::make_passthrough(bool in_passthrough) {
	resource_picker->make_passthrough(in_passthrough);
}

void EditorPropertyResource::update_property() {
	Ref<Resource> res = get_edited_property_display_value();

	if (use_sub_inspector) {
		if (res.is_valid() != resource_picker->is_toggle_mode()) {
			resource_picker->set_toggle_mode(res.is_valid());
		}

		if (res.is_valid() && get_edited_object()->editor_is_section_unfolded(get_edited_property())) {
			if (!sub_inspector) {
				sub_inspector = heap_new(EditorInspector);
				sub_inspector->set_vertical_scroll_mode(ScrollContainer::SCROLL_MODE_DISABLED);
				sub_inspector->set_show_categories(true, true);
				sub_inspector->set_use_doc_hints(true);

				EditorInspector *parent_inspector = get_parent_inspector();
				if (parent_inspector) {
					sub_inspector->set_root_inspector(parent_inspector->get_root_inspector());
					sub_inspector->register_text_enter(parent_inspector->search_box);
				}

				sub_inspector->set_property_name_style(InspectorDock::get_singleton()->get_property_name_style());

				sub_inspector->connect("property_keyed", member_callable(this, &EditorPropertyResource::_sub_inspector_property_keyed));
				sub_inspector->connect("resource_selected", member_callable(this, &EditorPropertyResource::_sub_inspector_resource_selected));
				sub_inspector->connect("object_id_selected", member_callable(this, &EditorPropertyResource::_sub_inspector_object_id_selected));
				sub_inspector->set_keying(is_keying());
				sub_inspector->set_read_only(is_read_only());
				sub_inspector->set_use_folding(is_using_folding());

				sub_inspector->set_draw_focus_border(false);
				sub_inspector->set_focus_mode(FocusMode::FOCUS_NONE);

				sub_inspector->set_use_filter(use_filter);

				add_child(sub_inspector);
				set_bottom_editor(sub_inspector);

				resource_picker->set_toggle_pressed(true);

				Array editor_list;
				for (int i = 0; i < EditorNode::get_editor_data().get_editor_plugin_count(); i++) {
					EditorPlugin *ep = EditorNode::get_editor_data().get_editor_plugin(i);
					if (ep->handles(res.ptr())) {
						editor_list.push_back(ep);
					}
				}

				if (!editor_list.is_empty()) {
					// Open editor directly.
					_open_editor_pressed();
					opened_editor = true;
				}
			}

			sub_inspector->set_read_only(is_checkable() && !is_checked());
			sub_inspector->set_category_color_level(get_sub_inspector_color_level());

			if (res.ptr() != sub_inspector->get_edited_object()) {
				sub_inspector->edit(res.ptr());
				_update_property_bg();
			}

		} else if (sub_inspector) {
			set_bottom_editor(nullptr);
			heap_delete(sub_inspector);
			sub_inspector = nullptr;

			if (opened_editor) {
				EditorNode::get_singleton()->hide_unused_editors();
				opened_editor = false;
			}
		}
	}

	resource_picker->set_edited_resource_no_check(res);
	const Ref<Resource> &real_res = get_edited_property_value();
	resource_picker->set_force_allow_unique(real_res.is_null() && res.is_valid());

	user_opened_editor = false;
}

void EditorPropertyResource::collapse_all_folding() {
	if (sub_inspector) {
		sub_inspector->collapse_all_folding();
	}
}

void EditorPropertyResource::expand_all_folding() {
	if (sub_inspector) {
		sub_inspector->expand_all_folding();
	}
}

void EditorPropertyResource::expand_revertable() {
	if (sub_inspector) {
		sub_inspector->expand_revertable();
	}
}

void EditorPropertyResource::set_use_sub_inspector(bool in_enable) {
	use_sub_inspector = in_enable;
}

void EditorPropertyResource::set_use_filter(bool in_use_arg) {
	use_filter = in_use_arg;
	if (sub_inspector) {
		update_property();
	}
}

void EditorPropertyResource::update_properties_recursive() {
	update_property();
	if (sub_inspector) {
		sub_inspector->update_properties_recursive();
	}
}

void EditorPropertyResource::fold_resource() {
	bool unfolded = get_edited_object()->editor_is_section_unfolded(get_edited_property());
	if (unfolded) {
		resource_picker->set_toggle_pressed(false);
		get_edited_object()->editor_set_section_unfold(get_edited_property(), false);
		update_property();
	}
}

void EditorPropertyResource::set_keying(bool in_keying) {
	EditorProperty::set_keying(in_keying);
	if (sub_inspector) {
		sub_inspector->set_keying(in_keying);
	}
}

bool EditorPropertyResource::is_colored(ColorationMode in_mode) {
	switch (in_mode) {
		case COLORATION_CONTAINER_RESOURCE:
			return sub_inspector != nullptr;
		case COLORATION_RESOURCE:
			return true;
		case COLORATION_EXTERNAL:
			if (sub_inspector) {
				Resource *edited_resource = Object::cast_to<Resource>(sub_inspector->get_edited_object());
				return edited_resource && !edited_resource->is_built_in();
			}
			break;
	}
	return false;
}

void EditorPropertyResource::_notification(int in_what) {
	switch (in_what) {
		case NOTIFICATION_EXIT_STAGE: {
			const EditorInspector *ei = get_parent_inspector();
			const EditorInspector *main_ei = InspectorDock::get_inspector_singleton();
			if (ei && main_ei && ei != main_ei && !main_ei->is_ancestor_of(ei)) {
				fold_resource();
			}
		} break;
	}
}

void EditorPropertyResource::register_members() {
	ClassRegistry::bind_method(D_METHOD("_should_stop_editing"), &EditorPropertyResource::_should_stop_editing);
}

EditorPropertyResource::EditorPropertyResource() {
	use_sub_inspector = bool(GET_EDITOR_SETTING("interface/inspector/open_resources_in_current_inspector"));
	has_borders = true;
}

////////////// DEFAULT PLUGIN //////////////////////

bool EditorInspectorDefaultPlugin::can_handle(Object *in_object) {
	return true; // Can handle everything.
}

bool EditorInspectorDefaultPlugin::parse_property(Object *in_object, const Variant::Type in_type_arg, const String &in_path, const PropertyHint in_hint, const String &in_hint_text, const BitField<PropertyUsageFlags> in_usage, const bool in_wide) {
	Control *editor = EditorInspectorDefaultPlugin::get_editor_for_property(in_object, in_type_arg, in_path, in_hint, in_hint_text, in_usage, in_wide);
	if (editor) {
		add_property_editor(in_path, editor);
	}
	return false;
}

static EditorPropertyRangeHint _parse_range_hint(PropertyHint in_hint, const String &in_hint_text, double in_default_step, bool is_int = false) {
	EditorPropertyRangeHint hint;
	hint.step = in_default_step;
	if (is_int) {
		hint.hide_control = false; // Always show controls for ints, unless specified in hint range.
	}
	Vector<String> slices = in_hint_text.split(",");
	if (in_hint == PROPERTY_HINT_RANGE) {
		RETURN_VALUE_IF_MSG(slices.size() < 2, hint,
				vformat("Invalid PROPERTY_HINT_RANGE with hint \"%s\": Missing required min and/or max values.", in_hint_text));

		hint.or_greater = false; // If using ranged, assume false by default.
		hint.or_less = false;

		hint.min = slices[0].to_float();
		hint.max = slices[1].to_float();

		if (slices.size() >= 3 && slices[2].is_valid_float()) {
			// Step is optional, could be something else if not a number.
			hint.step = slices[2].to_float();
		}
		hint.hide_control = false;
		for (int i = 2; i < slices.size(); i++) {
			String slice = slices[i].strip_edges();
			if (slice == "or_greater") {
				hint.or_greater = true;
			} else if (slice == "or_less") {
				hint.or_less = true;
			} else if (slice == "prefer_slider") {
				hint.prefer_slider = true;
			} else if (slice == "hide_control") {
				hint.hide_control = true;
			} else if (slice == "exp") {
				hint.exp_range = true;
			}
		}
	}
	bool degrees = false;
	for (int i = 0; i < slices.size(); i++) {
		String slice = slices[i].strip_edges();
		if (slice == "radians_as_degrees") {
			hint.radians_as_degrees = true;
		} else if (slice == "degrees") {
			degrees = true;
		} else if (slice.begins_with("suffix:")) {
			hint.suffix = " " + slice.replace_first("suffix:", "").strip_edges();
		}
	}

	if ((hint.radians_as_degrees || degrees) && hint.suffix.is_empty()) {
		hint.suffix = U"\u00B0";
	}

	RETURN_VALUE_IF_MSG(hint.step == 0, hint,
			vformat("Invalid PROPERTY_HINT_RANGE with hint \"%s\": Step cannot be 0.", in_hint_text));

	return hint;
}

static EditorProperty *_get_input_action_editor(const String &in_hint_text, bool is_string_name) {
	// TODO: Should probably use a better editor GUI with a search bar.
	// Said GUI could also handle showing builtin options, requiring 1 less hint.
	EditorPropertyTextEnum *editor = heap_new(EditorPropertyTextEnum);
	Vector<String> options;
	Vector<String> builtin_options;
	List<PropertyInfo> pinfo;
	ProjectSettings::get_singleton()->get_property_list(&pinfo);
	Vector<String> hints = in_hint_text.remove_char(' ').split(",", false);

	HashMap<String, List<Ref<InputEvent>>> builtins(InputMap::get_singleton()->get_builtins());
	bool show_builtin = hints.has("show_builtin");

	for (const PropertyInfo &pi : pinfo) {
		if (!pi.name.begins_with("input/")) {
			continue;
		}

		const String action_name = pi.name.get_slicec('/', 1);
		if (builtins.has(action_name)) {
			if (show_builtin) {
				builtin_options.append(action_name);
			}
		} else {
			options.append(action_name);
		}
	}
	options.append_array(builtin_options);
	editor->setup(options, Vector<String>(), is_string_name, hints.has("loose_mode"));
	return editor;
}

static EditorProperty *_get_audio_bus_editor(bool is_string_name) {
	EditorPropertyTextEnum *editor = heap_new(EditorPropertyTextEnum);
	Vector<String> options;
	for (int i = 0; i < AudioSystem::get_singleton()->get_bus_count(); i++) {
		options.append(AudioSystem::get_singleton()->get_bus_name(i));
	}
	editor->setup(options, Vector<String>(), is_string_name, false);
	return editor;
}

EditorProperty *EditorInspectorDefaultPlugin::get_editor_for_property(Object *in_object, const Variant::Type in_type_arg, const String &in_path, const PropertyHint in_hint, const String &in_hint_text, const BitField<PropertyUsageFlags> in_usage, const bool in_wide) {
	double default_float_step = GET_EDITOR_SETTING("interface/inspector/default_float_step");

	switch (in_type_arg) {
		// atomic types
		case Variant::NIL: {
			if (in_usage & PROPERTY_USAGE_NIL_IS_VARIANT) {
				return heap_new(EditorPropertyVariant);
			} else {
				return heap_new(EditorPropertyNil);
			}
		} break;
		case Variant::BOOL: {
			EditorPropertyCheck *editor = heap_new(EditorPropertyCheck);
			return editor;
		} break;
		case Variant::INT: {
			if (in_hint == PROPERTY_HINT_ENUM) {
				EditorPropertyEnum *editor = heap_new(EditorPropertyEnum);
				Vector<String> options = in_hint_text.split(",");
				editor->setup(options);
				return editor;

			} else if (in_hint == PROPERTY_HINT_FLAGS) {
				EditorPropertyFlags *editor = heap_new(EditorPropertyFlags);
				Vector<String> options = in_hint_text.split(",");
				editor->setup(options);
				return editor;

			} else if (in_hint == PROPERTY_HINT_LAYERS_2D_PHYSICS ||
					in_hint == PROPERTY_HINT_LAYERS_2D_RENDER ||
					in_hint == PROPERTY_HINT_LAYERS_2D_NAVIGATION ||
					in_hint == PROPERTY_HINT_LAYERS_3D_PHYSICS ||
					in_hint == PROPERTY_HINT_LAYERS_3D_RENDER ||
					in_hint == PROPERTY_HINT_LAYERS_3D_NAVIGATION ||
					in_hint == PROPERTY_HINT_LAYERS_AVOIDANCE) {
				EditorPropertyLayers::LayerType lt = EditorPropertyLayers::LAYER_RENDER_PLANAR;
				switch (in_hint) {
					case PROPERTY_HINT_LAYERS_2D_RENDER:
						lt = EditorPropertyLayers::LAYER_RENDER_PLANAR;
						break;
					case PROPERTY_HINT_LAYERS_2D_PHYSICS:
						lt = EditorPropertyLayers::LAYER_PHYSICS_PLANAR;
						break;
					case PROPERTY_HINT_LAYERS_2D_NAVIGATION:
						lt = EditorPropertyLayers::LAYER_NAVIGATION_PLANAR;
						break;
					case PROPERTY_HINT_LAYERS_3D_RENDER:
						lt = EditorPropertyLayers::LAYER_RENDER_SPATIAL;
						break;
					case PROPERTY_HINT_LAYERS_3D_PHYSICS:
						lt = EditorPropertyLayers::LAYER_PHYSICS_SPATIAL;
						break;
					case PROPERTY_HINT_LAYERS_3D_NAVIGATION:
						lt = EditorPropertyLayers::LAYER_NAVIGATION_SPATIAL;
						break;
					case PROPERTY_HINT_LAYERS_AVOIDANCE:
						lt = EditorPropertyLayers::LAYER_AVOIDANCE;
						break;
					default: {
					} //compiler could be smarter here and realize this can't happen
				}
				EditorPropertyLayers *editor = heap_new(EditorPropertyLayers);
				editor->setup(lt);
				return editor;
			} else if (in_hint == PROPERTY_HINT_OBJECT_ID) {
				EditorPropertyObjectID *editor = heap_new(EditorPropertyObjectID);
				editor->setup(in_hint_text);
				return editor;

			} else {
				EditorPropertyInteger *editor = heap_new(EditorPropertyInteger);
				editor->setup(_parse_range_hint(in_hint, in_hint_text, 1, true));
				return editor;
			}
		} break;
		case Variant::FLOAT: {
			if (in_hint == PROPERTY_HINT_EXP_EASING) {
				EditorPropertyEasing *editor = heap_new(EditorPropertyEasing);
				bool positive_only = false;
				bool flip = false;
				const Vector<String> hints = in_hint_text.split(",");
				for (int i = 0; i < hints.size(); i++) {
					const String hint = hints[i].strip_edges();
					if (hint == "attenuation") {
						flip = true;
					}
					if (hint == "positive_only") {
						positive_only = true;
					}
				}

				editor->setup(positive_only, flip);
				return editor;

			} else {
				EditorPropertyFloat *editor = heap_new(EditorPropertyFloat);
				editor->setup(_parse_range_hint(in_hint, in_hint_text, default_float_step));
				return editor;
			}
		} break;
		case Variant::STRING: {
			if (in_hint == PROPERTY_HINT_ENUM || in_hint == PROPERTY_HINT_ENUM_SUGGESTION) {
				EditorPropertyTextEnum *editor = heap_new(EditorPropertyTextEnum);
				const Vector<String> options = in_hint_text.split(",", false);
				editor->setup(options, Vector<String>(), false, (in_hint == PROPERTY_HINT_ENUM_SUGGESTION));
				return editor;
			} else if (in_hint == PROPERTY_HINT_INPUT_NAME) {
				return _get_input_action_editor(in_hint_text, false);
			} else if (in_hint == PROPERTY_HINT_AUDIO_BUS) {
				return _get_audio_bus_editor(false);
			} else if (in_hint == PROPERTY_HINT_MULTILINE_TEXT) {
				Vector<String> options = in_hint_text.split(",", false);
				EditorPropertyMultilineText *editor = heap_new(EditorPropertyMultilineText(false));
				if (options.has("monospace")) {
					editor->set_monospaced(true);
				}
				if (options.has("no_wrap")) {
					editor->set_wrap_lines(false);
				}
				return editor;
			} else if (in_hint == PROPERTY_HINT_EXPRESSION) {
				EditorPropertyMultilineText *editor = heap_new(EditorPropertyMultilineText(true));
				return editor;
			} else if (in_hint == PROPERTY_HINT_TYPE_STRING) {
				EditorPropertyClassName *editor = heap_new(EditorPropertyClassName);
				editor->setup(in_hint_text, in_hint_text);
				return editor;
			} else if (in_hint == PROPERTY_HINT_LOCALE_ID) {
				EditorPropertyLocale *editor = heap_new(EditorPropertyLocale);
				editor->setup(in_hint_text);
				return editor;
			} else if (in_hint == PROPERTY_HINT_DIR || in_hint == PROPERTY_HINT_FILE || in_hint == PROPERTY_HINT_SAVE_FILE || in_hint == PROPERTY_HINT_GLOBAL_SAVE_FILE || in_hint == PROPERTY_HINT_GLOBAL_DIR || in_hint == PROPERTY_HINT_GLOBAL_FILE || in_hint == PROPERTY_HINT_FILE_PATH) {
				Vector<String> extensions = in_hint_text.split(",");
				bool global = in_hint == PROPERTY_HINT_GLOBAL_DIR || in_hint == PROPERTY_HINT_GLOBAL_FILE || in_hint == PROPERTY_HINT_GLOBAL_SAVE_FILE;
				bool folder = in_hint == PROPERTY_HINT_DIR || in_hint == PROPERTY_HINT_GLOBAL_DIR;
				bool save = in_hint == PROPERTY_HINT_SAVE_FILE || in_hint == PROPERTY_HINT_GLOBAL_SAVE_FILE;
				bool enable_uid = in_hint == PROPERTY_HINT_FILE;
				EditorPropertyPath *editor = heap_new(EditorPropertyPath);
				editor->setup(extensions, folder, global, enable_uid);
				if (save) {
					editor->set_save_mode();
				}
				return editor;
			} else {
				EditorPropertyText *editor = heap_new(EditorPropertyText);

				Vector<String> hints = in_hint_text.split(",");
				if (hints.has("monospace")) {
					editor->set_monospaced(true);
				}

				if (in_hint == PROPERTY_HINT_PLACEHOLDER_TEXT) {
					editor->set_placeholder(in_hint_text);
				} else if (in_hint == PROPERTY_HINT_PASSWORD) {
					editor->set_secret(true);
					editor->set_placeholder(in_hint_text);
				}
				return editor;
			}
		} break;

			// math types

		case Variant::VECTOR2: {
			EditorPropertyVector2 *editor = heap_new(EditorPropertyVector2(in_wide));
			editor->setup(_parse_range_hint(in_hint, in_hint_text, default_float_step), in_hint == PROPERTY_HINT_LINK);
			return editor;

		} break;
		case Variant::VECTOR2I: {
			EditorPropertyVector2i *editor = heap_new(EditorPropertyVector2i(in_wide));
			EditorPropertyRangeHint hint = _parse_range_hint(in_hint, in_hint_text, 1, true);
			hint.step = Math::round(hint.step);
			editor->setup(hint, in_hint == PROPERTY_HINT_LINK, true);
			return editor;

		} break;
		case Variant::RECT2: {
			EditorPropertyRect2 *editor = heap_new(EditorPropertyRect2(in_wide));
			editor->setup(_parse_range_hint(in_hint, in_hint_text, default_float_step));
			return editor;
		} break;
		case Variant::RECT2I: {
			EditorPropertyRect2i *editor = heap_new(EditorPropertyRect2i(in_wide));
			editor->setup(_parse_range_hint(in_hint, in_hint_text, 1, true));
			return editor;
		} break;
		case Variant::VECTOR3: {
			EditorPropertyVector3 *editor = heap_new(EditorPropertyVector3(in_wide));
			editor->setup(_parse_range_hint(in_hint, in_hint_text, default_float_step), in_hint == PROPERTY_HINT_LINK);
			return editor;

		} break;
		case Variant::VECTOR3I: {
			EditorPropertyVector3i *editor = heap_new(EditorPropertyVector3i(in_wide));
			EditorPropertyRangeHint hint = _parse_range_hint(in_hint, in_hint_text, 1, true);
			hint.step = Math::round(hint.step);
			editor->setup(hint, in_hint == PROPERTY_HINT_LINK, true);
			return editor;

		} break;
		case Variant::VECTOR4: {
			EditorPropertyVector4 *editor = heap_new(EditorPropertyVector4);
			editor->setup(_parse_range_hint(in_hint, in_hint_text, default_float_step), in_hint == PROPERTY_HINT_LINK);
			return editor;

		} break;
		case Variant::VECTOR4I: {
			EditorPropertyVector4i *editor = heap_new(EditorPropertyVector4i);
			EditorPropertyRangeHint hint = _parse_range_hint(in_hint, in_hint_text, 1, true);
			hint.step = Math::round(hint.step);
			editor->setup(hint, in_hint == PROPERTY_HINT_LINK, true);
			return editor;

		} break;
		case Variant::TRANSFORM2D: {
			EditorPropertyTransform2D *editor = heap_new(EditorPropertyTransform2D);
			editor->setup(_parse_range_hint(in_hint, in_hint_text, default_float_step));
			return editor;
		} break;
		case Variant::PLANE: {
			EditorPropertyPlane *editor = heap_new(EditorPropertyPlane(in_wide));
			editor->setup(_parse_range_hint(in_hint, in_hint_text, default_float_step));
			return editor;
		} break;
		case Variant::QUATERNION: {
			EditorPropertyQuaternion *editor = heap_new(EditorPropertyQuaternion);
			// Quaternions are almost never used for human-readable values that need stepifying,
			// so we should be more precise with their step, as much as the float precision allows.
#ifdef REAL_T_IS_DOUBLE
			constexpr double QUATERNION_STEP = 1e-14;
#else
			constexpr double QUATERNION_STEP = 1e-6;
#endif
			editor->setup(_parse_range_hint(in_hint, in_hint_text, QUATERNION_STEP), in_hint == PROPERTY_HINT_HIDE_QUATERNION_EDIT);
			return editor;
		} break;
		case Variant::AABB: {
			EditorPropertyAABB *editor = heap_new(EditorPropertyAABB);
			editor->setup(_parse_range_hint(in_hint, in_hint_text, default_float_step));
			return editor;
		} break;
		case Variant::BASIS: {
			EditorPropertyBasis *editor = heap_new(EditorPropertyBasis);
			editor->setup(_parse_range_hint(in_hint, in_hint_text, default_float_step));
			return editor;
		} break;
		case Variant::TRANSFORM3D: {
			EditorPropertyTransform3D *editor = heap_new(EditorPropertyTransform3D);
			editor->setup(_parse_range_hint(in_hint, in_hint_text, default_float_step));
			return editor;

		} break;
		case Variant::PROJECTION: {
			EditorPropertyProjection *editor = heap_new(EditorPropertyProjection);
			editor->setup(_parse_range_hint(in_hint, in_hint_text, default_float_step));
			return editor;

		} break;

		// misc types
		case Variant::COLOR: {
			EditorPropertyColor *editor = heap_new(EditorPropertyColor);
			editor->setup(in_hint != PROPERTY_HINT_COLOR_NO_ALPHA);
			return editor;
		} break;
		case Variant::STRING_NAME: {
			if (in_hint == PROPERTY_HINT_ENUM || in_hint == PROPERTY_HINT_ENUM_SUGGESTION) {
				EditorPropertyTextEnum *editor = heap_new(EditorPropertyTextEnum);
				Vector<String> options = in_hint_text.split(",", false);
				editor->setup(options, Vector<String>(), true, (in_hint == PROPERTY_HINT_ENUM_SUGGESTION));
				return editor;
			} else if (in_hint == PROPERTY_HINT_INPUT_NAME) {
				return _get_input_action_editor(in_hint_text, true);
			} else if (in_hint == PROPERTY_HINT_AUDIO_BUS) {
				return _get_audio_bus_editor(true);
			} else {
				EditorPropertyText *editor = heap_new(EditorPropertyText);
				if (in_hint == PROPERTY_HINT_PLACEHOLDER_TEXT) {
					editor->set_placeholder(in_hint_text);
				} else if (in_hint == PROPERTY_HINT_PASSWORD) {
					editor->set_secret(true);
					editor->set_placeholder(in_hint_text);
				}
				editor->set_string_name(true);
				return editor;
			}
		} break;
		case Variant::ENTITY_PATH: {
			EditorPropertyEntityPath *editor = heap_new(EditorPropertyEntityPath);
			if (in_hint == PROPERTY_HINT_ENTITY_PATH_VALID_TYPES && !in_hint_text.is_empty()) {
				Vector<String> types = in_hint_text.split(",", false);
				Vector<StringName> sn = Variant(types); //convert via variant
				editor->setup(sn, (in_usage & PROPERTY_USAGE_ENTITY_PATH_FROM_SCENE_ROOT));
			}
			return editor;

		} break;
		case Variant::RID: {
			EditorPropertyRID *editor = heap_new(EditorPropertyRID);
			return editor;
		} break;
		case Variant::OBJECT: {
			if (in_hint == PROPERTY_HINT_ENTITY_TYPE) {
				EditorPropertyEntityPath *editor = heap_new(EditorPropertyEntityPath);
				Vector<String> types = in_hint_text.split(",", false);
				Vector<StringName> sn = Variant(types); //convert via variant
				editor->setup(sn, false, true);
				return editor;
			} else {
				EditorPropertyResource *editor = heap_new(EditorPropertyResource);
				editor->setup(in_object, in_path, in_hint == PROPERTY_HINT_RESOURCE_TYPE ? in_hint_text : "Resource");

				if (in_hint == PROPERTY_HINT_RESOURCE_TYPE) {
					const PackedStringArray open_in_new_inspector = GET_EDITOR_SETTING("interface/inspector/resources_to_open_in_new_inspector");

					for (const String &type : open_in_new_inspector) {
						for (int j = 0; j < in_hint_text.get_slice_count(","); j++) {
							const String inherits = in_hint_text.get_slicec(',', j);
							if (ClassRegistry::is_parent_class(inherits, type)) {
								editor->set_use_sub_inspector(false);
							}
						}
					}
				}

				return editor;
			}

		} break;
		case Variant::CALLABLE: {
			EditorPropertyCallable *editor = heap_new(EditorPropertyCallable);
			return editor;
		} break;
		case Variant::SIGNAL: {
			EditorPropertySignal *editor = heap_new(EditorPropertySignal);
			return editor;
		} break;
		case Variant::DICTIONARY: {
			if (in_hint == PROPERTY_HINT_LOCALIZABLE_STRING) {
				EditorPropertyLocalizableString *editor = heap_new(EditorPropertyLocalizableString);
				return editor;
			} else {
				EditorPropertyDictionary *editor = heap_new(EditorPropertyDictionary);
				editor->setup(in_hint, in_hint_text);
				return editor;
			}
		} break;
		case Variant::ARRAY: {
			EditorPropertyArray *editor = heap_new(EditorPropertyArray);
			editor->setup(Variant::ARRAY, in_hint_text);
			return editor;
		} break;
		case Variant::PACKED_BYTE_ARRAY: {
			EditorPropertyArray *editor = heap_new(EditorPropertyArray);
			editor->setup(Variant::PACKED_BYTE_ARRAY, in_hint_text);
			return editor;
		} break;
		case Variant::PACKED_INT32_ARRAY: {
			EditorPropertyArray *editor = heap_new(EditorPropertyArray);
			editor->setup(Variant::PACKED_INT32_ARRAY, in_hint_text);
			return editor;
		} break;
		case Variant::PACKED_INT64_ARRAY: {
			EditorPropertyArray *editor = heap_new(EditorPropertyArray);
			editor->setup(Variant::PACKED_INT64_ARRAY, in_hint_text);
			return editor;
		} break;
		case Variant::PACKED_FLOAT32_ARRAY: {
			EditorPropertyArray *editor = heap_new(EditorPropertyArray);
			editor->setup(Variant::PACKED_FLOAT32_ARRAY, in_hint_text);
			return editor;
		} break;
		case Variant::PACKED_FLOAT64_ARRAY: {
			EditorPropertyArray *editor = heap_new(EditorPropertyArray);
			editor->setup(Variant::PACKED_FLOAT64_ARRAY, in_hint_text);
			return editor;
		} break;
		case Variant::PACKED_STRING_ARRAY: {
			EditorPropertyArray *editor = heap_new(EditorPropertyArray);
			editor->setup(Variant::PACKED_STRING_ARRAY, in_hint_text);
			return editor;
		} break;
		case Variant::PACKED_VECTOR2_ARRAY: {
			EditorPropertyArray *editor = heap_new(EditorPropertyArray);
			editor->setup(Variant::PACKED_VECTOR2_ARRAY, in_hint_text);
			return editor;
		} break;
		case Variant::PACKED_VECTOR3_ARRAY: {
			EditorPropertyArray *editor = heap_new(EditorPropertyArray);
			editor->setup(Variant::PACKED_VECTOR3_ARRAY, in_hint_text);
			return editor;
		} break;
		case Variant::PACKED_COLOR_ARRAY: {
			EditorPropertyArray *editor = heap_new(EditorPropertyArray);
			editor->setup(Variant::PACKED_COLOR_ARRAY, in_hint_text);
			return editor;
		} break;
		case Variant::PACKED_VECTOR4_ARRAY: {
			EditorPropertyArray *editor = heap_new(EditorPropertyArray);
			editor->setup(Variant::PACKED_VECTOR4_ARRAY, in_hint_text);
			return editor;
		} break;
		default: {
		}
	}

	return nullptr;
}
