/**************************************************************************/
/*  editor_property_dictionary_slots.cpp                                  */

// The rows of EditorPropertyDictionary: their widgets, and the editors that follow the types.

#include "core/io/marshalls.h"
#include "core/object/callable_mp.h"
#include "editor/inspector/editor_properties.h"
#include "editor/inspector/editor_properties_array_dict.h"
#include "editor/widgets/editor_variant_type_selectors.h"
#include "scene/ui/button.h"

namespace {

// Puts in_next where io_current is. The caller binds it to its property.
void collection_swap_editor(EditorProperty *&io_current, EditorProperty *in_next) {
	io_current->add_sibling(in_next);
	io_current->queue_destroy();
	io_current = in_next;
}

// A collection used as a key shows its contents, because it cannot be unfolded.
void collection_show_as_preview(EditorProperty *in_editor) {
	if (EditorPropertyArray *array = Object::cast_to<EditorPropertyArray>(in_editor)) {
		array->set_preview_value(true);
	}
	if (EditorPropertyDictionary *dictionary = Object::cast_to<EditorPropertyDictionary>(in_editor)) {
		dictionary->set_preview_value(true);
	}
}

} // namespace

void EditorPropertyDictionary::_add_slot(int in_index) {
	const bool is_entry = in_index >= 0;
	Slot slot;
	slot.container = heap_new(HBoxContainer);
	if (is_entry) {
		slot.prop_key = heap_new(EditorPropertyNil);
	}
	slot.prop = heap_new(EditorPropertyNil);
	slot.prop->set_h_size_flags(SIZE_EXPAND_FILL);
	slot.container->add_child(slot.prop);
	if (slot.prop_key) {
		slot.prop->add_inline_control(slot.prop_key, INLINE_CONTROL_LEFT);
	}

	const bool for_key = in_index == EditorPropertyDictionaryObject::NEW_KEY_INDEX;
	const bool untyped = (for_key ? key_subtype : value_subtype).type == Variant::NIL;
	// A typed row being composed needs no button.
	if (untyped || is_entry) {
		_add_slot_button(slot, untyped);
	}

	// Entries are added before the panel for a new pair, so the panel only takes the new pair.
	if (body.add_panel) {
		body.add_panel->get_child(0)->add_child(slot.container);
	} else {
		body.rows->add_child(slot.container);
	}
	_bind_slot(slot, is_entry ? in_index + page_index * page_length : in_index);
	slots.push_back(slot);
}

// Untyped values can change type, which also offers removal. Typed entries can only be removed.
void EditorPropertyDictionary::_add_slot_button(Slot &io_slot, bool in_untyped) {
	const int position = slots.size();
	Button *button = nullptr;
	if (in_untyped) {
		button = collection_ui::make_row_button(TTRC("Edit"), CACHED_NAME("Edit"), is_read_only());
		button->connect(SCENE_NAME(pressed), member_callable(this, &EditorPropertyDictionary::_change_type).bind(button, position));
		io_slot.edit_button = button;
	} else {
		button = collection_ui::make_row_button(TTRC("Remove"), CACHED_NAME("Remove"), is_read_only());
		button->connect(SCENE_NAME(pressed), member_callable(this, &EditorPropertyDictionary::_remove_pressed).bind(position));
		io_slot.remove_button = button;
	}
	io_slot.prop->add_inline_control(button, INLINE_CONTROL_RIGHT);
}

void EditorPropertyDictionary::_bind_slot(Slot &io_slot, int in_index) {
	io_slot.index = in_index;
	io_slot.prop_name = object->get_property_name_for_index(in_index);
	io_slot.key_name = object->get_key_name_for_index(in_index);
	_rebind_slot(io_slot);
}

// Also needed after the dictionary changes, because the property values and labels move.
void EditorPropertyDictionary::_rebind_slot(Slot &io_slot) {
	io_slot.prop->set_object_and_property(object.ptr(), io_slot.prop_name);
	if (io_slot.prop_key) {
		io_slot.prop_key->set_object_and_property(object.ptr(), io_slot.key_name);
	} else {
		io_slot.prop->set_label(object->get_label_for_index(io_slot.index));
	}
}

void EditorPropertyDictionary::_refresh_slot(Slot &io_slot, const Dictionary &in_dict) {
	const bool shown = io_slot.index < in_dict.size();
	io_slot.container->set_visible(shown);
	if (!shown) {
		return;
	}
	if (io_slot.prop_key) {
		_refresh_key(io_slot);
	}
	_refresh_value(io_slot, in_dict);

	// Focus the row whose type was just picked, even if it kept that type. Otherwise focus stays on
	// the type button.
	if (changing_type_index == io_slot.index && (!change_type || !change_type->is_visible())) {
		member_callable(io_slot.prop, &EditorProperty::grab_focus).call_deferred(0);
		changing_type_index = EditorPropertyDictionaryObject::NOT_CHANGING_TYPE;
	}

	io_slot.prop->update_property();
	if (io_slot.prop_key) {
		io_slot.prop_key->update_property();
	}
}

void EditorPropertyDictionary::_refresh_key(Slot &io_slot) {
	Variant key;
	object->get_by_property_name(io_slot.key_name, key);
	const Variant::Type type = key.get_type();
	const bool as_id = Object::cast_to<EncodedObjectAsID>(key);
	if (type != io_slot.key_type || (type == Variant::OBJECT && as_id != io_slot.key_as_id)) {
		io_slot.key_type = type;
		io_slot.key_as_id = as_id;
		_replace_key_editor(io_slot);
	}
}

void EditorPropertyDictionary::_replace_key_editor(Slot &io_slot) {
	EditorProperty *editor = collection_ui::make_value_editor(this, io_slot.key_type, io_slot.key_as_id, key_subtype);
	editor->set_read_only(true);
	editor->set_selectable(false);
	editor->set_use_folding(is_using_folding());
	editor->set_h_size_flags(SIZE_EXPAND_FILL);
	editor->set_focus_mode(Control::FOCUS_ACCESSIBILITY);
	editor->set_draw_label(false);
	editor->set_draw_background(false);
	editor->make_passthrough(true);
	editor->connect(CACHED_NAME("object_id_selected"), member_callable(this, &EditorPropertyDictionary::_object_id_selected));
	collection_show_as_preview(editor);

	collection_swap_editor(io_slot.prop_key, editor);
	_rebind_slot(io_slot);
	if (io_slot.prop) {
		io_slot.prop->add_inline_control(editor, INLINE_CONTROL_LEFT);
	}
}

void EditorPropertyDictionary::_refresh_value(Slot &io_slot, const Dictionary &in_dict) {
	Variant value;
	object->get_by_property_name(io_slot.prop_name, value);
	// Typed entries keep the declared type, so that a null object still gets the right picker.
	const bool declared = in_dict.is_typed_value() && value_subtype.type != Variant::NIL && io_slot.prop_key;
	const Variant::Type type = declared ? value_subtype.type : value.get_type();
	const bool as_id = Object::cast_to<EncodedObjectAsID>(value);
	if (type != io_slot.type || (type == Variant::OBJECT && as_id != io_slot.as_id)) {
		io_slot.type = type;
		io_slot.as_id = as_id;
		_replace_value_editor(io_slot);
	} else if (io_slot.is_entry()) {
		io_slot.prop->set_tooltip_text(in_dict.get_key_at_index(io_slot.index).get_construct_string());
	}
}

void EditorPropertyDictionary::_replace_value_editor(Slot &io_slot) {
	const bool for_key = io_slot.index == EditorPropertyDictionaryObject::NEW_KEY_INDEX;
	EditorProperty *editor = collection_ui::make_value_editor(this, io_slot.type, io_slot.as_id, for_key ? key_subtype : value_subtype);
	editor->set_selectable(false);
	editor->set_use_folding(is_using_folding());
	editor->set_h_size_flags(SIZE_EXPAND_FILL);
	// The key view stands in for the label of an entry.
	if (io_slot.is_entry()) {
		editor->set_label(" ");
		editor->set_label_overlayed(true);
	}
	editor->set_read_only(is_read_only());
	editor->connect(CACHED_NAME("property_changed"), member_callable(this, &EditorPropertyDictionary::_property_changed));
	editor->connect(CACHED_NAME("object_id_selected"), member_callable(this, &EditorPropertyDictionary::_object_id_selected));
	if (io_slot.type == Variant::OBJECT) {
		editor->connect("resource_selected", member_callable(this, &EditorPropertyDictionary::_resource_selected), CONNECT_DEFERRED);
	}

	if (io_slot.remove_button) {
		editor->add_inline_control(io_slot.remove_button, INLINE_CONTROL_RIGHT);
	}
	if (io_slot.edit_button) {
		editor->add_inline_control(io_slot.edit_button, INLINE_CONTROL_RIGHT);
	}
	if (io_slot.prop_key) {
		editor->add_inline_control(io_slot.prop_key, INLINE_CONTROL_LEFT);
	}
	collection_ui::move_right_controls_last(editor);

	collection_swap_editor(io_slot.prop, editor);
	_rebind_slot(io_slot);
}
