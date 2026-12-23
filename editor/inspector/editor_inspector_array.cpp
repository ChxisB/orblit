/**************************************************************************/
/*  editor_inspector_array.cpp                                            */

#include "core/object/callable_mp.h"
#include "core/os/keyboard.h"
#include "editor/editor_node.h"
#include "editor/editor_string_names.h"
#include "editor/editor_undo_redo_manager.h"
#include "editor/inspector/editor_inspector.h"
#include "editor/inspector/property_array_logic.h"
#include "editor/themes/editor_scale.h"
#include "scene/resources/style_box_flat.h"
#include "scene/ui/dialogs.h"
#include "scene/ui/line_edit.h"
#include "scene/ui/margin_container.h"
#include "scene/ui/popup_menu.h"
#include "scene/ui/spin_box.h"
#include "scene/ui/texture_rect.h"
#include "systems/display/accessibility_system.h"

namespace {

const char *const DRAG_TYPE = "property_array_element";

// Both element panels and the move buttons look up the same icons, so a theme change can refresh them.
const char *const ICON_DRAG_HANDLE = "DragHandle";

} // namespace

void ArrayPanelContainer::_accessibility_action_menu(const Variant &in_data_arg) {
	EditorInspectorArray *owner = Object::cast_to<EditorInspectorArray>(get_meta("element"));
	if (owner == nullptr) {
		return;
	}
	owner->show_menu(get_meta("index"), Vector2());
}

void ArrayPanelContainer::_notification(int in_what) {
	if (in_what != NOTIFICATION_ACCESSIBILITY_UPDATE) {
		return;
	}
	const RID element = get_accessibility_element();
	RETURN_IF(element.is_null());

	AccessibilitySystem *access = AccessibilitySystem::get_singleton();
	access->update_set_role(element, AccessibilitySystemEnums::AccessibilityRole::ROLE_BUTTON);
	access->update_set_name(element, get_meta("text"));
	access->update_set_popup_type(element, AccessibilitySystemEnums::AccessibilityPopupType::POPUP_MENU);
	access->update_add_action(element, AccessibilitySystemEnums::AccessibilityAction::ACTION_SHOW_CONTEXT_MENU, member_callable(this, &ArrayPanelContainer::_accessibility_action_menu));
}

ArrayPanelContainer::ArrayPanelContainer() {
	set_focus_mode(FOCUS_ACCESSIBILITY);
}

void EditorInspectorArray::register_members() {
	ADD_SIGNAL(MethodInfo("page_change_request"));
}

EditorInspectorArray::EditorInspectorArray(bool in_read_only) {
	read_only = in_read_only;
	odd_style.instantiate();
	even_style.instantiate();

	_create_move_menu();

	elements_vbox = heap_new(VBoxContainer);
	elements_vbox->add_theme_constant_override("separation", 0);
	vbox->add_child(elements_vbox);

	add_button = heap_new(EditorInspectorActionButton(TTRC("Add Element"), CACHED_NAME("Add")));
	add_button->set_disabled(read_only);
	add_button->connect(SCENE_NAME(pressed), member_callable(this, &EditorInspectorArray::_add_button_pressed));
	vbox->add_child(add_button);

	control_dropping = heap_new(Control);
	control_dropping->set_mouse_filter(Control::MOUSE_FILTER_IGNORE);
	control_dropping->connect(SCENE_NAME(draw), member_callable(this, &EditorInspectorArray::_control_dropping_draw));
	add_child(control_dropping);

	_create_resize_dialog();
	vbox->connect(SCENE_NAME(visibility_changed), member_callable(this, &EditorInspectorArray::_vbox_visibility_changed));
}

void EditorInspectorArray::_create_move_menu() {
	rmb_popup = heap_new(PopupMenu);
	rmb_popup->set_accessibility_name(TTRC("Move"));
	rmb_popup->add_item(TTR("Move Up"), OPTION_MOVE_UP);
	rmb_popup->add_item(TTR("Move Down"), OPTION_MOVE_DOWN);
	rmb_popup->add_separator();
	rmb_popup->add_item(TTR("Insert New Before"), OPTION_NEW_BEFORE);
	rmb_popup->add_item(TTR("Insert New After"), OPTION_NEW_AFTER);
	rmb_popup->add_separator();
	rmb_popup->add_item(TTR("Remove"), OPTION_REMOVE);
	rmb_popup->add_separator();
	rmb_popup->add_item(TTR("Clear Array"), OPTION_CLEAR_ARRAY);
	rmb_popup->add_item(TTR("Resize Array..."), OPTION_RESIZE_ARRAY);
	rmb_popup->connect(SCENE_NAME(id_pressed), member_callable(this, &EditorInspectorArray::_rmb_popup_id_pressed));
	add_child(rmb_popup);
}

void EditorInspectorArray::_create_resize_dialog() {
	resize_dialog = heap_new(AcceptDialog);
	resize_dialog->set_title(TTRC("Resize Array"));
	resize_dialog->add_cancel_button();
	resize_dialog->connect(SCENE_NAME(confirmed), member_callable(this, &EditorInspectorArray::_resize_dialog_confirmed));
	add_child(resize_dialog);

	new_size_spin_box = heap_new(SpinBox);
	new_size_spin_box->set_accessibility_name(TTRC("New Size:"));
	new_size_spin_box->set_max(16384);
	new_size_spin_box->set_editable(!read_only);
	new_size_spin_box->connect(SCENE_NAME(value_changed), member_callable(this, &EditorInspectorArray::_new_size_spin_box_value_changed));
	new_size_spin_box->get_line_edit()->connect(SCENE_NAME(text_submitted), member_callable(this, &EditorInspectorArray::_new_size_spin_box_text_submitted));

	VBoxContainer *dialog_box = heap_new(VBoxContainer);
	resize_dialog->add_child(dialog_box);
	dialog_box->add_margin_child(TTRC("New Size:"), new_size_spin_box);
}

void EditorInspectorArray::_notification(int in_what) {
	switch (in_what) {
		case NOTIFICATION_ACCESSIBILITY_UPDATE: {
			const RID element = get_accessibility_element();
			RETURN_IF(element.is_null());
			AccessibilitySystem::get_singleton()->update_set_name(element, vformat(TTR("Array: %s"), get_label()));
		} break;

		case NOTIFICATION_THEME_CHANGED: {
			const Color base = get_theme_color(CACHED_NAME("bg"), CACHED_NAME("EditorInspectorArray"));
			odd_style->set_bg_color(base.darkened(-0.1));
			even_style->set_bg_color(base.darkened(0.1));
			for (ArrayElement &element : array_elements) {
				_refresh_element_icons(element);
				_apply_margin_overrides(element);
			}
		} break;

		case NOTIFICATION_DRAG_BEGIN: {
			if (_is_element_drag(get_viewport()->gui_get_drag_data())) {
				dropping = true;
				control_dropping->queue_redraw();
			}
		} break;

		case NOTIFICATION_DRAG_END: {
			if (dropping) {
				dropping = false;
				control_dropping->queue_redraw();
			}
		} break;
	}
}

bool EditorInspectorArray::_is_element_drag(const Dictionary &in_data) const {
	return in_data.has("type") && in_data["type"] == DRAG_TYPE && String(in_data["property_array_prefix"]) == array_element_prefix;
}

void EditorInspectorArray::_refresh_element_icons(ArrayElement &io_element) {
	if (io_element.move_texture_rect) {
		io_element.move_texture_rect->set_texture(get_editor_theme_icon(CACHED_NAME(ICON_DRAG_HANDLE)));
	}
	if (io_element.move_up) {
		io_element.move_up->set_button_icon(get_editor_theme_icon(CACHED_NAME("MoveUp")));
	}
	if (io_element.move_down) {
		io_element.move_down->set_button_icon(get_editor_theme_icon(CACHED_NAME("MoveDown")));
	}
	if (io_element.erase) {
		io_element.erase->set_button_icon(get_editor_theme_icon(CACHED_NAME("Remove")));
	}
}

void EditorInspectorArray::_apply_margin_overrides(ArrayElement &io_element) {
	// The focus frame is drawn inside the panel, so the content keeps half of its size free on each side.
	const Size2 frame = get_theme_stylebox(CACHED_NAME("Focus"), EditorStringName(EditorStyles))->get_minimum_size();
	const struct {
		const char *name;
		real_t room;
	} margins[] = {
		{ "margin_left", frame.x / 2 },
		{ "margin_top", frame.y / 2 },
		{ "margin_right", frame.x / 2 },
		{ "margin_bottom", frame.y / 2 },
	};

	io_element.margin->begin_bulk_theme_override();
	for (const auto &side : margins) {
		io_element.margin->add_theme_constant_override(side.name, side.room);
	}
	io_element.margin->end_bulk_theme_override();
}

int EditorInspectorArray::_get_array_count() {
	switch (mode) {
		case MODE_USE_MOVE_ARRAY_ELEMENT_FUNCTION: {
			List<PropertyInfo> properties;
			object->get_property_list(&properties);
			return _extract_properties_as_array(properties).size();
		}
		case MODE_USE_COUNT_PROPERTY: {
			bool valid;
			const int stored = object->get(count_property, &valid);
			RETURN_VALUE_IF_MSG(!valid, 0, vformat("%s is not a valid property to be used as array count.", count_property));
			return stored;
		}
		default:
			return 0;
	}
}

void EditorInspectorArray::_refresh_page_bounds() {
	begin_array_index = page * page_length;
	end_array_index = MIN(count, (page + 1) * page_length);
	max_page = MAX(0, count - 1) / page_length;
}

void EditorInspectorArray::setup_with_move_element_function(Object *in_object, const String &in_category, const String &in_label, const StringName &in_array_element_prefix, int in_page, const Color &in_bg_color, bool in_foldable, bool in_movable, bool in_is_const, bool in_numbered, int in_page_length, const String &in_add_item_text) {
	mode = MODE_USE_MOVE_ARRAY_ELEMENT_FUNCTION;
	count_property = "";
	array_element_prefix = in_array_element_prefix;
	page_length = in_page_length;
	page = in_page;
	numbered = in_numbered;
	is_const = in_is_const;
	movable = in_movable;

	EditorInspectorSection::setup(String(in_array_element_prefix) + "_array", in_label, in_object, in_bg_color, in_foldable, 0);
	_setup();
}

void EditorInspectorArray::setup_with_count_property(Object *in_object, const String &in_category, const String &in_label, const StringName &in_count_property, const StringName &in_array_element_prefix, int in_page, const Color &in_bg_color, bool in_foldable, bool in_movable, bool in_is_const, bool in_numbered, int in_page_length, const String &in_add_item_text, const String &in_swap_method) {
	mode = MODE_USE_COUNT_PROPERTY;
	count_property = in_count_property;
	swap_method = in_swap_method;
	array_element_prefix = in_array_element_prefix;
	page_length = in_page_length;
	page = in_page;
	numbered = in_numbered;
	is_const = in_is_const;
	movable = in_movable;

	add_button->set_text(in_add_item_text);
	EditorInspectorSection::setup(String(count_property) + "_array", in_label, in_object, in_bg_color, in_foldable, 0);
	_setup();
}

void EditorInspectorArray::_setup() {
	count = _get_array_count();
	_refresh_page_bounds();
	array_elements.resize(MAX(0, end_array_index - begin_array_index));
	if (page < 0 || page > max_page) {
		PRINT_WARNING(vformat("Invalid page number %d", page));
		page = CLAMP(page, 0, max_page);
	}

	const bool unresizable = is_const || read_only;
	Ref<Font> number_font;
	int number_width = 0;
	if (numbered) {
		number_font = get_theme_font(CACHED_NAME("bold"), EditorStringName(EditorFonts));
		// The widest number has as many digits as the count, so measure that many eights.
		String widest;
		for (int rest = count; rest != 0; rest /= 10) {
			widest += "8";
		}
		number_width = number_font->get_string_size(widest).width;
	}

	for (int i = 0; i < (int)array_elements.size(); i++) {
		ArrayElement &element = array_elements[i];
		const int position = begin_array_index + i;

		_create_panel(element, i, position);
		_create_row(element);
		if (movable) {
			_create_move_column(element, position);
		}
		if (numbered) {
			_create_number(element, position, number_font, number_width);
		}
		_create_content_box(element);
		if (!unresizable) {
			_create_remove_button(element, position);
		}
	}

	add_button->set_visible(page == max_page && !unresizable);

	if (max_page > 0) {
		EditorPaginator *paginator = heap_new(EditorPaginator);
		paginator->update(page, max_page);
		paginator->connect("page_changed", member_callable(this, &EditorInspectorArray::_paginator_page_changed));
		vbox->add_child(paginator);
	}
}

void EditorInspectorArray::_create_panel(ArrayElement &io_element, int in_slot, int in_position) {
	io_element.panel = heap_new(ArrayPanelContainer);
	io_element.panel->set_focus_mode(FOCUS_ALL);
	io_element.panel->set_mouse_filter(MOUSE_FILTER_PASS);
	SET_DRAG_FORWARDING_GCD(io_element.panel, EditorInspectorArray);

	const String element_name = vformat(TTR("Element %d: %s%d*"), in_position, array_element_prefix, in_position);
	io_element.panel->set_meta("name", element_name);
	io_element.panel->set_meta("index", in_position);
	io_element.panel->set_meta("element", this);
	io_element.panel->set_tooltip_text(element_name);

	io_element.panel->connect(SCENE_NAME(draw), member_callable(this, &EditorInspectorArray::_panel_draw).bind(in_slot));
	io_element.panel->connect(SCENE_NAME(gui_input), member_callable(this, &EditorInspectorArray::_panel_gui_input).bind(in_slot));
	io_element.panel->connect(SCENE_NAME(focus_exited), member_callable(this, &EditorInspectorArray::_panel_gui_unfocus).bind(in_slot));
	io_element.panel->connect(SCENE_NAME(focus_entered), member_callable(this, &EditorInspectorArray::_panel_gui_focus).bind(in_slot));
	io_element.panel->add_theme_style_override(SCENE_NAME(panel), in_slot % 2 ? odd_style : even_style);
	elements_vbox->add_child(io_element.panel);
}

void EditorInspectorArray::_create_row(ArrayElement &io_element) {
	io_element.margin = heap_new(MarginContainer);
	io_element.margin->set_mouse_filter(MOUSE_FILTER_PASS);
	if (is_inside_stage()) {
		_apply_margin_overrides(io_element);
	}
	io_element.panel->add_child(io_element.margin);

	io_element.hbox = heap_new(HBoxContainer);
	io_element.hbox->set_v_size_flags(SIZE_EXPAND_FILL);
	io_element.hbox->set_h_size_flags(SIZE_EXPAND_FILL);
	io_element.margin->add_child(io_element.hbox);
}

void EditorInspectorArray::_create_move_column(ArrayElement &io_element, int in_position) {
	VBoxContainer *column = heap_new(VBoxContainer);
	column->set_alignment(BoxContainer::ALIGNMENT_CENTER);
	column->set_v_size_flags(SIZE_EXPAND_FILL);
	io_element.hbox->add_child(column);

	if (in_position > 0) {
		io_element.move_up = heap_new(Button);
		io_element.move_up->set_accessibility_name(TTRC("Move Up"));
		io_element.move_up->set_button_icon(get_editor_theme_icon(CACHED_NAME("MoveUp")));
		io_element.move_up->connect(SCENE_NAME(pressed), member_callable(this, &EditorInspectorArray::_move_element).bind(in_position, in_position - 1));
		column->add_child(io_element.move_up);
	}

	io_element.move_texture_rect = heap_new(TextureRect);
	io_element.move_texture_rect->set_stretch_mode(TextureRect::STRETCH_KEEP_CENTERED);
	io_element.move_texture_rect->set_default_cursor_shape(Control::CURSOR_MOVE);
	if (is_inside_stage()) {
		io_element.move_texture_rect->set_texture(get_editor_theme_icon(CACHED_NAME(ICON_DRAG_HANDLE)));
	}
	column->add_child(io_element.move_texture_rect);

	if (in_position < count - 1) {
		io_element.move_down = heap_new(Button);
		io_element.move_down->set_accessibility_name(TTRC("Move Down"));
		io_element.move_down->set_button_icon(get_editor_theme_icon(CACHED_NAME("MoveDown")));
		io_element.move_down->connect(SCENE_NAME(pressed), member_callable(this, &EditorInspectorArray::_move_element).bind(in_position, in_position + 2));
		column->add_child(io_element.move_down);
	}
}

void EditorInspectorArray::_create_number(ArrayElement &io_element, int in_position, const Ref<Font> &in_font, int in_min_width) {
	io_element.number = heap_new(Label);
	io_element.number->add_theme_font_override(SCENE_NAME(font), in_font);
	io_element.number->set_custom_minimum_size(Size2(in_min_width, 0));
	io_element.number->set_horizontal_alignment(HORIZONTAL_ALIGNMENT_RIGHT);
	io_element.number->set_vertical_alignment(VERTICAL_ALIGNMENT_CENTER);
	io_element.number->set_text(itos(in_position));
	io_element.hbox->add_child(io_element.number);
}

void EditorInspectorArray::_create_content_box(ArrayElement &io_element) {
	io_element.vbox = heap_new(VBoxContainer);
	io_element.vbox->set_v_size_flags(SIZE_EXPAND_FILL);
	io_element.vbox->set_h_size_flags(SIZE_EXPAND_FILL);
	io_element.hbox->add_child(io_element.vbox);
}

void EditorInspectorArray::_create_remove_button(ArrayElement &io_element, int in_position) {
	io_element.erase = heap_new(Button);
	io_element.erase->set_accessibility_name(TTRC("Remove"));
	io_element.erase->set_button_icon(get_editor_theme_icon(CACHED_NAME("Remove")));
	io_element.erase->set_v_size_flags(SIZE_SHRINK_CENTER);
	io_element.erase->connect(SCENE_NAME(pressed), member_callable(this, &EditorInspectorArray::_remove_item).bind(in_position));
	io_element.hbox->add_child(io_element.erase);
}

VBoxContainer *EditorInspectorArray::get_vbox(int in_index) {
	if (in_index >= begin_array_index && in_index < end_array_index) {
		return array_elements[in_index - begin_array_index].vbox;
	}
	return in_index < 0 ? vbox : nullptr;
}

void EditorInspectorArray::_add_button_pressed() {
	_move_element(-1, -1);
}

void EditorInspectorArray::_remove_item(int in_index) {
	_move_element(in_index, -1);
}

void EditorInspectorArray::_paginator_page_changed(int in_page) {
	emit_signal("page_change_request", in_page);
}

void EditorInspectorArray::_vbox_visibility_changed() {
	control_dropping->set_visible(vbox->is_visible_in_stage());
}

void EditorInspectorArray::_open_element_menu(int in_index, const Point2 &in_screen_position) {
	popup_array_index_pressed = begin_array_index + in_index;
	rmb_popup->set_item_disabled(OPTION_MOVE_UP, popup_array_index_pressed == 0);
	rmb_popup->set_item_disabled(OPTION_MOVE_DOWN, popup_array_index_pressed == count - 1);
	rmb_popup->set_position(in_screen_position);
	rmb_popup->reset_size();
	rmb_popup->popup();
}

void EditorInspectorArray::show_menu(int in_index, const Vector2 &in_offset_arg) {
	_open_element_menu(in_index, get_screen_position() + in_offset_arg);
}

void EditorInspectorArray::_show_resize_dialog() {
	new_size_spin_box->set_value(count);
	resize_dialog->get_ok_button()->set_disabled(true);
	resize_dialog->popup_centered(Size2(250, 0) * EDSCALE);
	new_size_spin_box->get_line_edit()->grab_focus();
	new_size_spin_box->get_line_edit()->select_all();
}

void EditorInspectorArray::_rmb_popup_id_pressed(int in_id_arg) {
	const int pressed = popup_array_index_pressed;
	switch (in_id_arg) {
		case OPTION_MOVE_UP: {
			if (pressed > 0) {
				_move_element(pressed, pressed - 1);
			}
		} break;
		case OPTION_MOVE_DOWN: {
			if (pressed < count - 1) {
				_move_element(pressed, pressed + 2);
			}
		} break;
		case OPTION_NEW_BEFORE: {
			_move_element(-1, pressed);
		} break;
		case OPTION_NEW_AFTER: {
			_move_element(-1, pressed + 1);
		} break;
		case OPTION_REMOVE: {
			_move_element(pressed, -1);
		} break;
		case OPTION_CLEAR_ARRAY: {
			_clear_array();
		} break;
		case OPTION_RESIZE_ARRAY: {
			_show_resize_dialog();
		} break;
		default:
			break;
	}
}

void EditorInspectorArray::_new_size_spin_box_value_changed(float in_value) {
	resize_dialog->get_ok_button()->set_disabled(int(in_value) == count);
}

void EditorInspectorArray::_new_size_spin_box_text_submitted(const String &in_text) {
	_resize_dialog_confirmed();
}

void EditorInspectorArray::_resize_dialog_confirmed() {
	const int requested = int(new_size_spin_box->get_value());
	if (requested == count) {
		return;
	}
	resize_dialog->hide();
	_resize_array(requested);
}

int EditorInspectorArray::_drop_position() const {
	for (int i = 0; i < (int)array_elements.size(); i++) {
		const Control *panel = array_elements[i].panel;
		const Size2 extent = panel->get_size();
		const Vector2 pointer = panel->get_local_mouse_position();
		if (Rect2(Vector2(), extent).has_point(pointer)) {
			return pointer.y < extent.y / 2 ? i : i + 1;
		}
	}
	return -1;
}

void EditorInspectorArray::_control_dropping_draw() {
	const int slot = _drop_position();
	if (!dropping || slot < 0) {
		return;
	}

	Vector2 from;
	Vector2 to;
	const real_t row_width = elements_vbox->get_size().x;
	if (slot < elements_vbox->get_child_count()) {
		const Transform2D xform = Object::cast_to<Control>(elements_vbox->get_child(slot))->get_transform();
		from = xform.xform(Vector2());
		to = xform.xform(Vector2(row_width, 0));
	} else {
		// Past the last row, the line goes under it.
		const Control *last = Object::cast_to<Control>(elements_vbox->get_child(slot - 1));
		const Transform2D xform = last->get_transform();
		from = xform.xform(Vector2(0, last->get_size().y));
		to = xform.xform(Vector2(row_width, last->get_size().y));
	}
	control_dropping->draw_line(from, to, get_theme_color(CACHED_NAME("accent_color"), EditorStringName(Editor)), 2);
}

void EditorInspectorArray::_panel_draw(int in_index) {
	RETURN_IF_BAD_INDEX(in_index, (int)array_elements.size());

	const Ref<StyleBox> frame = get_theme_stylebox(CACHED_NAME("Focus"), EditorStringName(EditorStyles));
	PanelContainer *panel = array_elements[in_index].panel;
	if (frame.is_valid() && panel->has_focus(true)) {
		panel->draw_style_box(frame, Rect2(Vector2(), panel->get_size()));
	}
}

void EditorInspectorArray::_panel_gui_focus(int in_index) {
	selected = in_index;
	array_elements[in_index].panel->queue_redraw();
}

void EditorInspectorArray::_panel_gui_unfocus(int in_index) {
	if (selected == in_index) {
		selected = -1;
	}
	array_elements[in_index].panel->queue_redraw();
}

void EditorInspectorArray::_panel_gui_input(Ref<InputEvent> in_event, int in_index) {
	RETURN_IF_BAD_INDEX(in_index, (int)array_elements.size());
	if (read_only) {
		return;
	}

	const Ref<InputEventKey> key = in_event;
	if (key.is_valid() && key->is_pressed() && key->get_keycode() == Key::KEY_DELETE && array_elements[in_index].panel->has_focus()) {
		_move_element(begin_array_index + in_index, -1);
		array_elements[in_index].panel->accept_event();
	}

	const Ref<InputEventMouseButton> button = in_event;
	if (button.is_valid() && movable && button->get_button_index() == MouseButton::RIGHT) {
		array_elements[in_index].panel->accept_event();
		_open_element_menu(in_index, array_elements[in_index].panel->get_screen_position() + button->get_position());
	}
}

Variant EditorInspectorArray::get_drag_data_fw(const Point2 &in_point, Control *in_from) {
	if (!movable) {
		return Variant();
	}
	Dictionary payload;
	payload["type"] = DRAG_TYPE;
	payload["property_array_prefix"] = array_element_prefix;
	payload["index"] = int(in_from->get_meta("index"));
	return payload;
}

void EditorInspectorArray::drop_data_fw(const Point2 &in_point, const Variant &in_data_arg, Control *in_from) {
	const Dictionary payload = in_data_arg;
	const bool by_keyboard = in_point == Vector2(Math::INF, Math::INF);
	const int slot = by_keyboard ? selected : _drop_position();
	if (slot < 0) {
		return;
	}
	_move_element(payload["index"], begin_array_index + slot);
}

bool EditorInspectorArray::can_drop_data_fw(const Point2 &in_point, const Variant &in_data_arg, Control *in_from) const {
	if (!movable || read_only) {
		return false;
	}
	// The drop marker follows the pointer, so it is refreshed on every query.
	control_dropping->queue_redraw();

	if (in_data_arg.get_type() != Variant::DICTIONARY) {
		return false;
	}
	const Dictionary payload = in_data_arg;
	const bool by_keyboard = in_point == Vector2(Math::INF, Math::INF);
	const int slot = by_keyboard ? selected : _drop_position();
	if (slot < 0 || !_is_element_drag(payload)) {
		return false;
	}

	// Dropping next to the element itself would not move it.
	const int moved = int(payload["index"]);
	const int target = begin_array_index + slot;
	return target != moved && target - 1 != moved;
}

Array EditorInspectorArray::_extract_properties_as_array(const List<PropertyInfo> &in_list_arg) {
	Array rows;
	for (const PropertyInfo &info : in_list_arg) {
		if (!(info.usage & PROPERTY_USAGE_EDITOR) || !info.name.begins_with(array_element_prefix)) {
			continue;
		}

		const String tail = info.name.trim_prefix(array_element_prefix);
		const int digits = property_array::leading_digit_count(tail);
		if (digits == 0) {
			continue;
		}

		const int row_index = tail.left(digits).to_int();
		if (row_index >= rows.size() && rows.resize(row_index + 1) != OK) {
			PRINT_WARNING(vformat("Array element %s has an index too high. Array allocation failed.", info.name));
			continue;
		}
		// The key keeps a "%d" slot so the row index can be filled in later.
		Dictionary row = rows[row_index];
		row[String(array_element_prefix) + "%d" + tail.substr(digits)] = object->get(info.name);
		rows[row_index] = row;
	}
	return rows;
}

Array EditorInspectorArray::_read_property_rows() {
	List<PropertyInfo> properties;
	object->get_property_list(&properties);
	Array rows = _extract_properties_as_array(properties);
	rows.resize(count);
	return rows;
}

void EditorInspectorArray::_queue_undo_row(EditorUndoRedoManager *in_undo_redo, Dictionary in_row, int in_index) {
	for (const KeyValue<Variant, Variant> &entry : in_row) {
		in_undo_redo->add_undo_property(object, vformat(entry.key, in_index), entry.value);
	}
}

void EditorInspectorArray::_queue_do_row(EditorUndoRedoManager *in_undo_redo, Dictionary in_row, int in_index) {
	for (const KeyValue<Variant, Variant> &entry : in_row) {
		in_undo_redo->add_do_property(object, vformat(entry.key, in_index), entry.value);
	}
}

void EditorInspectorArray::_queue_do_swaps(EditorUndoRedoManager *in_undo_redo, int in_from, int in_to) {
	for (const Vector2i &pair : property_array::swap_path(in_from, in_to)) {
		in_undo_redo->add_do_method(object, swap_method, pair.x, pair.y);
	}
}

void EditorInspectorArray::_queue_undo_swaps(EditorUndoRedoManager *in_undo_redo, int in_from, int in_to) {
	for (const Vector2i &pair : property_array::swap_path(in_from, in_to)) {
		in_undo_redo->add_undo_method(object, swap_method, pair.x, pair.y);
	}
}

void EditorInspectorArray::_call_move_function(EditorUndoRedoManager *in_undo_redo, int in_element, int in_to) {
	Callable move_function = EditorNode::get_editor_data().get_move_array_element_function(object->get_class_name());
	if (!move_function.is_valid()) {
		PRINT_WARNING(vformat("Could not find a function to move arrays elements for class %s. Register a move element function using EditorData::add_move_array_element_function", object->get_class_name()));
		return;
	}
	move_function.call(in_undo_redo, object, array_element_prefix, in_element, in_to);
}

String EditorInspectorArray::_describe_move(int in_element, int in_to) const {
	if (in_element < 0) {
		return vformat(TTR("Add element to property array with prefix %s."), array_element_prefix);
	}
	if (in_to < 0) {
		return vformat(TTR("Remove element %d from property array with prefix %s."), in_element, array_element_prefix);
	}
	return vformat(TTR("Move element %d to position %d in property array with prefix %s."), in_element, in_to, array_element_prefix);
}

void EditorInspectorArray::_record_swap_add(EditorUndoRedoManager *in_undo_redo, int in_to) {
	in_undo_redo->add_do_property(object, count_property, count + 1);
	if (in_to >= 0) {
		_queue_do_swaps(in_undo_redo, count, in_to);
		_queue_undo_swaps(in_undo_redo, in_to, count);
	}
	in_undo_redo->add_undo_property(object, count_property, count);
}

void EditorInspectorArray::_record_swap_remove(EditorUndoRedoManager *in_undo_redo, int in_element) {
	if (count <= 0) {
		return;
	}
	in_undo_redo->add_undo_property(object, count_property, count);
	_queue_do_swaps(in_undo_redo, in_element, count - 1);
	_queue_undo_swaps(in_undo_redo, count, in_element);

	// The swaps push the removed values to the end, so undo has to restore them from there.
	List<PropertyInfo> properties;
	object->get_property_list(&properties);
	const String erased_prefix = String(array_element_prefix) + itos(in_element);
	for (const PropertyInfo &info : properties) {
		if (info.name.begins_with(erased_prefix)) {
			in_undo_redo->add_undo_property(object, info.name, object->get(info.name));
		}
	}
	in_undo_redo->add_do_property(object, count_property, count - 1);
}

void EditorInspectorArray::_record_swap_reorder(EditorUndoRedoManager *in_undo_redo, int in_element, int in_to) {
	// The target counts the slot before removal, so moving down lands one place earlier.
	const int landing = in_to > in_element ? in_to - 1 : in_to;
	_queue_do_swaps(in_undo_redo, in_element, landing);
	_queue_undo_swaps(in_undo_redo, landing, in_element);
}

void EditorInspectorArray::_record_property_move(EditorUndoRedoManager *in_undo_redo, int in_element, int in_to) {
	Array rows = _read_property_rows();

	in_undo_redo->add_undo_property(object, count_property, rows.size());
	for (int i = 0; i < (int)rows.size(); i++) {
		_queue_undo_row(in_undo_redo, rows[i], i);
	}

	property_array::apply_move(rows, in_element, in_to);

	in_undo_redo->add_do_property(object, count_property, rows.size());
	for (int i = 0; i < (int)rows.size(); i++) {
		_queue_do_row(in_undo_redo, rows[i], i);
	}
}

void EditorInspectorArray::_move_element(int in_element_index, int in_to_pos) {
	// Checked before the action is opened, so a refused move leaves none behind.
	if (mode == MODE_USE_COUNT_PROPERTY) {
		RETURN_IF(in_to_pos < -1 || in_to_pos > count);
		RETURN_IF(!swap_method.is_empty() && !object->has_method(swap_method));
	}

	EditorUndoRedoManager *undo_redo = EditorUndoRedoManager::get_singleton();
	undo_redo->create_action(_describe_move(in_element_index, in_to_pos));

	if (mode == MODE_USE_MOVE_ARRAY_ELEMENT_FUNCTION) {
		_call_move_function(undo_redo, in_element_index, in_to_pos);
	} else if (mode == MODE_USE_COUNT_PROPERTY) {
		if (swap_method.is_empty()) {
			_record_property_move(undo_redo, in_element_index, in_to_pos);
		} else {
			if (in_element_index < 0) {
				_record_swap_add(undo_redo, in_to_pos);
			} else if (in_to_pos < 0) {
				_record_swap_remove(undo_redo, in_element_index);
			} else {
				_record_swap_reorder(undo_redo, in_element_index, in_to_pos);
			}
		}
	}
	undo_redo->commit_action();

	_follow_page_after_move(in_element_index, in_to_pos);
	_refresh_page_bounds();
}

void EditorInspectorArray::_follow_page_after_move(int in_element, int in_to) {
	if (in_element < 0) {
		const int added_index = in_to < 0 ? count : in_to;
		emit_signal(CACHED_NAME("page_change_request"), added_index / page_length);
		count += 1;
	} else if (in_to < 0) {
		count -= 1;
		const bool last_page_vanished = page == max_page && (MAX(0, count - 1) / page_length != max_page);
		if (last_page_vanished) {
			emit_signal(CACHED_NAME("page_change_request"), max_page - 1);
		}
	} else if (in_to == begin_array_index - 1) {
		emit_signal(CACHED_NAME("page_change_request"), page - 1);
	} else if (in_to > end_array_index) {
		emit_signal(CACHED_NAME("page_change_request"), page + 1);
	}
}

void EditorInspectorArray::_clear_array() {
	EditorUndoRedoManager *undo_redo = EditorUndoRedoManager::get_singleton();
	undo_redo->create_action(vformat(TTR("Clear Property Array with Prefix %s"), array_element_prefix));

	if (mode == MODE_USE_MOVE_ARRAY_ELEMENT_FUNCTION) {
		for (int i = count - 1; i >= 0; i--) {
			_call_move_function(undo_redo, i, -1);
		}
	} else if (mode == MODE_USE_COUNT_PROPERTY) {
		const Array rows = _read_property_rows();
		undo_redo->add_undo_property(object, count_property, count);
		for (int i = 0; i < (int)rows.size(); i++) {
			_queue_undo_row(undo_redo, rows[i], i);
		}
		undo_redo->add_do_property(object, count_property, 0);
	}
	undo_redo->commit_action();

	emit_signal(CACHED_NAME("page_change_request"), 0);
	count = 0;
	begin_array_index = 0;
	end_array_index = 0;
	max_page = 0;
}

void EditorInspectorArray::_resize_array(int in_size_arg) {
	RETURN_IF(in_size_arg < 0);
	if (in_size_arg == count) {
		return;
	}

	EditorUndoRedoManager *undo_redo = EditorUndoRedoManager::get_singleton();
	undo_redo->create_action(vformat(TTR("Resize Property Array with Prefix %s"), array_element_prefix));
	if (in_size_arg > count) {
		_queue_growth(undo_redo, in_size_arg);
	} else {
		_queue_shrink(undo_redo, in_size_arg);
	}
	undo_redo->commit_action();

	emit_signal(CACHED_NAME("page_change_request"), 0);
}

void EditorInspectorArray::_queue_growth(EditorUndoRedoManager *in_undo_redo, int in_size) {
	if (mode == MODE_USE_MOVE_ARRAY_ELEMENT_FUNCTION) {
		for (int i = count; i < in_size; i++) {
			_call_move_function(in_undo_redo, -1, -1);
		}
	} else if (mode == MODE_USE_COUNT_PROPERTY) {
		in_undo_redo->add_undo_property(object, count_property, count);
		in_undo_redo->add_do_property(object, count_property, in_size);
	}
}

void EditorInspectorArray::_queue_shrink(EditorUndoRedoManager *in_undo_redo, int in_size) {
	if (mode == MODE_USE_MOVE_ARRAY_ELEMENT_FUNCTION) {
		for (int i = count - 1; i >= in_size; i--) {
			_call_move_function(in_undo_redo, i, -1);
		}
	} else if (mode == MODE_USE_COUNT_PROPERTY) {
		const Array rows = _read_property_rows();
		in_undo_redo->add_undo_property(object, count_property, count);
		// Only the rows that are cut off need to come back on undo.
		for (int i = count - 1; i >= in_size; i--) {
			_queue_undo_row(in_undo_redo, rows[i], i);
		}
		in_undo_redo->add_do_property(object, count_property, in_size);
	}
}
