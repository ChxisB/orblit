/**************************************************************************/
/*  editor_properties_array_dict.cpp                                      */

#include "editor_properties_array_dict.h"

#include "core/object/callable_mp.h"
#include "editor/inspector/editor_properties.h"
#include "editor/settings/editor_settings.h"
#include "editor/widgets/editor_icon_manager.h"
#include "editor/widgets/editor_variant_type_selectors.h"
#include "scene/ui/button.h"

namespace collection_ui {

int page_length_setting() {
	return int(GET_EDITOR_SETTING("interface/inspector/max_array_dictionary_items_per_page"));
}

Button *add_header_button(EditorProperty *in_owner, const Callable &in_pressed) {
	Button *header = heap_new(Button);
	header->set_accessibility_name(TTRC("Edit"));
	header->set_theme_type_variation(CACHED_NAME("EditorInspectorButton"));
	header->set_h_size_flags(Control::SIZE_EXPAND_FILL);
	header->set_clip_text(true);
	header->set_toggle_mode(true);
	header->connect(SCENE_NAME(pressed), in_pressed);
	in_owner->add_child(header);
	in_owner->add_focusable(header);
	return header;
}

EditorVariantTypePopupMenu *add_type_menu(Control *in_owner, const Callable &in_picked) {
	EditorVariantTypePopupMenu *menu = heap_new(EditorVariantTypePopupMenu(true));
	in_owner->add_child(menu);
	menu->connect(SCENE_NAME(id_pressed), in_picked);
	return menu;
}

void popup_type_menu(PopupMenu *in_menu, Object *in_button) {
	const Rect2 anchor = Object::cast_to<Button>(in_button)->get_screen_rect();
	in_menu->reset_size();
	in_menu->set_position(anchor.get_end() - Vector2(in_menu->get_contents_minimum_size().x, 0));
	in_menu->popup();
}

VBoxContainer *add_column(Control *in_parent) {
	VBoxContainer *column = heap_new(VBoxContainer);
	column->set_theme_type_variation(CACHED_NAME("EditorPropertyContainer"));
	in_parent->add_child(column);
	return column;
}

Button *make_row_button(const String &in_name, const StringName &in_icon, bool in_disabled) {
	Button *button = heap_new(Button);
	button->set_accessibility_name(in_name);
	button->set_button_icon(EditorIconManager::get_icon(in_icon));
	button->set_theme_type_variation(CACHED_NAME("EditorInspectorFlatButton"));
	button->set_disabled(in_disabled);
	return button;
}

EditorProperty *make_value_editor(EditorProperty *in_owner, Variant::Type in_type, bool in_as_id, const collection_rules::ElementType &in_declared) {
	// An object of a running game is only known by its ID.
	if (in_type == Variant::OBJECT && in_as_id) {
		EditorPropertyObjectID *editor = heap_new(EditorPropertyObjectID);
		editor->setup("Object");
		return editor;
	}
	return EditorInspector::instantiate_property_editor(in_owner, in_type, "", in_declared.hint, in_declared.hint_string, PROPERTY_USAGE_NONE);
}

// Keyboard focus follows child order, and should reach the right side buttons after the value.
void move_right_controls_last(EditorProperty *in_editor) {
	Control *right = in_editor->get_inline_container(EditorProperty::INLINE_CONTROL_RIGHT);
	right->get_parent()->move_child(right, in_editor->get_child_count() - 1);
}

void show_nil(Button *in_header, const String &in_type_name, bool in_preview) {
	if (in_preview) {
		in_header->set_text(in_type_name);
		in_header->set_button_icon(EditorIconManager::get_icon(CACHED_NAME("Nil")));
		in_header->set_text_alignment(HORIZONTAL_ALIGNMENT_LEFT);
	} else {
		in_header->set_text(vformat(TTR("(Nil) %s"), in_type_name));
		in_header->set_button_icon(Ref<Texture2D>());
		in_header->set_text_alignment(HORIZONTAL_ALIGNMENT_CENTER);
	}
	in_header->set_pressed(false);
}

void show_size(Button *in_header, const String &in_type_name, int in_size) {
	in_header->set_text(vformat(TTR("%s (size %d)"), in_type_name, in_size));
	in_header->set_button_icon(Ref<Texture2D>());
	in_header->set_text_alignment(HORIZONTAL_ALIGNMENT_CENTER);
}

void show_preview(Button *in_header, const collection_rules::Labels &in_labels, const String &in_contents, int in_size) {
	in_header->set_text(vformat("%s%s", in_labels.suffix, in_contents));
	in_header->set_tooltip_text(vformat(TTR("%s%s (size %d)"), in_labels.name, in_labels.suffix, in_size));
	in_header->set_button_icon(EditorIconManager::get_icon(in_labels.name));
	in_header->set_text_alignment(HORIZONTAL_ALIGNMENT_LEFT);
	in_header->set_text_overrun_behavior(TextSystem::OVERRUN_TRIM_ELLIPSIS);
}

// An emptied resource picker sends a null Ref. The property should hold a plain null.
void clear_null_object(Variant &io_value) {
	if (io_value.get_type() == Variant::OBJECT && io_value.is_null()) {
		io_value = Variant();
	}
}

} // namespace collection_ui
