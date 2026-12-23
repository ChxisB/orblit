/**************************************************************************/
/*  editor_property_localizable_string.cpp                                */

#include "core/object/callable_mp.h"
#include "editor/inspector/editor_properties.h"
#include "editor/inspector/editor_properties_array_dict.h"
#include "editor/widgets/editor_icon_manager.h"
#include "scene/ui/button.h"
#include "scene/ui/margin_container.h"

EditorPropertyLocalizableString::EditorPropertyLocalizableString() {
	object.instantiate();
	page_length = collection_ui::page_length_setting();
	edit = collection_ui::add_header_button(this, member_callable(this, &EditorPropertyLocalizableString::_edit_pressed));

	locale_select = heap_new(EditorLocaleDialog);
	locale_select->connect("locale_selected", member_callable(this, &EditorPropertyLocalizableString::_add_locale));
	add_child(locale_select);
}

void EditorPropertyLocalizableString::update_property() {
	const Variant value = get_edited_property_value();
	if (value.get_type() == Variant::NIL) {
		edit->set_text(TTR("Localizable String (Nil)"));
		edit->set_pressed(false);
		_close_body();
		return;
	}
	const Dictionary dict = value;
	object->set_dict(dict);
	edit->set_text(vformat(TTR("Localizable String (size %d)"), dict.size()));

	const bool unfolded = get_edited_object()->editor_is_section_unfolded(get_edited_property());
	edit->set_pressed(unfolded);
	if (!unfolded) {
		_close_body();
		return;
	}

	updating = true;
	if (panel) {
		_clear_rows();
	} else {
		_build_body();
	}
	_fill_rows(dict);
	updating = false;
}

void EditorPropertyLocalizableString::_build_body() {
	panel = heap_new(MarginContainer);
	panel->set_theme_type_variation("MarginContainer4px");
	add_child(panel);
	set_bottom_editor(panel);
	VBoxContainer *column = collection_ui::add_column(panel);

	rows = collection_ui::add_column(column);
	rows->set_h_size_flags(SIZE_EXPAND_FILL);

	paginator = heap_new(EditorPaginator);
	paginator->connect("page_changed", member_callable(this, &EditorPropertyLocalizableString::_page_changed));
	column->add_child(paginator);
}

void EditorPropertyLocalizableString::_close_body() {
	if (!panel) {
		return;
	}
	set_bottom_editor(nullptr);
	heap_delete(panel);
	panel = nullptr;
}

// Freed later, because the button that asked for this update is among them.
void EditorPropertyLocalizableString::_clear_rows() {
	for (int i = rows->get_child_count() - 1; i >= 0; i--) {
		rows->get_child(i)->queue_destroy();
	}
}

void EditorPropertyLocalizableString::_fill_rows(const Dictionary &in_dict) {
	const int size = in_dict.size();
	const int max_page = collection_rules::last_page(size, page_length);
	page_index = MIN(page_index, max_page);
	paginator->update(page_index, max_page);
	paginator->set_visible(max_page > 0);

	const int first = page_index * page_length;
	const int end = first + MIN(size - first, page_length);
	for (int i = first; i < end; i++) {
		_add_translation_row(in_dict.get_key_at_index(i), i);
	}
	if (page_index == max_page) {
		_add_translation_button();
	}
}

void EditorPropertyLocalizableString::_add_translation_row(const Variant &in_locale, int in_index) {
	EditorProperty *text = heap_new(EditorPropertyText);
	const String locale = in_locale.get_construct_string();
	text->set_object_and_property(object.ptr(), "indices/" + itos(in_index));
	text->set_label(locale);
	text->set_tooltip_text(locale);
	text->set_selectable(false);
	text->connect("property_changed", member_callable(this, &EditorPropertyLocalizableString::_property_changed));
	text->connect("object_id_selected", member_callable(this, &EditorPropertyLocalizableString::_object_id_selected));

	HBoxContainer *row = heap_new(HBoxContainer);
	rows->add_child(row);
	row->add_child(text);
	text->set_h_size_flags(SIZE_EXPAND_FILL);

	Button *remove = heap_new(Button);
	remove->set_accessibility_name(TTRC("Remove Translation"));
	remove->set_button_icon(EditorIconManager::get_icon(CACHED_NAME("Remove")));
	remove->connect(SCENE_NAME(pressed), member_callable(this, &EditorPropertyLocalizableString::_remove_item).bind(remove, in_index));
	row->add_child(remove);

	text->update_property();
}

void EditorPropertyLocalizableString::_add_translation_button() {
	Button *add = heap_new(EditorInspectorActionButton(TTRC("Add Translation"), CACHED_NAME("Add")));
	add->set_accessibility_name(TTRC("Add Translation"));
	add->connect(SCENE_NAME(pressed), member_callable(this, &EditorPropertyLocalizableString::_add_locale_popup));
	rows->add_child(add);
}

void EditorPropertyLocalizableString::_edit_pressed() {
	Variant value = get_edited_property_value();
	if (value.get_type() == Variant::NIL && edit->is_pressed()) {
		VariantInternal::initialize(&value, Variant::DICTIONARY);
		get_edited_object()->set(get_edited_property(), value);
	}
	get_edited_object()->editor_set_section_unfold(get_edited_property(), edit->is_pressed());
	update_property();
}

void EditorPropertyLocalizableString::_page_changed(int in_page) {
	if (updating) {
		return;
	}
	page_index = in_page;
	update_property();
}

void EditorPropertyLocalizableString::_property_changed(const String &in_property, const Variant &in_value, const String &in_name_arg, bool in_changing) {
	if (!in_property.begins_with("indices")) {
		return;
	}
	Dictionary dict = object->get_dict().duplicate();
	dict[dict.get_key_at_index(in_property.get_slicec('/', 1).to_int())] = in_value;
	object->set_dict(dict);
	emit_changed(get_edited_property(), dict, "", true);
}

void EditorPropertyLocalizableString::_add_locale_popup() {
	locale_select->popup_locale_dialog();
}

void EditorPropertyLocalizableString::_add_locale(const String &in_locale) {
	Dictionary dict = object->get_dict().duplicate();
	dict[in_locale] = String();
	emit_changed(get_edited_property(), dict, "", false);
	update_property();
}

void EditorPropertyLocalizableString::_remove_item(Object *in_button, int in_index) {
	Dictionary dict = object->get_dict().duplicate();
	dict.erase(dict.get_key_at_index(in_index));
	emit_changed(get_edited_property(), dict, "", false);
	update_property();
}

void EditorPropertyLocalizableString::_object_id_selected(const StringName &in_property, ObjectID in_id_arg) {
	emit_signal(CACHED_NAME("object_id_selected"), in_property, in_id_arg);
}
