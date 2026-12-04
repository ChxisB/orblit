/**************************************************************************/
/*  graph_node.cpp                                                        */

#include "graph_node.h"

#include "core/object/callable_mp.h"
#include "core/object/class_registry.h"
#include "scene/stage/stage.h"
#include "scene/theme/theme_db.h"
#include "scene/ui/box_container.h"
#include "scene/ui/graph_edit.h"
#include "scene/ui/label.h"
#include "systems/display/accessibility_system.h"

// The saved properties of a slot, in the order the inspector lists them.
template <typename S, typename V>
static void _visit_graph_node_slot(S &io_slot, V in_visit) {
	in_visit("left_enabled", io_slot.enable_left);
	in_visit("left_type", io_slot.type_left);
	in_visit("left_color", io_slot.color_left);
	in_visit("left_icon", io_slot.custom_port_icon_left);
	in_visit("right_enabled", io_slot.enable_right);
	in_visit("right_type", io_slot.type_right);
	in_visit("right_color", io_slot.color_right);
	in_visit("right_icon", io_slot.custom_port_icon_right);
	in_visit("draw_stylebox", io_slot.draw_stylebox);
}

bool GraphNode::_set(const StringName &in_name_arg, const Variant &in_value) {
	const String name = in_name_arg;
	if (!name.begins_with("slot/")) {
		return false;
	}
	const int index = name.get_slicec('/', 1).to_int();
	const String property = name.get_slicec('/', 2);

	Slot slot = _get_slot(index);
	bool found = false;
	_visit_graph_node_slot(slot, [&](const char *in_field_name, auto &out_field) {
		if (property == in_field_name) {
			out_field = in_value;
			found = true;
		}
	});
	if (found) {
		_store_slot(index, slot);
	}
	return found;
}

bool GraphNode::_get(const StringName &in_name_arg, Variant &out_ret) const {
	const String name = in_name_arg;
	if (!name.begins_with("slot/")) {
		return false;
	}
	const Slot slot = _get_slot(name.get_slicec('/', 1).to_int());
	const String property = name.get_slicec('/', 2);

	bool found = false;
	_visit_graph_node_slot(slot, [&](const char *in_field_name, const auto &in_field) {
		if (property == in_field_name) {
			out_ret = in_field;
			found = true;
		}
	});
	return found;
}

void GraphNode::_get_property_list(List<PropertyInfo> *in_list_arg) const {
	const Slot defaults;
	int index = 0;
	for (int i = 0; i < get_child_count(false); i++) {
		if (!as_sortable_control(get_child(i, false), SortableVisibilityMode::IGNORE)) {
			continue;
		}
		const String base = "slot/" + itos(index++) + "/";
		_visit_graph_node_slot(defaults, [&](const char *in_field_name, const auto &in_field) {
			PropertyInfo info = GetTypeInfo<std::decay_t<decltype(in_field)>>::get_class_info();
			info.name = base + in_field_name;
			if (info.type == Variant::OBJECT) {
				info.usage |= PROPERTY_USAGE_STORE_IF_NULL;
			}
			in_list_arg->push_back(info);
		});
	}
}

// Slot n belongs to the n-th child that takes part in the layout.
LocalVector<Control *> GraphNode::_get_rows() const {
	LocalVector<Control *> rows;
	for (int i = 0; i < get_child_count(false); i++) {
		Control *row = as_sortable_control(get_child(i, false));
		if (row) {
			rows.push_back(row);
		}
	}
	return rows;
}

GraphNode::Slot GraphNode::_get_slot(int in_slot_index) const {
	const Slot *slot = slot_table.getptr(in_slot_index);
	return slot ? *slot : Slot();
}

void GraphNode::_store_slot(int in_slot_index, const Slot &in_slot) {
	RETURN_IF_MSG(in_slot_index < 0, vformat("Cannot set slot with index (%d) lesser than zero.", in_slot_index));

	const bool drew_stylebox = _get_slot(in_slot_index).draw_stylebox;
	if (!in_slot.is_default()) {
		slot_table[in_slot_index] = in_slot;
	} else if (!slot_table.erase(in_slot_index)) {
		return;
	}
	_slot_changed(in_slot_index);

	if (drew_stylebox != in_slot.draw_stylebox) {
		queue_sort();
		update_minimum_size();
	}
}

template <typename T>
void GraphNode::_change_slot(int in_slot_index, T Slot::*in_field, const T &in_value) {
	Slot &slot = slot_table[in_slot_index];
	if (slot.*in_field == in_value) {
		return;
	}
	slot.*in_field = in_value;
	_slot_changed(in_slot_index);
}

void GraphNode::_slot_changed(int in_slot_index) {
	queue_accessibility_update();
	queue_redraw();
	port_pos_dirty = true;
	emit_signal(CACHED_NAME("slot_updated"), in_slot_index);
}

LocalVector<GraphNode::Row> GraphNode::_measure_rows() const {
	LocalVector<Row> rows;
	for (Control *control : _get_rows()) {
		Row row;
		row.control = control;
		row.boxed = _get_slot(rows.size()).draw_stylebox;

		const Size2 box = row.boxed ? theme_cache.slot->get_minimum_size() : Size2();
		const Size2 max_size = control->get_combined_maximum_size();
		row.min_height = control->get_bound_minimum_size().height + box.height;
		row.max_height = max_size.height >= 0 ? int(max_size.height) + int(box.height) : -1;
		row.height = row.min_height;

		row.stretches = control->get_v_size_flags().has_flag(SIZE_EXPAND);
		row.stretch_ratio = control->get_stretch_ratio();
		if (control->get_v_size_flags().has_flag(SIZE_MAXIMIZE)) {
			row.stretch_ratio *= MAXIMIZE_STRETCH_FACTOR;
		}
		rows.push_back(row);
	}
	return rows;
}

// Gives stretching rows their share of the height that is left. A row that
// cannot take its share is held at its limit and the rest is shared again.
void GraphNode::_stretch_rows(LocalVector<Row> &io_rows, float in_spare) {
	int pool = 0;
	float ratio_sum = 0;
	for (const Row &row : io_rows) {
		if (row.stretches) {
			pool += row.min_height;
			ratio_sum += row.stretch_ratio;
		}
	}
	pool += in_spare;

	bool held = true;
	while (held && ratio_sum > 0) {
		held = false;
		for (Row &row : io_rows) {
			if (!row.stretches) {
				continue;
			}
			const int share = pool * row.stretch_ratio / ratio_sum;
			const bool too_small = share < row.min_height;
			const bool too_big = !too_small && row.max_height >= 0 && share > row.max_height;
			row.height = too_small ? row.min_height : (too_big ? row.max_height : share);
			if (too_small || too_big) {
				row.stretches = false;
				ratio_sum -= row.stretch_ratio;
				pool -= row.height;
				held = true;
				break;
			}
		}
	}
}

void GraphNode::_place_rows(const LocalVector<Row> &in_rows, int in_top) {
	const Ref<StyleBox> sb_panel = theme_cache.panel;
	const Ref<StyleBox> sb_slot = theme_cache.slot;
	const int width = get_size().width - sb_panel->get_minimum_size().width;

	slot_y_cache.clear();
	int top = in_top;
	for (uint32_t i = 0; i < in_rows.size(); i++) {
		const Row &row = in_rows[i];
		top += i > 0 ? theme_cache.separation : 0;
		int bottom = top + row.height;
		// The last stretching row takes up what rounding left over.
		if (row.stretches && i == in_rows.size() - 1) {
			bottom = get_size().height - sb_panel->get_margin(SIDE_BOTTOM);
		}

		const Size2 box = row.boxed ? sb_slot->get_minimum_size() : Size2();
		const Point2 box_offset = row.boxed ? Point2(sb_slot->get_margin(SIDE_LEFT), sb_slot->get_margin(SIDE_TOP)) : Point2();
		const Point2 position(sb_panel->get_margin(SIDE_LEFT) + box_offset.x, top + box_offset.y);
		fit_child_in_rect(row.control, Rect2(position, Size2(width - box.x, (bottom - top) - box.y)));

		slot_y_cache.push_back(row.control->get_rect().position.y + row.control->get_rect().size.height * 0.5);
		top = bottom;
	}
}

void GraphNode::_resort() {
	const Ref<StyleBox> sb_panel = theme_cache.panel;
	const Ref<StyleBox> sb_titlebar = theme_cache.titlebar;

	const Size2 titlebar_size = Size2(get_size().width, titlebar_hbox->get_size().height) - sb_titlebar->get_minimum_size();
	fit_child_in_rect(titlebar_hbox, Rect2(sb_titlebar->get_offset(), titlebar_size));
	// Fitting can change the height, for example when a label wraps.
	const Size2i titlebar_min_size = titlebar_hbox->get_bound_minimum_size();

	LocalVector<Row> rows = _measure_rows();
	slot_count = rows.size();
	if (selected_slot >= slot_count) {
		selected_slot = -1;
	}

	int rows_min = 0;
	for (int i = 0; i < slot_count; i++) {
		rows_min += rows[i].min_height;
		// The setters for one field need the slot of every row to exist.
		if (!slot_table.has(i)) {
			slot_table.insert(i, Slot());
		}
	}

	const int gaps = (slot_count - 1) * theme_cache.separation;
	const int left_over = MAX(int(get_size().height - gaps) - rows_min, 0);
	_stretch_rows(rows, left_over - sb_panel->get_margin(SIDE_BOTTOM) - sb_panel->get_margin(SIDE_TOP) - titlebar_min_size.height - sb_titlebar->get_minimum_size().height);
	_place_rows(rows, sb_panel->get_margin(SIDE_TOP) + titlebar_min_size.height + sb_titlebar->get_minimum_size().height);

	queue_accessibility_update();
	queue_redraw();
	port_pos_dirty = true;
	emit_signal(CACHED_NAME("slot_sizes_changed"));
}

void GraphNode::draw_port(int in_slot_index, Point2i in_pos_arg, bool in_left_arg, const Color &in_color) {
	if (ORBLIT_VIRTUAL_CALL(_draw_port, in_slot_index, in_pos_arg, in_left_arg, in_color)) {
		return;
	}

	const Slot slot = _get_slot(in_slot_index);
	Ref<Texture2D> icon = in_left_arg ? slot.custom_port_icon_left : slot.custom_port_icon_right;
	if (icon.is_null()) {
		icon = theme_cache.port;
	}

	const Point2i offset = -icon->get_size() * 0.5;
	icon->draw(get_canvas_item(), in_pos_arg + offset, in_color);
}

int GraphNode::_find_selected_port(Side in_side) const {
	const Vector<PortCache> &ports = in_side == SIDE_LEFT ? left_port_cache : right_port_cache;
	for (int i = 0; i < ports.size(); i++) {
		if (ports[i].slot_index == selected_slot) {
			return i;
		}
	}
	return -1;
}

// Starts a keyboard connection from the selected slot, or finishes one on it.
bool GraphNode::_toggle_keyboard_connection(Side in_side) {
	GraphEdit *graph = Object::cast_to<GraphEdit>(get_parent());
	const int port = _find_selected_port(in_side);
	if (!graph || port < 0) {
		return false;
	}

	const int input = in_side == SIDE_LEFT ? port : -1;
	const int output = in_side == SIDE_LEFT ? -1 : port;
	if (graph->is_keyboard_connecting()) {
		graph->end_keyboard_connecting(this, input, output);
	} else {
		graph->start_keyboard_connecting(this, input, output);
	}
	return true;
}

bool GraphNode::_focus_connected_node(Side in_side) {
	GraphEdit *graph = Object::cast_to<GraphEdit>(get_parent());
	const int port = _find_selected_port(in_side);
	if (!graph || port < 0) {
		return false;
	}

	GraphNode *target = in_side == SIDE_LEFT ? graph->get_input_connection_target(get_name(), port) : graph->get_output_connection_target(get_name(), port);
	if (!target) {
		return false;
	}
	target->grab_focus();
	return true;
}

bool GraphNode::_focus_selected_row() {
	const LocalVector<Control *> rows = _get_rows();
	if (selected_slot < 0 || selected_slot >= int(rows.size())) {
		return false;
	}
	Control *row = rows[selected_slot];
	selected_slot = -1;
	row->grab_focus();
	return true;
}

void GraphNode::_accessibility_action_slot(const Variant &in_data_arg) {
	_ensure_ports();

	bool toggled = false;
	switch (CustomAccessibilityAction(in_data_arg.operator int())) {
		case ACTION_CONNECT_INPUT: {
			toggled = _toggle_keyboard_connection(SIDE_LEFT);
		} break;
		case ACTION_CONNECT_OUTPUT: {
			toggled = _toggle_keyboard_connection(SIDE_RIGHT);
		} break;
		case ACTION_FOLLOW_INPUT: {
			_focus_connected_node(SIDE_LEFT);
		} break;
		case ACTION_FOLLOW_OUTPUT: {
			_focus_connected_node(SIDE_RIGHT);
		} break;
	}

	if (toggled) {
		queue_accessibility_update();
		queue_redraw();
	}
}

void GraphNode::_move_selection(const Ref<InputEvent> &in_event) {
	const bool accessibility = get_stage() && get_stage()->is_accessibility_enabled();
	if (slots_focus_mode != FOCUS_ALL && !(accessibility && slots_focus_mode == FOCUS_ACCESSIBILITY)) {
		return;
	}

	int next = selected_slot;
	if (in_event->is_action("ui_up", true)) {
		next--;
	} else if (in_event->is_action("ui_down", true)) {
		next++;
	} else {
		return;
	}

	// Stepping past either end leaves the slots, so the event moves on.
	if (next < 0 || next >= slot_count) {
		selected_slot = -1;
		return;
	}
	selected_slot = next;
	accept_event();
}

void GraphNode::_run_slot_command(const Ref<InputEvent> &in_event) {
	GraphEdit *graph = Object::cast_to<GraphEdit>(get_parent());
	const bool connecting = graph && graph->is_keyboard_connecting();

	bool handled = true;
	if (connecting && in_event->is_action("ui_cancel", true)) {
		graph->force_connection_drag_end();
	} else if (connecting && in_event->is_action("ui_graph_delete", true)) {
		graph->end_keyboard_connecting(this, -1, -1);
	} else if (in_event->is_action("ui_graph_follow_left", true)) {
		handled = _focus_connected_node(SIDE_LEFT);
	} else if (in_event->is_action("ui_graph_follow_right", true)) {
		handled = _focus_connected_node(SIDE_RIGHT);
	} else if (in_event->is_action("ui_left", true)) {
		handled = _toggle_keyboard_connection(SIDE_LEFT);
	} else if (in_event->is_action("ui_right", true)) {
		handled = _toggle_keyboard_connection(SIDE_RIGHT);
	} else if (in_event->is_action("ui_accept", true)) {
		handled = _focus_selected_row();
	} else {
		handled = false;
	}

	if (handled) {
		accept_event();
	}
}

void GraphNode::gui_input(const Ref<InputEvent> &in_event) {
	RETURN_IF(in_event.is_null());
	_ensure_ports();

	if (in_event->is_pressed() && slot_count > 0) {
		_move_selection(in_event);
		_run_slot_command(in_event);
		queue_accessibility_update();
		queue_redraw();
	}

	GraphElement::gui_input(in_event);
}

// The type of a port on the selected slot and what it connects to.
String GraphNode::_describe_port(Side in_side, int in_type) const {
	GraphEdit *graph = Object::cast_to<GraphEdit>(get_parent());
	const Dictionary type_names = graph ? graph->get_type_names() : Dictionary();
	const bool input = in_side == SIDE_LEFT;

	String text = type_names.has(in_type)
			? vformat(input ? ETR("input port, type: %s") : ETR("output port, type: %s"), type_names[in_type])
			: vformat(input ? ETR("input port, type: %d") : ETR("output port, type: %d"), in_type);

	const int port = _find_selected_port(in_side);
	if (graph && port >= 0) {
		const String description = graph->get_connections_description(get_name(), port);
		text += " " + (description.is_empty() ? ETR("no connections") : description);
	}
	return text;
}

String GraphNode::_get_accessibility_name() const {
	String name = Control::_get_accessibility_name();
	if (name.is_empty()) {
		name = get_name();
	}
	name = vformat(ETR("graph node %s (%s)"), name, get_title());

	if (selected_slot < 0) {
		return name + ", " + vformat(ETR("has %d slots"), slot_count);
	}

	const Slot slot = _get_slot(selected_slot);
	name += ", " + vformat(ETR("slot %d of %d"), selected_slot + 1, slot_count);
	if (slot.enable_left) {
		name += "," + _describe_port(SIDE_LEFT, slot.type_left);
	}
	if (slot.enable_right) {
		name += "," + _describe_port(SIDE_RIGHT, slot.type_right);
	}

	const GraphEdit *graph = Object::cast_to<GraphEdit>(get_parent());
	if (graph && graph->is_keyboard_connecting()) {
		name += ", " + ETR("currently selecting target port");
	}
	return name;
}

void GraphNode::_describe_to_accessibility() {
	const RID element = get_accessibility_element();
	RETURN_IF(element.is_null());

	AccessibilitySystem *accessibility = AccessibilitySystem::get_singleton();
	accessibility->update_set_role(element, AccessibilitySystemEnums::AccessibilityRole::ROLE_LIST);
	accessibility->update_add_custom_action(element, ACTION_CONNECT_INPUT, ETR("Edit Input Port Connection"));
	accessibility->update_add_custom_action(element, ACTION_CONNECT_OUTPUT, ETR("Edit Output Port Connection"));
	accessibility->update_add_custom_action(element, ACTION_FOLLOW_INPUT, ETR("Follow Input Port Connection"));
	accessibility->update_add_custom_action(element, ACTION_FOLLOW_OUTPUT, ETR("Follow Output Port Connection"));
	accessibility->update_add_action(element, AccessibilitySystemEnums::AccessibilityAction::ACTION_CUSTOM, member_callable(this, &GraphNode::_accessibility_action_slot));
}

void GraphNode::_draw_port_selection(const Ref<Texture2D> &in_custom_icon, const Point2 &in_center) {
	const Ref<Texture2D> icon = in_custom_icon.is_valid() ? in_custom_icon : theme_cache.port;
	const Size2i size = icon->get_size() + theme_cache.slot_selected->get_minimum_size();
	draw_style_box(theme_cache.slot_selected, Rect2i(in_center.x - size.x * 0.5, in_center.y - size.y * 0.5, size.x, size.y));
}

void GraphNode::_draw_slot_box(const Control *in_row) {
	const Ref<StyleBox> sb_slot = theme_cache.slot;
	const int width = get_size().width - theme_cache.panel->get_minimum_size().x;

	Rect2 rect = in_row->get_rect();
	rect.position.x = theme_cache.panel->get_margin(SIDE_LEFT);
	rect.size.width = width;
	rect.position.y -= sb_slot->get_margin(SIDE_TOP);
	rect.size.height += sb_slot->get_margin(SIDE_TOP) + sb_slot->get_margin(SIDE_BOTTOM);
	draw_style_box(sb_slot, rect);
}

void GraphNode::_draw_slot(int in_slot_index, const Control *in_row) {
	const Slot slot = _get_slot(in_slot_index);
	const int y = slot_y_cache[in_slot_index];
	const int edge = theme_cache.port_h_offset;

	if (slot.enable_left) {
		draw_port(in_slot_index, Point2i(edge, y), true, slot.color_left);
	}
	if (slot.enable_right) {
		draw_port(in_slot_index, Point2i(get_size().x - edge, y), false, slot.color_right);
	}
	if (in_slot_index == selected_slot) {
		_draw_port_selection(slot.custom_port_icon_left, Point2(edge, y));
		_draw_port_selection(slot.custom_port_icon_right, Point2(get_size().x - edge, y));
	}
	if (slot.draw_stylebox) {
		_draw_slot_box(in_row);
	}
}

void GraphNode::_draw_node() {
	const Ref<StyleBox> sb_titlebar = theme_cache.titlebar;
	Rect2 titlebar_rect(Point2(), titlebar_hbox->get_size() + sb_titlebar->get_minimum_size());
	titlebar_rect.size.width = get_size().width;
	const Rect2 body_rect(0, titlebar_rect.size.height, get_size().width, get_size().height - titlebar_rect.size.height);

	draw_style_box(selected ? theme_cache.panel_selected : theme_cache.panel, body_rect);
	draw_style_box(selected ? theme_cache.titlebar_selected : sb_titlebar, titlebar_rect);

	// Rows added since the last layout have no height to draw at yet.
	const LocalVector<Control *> rows = _get_rows();
	const int placed = MIN(int(rows.size()), int(slot_y_cache.size()));
	for (int i = 0; i < placed; i++) {
		_draw_slot(i, rows[i]);
	}

	if (resizable) {
		draw_texture(theme_cache.resizer, get_size() - theme_cache.resizer->get_size(), theme_cache.resizer_color);
	}
}

void GraphNode::_notification(int in_what) {
	switch (in_what) {
		case NOTIFICATION_ACCESSIBILITY_UPDATE: {
			_describe_to_accessibility();
		} break;
		case NOTIFICATION_FOCUS_EXIT: {
			selected_slot = -1;
			queue_redraw();
		} break;
		case NOTIFICATION_DRAW: {
			_draw_node();
		} break;
	}
}

void GraphNode::set_slot(int in_slot_index, bool in_enable_left, int in_type_left, const Color &in_color_left, bool in_enable_right, int in_type_right, const Color &in_color_right, const Ref<Texture2D> &in_custom_left, const Ref<Texture2D> &in_custom_right, bool in_draw_stylebox) {
	Slot slot;
	slot.enable_left = in_enable_left;
	slot.type_left = in_type_left;
	slot.color_left = in_color_left;
	slot.enable_right = in_enable_right;
	slot.type_right = in_type_right;
	slot.color_right = in_color_right;
	slot.custom_port_icon_left = in_custom_left;
	slot.custom_port_icon_right = in_custom_right;
	slot.draw_stylebox = in_draw_stylebox;
	_store_slot(in_slot_index, slot);
}

void GraphNode::clear_slot(int in_slot_index) {
	if (slot_table.has(in_slot_index)) {
		_store_slot(in_slot_index, Slot());
	}
}

void GraphNode::clear_all_slots() {
	LocalVector<int> indices;
	for (const KeyValue<int, Slot> &entry : slot_table) {
		indices.push_back(entry.key);
	}
	for (int index : indices) {
		clear_slot(index);
	}
}

bool GraphNode::is_slot_enabled_left(int in_slot_index) const {
	return _get_slot(in_slot_index).enable_left;
}

void GraphNode::set_slot_enabled_left(int in_slot_index, bool in_enable) {
	RETURN_IF_MSG(in_slot_index < 0, vformat("Cannot set enable_left for the slot with index (%d) lesser than zero.", in_slot_index));
	_change_slot(in_slot_index, &Slot::enable_left, in_enable);
}

void GraphNode::set_slot_type_left(int in_slot_index, int in_type_arg) {
	RETURN_IF_MSG(!slot_table.has(in_slot_index), vformat("Cannot set type_left for the slot with index '%d' because it hasn't been enabled.", in_slot_index));
	_change_slot(in_slot_index, &Slot::type_left, in_type_arg);
}

int GraphNode::get_slot_type_left(int in_slot_index) const {
	return _get_slot(in_slot_index).type_left;
}

void GraphNode::set_slot_color_left(int in_slot_index, const Color &in_color) {
	RETURN_IF_MSG(!slot_table.has(in_slot_index), vformat("Cannot set color_left for the slot with index '%d' because it hasn't been enabled.", in_slot_index));
	_change_slot(in_slot_index, &Slot::color_left, in_color);
}

Color GraphNode::get_slot_color_left(int in_slot_index) const {
	return _get_slot(in_slot_index).color_left;
}

void GraphNode::set_slot_custom_icon_left(int in_slot_index, const Ref<Texture2D> &in_custom_icon) {
	RETURN_IF_MSG(!slot_table.has(in_slot_index), vformat("Cannot set custom_port_icon_left for the slot with index '%d' because it hasn't been enabled.", in_slot_index));
	_change_slot(in_slot_index, &Slot::custom_port_icon_left, in_custom_icon);
}

Ref<Texture2D> GraphNode::get_slot_custom_icon_left(int in_slot_index) const {
	return _get_slot(in_slot_index).custom_port_icon_left;
}

void GraphNode::set_slot_metadata_left(int in_slot_index, const Variant &in_value) {
	RETURN_IF_MSG(!slot_table.has(in_slot_index), vformat("Cannot set left metadata for the slot with index '%d' because it hasn't been enabled.", in_slot_index));
	slot_table[in_slot_index].metadata_left = in_value;
}

Variant GraphNode::get_slot_metadata_left(int in_slot_index) const {
	return _get_slot(in_slot_index).metadata_left;
}

bool GraphNode::is_slot_enabled_right(int in_slot_index) const {
	return _get_slot(in_slot_index).enable_right;
}

void GraphNode::set_slot_enabled_right(int in_slot_index, bool in_enable) {
	RETURN_IF_MSG(in_slot_index < 0, vformat("Cannot set enable_right for the slot with index (%d) lesser than zero.", in_slot_index));
	_change_slot(in_slot_index, &Slot::enable_right, in_enable);
}

void GraphNode::set_slot_type_right(int in_slot_index, int in_type_arg) {
	RETURN_IF_MSG(!slot_table.has(in_slot_index), vformat("Cannot set type_right for the slot with index '%d' because it hasn't been enabled.", in_slot_index));
	_change_slot(in_slot_index, &Slot::type_right, in_type_arg);
}

int GraphNode::get_slot_type_right(int in_slot_index) const {
	return _get_slot(in_slot_index).type_right;
}

void GraphNode::set_slot_color_right(int in_slot_index, const Color &in_color) {
	RETURN_IF_MSG(!slot_table.has(in_slot_index), vformat("Cannot set color_right for the slot with index '%d' because it hasn't been enabled.", in_slot_index));
	_change_slot(in_slot_index, &Slot::color_right, in_color);
}

Color GraphNode::get_slot_color_right(int in_slot_index) const {
	return _get_slot(in_slot_index).color_right;
}

void GraphNode::set_slot_custom_icon_right(int in_slot_index, const Ref<Texture2D> &in_custom_icon) {
	RETURN_IF_MSG(!slot_table.has(in_slot_index), vformat("Cannot set custom_port_icon_right for the slot with index '%d' because it hasn't been enabled.", in_slot_index));
	_change_slot(in_slot_index, &Slot::custom_port_icon_right, in_custom_icon);
}

Ref<Texture2D> GraphNode::get_slot_custom_icon_right(int in_slot_index) const {
	return _get_slot(in_slot_index).custom_port_icon_right;
}

void GraphNode::set_slot_metadata_right(int in_slot_index, const Variant &in_value) {
	RETURN_IF_MSG(!slot_table.has(in_slot_index), vformat("Cannot set right metadata for the slot with index '%d' because it hasn't been enabled.", in_slot_index));
	slot_table[in_slot_index].metadata_right = in_value;
}

Variant GraphNode::get_slot_metadata_right(int in_slot_index) const {
	return _get_slot(in_slot_index).metadata_right;
}

bool GraphNode::is_slot_draw_stylebox(int in_slot_index) const {
	return _get_slot(in_slot_index).draw_stylebox;
}

void GraphNode::set_slot_draw_stylebox(int in_slot_index, bool in_enable) {
	RETURN_IF_MSG(in_slot_index < 0, vformat("Cannot set draw_stylebox for the slot with p_index (%d) lesser than zero.", in_slot_index));
	if (_get_slot(in_slot_index).draw_stylebox == in_enable) {
		return;
	}
	_change_slot(in_slot_index, &Slot::draw_stylebox, in_enable);
	queue_sort();
	update_minimum_size();
}

void GraphNode::set_ignore_invalid_connection_type(bool in_ignore) {
	ignore_invalid_connection_type = in_ignore;
}

bool GraphNode::is_ignoring_valid_connection_type() const {
	return ignore_invalid_connection_type;
}

Size2 GraphNode::_get_minimum_size(bool in_use_desired_sizes) const {
	const Ref<StyleBox> sb_panel = theme_cache.panel;
	Size2 minsize = (in_use_desired_sizes ? titlebar_hbox->get_bound_desired_size() : titlebar_hbox->get_minimum_size()) + theme_cache.titlebar->get_minimum_size();

	const LocalVector<Control *> rows = _get_rows();
	for (uint32_t i = 0; i < rows.size(); i++) {
		const Control *row = rows[i];
		Size2 size = in_use_desired_sizes ? row->get_bound_desired_size() : row->get_bound_minimum_size();
		const Size2 max_size = row->get_custom_maximum_size();
		if (max_size.width >= 0 && row->get_h_size_flags().has_flag(SIZE_MAXIMIZE)) {
			size.width = max_size.width;
		}
		if (max_size.height >= 0 && row->get_v_size_flags().has_flag(SIZE_MAXIMIZE)) {
			size.height = max_size.height;
		}
		if (_get_slot(i).draw_stylebox) {
			size += theme_cache.slot->get_minimum_size();
		}

		minsize.width = MAX(minsize.width, size.width + sb_panel->get_minimum_size().width);
		minsize.height += size.height + (i > 0 ? theme_cache.separation : 0);
	}

	minsize.height += sb_panel->get_minimum_size().height;
	return minsize;
}

Size2 GraphNode::get_minimum_size() const {
	return _get_minimum_size(false);
}

Size2 GraphNode::get_desired_size() const {
	return _get_minimum_size(true);
}

void GraphNode::_port_pos_update() {
	const int edge = theme_cache.port_h_offset;
	int stacked_top = titlebar_hbox->get_size().height + theme_cache.titlebar->get_minimum_size().height + theme_cache.panel->get_margin(SIDE_TOP);

	left_port_cache.clear();
	right_port_cache.clear();

	const LocalVector<Control *> rows = _get_rows();
	for (uint32_t i = 0; i < rows.size(); i++) {
		const Slot slot = _get_slot(i);
		// Before the first layout the rows have no position yet, so they are stacked by hand.
		const real_t top = slot_y_cache.is_empty() ? real_t(stacked_top) : rows[i]->get_position().y;
		const int y = top + rows[i]->get_size().height * 0.5;

		if (slot.enable_left) {
			left_port_cache.push_back({ Point2i(edge, y), int(i), slot.type_left, slot.color_left });
		}
		if (slot.enable_right) {
			right_port_cache.push_back({ Point2i(get_size().width - edge, y), int(i), slot.type_right, slot.color_right });
		}
		stacked_top += rows[i]->get_size().height + theme_cache.separation;
	}

	slot_count = rows.size();
	if (selected_slot >= slot_count) {
		selected_slot = -1;
	}
	port_pos_dirty = false;
}

void GraphNode::_ensure_ports() {
	if (port_pos_dirty) {
		_port_pos_update();
	}
}

int GraphNode::get_input_port_count() {
	_ensure_ports();
	return left_port_cache.size();
}

int GraphNode::get_output_port_count() {
	_ensure_ports();
	return right_port_cache.size();
}

Vector2 GraphNode::get_input_port_position(int in_port_idx) {
	_ensure_ports();
	RETURN_VALUE_IF_BAD_INDEX(in_port_idx, left_port_cache.size(), Vector2());
	return left_port_cache[in_port_idx].pos;
}

int GraphNode::get_input_port_type(int in_port_idx) {
	_ensure_ports();
	RETURN_VALUE_IF_BAD_INDEX(in_port_idx, left_port_cache.size(), 0);
	return left_port_cache[in_port_idx].type;
}

Color GraphNode::get_input_port_color(int in_port_idx) {
	_ensure_ports();
	RETURN_VALUE_IF_BAD_INDEX(in_port_idx, left_port_cache.size(), Color());
	return left_port_cache[in_port_idx].color;
}

int GraphNode::get_input_port_slot(int in_port_idx) {
	_ensure_ports();
	RETURN_VALUE_IF_BAD_INDEX(in_port_idx, left_port_cache.size(), -1);
	return left_port_cache[in_port_idx].slot_index;
}

Vector2 GraphNode::get_output_port_position(int in_port_idx) {
	_ensure_ports();
	RETURN_VALUE_IF_BAD_INDEX(in_port_idx, right_port_cache.size(), Vector2());
	return right_port_cache[in_port_idx].pos;
}

int GraphNode::get_output_port_type(int in_port_idx) {
	_ensure_ports();
	RETURN_VALUE_IF_BAD_INDEX(in_port_idx, right_port_cache.size(), 0);
	return right_port_cache[in_port_idx].type;
}

Color GraphNode::get_output_port_color(int in_port_idx) {
	_ensure_ports();
	RETURN_VALUE_IF_BAD_INDEX(in_port_idx, right_port_cache.size(), Color());
	return right_port_cache[in_port_idx].color;
}

int GraphNode::get_output_port_slot(int in_port_idx) {
	_ensure_ports();
	RETURN_VALUE_IF_BAD_INDEX(in_port_idx, right_port_cache.size(), -1);
	return right_port_cache[in_port_idx].slot_index;
}

String GraphNode::get_accessibility_container_name(const Entity *in_node_arg) const {
	const LocalVector<Control *> rows = _get_rows();
	for (uint32_t i = 0; i < rows.size(); i++) {
		if (rows[i] != in_node_arg) {
			continue;
		}
		String name = get_accessibility_name();
		if (name.is_empty()) {
			name = get_name();
		}
		return vformat(ETR(", in slot %d of graph node %s (%s)"), i + 1, name, get_title());
	}
	return String();
}

void GraphNode::set_title(const String &in_title) {
	if (title == in_title) {
		return;
	}
	title = in_title;
	title_label->set_text(title);
	queue_accessibility_update();
	update_minimum_size();
}

String GraphNode::get_title() const {
	return title;
}

HBoxContainer *GraphNode::get_titlebar_hbox() {
	return titlebar_hbox;
}

Control::CursorShape GraphNode::get_cursor_shape(const Point2 &in_pos_arg) const {
	if (resizable) {
		const Point2 corner = get_size() - theme_cache.resizer->get_size();
		if (resizing || (in_pos_arg.x > corner.x && in_pos_arg.y > corner.y)) {
			return CURSOR_FDIAGSIZE;
		}
	}
	return Control::get_cursor_shape(in_pos_arg);
}

Vector<int> GraphNode::get_allowed_size_flags_horizontal() const {
	return { SIZE_FILL, SIZE_SHRINK_BEGIN, SIZE_SHRINK_CENTER, SIZE_SHRINK_END, SIZE_MAXIMIZE };
}

Vector<int> GraphNode::get_allowed_size_flags_vertical() const {
	return { SIZE_FILL, SIZE_EXPAND, SIZE_SHRINK_BEGIN, SIZE_SHRINK_CENTER, SIZE_SHRINK_END, SIZE_MAXIMIZE };
}

void GraphNode::set_slots_focus_mode(Control::FocusMode in_focus_mode) {
	if (slots_focus_mode == in_focus_mode) {
		return;
	}
	RETURN_IF(in_focus_mode < FOCUS_CLICK || in_focus_mode > FOCUS_ACCESSIBILITY);

	slots_focus_mode = in_focus_mode;
	if (slots_focus_mode == FOCUS_CLICK && selected_slot > -1) {
		selected_slot = -1;
		queue_redraw();
	}
}

Control::FocusMode GraphNode::get_slots_focus_mode() const {
	return slots_focus_mode;
}

void GraphNode::register_members() {
	ClassRegistry::bind_method(D_METHOD("set_title", "title"), &GraphNode::set_title);
	ClassRegistry::bind_method(D_METHOD("get_title"), &GraphNode::get_title);

	ClassRegistry::bind_method(D_METHOD("get_titlebar_hbox"), &GraphNode::get_titlebar_hbox);

	ClassRegistry::bind_method(D_METHOD("set_slot", "slot_index", "enable_left_port", "type_left", "color_left", "enable_right_port", "type_right", "color_right", "custom_icon_left", "custom_icon_right", "draw_stylebox"), &GraphNode::set_slot, DEFVAL(Ref<Texture2D>()), DEFVAL(Ref<Texture2D>()), DEFVAL(true));
	ClassRegistry::bind_method(D_METHOD("clear_slot", "slot_index"), &GraphNode::clear_slot);
	ClassRegistry::bind_method(D_METHOD("clear_all_slots"), &GraphNode::clear_all_slots);

	ClassRegistry::bind_method(D_METHOD("is_slot_enabled_left", "slot_index"), &GraphNode::is_slot_enabled_left);
	ClassRegistry::bind_method(D_METHOD("set_slot_enabled_left", "slot_index", "enable"), &GraphNode::set_slot_enabled_left);

	ClassRegistry::bind_method(D_METHOD("set_slot_type_left", "slot_index", "type"), &GraphNode::set_slot_type_left);
	ClassRegistry::bind_method(D_METHOD("get_slot_type_left", "slot_index"), &GraphNode::get_slot_type_left);

	ClassRegistry::bind_method(D_METHOD("set_slot_color_left", "slot_index", "color"), &GraphNode::set_slot_color_left);
	ClassRegistry::bind_method(D_METHOD("get_slot_color_left", "slot_index"), &GraphNode::get_slot_color_left);

	ClassRegistry::bind_method(D_METHOD("set_slot_custom_icon_left", "slot_index", "custom_icon"), &GraphNode::set_slot_custom_icon_left);
	ClassRegistry::bind_method(D_METHOD("get_slot_custom_icon_left", "slot_index"), &GraphNode::get_slot_custom_icon_left);

	ClassRegistry::bind_method(D_METHOD("set_slot_metadata_left", "slot_index", "value"), &GraphNode::set_slot_metadata_left);
	ClassRegistry::bind_method(D_METHOD("get_slot_metadata_left", "slot_index"), &GraphNode::get_slot_metadata_left);

	ClassRegistry::bind_method(D_METHOD("is_slot_enabled_right", "slot_index"), &GraphNode::is_slot_enabled_right);
	ClassRegistry::bind_method(D_METHOD("set_slot_enabled_right", "slot_index", "enable"), &GraphNode::set_slot_enabled_right);

	ClassRegistry::bind_method(D_METHOD("set_slot_type_right", "slot_index", "type"), &GraphNode::set_slot_type_right);
	ClassRegistry::bind_method(D_METHOD("get_slot_type_right", "slot_index"), &GraphNode::get_slot_type_right);

	ClassRegistry::bind_method(D_METHOD("set_slot_color_right", "slot_index", "color"), &GraphNode::set_slot_color_right);
	ClassRegistry::bind_method(D_METHOD("get_slot_color_right", "slot_index"), &GraphNode::get_slot_color_right);

	ClassRegistry::bind_method(D_METHOD("set_slot_custom_icon_right", "slot_index", "custom_icon"), &GraphNode::set_slot_custom_icon_right);
	ClassRegistry::bind_method(D_METHOD("get_slot_custom_icon_right", "slot_index"), &GraphNode::get_slot_custom_icon_right);

	ClassRegistry::bind_method(D_METHOD("set_slot_metadata_right", "slot_index", "value"), &GraphNode::set_slot_metadata_right);
	ClassRegistry::bind_method(D_METHOD("get_slot_metadata_right", "slot_index"), &GraphNode::get_slot_metadata_right);

	ClassRegistry::bind_method(D_METHOD("is_slot_draw_stylebox", "slot_index"), &GraphNode::is_slot_draw_stylebox);
	ClassRegistry::bind_method(D_METHOD("set_slot_draw_stylebox", "slot_index", "enable"), &GraphNode::set_slot_draw_stylebox);

	ClassRegistry::bind_method(D_METHOD("set_ignore_invalid_connection_type", "ignore"), &GraphNode::set_ignore_invalid_connection_type);
	ClassRegistry::bind_method(D_METHOD("is_ignoring_valid_connection_type"), &GraphNode::is_ignoring_valid_connection_type);

	ClassRegistry::bind_method(D_METHOD("set_slots_focus_mode", "focus_mode"), &GraphNode::set_slots_focus_mode);
	ClassRegistry::bind_method(D_METHOD("get_slots_focus_mode"), &GraphNode::get_slots_focus_mode);

	ClassRegistry::bind_method(D_METHOD("get_input_port_count"), &GraphNode::get_input_port_count);
	ClassRegistry::bind_method(D_METHOD("get_input_port_position", "port_idx"), &GraphNode::get_input_port_position);
	ClassRegistry::bind_method(D_METHOD("get_input_port_type", "port_idx"), &GraphNode::get_input_port_type);
	ClassRegistry::bind_method(D_METHOD("get_input_port_color", "port_idx"), &GraphNode::get_input_port_color);
	ClassRegistry::bind_method(D_METHOD("get_input_port_slot", "port_idx"), &GraphNode::get_input_port_slot);

	ClassRegistry::bind_method(D_METHOD("get_output_port_count"), &GraphNode::get_output_port_count);
	ClassRegistry::bind_method(D_METHOD("get_output_port_position", "port_idx"), &GraphNode::get_output_port_position);
	ClassRegistry::bind_method(D_METHOD("get_output_port_type", "port_idx"), &GraphNode::get_output_port_type);
	ClassRegistry::bind_method(D_METHOD("get_output_port_color", "port_idx"), &GraphNode::get_output_port_color);
	ClassRegistry::bind_method(D_METHOD("get_output_port_slot", "port_idx"), &GraphNode::get_output_port_slot);

	ORBLIT_VIRTUAL_BIND(_draw_port, "slot_index", "position", "left", "color")

	ADD_PROPERTY(PropertyInfo(Variant::STRING, "title"), "set_title", "get_title");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "ignore_invalid_connection_type"), "set_ignore_invalid_connection_type", "is_ignoring_valid_connection_type");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "slots_focus_mode", PROPERTY_HINT_ENUM, "Click:1,All:2,Accessibility:3"), "set_slots_focus_mode", "get_slots_focus_mode");

	ADD_SIGNAL(MethodInfo("slot_updated", PropertyInfo(Variant::INT, "slot_index")));
	ADD_SIGNAL(MethodInfo("slot_sizes_changed"));

	BIND_THEME_ITEM(Theme::DATA_TYPE_STYLEBOX, GraphNode, panel);
	BIND_THEME_ITEM(Theme::DATA_TYPE_STYLEBOX, GraphNode, panel_selected);
	BIND_THEME_ITEM(Theme::DATA_TYPE_STYLEBOX, GraphNode, panel_focus);
	BIND_THEME_ITEM(Theme::DATA_TYPE_STYLEBOX, GraphNode, titlebar);
	BIND_THEME_ITEM(Theme::DATA_TYPE_STYLEBOX, GraphNode, titlebar_selected);
	BIND_THEME_ITEM(Theme::DATA_TYPE_STYLEBOX, GraphNode, slot);
	BIND_THEME_ITEM(Theme::DATA_TYPE_STYLEBOX, GraphNode, slot_selected);

	BIND_THEME_ITEM(Theme::DATA_TYPE_CONSTANT, GraphNode, separation);
	BIND_THEME_ITEM(Theme::DATA_TYPE_CONSTANT, GraphNode, port_h_offset);

	BIND_THEME_ITEM(Theme::DATA_TYPE_ICON, GraphNode, port);
	BIND_THEME_ITEM(Theme::DATA_TYPE_ICON, GraphNode, resizer);
	BIND_THEME_ITEM(Theme::DATA_TYPE_COLOR, GraphNode, resizer_color);
}

GraphNode::GraphNode() {
	titlebar_hbox = heap_new(HBoxContainer);
	titlebar_hbox->set_h_size_flags(SIZE_EXPAND_FILL);
	titlebar_hbox->set_use_parent_material(true);
	add_child(titlebar_hbox, false, INTERNAL_MODE_FRONT);

	title_label = heap_new(Label);
	title_label->set_theme_type_variation("GraphNodeTitleLabel");
	title_label->set_h_size_flags(SIZE_EXPAND_FILL);
	title_label->set_use_parent_material(true);
	titlebar_hbox->add_child(title_label);

	set_mouse_filter(MOUSE_FILTER_STOP);
	set_focus_mode(FOCUS_ACCESSIBILITY);
}
