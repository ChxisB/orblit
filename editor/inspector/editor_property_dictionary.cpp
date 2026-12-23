/**************************************************************************/
/*  editor_property_dictionary.cpp                                        */

#include "core/object/callable_mp.h"
#include "core/object/script_language.h"
#include "editor/inspector/editor_properties_array_dict.h"
#include "editor/widgets/editor_variant_type_selectors.h"
#include "scene/ui/button.h"

namespace {

// The pair being composed starts over as the default value of the type it had.
Variant collection_blank_of(Variant in_value) {
	const Variant::Type type = in_value.get_type();
	in_value.zero();
	VariantInternal::initialize(&in_value, type);
	return in_value;
}

Variant collection_typed_as(Variant in_value, Variant::Type in_type) {
	VariantInternal::initialize(&in_value, in_type);
	return in_value;
}

} // namespace

EditorPropertyDictionary::EditorPropertyDictionary() {
	object.instantiate();
	page_length = collection_ui::page_length_setting();
	edit = collection_ui::add_header_button(this, member_callable(this, &EditorPropertyDictionary::_edit_pressed));
	change_type = collection_ui::add_type_menu(this, member_callable(this, &EditorPropertyDictionary::_change_type_menu));
	has_borders = true;
}

// The hint holds the key type and the value type, separated by ";".
void EditorPropertyDictionary::setup(PropertyHint in_hint, const String &in_hint_string) {
	const PackedStringArray sides = in_hint_string.split(";", true, 1);
	if (sides.size() > 0 && !sides[0].is_empty()) {
		key_subtype = collection_rules::parse_element_type(sides[0]);
		object->set_new_item_key(collection_typed_as(object->get_new_item_key(), key_subtype.type));
	}
	if (sides.size() > 1 && !sides[1].is_empty()) {
		value_subtype = collection_rules::parse_element_type(sides[1]);
		object->set_new_item_value(collection_typed_as(object->get_new_item_value(), value_subtype.type));
	}
}

bool EditorPropertyDictionary::_is_typed() const {
	return key_subtype.type != Variant::NIL || value_subtype.type != Variant::NIL;
}

collection_rules::Labels EditorPropertyDictionary::_type_labels() const {
	String element_names;
	if (_is_typed()) {
		element_names = vformat("%s, %s", collection_rules::display_name(key_subtype), collection_rules::display_name(value_subtype));
	}
	return collection_rules::make_labels("Dictionary", element_names, preview_value);
}

void EditorPropertyDictionary::_initialize_dictionary(Variant &io_dictionary) const {
	if (!_is_typed()) {
		VariantInternal::initialize(&io_dictionary, Variant::DICTIONARY);
		return;
	}
	Dictionary typed;
	typed.set_typed(key_subtype.type, collection_rules::native_class(key_subtype), Ref<Script>(), value_subtype.type, collection_rules::native_class(value_subtype), Ref<Script>());
	io_dictionary = typed;
}

void EditorPropertyDictionary::_show_summary(const Variant &in_dictionary, const collection_rules::Labels &in_labels, int in_size) {
	if (!preview_value) {
		collection_ui::show_size(edit, in_labels.name, in_size);
		return;
	}
	const String contents = collection_rules::dictionary_preview(in_dictionary.get_construct_string(), _is_typed());
	collection_ui::show_preview(edit, in_labels, contents, in_size);
}

void EditorPropertyDictionary::update_property() {
	const Variant value = get_edited_property_value();
	const collection_rules::Labels labels = _type_labels();
	if (value.get_type() != Variant::DICTIONARY) {
		collection_ui::show_nil(edit, labels.name, preview_value);
		_close_body();
		return;
	}
	const Dictionary dict = value;
	object->set_dict(dict);
	_show_summary(value, labels, dict.size());

	const bool unfolded = get_edited_object()->editor_is_section_unfolded(get_edited_property());
	edit->set_pressed(unfolded);
	if (!unfolded) {
		_close_body();
		return;
	}

	updating = true;
	if (!body.panel) {
		_build_body();
	}
	_refresh_pages(dict.size());
	for (Slot &slot : slots) {
		_refresh_slot(slot, dict);
	}
	updating = false;
}

void EditorPropertyDictionary::_build_body() {
	body.panel = heap_new(PanelContainer);
	add_child(body.panel);
	set_bottom_editor(body.panel);
	VBoxContainer *column = collection_ui::add_column(body.panel);

	body.rows = collection_ui::add_column(column);
	body.rows->set_h_size_flags(SIZE_EXPAND_FILL);

	body.paginator = heap_new(EditorPaginator);
	body.paginator->connect("page_changed", member_callable(this, &EditorPropertyDictionary::_page_changed));
	column->add_child(body.paginator);

	for (int i = 0; i < page_length; i++) {
		_add_slot(slots.size());
	}
	_build_add_panel();
}

void EditorPropertyDictionary::_build_add_panel() {
	body.add_panel = heap_new(PanelContainer);
	body.rows->add_child(body.add_panel);
	_style_add_panel();
	VBoxContainer *column = collection_ui::add_column(body.add_panel);

	_add_slot(EditorPropertyDictionaryObject::NEW_KEY_INDEX);
	_add_slot(EditorPropertyDictionaryObject::NEW_VALUE_INDEX);

	body.add_button = heap_new(EditorInspectorActionButton(TTRC("Add Key/Value Pair"), CACHED_NAME("Add")));
	body.add_button->set_accessibility_name(TTRC("Add"));
	body.add_button->set_disabled(is_read_only());
	body.add_button->connect(SCENE_NAME(pressed), member_callable(this, &EditorPropertyDictionary::_add_key_value));
	column->add_child(body.add_button);
}

void EditorPropertyDictionary::_style_add_panel() {
	body.add_panel->add_theme_style_override(SCENE_NAME(panel), get_theme_stylebox(CACHED_NAME("DictionaryAddItem")));
}

void EditorPropertyDictionary::_close_body() {
	if (!body.panel) {
		return;
	}
	set_bottom_editor(nullptr);
	heap_delete(body.panel);
	body = Body();
	slots.clear();
}

void EditorPropertyDictionary::_refresh_pages(int in_size) {
	const int max_page = collection_rules::last_page(in_size, page_length);
	if (page_index > max_page) {
		_page_changed(max_page);
	}
	body.paginator->update(page_index, max_page);
	body.paginator->set_visible(max_page > 0);
	body.add_panel->set_visible(page_index == max_page);
}

void EditorPropertyDictionary::_page_changed(int in_page) {
	page_index = in_page;
	int next = in_page * page_length;
	for (Slot &slot : slots) {
		if (slot.is_entry()) {
			_bind_slot(slot, next++);
		}
	}
	// update_property() changes the page itself, and goes on to refresh the rows.
	if (!updating) {
		update_property();
	}
}

void EditorPropertyDictionary::update_properties_recursive() {
	for (const Slot &slot : slots) {
		if (slot.prop) {
			slot.prop->update_properties_recursive();
		}
		if (slot.prop_key) {
			slot.prop_key->update_properties_recursive();
		}
	}
}

void EditorPropertyDictionary::make_passthrough(bool in_passthrough) {
	edit->set_mouse_filter(in_passthrough ? Control::MOUSE_FILTER_PASS : Control::MOUSE_FILTER_STOP);
}

bool EditorPropertyDictionary::is_colored(ColorationMode in_mode) {
	return in_mode == COLORATION_CONTAINER_RESOURCE;
}

void EditorPropertyDictionary::_edit_pressed() {
	Variant value = get_edited_property_value();
	if (value.get_type() == Variant::NIL && edit->is_pressed()) {
		_initialize_dictionary(value);
		emit_changed(get_edited_property(), value);
	}
	get_edited_object()->editor_set_section_unfold(get_edited_property(), edit->is_pressed());
	update_property();
}

void EditorPropertyDictionary::_property_changed(const String &in_property, Variant in_value, const String &in_name_arg, bool in_changing) {
	collection_ui::clear_null_object(in_value);
	object->set(in_property, in_value);

	// The pair being composed is not part of the dictionary yet, so it must not end up in undo.
	const bool is_new_item = !in_property.begins_with("indices");
	emit_changed(get_edited_property(), object->get_dict(), "", in_changing || is_new_item);
	if (is_new_item) {
		update_property();
	}
}

void EditorPropertyDictionary::_add_key_value() {
	const Variant key = object->get_new_item_key();
	// A null key cannot be edited or removed again.
	if (key.get_type() == Variant::NIL) {
		return;
	}
	const Variant value = object->get_new_item_value();
	Dictionary dict = object->get_dict().duplicate();
	dict[key] = value;
	object->set_new_item_key(collection_blank_of(key));
	object->set_new_item_value(collection_blank_of(value));
	object->set_dict(dict);
	_rebind_slot(slots[(dict.size() - 1) % page_length]);
	emit_changed(get_edited_property(), dict);
}

void EditorPropertyDictionary::_remove_pressed(int in_slot_index) {
	Dictionary dict = object->get_dict().duplicate();
	dict.erase(dict.get_key_at_index(slots[in_slot_index].index));
	emit_changed(get_edited_property(), dict);
}

void EditorPropertyDictionary::_change_type(Object *in_button, int in_slot_index) {
	const int index = slots[in_slot_index].index;
	// The entry past the last type removes a pair, which a new one cannot be.
	change_type->set_item_disabled(change_type->get_item_index(Variant::VARIANT_MAX), index < 0);
	collection_ui::popup_type_menu(change_type, in_button);
	changing_type_index = index;
}

void EditorPropertyDictionary::_change_type_menu(int in_index) {
	RETURN_IF_MSG(
			changing_type_index == EditorPropertyDictionaryObject::NOT_CHANGING_TYPE,
			"Tried to change the type of a dict key or value, but nothing was selected.");

	if (changing_type_index < 0) {
		_change_new_item_type(Variant::Type(in_index));
	} else {
		_change_entry_type(in_index);
	}
}

void EditorPropertyDictionary::_change_new_item_type(Variant::Type in_type) {
	Variant value;
	VariantInternal::initialize(&value, in_type);
	if (changing_type_index == EditorPropertyDictionaryObject::NEW_KEY_INDEX) {
		object->set_new_item_key(value);
	} else {
		object->set_new_item_value(value);
	}
	update_property();
}

void EditorPropertyDictionary::_change_entry_type(int in_type) {
	Dictionary dict = object->get_dict().duplicate();
	const Variant key = dict.get_key_at_index(changing_type_index);
	if (in_type < Variant::VARIANT_MAX) {
		Variant value;
		VariantInternal::initialize(&value, Variant::Type(in_type));
		dict[key] = value;
	} else {
		dict.erase(key);
		object->set_dict(dict);
		for (Slot &slot : slots) {
			_rebind_slot(slot);
		}
	}
	emit_changed(get_edited_property(), dict);
}

void EditorPropertyDictionary::_object_id_selected(const StringName &in_property, ObjectID in_id_arg) {
	emit_signal(CACHED_NAME("object_id_selected"), in_property, in_id_arg);
}

void EditorPropertyDictionary::_resource_selected(const String &in_path, Ref<Resource> in_resource) {
	emit_signal(CACHED_NAME("resource_selected"), get_edited_property(), in_resource);
}

void EditorPropertyDictionary::_notification(int in_what) {
	if (in_what == NOTIFICATION_THEME_CHANGED && body.add_button) {
		_style_add_panel();
	}
}
