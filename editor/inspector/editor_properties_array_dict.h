/**************************************************************************/
/*  editor_properties_array_dict.h                                        */

#pragma once

// The array, dictionary and translation properties, and the widgets all three build the same way.

#include "editor/inspector/editor_property_array.h"
#include "editor/inspector/editor_property_dictionary.h"
#include "editor/inspector/editor_property_localizable_string.h"

class PopupMenu;

namespace collection_ui {

[[nodiscard]] int page_length_setting();

// The button that shows the summary and folds the elements away.
[[nodiscard]] Button *add_header_button(EditorProperty *in_owner, const Callable &in_pressed);
[[nodiscard]] EditorVariantTypePopupMenu *add_type_menu(Control *in_owner, const Callable &in_picked);
// Opens the menu below the right edge of the button that asked for it.
void popup_type_menu(PopupMenu *in_menu, Object *in_button);

[[nodiscard]] VBoxContainer *add_column(Control *in_parent);
[[nodiscard]] Button *make_row_button(const String &in_name, const StringName &in_icon, bool in_disabled);

// The editor for one element, key or value of the given type.
[[nodiscard]] EditorProperty *make_value_editor(EditorProperty *in_owner, Variant::Type in_type, bool in_as_id, const collection_rules::ElementType &in_declared);
void move_right_controls_last(EditorProperty *in_editor);

void show_nil(Button *in_header, const String &in_type_name, bool in_preview);
void show_size(Button *in_header, const String &in_type_name, int in_size);
void show_preview(Button *in_header, const collection_rules::Labels &in_labels, const String &in_contents, int in_size);

void clear_null_object(Variant &io_value);

} // namespace collection_ui
