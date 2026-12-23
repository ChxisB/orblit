/**************************************************************************/
/*  editor_property_array.cpp                                             */

#include "core/io/marshalls.h"
#include "core/object/callable_mp.h"
#include "core/object/script_language.h"
#include "editor/inspector/editor_properties.h"
#include "editor/inspector/editor_properties_array_dict.h"
#include "editor/widgets/editor_icon_manager.h"
#include "editor/widgets/editor_spin_slider.h"
#include "editor/widgets/editor_variant_type_selectors.h"
#include "scene/ui/button.h"

EditorPropertyArray::EditorPropertyArray() {
	object.instantiate();
	page_length = collection_ui::page_length_setting();
	edit = collection_ui::add_header_button(this, member_callable(this, &EditorPropertyArray::_edit_pressed));
	edit->connect(SCENE_NAME(draw), member_callable(this, &EditorPropertyArray::_draw_drop_outline).bind(edit));
	SET_DRAG_FORWARDING_CD(edit, EditorPropertyArray);
	change_type = collection_ui::add_type_menu(this, member_callable(this, &EditorPropertyArray::_change_type_menu));
	has_borders = true;
}

void EditorPropertyArray::setup(Variant::Type in_array_type, const String &in_hint_string) {
	array_type = in_array_type;
	subtype = collection_rules::parse_element_type(in_hint_string);
}

bool EditorPropertyArray::_is_typed() const {
	return array_type == Variant::ARRAY && subtype.type != Variant::NIL;
}

collection_rules::Labels EditorPropertyArray::_type_labels() const {
	const String element_name = _is_typed() ? collection_rules::display_name(subtype) : String();
	return collection_rules::make_labels(Variant::get_type_name(array_type), element_name, preview_value);
}

void EditorPropertyArray::_initialize_array(Variant &io_array) const {
	if (!_is_typed()) {
		VariantInternal::initialize(&io_array, array_type);
		return;
	}
	Array typed;
	typed.set_typed(subtype.type, collection_rules::native_class(subtype), Ref<Script>());
	io_array = typed;
}

void EditorPropertyArray::_show_summary(const Variant &in_array, const collection_rules::Labels &in_labels, int in_size) {
	if (!preview_value) {
		collection_ui::show_size(edit, in_labels.name, in_size);
		return;
	}
	const String contents = collection_rules::array_preview(in_array.get_construct_string(), in_labels.name, _is_typed());
	collection_ui::show_preview(edit, in_labels, contents, in_size);
}

void EditorPropertyArray::update_property() {
	Variant array = get_edited_property_value();
	const collection_rules::Labels labels = _type_labels();
	if (!array.is_array()) {
		collection_ui::show_nil(edit, labels.name, preview_value);
		_close_body();
		return;
	}
	object->set_array(array);

	const int size = array.call("size");
	const int max_page = collection_rules::last_page(size, page_length);
	if (page_index > max_page) {
		_page_changed(max_page);
	}
	_show_summary(array, labels, size);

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
	body.size_slider->set_value(size);
	body.rows->set_visible(size > 0);
	body.add_button->set_visible(page_index == max_page);
	body.paginator->update(page_index, max_page);
	body.paginator->set_visible(max_page > 0);
	for (Slot &slot : slots) {
		_refresh_slot(slot, array, size);
	}
	if (is_inside_stage()) {
		_update_slots_size();
	}
	updating = false;
}

void EditorPropertyArray::_build_body() {
	body.panel = heap_new(PanelContainer);
	add_child(body.panel);
	set_bottom_editor(body.panel);
	VBoxContainer *column = collection_ui::add_column(body.panel);

	_build_size_row(column);
	body.rows = collection_ui::add_column(column);
	body.rows->set_h_size_flags(SIZE_EXPAND_FILL);
	_build_add_button(column);

	body.paginator = heap_new(EditorPaginator);
	body.paginator->connect("page_changed", member_callable(this, &EditorPropertyArray::_page_changed));
	column->add_child(body.paginator);

	for (int i = 0; i < page_length; i++) {
		_add_slot();
	}
}

void EditorPropertyArray::_build_size_row(Control *in_parent) {
	HBoxContainer *row = heap_new(HBoxContainer);
	in_parent->add_child(row);

	Label *caption = heap_new(Label(TTR("Size:")));
	caption->set_h_size_flags(SIZE_EXPAND_FILL);
	row->add_child(caption);

	EditorSpinSlider *slider = heap_new(EditorSpinSlider);
	slider->set_accessibility_name(TTRC("Size"));
	slider->set_step(1);
	slider->set_max(INT32_MAX);
	slider->set_editing_integer(true);
	slider->set_read_only(is_read_only());
	slider->set_h_size_flags(SIZE_EXPAND_FILL);
	slider->connect(SCENE_NAME(value_changed), member_callable(this, &EditorPropertyArray::_length_changed));
	row->add_child(slider);
	body.size_slider = slider;
}

void EditorPropertyArray::_build_add_button(Control *in_parent) {
	Button *add = heap_new(EditorInspectorActionButton(TTRC("Add Element"), CACHED_NAME("Add")));
	add->set_accessibility_name(TTRC("Add"));
	add->set_disabled(is_read_only());
	add->connect(SCENE_NAME(pressed), member_callable(this, &EditorPropertyArray::_add_element));
	add->connect(SCENE_NAME(draw), member_callable(this, &EditorPropertyArray::_draw_drop_outline).bind(add));
	SET_DRAG_FORWARDING_CD(add, EditorPropertyArray);
	in_parent->add_child(add);
	body.add_button = add;
}

void EditorPropertyArray::_close_body() {
	if (!body.panel) {
		return;
	}
	set_bottom_editor(nullptr);
	heap_delete(body.panel);
	body = Body();
	slots.clear();
}

void EditorPropertyArray::_add_slot() {
	const int position = slots.size();
	Slot slot;
	slot.container = heap_new(HBoxContainer);
	slot.prop = heap_new(EditorPropertyNil);
	slot.container->add_child(slot.prop);

	slot.reorder_button = collection_ui::make_row_button(TTRC("Reorder"), CACHED_NAME("DragHandle"), is_read_only());
	slot.reorder_button->set_default_cursor_shape(Control::CURSOR_MOVE);
	slot.reorder_button->connect(SCENE_NAME(gui_input), member_callable(this, &EditorPropertyArray::_reorder_button_gui_input));
	slot.reorder_button->connect(CACHED_NAME("button_up"), member_callable(this, &EditorPropertyArray::_reorder_button_up));
	slot.reorder_button->connect(CACHED_NAME("button_down"), member_callable(this, &EditorPropertyArray::_reorder_button_down).bind(position));
	slot.prop->add_inline_control(slot.reorder_button, INLINE_CONTROL_LEFT);

	Button *side = nullptr;
	if (object->get_array().get_type() == Variant::ARRAY && subtype.type == Variant::NIL) {
		side = collection_ui::make_row_button(TTRC("Edit"), CACHED_NAME("Edit"), is_read_only());
		side->connect(SCENE_NAME(pressed), member_callable(this, &EditorPropertyArray::_change_type).bind(side, position));
		slot.edit_button = side;
	} else {
		side = collection_ui::make_row_button(TTRC("Remove"), CACHED_NAME("Remove"), is_read_only());
		side->connect(SCENE_NAME(pressed), member_callable(this, &EditorPropertyArray::_remove_pressed).bind(position));
		slot.remove_button = side;
	}
	slot.prop->add_inline_control(side, INLINE_CONTROL_RIGHT);

	body.rows->add_child(slot.container);
	_bind_slot(slot, position + page_index * page_length);
	slots.push_back(slot);
}

void EditorPropertyArray::_bind_slot(Slot &io_slot, int in_index) {
	io_slot.prop->set_object_and_property(object.ptr(), "indices/" + itos(in_index));
	io_slot.prop->set_label(itos(in_index));
	io_slot.index = in_index;
}

void EditorPropertyArray::_refresh_slot(Slot &io_slot, const Variant &in_array, int in_size) {
	const bool shown = io_slot.index < in_size;
	io_slot.container->set_visible(shown);
	if (!shown) {
		return;
	}

	const Variant element = in_array.get(io_slot.index);
	const Variant::Type type = subtype.type == Variant::NIL ? element.get_type() : subtype.type;
	const bool as_id = Object::cast_to<EncodedObjectAsID>(element);
	if (type != io_slot.type || (type == Variant::OBJECT && as_id != io_slot.as_id)) {
		io_slot.type = type;
		io_slot.as_id = as_id;
		_replace_editor(io_slot);
	}

	if (io_slot.index == changing_type_index && (!change_type || !change_type->is_visible())) {
		member_callable(io_slot.prop, &EditorProperty::grab_focus).call_deferred(0);
		changing_type_index = EditorPropertyArrayObject::NOT_CHANGING_TYPE;
	}
	io_slot.prop->update_property();
}

// The editor depends on the element type, so a new type needs a new editor around the same buttons.
void EditorPropertyArray::_replace_editor(Slot &io_slot) {
	EditorProperty *editor = collection_ui::make_value_editor(this, io_slot.type, io_slot.as_id, subtype);
	editor->set_selectable(false);
	editor->set_use_folding(is_using_folding());
	editor->set_read_only(is_read_only());
	editor->set_name_split_ratio(0.0);
	editor->set_h_size_flags(SIZE_EXPAND_FILL);
	editor->connect(CACHED_NAME("property_changed"), member_callable(this, &EditorPropertyArray::_property_changed));
	editor->connect(CACHED_NAME("object_id_selected"), member_callable(this, &EditorPropertyArray::_object_id_selected));
	if (io_slot.type == Variant::OBJECT) {
		editor->connect("resource_selected", member_callable(this, &EditorPropertyArray::_resource_selected), CONNECT_DEFERRED);
	}

	if (io_slot.reorder_button) {
		editor->add_inline_control(io_slot.reorder_button, INLINE_CONTROL_LEFT);
		io_slot.reorder_button->get_parent()->move_child(io_slot.reorder_button, 0);
	}
	if (Button *side = io_slot.edit_button ? io_slot.edit_button : io_slot.remove_button) {
		editor->add_inline_control(side, INLINE_CONTROL_RIGHT);
	}
	collection_ui::move_right_controls_last(editor);

	io_slot.prop->add_sibling(editor, false);
	io_slot.prop->queue_destroy();
	io_slot.prop = editor;
	_bind_slot(io_slot, io_slot.index);
}

// Every label column is as wide as the widest number on the page.
void EditorPropertyArray::_update_slots_size() {
	if (slots.is_empty()) {
		return;
	}
	const int last_index = (page_index + 1) * page_length - 1;
	const String widest = String("M").repeat(itos(last_index).length());
	const float text_width = theme_cache.font->get_string_size(widest, HORIZONTAL_ALIGNMENT_LEFT, -1, theme_cache.font_size).x;
	const float column = slots[0].reorder_button->get_minimum_size().x + theme_cache.horizontal_separation + theme_cache.padding / 2 + text_width;
	for (Slot &slot : slots) {
		slot.prop->set_name_fixed_size(column);
	}
}

void EditorPropertyArray::_page_changed(int in_page) {
	if (updating) {
		return;
	}
	page_index = in_page;
	if (reorder_slot.index >= 0) {
		_renumber_around_dragged(in_page);
	} else {
		int next = in_page * page_length;
		for (Slot &slot : slots) {
			_bind_slot(slot, next++);
		}
	}
	update_property();
}

void EditorPropertyArray::update_properties_recursive() {
	for (const Slot &slot : slots) {
		if (slot.prop) {
			slot.prop->update_properties_recursive();
		}
	}
}

void EditorPropertyArray::make_passthrough(bool in_passthrough) {
	edit->set_mouse_filter(in_passthrough ? MOUSE_FILTER_PASS : MOUSE_FILTER_STOP);
}

bool EditorPropertyArray::is_colored(ColorationMode in_mode) {
	return in_mode == COLORATION_CONTAINER_RESOURCE;
}

void EditorPropertyArray::_edit_pressed() {
	Variant array = get_edited_property_value();
	if (!array.is_array() && edit->is_pressed()) {
		_initialize_array(array);
		emit_changed(get_edited_property(), array);
	}
	get_edited_object()->editor_set_section_unfold(get_edited_property(), edit->is_pressed());
	update_property();
}

void EditorPropertyArray::_length_changed(double in_length) {
	if (updating) {
		return;
	}
	Variant array = object->get_array().duplicate();
	array.call("resize", int(in_length));
	emit_changed(get_edited_property(), array);
}

void EditorPropertyArray::_add_element() {
	_length_changed(double(object->get_array().call("size")) + 1.0);
}

void EditorPropertyArray::_property_changed(const String &in_property, Variant in_value, const String &in_name_arg, bool in_changing) {
	if (!in_property.begins_with("indices")) {
		return;
	}
	collection_ui::clear_null_object(in_value);

	Variant array = object->get_array().duplicate();
	array.set(in_property.get_slicec('/', 1).to_int(), in_value);
	emit_changed(get_edited_property(), array, "", in_changing);
	if (in_changing) {
		object->set_array(array);
	}
}

void EditorPropertyArray::_change_type(Object *in_button, int in_slot_index) {
	changing_type_index = in_slot_index;
	collection_ui::popup_type_menu(change_type, in_button);
}

void EditorPropertyArray::_change_type_menu(int in_index) {
	// The entry past the last type removes the element.
	if (in_index == Variant::VARIANT_MAX) {
		_remove_pressed(changing_type_index);
		return;
	}
	RETURN_IF_MSG(
			changing_type_index == EditorPropertyArrayObject::NOT_CHANGING_TYPE,
			"Tried to change type of an array item, but no item was selected.");

	Variant value;
	VariantInternal::initialize(&value, Variant::Type(in_index));
	Variant array = object->get_array().duplicate();
	array.set(slots[changing_type_index].index, value);
	emit_changed(get_edited_property(), array);
}

void EditorPropertyArray::_remove_pressed(int in_slot_index) {
	Variant array = object->get_array().duplicate();
	array.call("remove_at", slots[in_slot_index].index);
	emit_changed(get_edited_property(), array);
}

void EditorPropertyArray::_object_id_selected(const StringName &in_property, ObjectID in_id_arg) {
	emit_signal(CACHED_NAME("object_id_selected"), in_property, in_id_arg);
}

void EditorPropertyArray::_resource_selected(const String &in_path, Ref<Resource> in_resource) {
	emit_signal(CACHED_NAME("resource_selected"), get_edited_property(), in_resource);
}

void EditorPropertyArray::_notification(int in_what) {
	switch (in_what) {
		case NOTIFICATION_THEME_CHANGED:
			_update_slots_size();
			break;
		case NOTIFICATION_DRAG_BEGIN:
			if (is_visible_in_stage() && _is_drop_valid(get_viewport()->gui_get_drag_data())) {
				_set_drop_highlight(true);
			}
			break;
		case NOTIFICATION_DRAG_END:
			if (dropping) {
				_set_drop_highlight(false);
			}
			break;
	}
}
