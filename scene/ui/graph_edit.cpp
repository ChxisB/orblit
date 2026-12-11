/**************************************************************************/
/*  graph_edit.cpp                                                        */

#include "graph_edit.h"

#include "core/config/engine.h"
#include "core/input/input.h"
#include "core/math/geometry_planar.h"
#include "core/math/math_funcs.h"
#include "core/object/callable_mp.h"
#include "core/object/class_registry.h"
#include "core/os/keyboard.h"
#include "scene/planar/line_planar.h"
#include "scene/resources/material.h"
#include "scene/resources/style_box_flat.h"
#include "scene/theme/theme_db.h"
#include "scene/ui/box_container.h"
#include "scene/ui/button.h"
#include "scene/ui/graph_edit_arranger.h"
#include "scene/ui/label.h"
#include "scene/ui/panel_container.h"
#include "scene/ui/scroll_bar.h"
#include "scene/ui/spin_box.h"
#include "scene/ui/view_panner.h"

constexpr int MINIMAP_OFFSET = 12;
constexpr int MINIMAP_PADDING = 5;
constexpr int MIN_DRAG_DISTANCE_FOR_VALID_CONNECTION = 20;
constexpr int MAX_CONNECTION_LINE_CURVE_TESSELATION_STAGES = 5;
constexpr int GRID_MINOR_STEPS_PER_MAJOR_LINE = 10;
constexpr int GRID_MINOR_STEPS_PER_MAJOR_DOT = 5;
constexpr int GRID_MIN_SNAPPING_DISTANCE = 2;
constexpr int GRID_MAX_SNAPPING_DISTANCE = 100;
// Scroll limits before the first resize gives the bars real ones.
constexpr int INITIAL_SCROLL_LIMIT = 10000;

// A gradient running from one end of a connection line to the other.
static Ref<Gradient> make_line_gradient(const Color &in_from, const Color &in_to) {
	Ref<Gradient> gradient = heap_new(Gradient);
	gradient->set_color(0, in_from);
	gradient->set_color(1, in_to);
	return gradient;
}

// FLT_MAX when the line has no segment.
static real_t get_distance_to_line(const Vector<Vector2> &in_line, const Vector2 &in_point) {
	real_t nearest = FLT_MAX;
	for (int i = 1; i < in_line.size(); i++) {
		nearest = MIN(nearest, Geometry2D::get_distance_to_segment(in_point, in_line[i - 1], in_line[i]));
	}
	return nearest;
}

static bool is_line_crossing_rect(const Vector<Vector2> &in_line, const Rect2 &in_rect) {
	for (int i = 1; i < in_line.size(); i++) {
		if (Geometry2D::segment_intersects_rect(in_line[i - 1], in_line[i], in_rect)) {
			return true;
		}
	}
	return false;
}

// Anchors and offsets are given in Side order: left, top, right, bottom.
static void pin_sides(Control *in_control, const Vector4 &in_anchors, const Vector4 &in_offsets) {
	for (int side = 0; side < 4; side++) {
		in_control->set_anchor_and_offset(Side(side), in_anchors[side], in_offsets[side]);
	}
}

bool GraphEdit::Connection::starts_at(const StringName &in_node, int in_port) const {
	return from_node == in_node && from_port == in_port;
}

bool GraphEdit::Connection::ends_at(const StringName &in_node, int in_port) const {
	return to_node == in_node && to_port == in_port;
}

bool GraphEdit::Connection::joins(const StringName &in_from, int in_from_port, const StringName &in_to, int in_to_port) const {
	return starts_at(in_from, in_from_port) && ends_at(in_to, in_to_port);
}

bool GraphEditFilter::has_point(const Point2 &in_point) const {
	return ge->_filter_input(in_point);
}

GraphEditFilter::GraphEditFilter(GraphEdit *in_edit) {
	ge = in_edit;
}

Control::CursorShape GraphEditMinimap::get_cursor_shape(const Point2 &in_pos_arg) const {
	if (is_resizing || (in_pos_arg.x < theme_cache.resizer->get_width() && in_pos_arg.y < theme_cache.resizer->get_height())) {
		return CURSOR_FDIAGSIZE;
	}

	return Control::get_cursor_shape(in_pos_arg);
}

void GraphEditMinimap::update_minimap() {
	const Vector2 graph_offset = _get_graph_offset();
	const Vector2 graph_size = _get_graph_size();

	camera_position = ge->get_scroll_offset() - graph_offset;
	camera_size = ge->get_size();

	// Widen the graph on one axis until it has the shape of the minimap.
	const Vector2 render_size = _get_render_size();
	const float target_ratio = render_size.width / render_size.height;
	graph_proportions = graph_size;
	if (graph_size.width / graph_size.height > target_ratio) {
		graph_proportions.height = graph_size.width / target_ratio;
	} else {
		graph_proportions.width = graph_size.height * target_ratio;
	}
	graph_padding = (graph_proportions - graph_size).abs() / 2;

	// The padded graph sits in the middle of the minimap.
	minimap_offset = minimap_padding + _convert_from_graph_position(graph_padding);
}

Rect2 GraphEditMinimap::get_camera_rect() {
	const Vector2 center = _convert_from_graph_position(camera_position + camera_size / 2) + minimap_offset;
	const Vector2 extent = _convert_from_graph_position(camera_size);
	return Rect2(center - extent / 2, extent);
}

Vector2 GraphEditMinimap::_get_render_size() {
	if (!is_inside_stage()) {
		return Vector2(0, 0);
	}

	return get_size() - 2 * minimap_padding;
}

Vector2 GraphEditMinimap::_get_graph_offset() {
	return ge->min_scroll_offset;
}

Vector2 GraphEditMinimap::_get_graph_size() {
	Vector2 graph_size = ge->max_scroll_offset - ge->min_scroll_offset;

	// Both sides are used as divisors.
	graph_size.width = graph_size.width == 0 ? 1 : graph_size.width;
	graph_size.height = graph_size.height == 0 ? 1 : graph_size.height;
	return graph_size;
}

Vector2 GraphEditMinimap::_convert_from_graph_position(const Vector2 &in_position) {
	return in_position * _get_render_size() / graph_proportions;
}

Vector2 GraphEditMinimap::_convert_to_graph_position(const Vector2 &in_position) {
	return in_position * graph_proportions / _get_render_size();
}

void GraphEditMinimap::gui_input(const Ref<InputEvent> &in_ev) {
	RETURN_IF(in_ev.is_null());

	if (!ge->is_minimap_enabled()) {
		return;
	}

	Ref<InputEventMouseButton> button = in_ev;
	if (button.is_valid() && button->get_button_index() == MouseButton::LEFT) {
		if (button->is_pressed()) {
			_press(button->get_position());
		} else {
			is_pressing = false;
			is_resizing = false;
		}
		accept_event();
		return;
	}

	Ref<InputEventMouseMotion> motion = in_ev;
	if (motion.is_valid() && is_pressing) {
		if (is_resizing) {
			_resize_by(motion->get_relative());
		} else {
			_scroll_to(motion->get_position());
		}
		accept_event();
	}
}

void GraphEditMinimap::_press(const Point2 &in_position) {
	is_pressing = true;
	if (Rect2(Point2(), theme_cache.resizer->get_size()).has_point(in_position)) {
		is_resizing = true;
	} else {
		_scroll_to(in_position);
	}
}

void GraphEditMinimap::_scroll_to(const Point2 &in_position) {
	_adjust_graph_scroll(_convert_to_graph_position(in_position - minimap_padding) - graph_padding);
}

void GraphEditMinimap::_resize_by(const Vector2 &in_relative) {
	// The handle is the top left corner, so dragging up or left grows the minimap.
	// It never gets wider than the graph.
	ge->set_minimap_size((get_size() - in_relative).min(ge->get_size() - 2.0 * minimap_padding));
	queue_redraw();
}

void GraphEditMinimap::_adjust_graph_scroll(const Vector2 &in_offset_arg) {
	Vector2 graph_offset = _get_graph_offset();
	ge->set_scroll_offset(in_offset_arg + graph_offset - camera_size / 2);
}

void GraphEditMinimap::register_members() {
	BIND_THEME_ITEM(Theme::DATA_TYPE_STYLEBOX, GraphEditMinimap, panel);
	BIND_THEME_ITEM_CUSTOM(Theme::DATA_TYPE_STYLEBOX, GraphEditMinimap, node_style, "node");
	BIND_THEME_ITEM_CUSTOM(Theme::DATA_TYPE_STYLEBOX, GraphEditMinimap, camera_style, "camera");
	BIND_THEME_ITEM(Theme::DATA_TYPE_ICON, GraphEditMinimap, resizer);
	BIND_THEME_ITEM(Theme::DATA_TYPE_COLOR, GraphEditMinimap, resizer_color);
}

GraphEditMinimap::GraphEditMinimap(GraphEdit *in_edit) {
	ge = in_edit;

	minimap_padding = Vector2(MINIMAP_PADDING, MINIMAP_PADDING);
	minimap_offset = minimap_padding + _convert_from_graph_position(graph_padding);
}

Ref<Shader> GraphEdit::default_connections_shader;

void GraphEdit::init_shaders() {
	default_connections_shader.instantiate();
	default_connections_shader->set_code(R"(
// Connection lines shader.
shader_type canvas_item;
render_mode blend_mix;

uniform vec4 rim_color : source_color;
uniform int from_type;
uniform int to_type;
uniform float line_width;

void fragment(){
	float fake_aa_width = 1.5/line_width;
	float rim_width = 1.5/line_width;

	float dist = abs(UV.y - 0.5);
	float alpha = smoothstep(0.5, 0.5-fake_aa_width, dist);
	vec4 final_color = mix(rim_color, COLOR, smoothstep(0.5-rim_width, 0.5-fake_aa_width-rim_width, dist));
	COLOR = vec4(final_color.rgb, final_color.a*alpha);
}
)");
}

void GraphEdit::finish_shaders() {
	default_connections_shader.unref();
}

Control::CursorShape GraphEdit::get_cursor_shape(const Point2 &in_pos_arg) const {
	if (moving_selection) {
		return CURSOR_MOVE;
	}

	return Control::get_cursor_shape(in_pos_arg);
}

/* Connections. */

Error GraphEdit::connect_node(const StringName &in_from, int in_from_port, const StringName &in_to, int in_to_port, bool in_keep_alive) {
	RETURN_VALUE_IF_NULL_MSG(connections_layer, FAILED, "connections_layer is missing.");

	if (is_node_connected(in_from, in_from_port, in_to, in_to_port)) {
		return OK;
	}
	Ref<Connection> conn;
	conn.instantiate();
	conn->from_node = in_from;
	conn->from_port = in_from_port;
	conn->to_node = in_to;
	conn->to_port = in_to_port;
	conn->keep_alive = in_keep_alive;
	connections.push_back(conn);
	connection_map[in_from].push_back(conn);
	connection_map[in_to].push_back(conn);

	conn->_cache.line = _add_connection_line(**conn);
	_queue_graph_redraw();
	return OK;
}

Line2D *GraphEdit::_add_connection_line(const Connection &in_connection) {
	Ref<ShaderMaterial> shader_material;
	shader_material.instantiate();
	shader_material->set_shader(connections_shader);

	// The first draw replaces the types and the rim color with the real ones.
	Ref<StyleBoxFlat> panel = theme_cache.panel;
	shader_material->set_shader_parameter("line_width", _get_shader_line_width());
	shader_material->set_shader_parameter("from_type", in_connection.from_port);
	shader_material->set_shader_parameter("to_type", in_connection.to_port);
	shader_material->set_shader_parameter("rim_color", panel.is_valid() ? panel->get_bg_color() : Color(0.0, 0.0, 0.0, 0.0));

	Line2D *line = heap_new(Line2D);
	line->set_texture_mode(Line2D::LineTextureMode::LINE_TEXTURE_STRETCH);
	line->set_material(shader_material);
	connections_layer->add_child(line);
	return line;
}

void GraphEdit::_forget_connection(const Ref<Connection> &in_connection) {
	connection_map[in_connection->from_node].erase(in_connection);
	connection_map[in_connection->to_node].erase(in_connection);
	in_connection->_cache.line->queue_destroy();
	connections.erase(in_connection);
}

bool GraphEdit::is_node_connected(const StringName &in_from, int in_from_port, const StringName &in_to, int in_to_port) {
	for (const Ref<Connection> &conn : connection_map[in_from]) {
		if (conn->joins(in_from, in_from_port, in_to, in_to_port)) {
			return true;
		}
	}
	return false;
}

void GraphEdit::disconnect_node(const StringName &in_from, int in_from_port, const StringName &in_to, int in_to_port) {
	RETURN_IF_NULL_MSG(connections_layer, "connections_layer is missing.");

	Ref<Connection> found;
	for (const Ref<Connection> &conn : connections) {
		if (conn->joins(in_from, in_from_port, in_to, in_to_port)) {
			found = conn;
			break;
		}
	}
	if (found.is_valid()) {
		_forget_connection(found);
		_queue_graph_redraw();
	}
}

const Vector<Ref<GraphEdit::Connection>> &GraphEdit::get_connections() const {
	return connections;
}

int GraphEdit::get_connection_count(const StringName &in_node_arg, int in_port_arg) {
	int count = 0;
	for (const Ref<Connection> &conn : connections) {
		if (conn->starts_at(in_node_arg, in_port_arg) || conn->ends_at(in_node_arg, in_port_arg)) {
			count++;
		}
	}
	return count;
}

GraphNode *GraphEdit::get_input_connection_target(const StringName &in_node_arg, int in_port_arg) {
	for (const Ref<Connection> &conn : connections) {
		if (!conn->ends_at(in_node_arg, in_port_arg)) {
			continue;
		}
		GraphNode *source = Object::cast_to<GraphNode>(get_entity(EntityPath(conn->from_node)));
		if (source) {
			return source;
		}
	}
	return nullptr;
}

GraphNode *GraphEdit::get_output_connection_target(const StringName &in_node_arg, int in_port_arg) {
	for (const Ref<Connection> &conn : connections) {
		if (!conn->starts_at(in_node_arg, in_port_arg)) {
			continue;
		}
		GraphNode *target = Object::cast_to<GraphNode>(get_entity(EntityPath(conn->to_node)));
		if (target) {
			return target;
		}
	}
	return nullptr;
}

String GraphEdit::get_connections_description(const StringName &in_node_arg, int in_port_arg) {
	String out;
	for (const Ref<Connection> &conn : connections) {
		if (conn->starts_at(in_node_arg, in_port_arg)) {
			_append_connection_text(out, conn->to_node, ETR("connection to %s (%s) port %d"), conn->to_port);
		} else if (conn->ends_at(in_node_arg, in_port_arg)) {
			_append_connection_text(out, conn->from_node, ETR("connection from %s (%s) port %d"), conn->from_port);
		}
	}
	return out;
}

void GraphEdit::_append_connection_text(String &io_text, const StringName &in_other, const String &in_format, int in_other_port) const {
	GraphNode *other = Object::cast_to<GraphNode>(get_entity(EntityPath(in_other)));
	if (!other) {
		return;
	}
	if (!io_text.is_empty()) {
		io_text += ", ";
	}
	String name = other->get_accessibility_name();
	if (name.is_empty()) {
		name = other->get_name();
	}
	io_text += vformat(in_format, name, other->get_title(), in_other_port);
}

/* Scrolling. */

void GraphEdit::set_scroll_offset(const Vector2 &in_offset_arg) {
	setting_scroll_offset = true;
	scroll_offset = in_offset_arg.clamp(min_scroll_offset, max_scroll_offset - get_size());
	_queue_scroll_offset_update();
	minimap->queue_redraw();
	queue_redraw();
	_update_scrollbars();
	_queue_top_connection_update();
	setting_scroll_offset = false;
}

Vector2 GraphEdit::get_scroll_offset() const {
	return scroll_offset;
}

void GraphEdit::_scrollbar_moved(double) {
	scroll_offset = Vector2(h_scrollbar->get_value(), v_scrollbar->get_value());
	_queue_scroll_offset_update();
	minimap->queue_redraw();
	queue_redraw();
	_queue_top_connection_update();
}

void GraphEdit::_queue_scroll_offset_update() {
	if (!awaiting_scroll_offset_update) {
		member_callable(this, &GraphEdit::_update_scroll_offset).call_deferred();
		awaiting_scroll_offset_update = true;
	}
}

void GraphEdit::_queue_top_connection_update() {
	member_callable(this, &GraphEdit::_update_top_connection_layer).call_deferred();
}

// Everything that shows the elements and the connections between them.
void GraphEdit::_queue_graph_redraw() {
	minimap->queue_redraw();
	queue_redraw();
	connections_layer->queue_redraw();
	_queue_top_connection_update();
}

void GraphEdit::_queue_selection_redraw() {
	top_layer->queue_redraw();
	minimap->queue_redraw();
}

GraphElement *GraphEdit::_get_element(int in_child) const {
	return Object::cast_to<GraphElement>(get_child(in_child));
}

void GraphEdit::_update_scroll_offset() {
	RETURN_IF_NULL_MSG(connections_layer, "connections_layer is missing.");

	set_block_minimum_size_adjust(true);

	for (int i = 0; i < get_child_count(); i++) {
		GraphElement *element = _get_element(i);
		if (!element) {
			continue;
		}
		element->set_position(element->get_position_offset() * zoom - scroll_offset);
		if (element->get_scale() != Vector2(zoom, zoom)) {
			element->set_scale(Vector2(zoom, zoom));
		}
	}

	connections_layer->set_position(-scroll_offset);
	set_block_minimum_size_adjust(false);
	awaiting_scroll_offset_update = false;

	// In Orblit, signals on value change are avoided by convention.
	if (!setting_scroll_offset) {
		emit_signal(CACHED_NAME("scroll_offset_changed"), get_scroll_offset());
	}
}

// The elements and the origin, with a whole view of room on every side.
Rect2 GraphEdit::_get_scrollable_rect() const {
	Rect2 used;
	for (int i = 0; i < get_child_count(); i++) {
		GraphElement *element = _get_element(i);
		if (element) {
			used = used.merge(Rect2(element->get_position_offset() * zoom, element->get_size() * zoom));
		}
	}
	used.position -= get_size();
	used.size += get_size() * 2.0;
	return used;
}

static void fit_scrollbar(ScrollBar *in_bar, const Vector2 &in_range, double in_page) {
	in_bar->set_min(in_range.x);
	in_bar->set_max(in_range.y);
	in_bar->set_page(in_page);
	in_bar->set_visible(in_bar->get_max() - in_bar->get_min() > in_bar->get_page());
}

void GraphEdit::_update_scrollbars() {
	if (updating) {
		return;
	}
	updating = true;

	h_scrollbar->set_value_no_signal(scroll_offset.x);
	v_scrollbar->set_value_no_signal(scroll_offset.y);

	set_block_minimum_size_adjust(true);

	const Rect2 reach = _get_scrollable_rect();
	min_scroll_offset = reach.position;
	max_scroll_offset = reach.position + reach.size;
	fit_scrollbar(h_scrollbar, Vector2(min_scroll_offset.x, max_scroll_offset.x), get_size().x);
	fit_scrollbar(v_scrollbar, Vector2(min_scroll_offset.y, max_scroll_offset.y), get_size().y);

	// Each bar stops short of the other one.
	const Size2 h_size = h_scrollbar->get_bound_minimum_size();
	const Size2 v_size = v_scrollbar->get_bound_minimum_size();
	h_scrollbar->set_anchor_and_offset(SIDE_RIGHT, ANCHOR_END, v_scrollbar->is_visible() ? -v_size.width : 0);
	v_scrollbar->set_anchor_and_offset(SIDE_BOTTOM, ANCHOR_END, h_scrollbar->is_visible() ? -h_size.height : 0);

	set_block_minimum_size_adjust(false);
	_queue_scroll_offset_update();

	updating = false;
}

/* Stacking order. */

void GraphEdit::_ensure_node_order_from(Entity *in_node_arg) {
	GraphElement *element = Object::cast_to<GraphElement>(in_node_arg);
	RETURN_IF_NULL(element);

	// A node only has to come in front of the other nodes.
	GraphFrame *frame = Object::cast_to<GraphFrame>(in_node_arg);
	if (!frame) {
		element->move_to_front();
		return;
	}
	_raise_frame_tree(frame);
}

// Frames stay behind the connection layer. A frame is raised first, then the frames inside it.
void GraphEdit::_raise_frame_tree(GraphFrame *in_root) {
	LocalVector<GraphFrame *> pending;
	pending.push_back(in_root);
	for (uint32_t next = 0; next < pending.size(); next++) {
		GraphFrame *frame = pending[next];
		frame->get_parent()->call_deferred("move_child", frame, background_nodes_separator_idx - 1);

		const HashSet<StringName> *attached = frame_attached_nodes.getptr(frame->get_name());
		if (!attached) {
			continue;
		}
		for (const StringName &name : *attached) {
			GraphFrame *inner = Object::cast_to<GraphFrame>(get_entity(EntityPath(name)));
			if (inner && inner != in_root) {
				pending.push_back(inner);
			}
		}
	}
}

void GraphEdit::_graph_element_selected(Entity *in_node_arg) {
	GraphElement *graph_element = Object::cast_to<GraphElement>(in_node_arg);
	RETURN_IF_NULL(graph_element);

	emit_signal(CACHED_NAME("node_selected"), graph_element);
}

void GraphEdit::_graph_element_deselected(Entity *in_node_arg) {
	GraphElement *graph_element = Object::cast_to<GraphElement>(in_node_arg);
	RETURN_IF_NULL(graph_element);

	emit_signal(CACHED_NAME("node_deselected"), graph_element);
}

void GraphEdit::_graph_element_visibility_changed(GraphElement *in_graph_element) {
	if (in_graph_element->is_selected() && !in_graph_element->is_visible()) {
		in_graph_element->set_selected(false);
	}
}

void GraphEdit::_graph_element_resize_request(const Vector2 &in_new_minsize, Entity *in_node_arg) {
	GraphElement *element = Object::cast_to<GraphElement>(in_node_arg);
	RETURN_IF_NULL(element);

	Vector2 new_size = in_new_minsize;
	if (snapping_enabled ^ Input::get_singleton()->is_key_pressed(Key::CTRL)) {
		new_size = new_size.snappedf(snapping_distance * snapping_distance_scale);
	}

	// A frame cannot be resized smaller than what it holds.
	GraphFrame *frame = Object::cast_to<GraphFrame>(element);
	if (frame && !frame->is_autoshrink_enabled()) {
		const Rect2 content = _compute_shrinked_frame_rect(frame);
		frame->set_size(new_size.max(content.position + content.size - frame->get_position_offset()));
	} else {
		element->set_size(new_size);
	}

	_update_parent_frame(element->get_name());
}

void GraphEdit::_update_parent_frame(const StringName &in_element) {
	GraphFrame *parent = get_element_frame(in_element);
	if (parent) {
		_update_graph_frame(parent);
	}
}

void GraphEdit::_graph_frame_autoshrink_changed(const Vector2 &in_new_minsize, GraphFrame *in_frame_arg) {
	RETURN_IF_NULL_MSG(connections_layer, "connections_layer is missing.");

	_update_graph_frame(in_frame_arg);
	_queue_graph_redraw();
}

void GraphEdit::_graph_element_moved(Entity *in_node_arg) {
	GraphElement *element = Object::cast_to<GraphElement>(in_node_arg);
	RETURN_IF_NULL(element);
	RETURN_IF_NULL_MSG(connections_layer, "connections_layer is missing.");

	_queue_graph_redraw();
}

// The next draw rebuilds the lines of these connections.
void GraphEdit::_mark_connections_dirty(const StringName &in_node) {
	for (const Ref<Connection> &conn : connection_map[in_node]) {
		conn->_cache.dirty = true;
	}
}

void GraphEdit::_graph_node_slot_updated(int in_index, Entity *in_node_arg) {
	RETURN_IF_NULL_MSG(connections_layer, "connections_layer is missing.");
	GraphNode *graph_node = Object::cast_to<GraphNode>(in_node_arg);
	RETURN_IF_NULL(graph_node);

	_mark_connections_dirty(graph_node->get_name());
	_queue_graph_redraw();
}

void GraphEdit::_graph_node_rect_changed(GraphNode *in_node_arg) {
	RETURN_IF_NULL_MSG(connections_layer, "connections_layer is missing.");

	// Panning moves the node on screen only, so its lines stay valid.
	if (panner->is_panning()) {
		return;
	}

	_mark_connections_dirty(in_node_arg->get_name());
	connections_layer->queue_redraw();
	_queue_top_connection_update();
	_update_parent_frame(in_node_arg->get_name());
}

void GraphEdit::_ensure_node_order_from_root(const StringName &in_node_arg) {
	// Find the root frame node of the frame tree starting from in_node_arg.
	GraphElement *root_frame = Object::cast_to<GraphElement>(get_entity(EntityPath(in_node_arg)));
	RETURN_IF_NULL(root_frame);

	while (linked_parent_map.has(root_frame->get_name())) {
		root_frame = Object::cast_to<GraphElement>(get_entity(EntityPath(linked_parent_map[root_frame->get_name()])));
	}

	_ensure_node_order_from(root_frame);
}

/* Children. */

void GraphEdit::add_child_notify(Entity *in_child) {
	Control::add_child_notify(in_child);

	_queue_top_layer_raise();

	GraphElement *element = Object::cast_to<GraphElement>(in_child);
	if (element) {
		_adopt_element(element);
	}
}

void GraphEdit::_queue_top_layer_raise() {
	member_callable((CanvasItem *)top_layer, &CanvasItem::move_to_front).call_deferred();
}

// The order of the connections here is the order the signals arrive in.
void GraphEdit::_adopt_element(GraphElement *in_element) {
	in_element->connect("position_offset_changed", member_callable(this, &GraphEdit::_graph_element_moved).bind(in_element));
	in_element->connect("node_selected", member_callable(this, &GraphEdit::_graph_element_selected).bind(in_element));
	in_element->connect("node_deselected", member_callable(this, &GraphEdit::_graph_element_deselected).bind(in_element));
	in_element->connect(SCENE_NAME(visibility_changed), member_callable(this, &GraphEdit::_graph_element_visibility_changed).bind(in_element));

	GraphNode *graph_node = Object::cast_to<GraphNode>(in_element);
	if (graph_node) {
		_adopt_node(graph_node);
	}
	GraphFrame *frame = Object::cast_to<GraphFrame>(in_element);
	if (frame) {
		_adopt_frame(frame);
	}

	in_element->connect("raise_request", member_callable(this, &GraphEdit::_ensure_node_order_from).bind(in_element));
	in_element->connect("resize_request", member_callable(this, &GraphEdit::_graph_element_resize_request).bind(in_element));
	if (connections_layer != nullptr) {
		in_element->connect(SCENE_NAME(item_rect_changed), member_callable((CanvasItem *)connections_layer, &CanvasItem::queue_redraw));
	}
	in_element->connect(SCENE_NAME(item_rect_changed), member_callable((CanvasItem *)minimap, &GraphEditMinimap::queue_redraw));

	in_element->set_scale(Vector2(zoom, zoom));
	_graph_element_moved(in_element);
	in_element->set_mouse_filter(MOUSE_FILTER_PASS);
}

void GraphEdit::_adopt_node(GraphNode *in_node) {
	in_node->connect("slot_updated", member_callable(this, &GraphEdit::_graph_node_slot_updated).bind(in_node));
	in_node->connect("slot_sizes_changed", member_callable(this, &GraphEdit::_graph_node_rect_changed).bind(in_node));
	in_node->connect(SCENE_NAME(item_rect_changed), member_callable(this, &GraphEdit::_graph_node_rect_changed).bind(in_node));
	_ensure_node_order_from(in_node);
}

void GraphEdit::_adopt_frame(GraphFrame *in_frame) {
	background_nodes_separator_idx++;

	// The new frame goes to the back and the connection layer goes above all frames.
	member_callable((Entity *)this, &Entity::move_child).call_deferred(in_frame, 0);
	member_callable((Entity *)this, &Entity::move_child).call_deferred(connections_layer, background_nodes_separator_idx);

	_update_graph_frame(in_frame);

	in_frame->connect("autoshrink_changed", member_callable(this, &GraphEdit::_graph_frame_autoshrink_changed).bind(in_frame));
}

void GraphEdit::remove_child_notify(Entity *in_child) {
	Control::remove_child_notify(in_child);

	if (in_child == top_layer) {
		top_layer = nullptr;
		minimap = nullptr;
	} else if (in_child == connections_layer) {
		connections_layer = nullptr;
		if (is_inside_stage()) {
			PRINT_WARNING("GraphEdit's connection_layer removed. This should not be done. If you like to remove all GraphElements from a GraphEdit node, do not simply remove all non-internal children but check their type since the connection layer has to be kept non-internal due to technical reasons.");
		}
	}

	if (top_layer != nullptr && is_inside_stage()) {
		_queue_top_layer_raise();
	}

	GraphElement *element = Object::cast_to<GraphElement>(in_child);
	if (element) {
		_release_element(element);
	}
}

void GraphEdit::_release_element(GraphElement *in_element) {
	in_element->disconnect("position_offset_changed", member_callable(this, &GraphEdit::_graph_element_moved));
	in_element->disconnect("node_selected", member_callable(this, &GraphEdit::_graph_element_selected));
	in_element->disconnect("node_deselected", member_callable(this, &GraphEdit::_graph_element_deselected));
	in_element->disconnect(SCENE_NAME(visibility_changed), member_callable(this, &GraphEdit::_graph_element_visibility_changed));

	GraphNode *graph_node = Object::cast_to<GraphNode>(in_element);
	if (graph_node) {
		_release_node(graph_node);
	}
	if (Object::cast_to<GraphFrame>(in_element)) {
		background_nodes_separator_idx--;
		in_element->disconnect("autoshrink_changed", member_callable(this, &GraphEdit::_graph_frame_autoshrink_changed));
	}

	_leave_parent_frame(in_element->get_name());
	_orphan_attached_elements(in_element->get_name());

	in_element->disconnect("raise_request", member_callable(this, &GraphEdit::_ensure_node_order_from));
	in_element->disconnect("resize_request", member_callable(this, &GraphEdit::_graph_element_resize_request));

	// When the whole GraphEdit is destroyed, the layer and the minimap may be gone already.
	if (connections_layer != nullptr && connections_layer->is_inside_stage()) {
		in_element->disconnect(SCENE_NAME(item_rect_changed), member_callable((CanvasItem *)connections_layer, &CanvasItem::queue_redraw));
	}
	if (minimap != nullptr && minimap->is_inside_stage()) {
		in_element->disconnect(SCENE_NAME(item_rect_changed), member_callable((CanvasItem *)minimap, &GraphEditMinimap::queue_redraw));
	}
}

void GraphEdit::_release_node(GraphNode *in_node) {
	in_node->disconnect("slot_updated", member_callable(this, &GraphEdit::_graph_node_slot_updated));
	in_node->disconnect("slot_sizes_changed", member_callable(this, &GraphEdit::_graph_node_rect_changed));
	in_node->disconnect(SCENE_NAME(item_rect_changed), member_callable(this, &GraphEdit::_graph_node_rect_changed));

	// The next draw drops the connections of a node that is gone.
	_mark_connections_dirty(in_node->get_name());
	if (connections_layer != nullptr && connections_layer->is_inside_stage()) {
		connections_layer->queue_redraw();
	}
}

void GraphEdit::_leave_parent_frame(const StringName &in_element) {
	if (!linked_parent_map.has(in_element)) {
		return;
	}
	GraphFrame *parent = Object::cast_to<GraphFrame>(get_entity(EntityPath(linked_parent_map[in_element])));
	if (!parent) {
		return;
	}
	if (frame_attached_nodes.has(parent->get_name())) {
		frame_attached_nodes.get(parent->get_name()).erase(in_element);
	}
	linked_parent_map.erase(in_element);
	_update_graph_frame(parent);
}

void GraphEdit::_orphan_attached_elements(const StringName &in_frame) {
	const HashSet<StringName> *attached = frame_attached_nodes.getptr(in_frame);
	if (!attached) {
		return;
	}
	for (const StringName &name : *attached) {
		GraphElement *element = Object::cast_to<GraphElement>(get_entity(EntityPath(name)));
		if (element) {
			linked_parent_map.erase(element->get_name());
		}
	}
	frame_attached_nodes.erase(in_frame);
}

void GraphEdit::_update_theme_item_cache() {
	Control::_update_theme_item_cache();

	theme_cache.base_scale = get_theme_default_base_scale();
}

/* Notifications and theme. */

void GraphEdit::_notification(int in_what) {
	switch (in_what) {
		case NOTIFICATION_THEME_CHANGED: {
			_apply_theme();
		} break;
		case NOTIFICATION_START: {
			_anchor_scrollbars();
		} break;
		case NOTIFICATION_FOCUS_ENTER:
		case NOTIFICATION_FOCUS_EXIT: {
			top_layer->queue_redraw();
		} break;
		case NOTIFICATION_DRAW: {
			draw_style_box(theme_cache.panel, Rect2(Point2(), get_size()));
			if (show_grid) {
				_draw_grid();
			}
		} break;
		case NOTIFICATION_RESIZED: {
			_update_scrollbars();
			minimap->queue_redraw();
			_queue_top_connection_update();
		} break;
		case NOTIFICATION_ENTER_STAGE: {
			update_warped_panning();
		} break;
	}
}

void GraphEdit::_apply_theme() {
	const struct {
		Button *button;
		const Ref<Texture2D> &icon;
	} icons[] = {
		{ zoom_minus_button, theme_cache.zoom_out },
		{ zoom_reset_button, theme_cache.zoom_reset },
		{ zoom_plus_button, theme_cache.zoom_in },
		{ toggle_snapping_button, theme_cache.snapping_toggle },
		{ toggle_grid_button, theme_cache.grid_toggle },
		{ minimap_button, theme_cache.minimap_toggle },
		{ arrange_button, theme_cache.layout },
	};
	for (const auto &entry : icons) {
		entry.button->set_button_icon(entry.icon);
	}

	zoom_label->set_custom_minimum_size(Size2(48, 0) * theme_cache.base_scale);
	menu_panel->add_theme_style_override(SCENE_NAME(panel), theme_cache.menu_panel);
}

// The bars run along the bottom and the right edge.
void GraphEdit::_anchor_scrollbars() {
	const Size2 h_size = h_scrollbar->get_bound_minimum_size();
	const Size2 v_size = v_scrollbar->get_bound_minimum_size();
	pin_sides(h_scrollbar, Vector4(ANCHOR_BEGIN, ANCHOR_END, ANCHOR_END, ANCHOR_END), Vector4(0, -h_size.height, 0, 0));
	pin_sides(v_scrollbar, Vector4(ANCHOR_END, ANCHOR_BEGIN, ANCHOR_END, ANCHOR_END), Vector4(-v_size.width, 0, 0, 0));
}

/* Frames. */

Rect2 GraphEdit::_compute_shrinked_frame_rect(const GraphFrame *in_frame_arg) {
	const Rect2 empty(in_frame_arg->get_position_offset(), Size2());

	if (!frame_attached_nodes.has(in_frame_arg->get_name())) {
		return empty;
	}

	Vector2 top_left{ FLT_MAX, FLT_MAX };
	Vector2 bottom_right{ -FLT_MAX, -FLT_MAX };
	for (const StringName &name : frame_attached_nodes.get(in_frame_arg->get_name())) {
		GraphElement *element = Object::cast_to<GraphElement>(get_entity_or_null(EntityPath(name)));
		if (!element) {
			frame_attached_nodes.get(in_frame_arg->get_name()).erase(name);
			continue;
		}
		if (element == in_frame_arg) {
			continue;
		}
		top_left = top_left.min(element->get_position_offset());
		bottom_right = bottom_right.max(element->get_position_offset() + element->get_size());
	}

	// Nothing was measured.
	if (top_left.x == FLT_MAX) {
		return empty;
	}

	// The margin goes all round, and the top also has to clear the title bar.
	const int margin = in_frame_arg->get_autoshrink_margin();
	top_left -= Size2(margin, MAX(margin, in_frame_arg->get_titlebar_size().y));
	bottom_right += Size2(margin, margin);
	return Rect2(top_left, bottom_right - top_left);
}

void GraphEdit::_update_graph_frame(GraphFrame *in_frame_arg) {
	const Rect2 content = _compute_shrinked_frame_rect(in_frame_arg);

	const HashSet<StringName> *attached = frame_attached_nodes.getptr(in_frame_arg->get_name());
	if (attached && attached->size() > 0) {
		_fit_frame(in_frame_arg, content);
	}

	// Frames around this one follow, from the inside out.
	_update_parent_frame(in_frame_arg->get_name());
}

void GraphEdit::_fit_frame(GraphFrame *in_frame, const Rect2 &in_content) {
	Vector2 top_left = in_content.position;
	Vector2 bottom_right = in_content.position + in_content.size;

	// Without autoshrink a frame only ever grows.
	if (!in_frame->is_autoshrink_enabled()) {
		const Vector2 offset = in_frame->get_position_offset();
		top_left = top_left.min(offset);
		bottom_right = bottom_right.max(offset + in_frame->get_size());
	}

	const Rect2 before = in_frame->get_rect();
	in_frame->set_position_offset(top_left);
	in_frame->set_size(bottom_right - top_left);

	if (before != in_frame->get_rect()) {
		emit_signal(CACHED_NAME("frame_rect_changed"), in_frame, in_frame->get_rect());
	}
}

void GraphEdit::_set_drag_frame_attached_nodes(GraphFrame *in_frame_arg, bool in_drag) {
	const HashSet<StringName> *attached = frame_attached_nodes.getptr(in_frame_arg->get_name());
	if (!attached) {
		return;
	}

	for (const StringName &name : *attached) {
		GraphElement *element = Object::cast_to<GraphElement>(get_entity(EntityPath(name)));
		if (!element) {
			continue;
		}
		element->set_drag(in_drag);
		GraphFrame *inner = Object::cast_to<GraphFrame>(element);
		if (inner) {
			_set_drag_frame_attached_nodes(inner, in_drag);
		}
	}
}

// Where a dragged element belongs now. Holding the key flips snapping for this move only.
Vector2 GraphEdit::_get_drag_target(GraphElement *in_element, Key in_snap_key) const {
	const Vector2 target = (in_element->get_drag_from() * zoom + drag_accum) / zoom;
	if (snapping_enabled ^ Input::get_singleton()->is_key_pressed(in_snap_key)) {
		return target.snappedf(snapping_distance * snapping_distance_scale);
	}
	return target;
}

void GraphEdit::_set_position_of_frame_attached_nodes(GraphFrame *in_frame_arg) {
	const HashSet<StringName> *attached = frame_attached_nodes.getptr(in_frame_arg->get_name());
	if (!attached) {
		return;
	}

	for (const StringName &name : *attached) {
		GraphElement *element = Object::cast_to<GraphElement>(get_entity_or_null(EntityPath(name)));
		if (!element) {
			continue;
		}
		element->set_position_offset(_get_drag_target(element, Key::CTRL));
		GraphFrame *inner = Object::cast_to<GraphFrame>(element);
		if (inner) {
			_set_position_of_frame_attached_nodes(inner);
		}
	}
}

/* Ports. */

// A port reacts over the height of its row, and never over less than its icon.
Vector2i GraphEdit::_get_port_hit_size(GraphNode *in_node, int in_slot) const {
	const Ref<Texture2D> icon = in_node->theme_cache.port;
	Vector2i size(icon->get_width(), icon->get_height());
	Control *row = Object::cast_to<Control>(in_node->get_child(in_slot, false));
	size.height = MAX(size.height, row ? row->get_size().y : 0);
	return size;
}

int GraphEdit::_get_port_count(GraphNode *in_node, bool in_output) const {
	return in_output ? in_node->get_output_port_count() : in_node->get_input_port_count();
}

int GraphEdit::_get_port_type(const PortRef &in_port) const {
	return in_port.output ? in_port.node->get_output_port_type(in_port.index) : in_port.node->get_input_port_type(in_port.index);
}

Color GraphEdit::_get_port_color(const PortRef &in_port) const {
	return in_port.output ? in_port.node->get_output_port_color(in_port.index) : in_port.node->get_input_port_color(in_port.index);
}

// Relative to the node, before zoom.
Vector2 GraphEdit::_get_port_offset(const PortRef &in_port) const {
	return in_port.output ? in_port.node->get_output_port_position(in_port.index) : in_port.node->get_input_port_position(in_port.index);
}

// In the coordinates of this control.
Vector2 GraphEdit::_get_port_position(const PortRef &in_port) const {
	return _get_port_offset(in_port) * zoom + in_port.node->get_position();
}

bool GraphEdit::_is_over_port(const PortRef &in_port, const Vector2 &in_point) {
	if (in_port.output) {
		const Vector2i size = _get_port_hit_size(in_port.node, in_port.node->get_output_port_slot(in_port.index));
		return is_in_output_hotzone(in_port.node, in_port.index, in_point, size);
	}
	const Vector2i size = _get_port_hit_size(in_port.node, in_port.node->get_input_port_slot(in_port.index));
	return is_in_input_hotzone(in_port.node, in_port.index, in_point, size);
}

// The index of the port under the point on one side of a node, or -1.
int GraphEdit::_find_port_on(GraphNode *in_node, bool in_output, const Vector2 &in_point) {
	for (int i = 0; i < _get_port_count(in_node, in_output); i++) {
		if (_is_over_port({ in_node, i, in_output }, in_point)) {
			return i;
		}
	}
	return -1;
}

// Topmost nodes first, and outputs before inputs. The node is null when no port is there.
GraphEdit::PortRef GraphEdit::_find_port_at(const Vector2 &in_point) {
	for (int i = get_child_count() - 1; i >= 0; i--) {
		GraphNode *graph_node = Object::cast_to<GraphNode>(get_child(i));
		if (!graph_node || !graph_node->is_visible_in_stage()) {
			continue;
		}
		const int output = _find_port_on(graph_node, true, in_point);
		if (output >= 0) {
			return { graph_node, output, true };
		}
		const int input = _find_port_on(graph_node, false, in_point);
		if (input >= 0) {
			return { graph_node, input, false };
		}
	}
	return {};
}

// Whether the point belongs to a port, so the click is not for the graph itself.
bool GraphEdit::_filter_input(const Point2 &in_point) {
	for (int i = get_child_count() - 1; i >= 0; i--) {
		GraphNode *graph_node = Object::cast_to<GraphNode>(get_child(i));
		if (!graph_node || !graph_node->is_visible_in_stage()) {
			continue;
		}
		if (_find_port_on(graph_node, false, in_point / zoom) >= 0 || _find_port_on(graph_node, true, in_point / zoom) >= 0) {
			return true;
		}
		// A port behind another node cannot be reached.
		if (Rect2(graph_node->get_position(), graph_node->get_size() * zoom).has_point(in_point)) {
			break;
		}
	}
	return false;
}

/* Dragging a connection. */

void GraphEdit::_set_connection_source(const PortRef &in_port, const Vector2 &in_to_point) {
	connecting_from_node = in_port.node->get_name();
	connecting_from_port_index = in_port.index;
	connecting_from_output = in_port.output;
	connecting_type = _get_port_type(in_port);
	connecting_color = _get_port_color(in_port);
	connecting_target_valid = false;
	connecting_to_point = in_to_point;
}

// Starts a drag at a port. A port that allows disconnecting picks up its connection instead.
void GraphEdit::_start_connection_at(const PortRef &in_port) {
	const Vector2 at = _get_port_position(in_port);
	const HashSet<int> &pick_up_types = in_port.output ? valid_left_disconnect_types : valid_right_disconnect_types;
	const bool can_pick_up = (!in_port.output && right_disconnects) || pick_up_types.has(_get_port_type(in_port));
	if (can_pick_up && _try_pick_up_connection(in_port, at)) {
		return;
	}

	_set_connection_source(in_port, at);
	if (connecting_type >= 0) {
		connecting = true;
		just_disconnected = false;
		emit_signal(CACHED_NAME("connection_drag_started"), connecting_from_node, connecting_from_port_index, in_port.output);
	}
}

bool GraphEdit::_try_pick_up_connection(const PortRef &in_port, const Vector2 &in_at) {
	const StringName name = in_port.node->get_name();
	for (const Ref<Connection> &conn : connection_map[name]) {
		if (!(in_port.output ? conn->starts_at(name, in_port.index) : conn->ends_at(name, in_port.index))) {
			continue;
		}
		GraphNode *other = Object::cast_to<GraphNode>(get_entity(EntityPath(in_port.output ? conn->to_node : conn->from_node)));
		if (other) {
			_pick_up_connection(conn, { other, in_port.output ? conn->to_port : conn->from_port, !in_port.output }, in_at);
			return true;
		}
	}
	return false;
}

// The drag carries on from the far end of the connection being taken off.
void GraphEdit::_pick_up_connection(const Ref<Connection> &in_connection, const PortRef &in_far_end, const Vector2 &in_at) {
	_set_connection_source(in_far_end, in_at);
	// Taking a line off an input counts as a disconnect even when the type cannot be dragged.
	just_disconnected = just_disconnected || in_far_end.output;
	if (connecting_type < 0) {
		return;
	}
	just_disconnected = true;
	emit_signal(CACHED_NAME("disconnection_request"), in_connection->from_node, in_connection->from_port, in_connection->to_node, in_connection->to_port);

	// The handler may have removed the node.
	if (Object::cast_to<GraphNode>(get_entity(EntityPath(connecting_from_node)))) {
		connecting = true;
		emit_signal(CACHED_NAME("connection_drag_started"), connecting_from_node, connecting_from_port_index, connecting_from_output);
	}
}

// Whether the dragged connection may end on this port.
bool GraphEdit::_accepts_connection(const PortRef &in_port) const {
	const int type = _get_port_type(in_port);
	if (type == connecting_type || in_port.node->is_ignoring_valid_connection_type()) {
		return true;
	}
	return valid_connection_types.has(in_port.output ? ConnectionType(type, connecting_type) : ConnectionType(connecting_type, type));
}

bool GraphEdit::_is_hover_allowed(const PortRef &in_port) {
	const StringName name = in_port.node->get_name();
	if (in_port.output) {
		return is_node_hover_valid(name, in_port.index, connecting_from_node, connecting_from_port_index);
	}
	return is_node_hover_valid(connecting_from_node, connecting_from_port_index, name, in_port.index);
}

void GraphEdit::_set_connection_target(const PortRef &in_port) {
	connecting_target_valid = true;
	connecting_to_point = _get_port_position(in_port);
	connecting_target_node = in_port.node->get_name();
	connecting_target_port_index = in_port.index;
}

// The first port on one side of a node that the drag can end on at this point, or -1.
int GraphEdit::_find_target_port(GraphNode *in_node, bool in_output, const Vector2 &in_point) {
	for (int i = 0; i < _get_port_count(in_node, in_output); i++) {
		const PortRef port = { in_node, i, in_output };
		if (_accepts_connection(port) && _is_over_port(port, in_point) && _is_hover_allowed(port)) {
			return i;
		}
	}
	return -1;
}

void GraphEdit::_snap_to_target_port(const Point2 &in_position) {
	const Vector2 point = in_position / zoom;
	const bool want_output = !connecting_from_output;
	for (int i = get_child_count() - 1; i >= 0; i--) {
		GraphNode *graph_node = Object::cast_to<GraphNode>(get_child(i));
		if (!graph_node || !graph_node->is_visible_in_stage()) {
			continue;
		}
		const int port = _find_target_port(graph_node, want_output, point);
		if (port >= 0) {
			_set_connection_target({ graph_node, port, want_output });
			return;
		}
		connecting_target_valid = false;
		// A port behind another node cannot be reached.
		if (Rect2(graph_node->get_position(), graph_node->get_size() * zoom).has_point(in_position)) {
			break;
		}
	}
}

void GraphEdit::_drag_connection_to(const Point2 &in_position) {
	connecting_to_point = in_position;
	minimap->queue_redraw();
	_queue_top_connection_update();

	// A short wobble on the port is a click, not a drag.
	connecting_valid = just_disconnected || click_pos.distance_to(connecting_to_point / zoom) > MIN_DRAG_DISTANCE_FOR_VALID_CONNECTION;
	if (connecting_valid) {
		_snap_to_target_port(in_position);
	}
}

// Asks for the connection the drag describes, or reports that it ended on nothing.
void GraphEdit::_report_connection_end(const Vector2 &in_release_position) {
	if (connecting && connecting_target_valid) {
		if (connecting_from_output) {
			emit_signal(CACHED_NAME("connection_request"), connecting_from_node, connecting_from_port_index, connecting_target_node, connecting_target_port_index);
		} else {
			emit_signal(CACHED_NAME("connection_request"), connecting_target_node, connecting_target_port_index, connecting_from_node, connecting_from_port_index);
		}
	} else if (!just_disconnected) {
		const StringName signal = connecting_from_output ? CACHED_NAME("connection_to_empty") : CACHED_NAME("connection_from_empty");
		emit_signal(signal, connecting_from_node, connecting_from_port_index, in_release_position);
	}
}

void GraphEdit::_release_connection(const Point2 &in_position) {
	if (connecting_valid) {
		_report_connection_end(in_position);
	} else {
		set_selected(get_entity_or_null(EntityPath(connecting_from_node)));
	}
	if (connecting) {
		force_connection_drag_end();
	}
}

void GraphEdit::_press_port(const Point2 &in_position) {
	if (keyboard_connecting) {
		force_connection_drag_end();
		keyboard_connecting = false;
	}
	connecting_valid = false;
	click_pos = in_position / zoom;

	const PortRef port = _find_port_at(click_pos);
	if (port.node) {
		_start_connection_at(port);
	}
}

void GraphEdit::_top_connection_layer_input(const Ref<InputEvent> &in_ev) {
	Ref<InputEventMouseButton> button = in_ev;
	if (button.is_valid() && button->get_button_index() == MouseButton::LEFT) {
		if (button->is_pressed()) {
			_press_port(button->get_position());
		} else {
			_release_connection(button->get_position());
		}
		return;
	}

	Ref<InputEventMouseMotion> motion = in_ev;
	if (motion.is_valid() && connecting && !keyboard_connecting) {
		_drag_connection_to(motion->get_position());
	}
}

void GraphEdit::start_keyboard_connecting(GraphNode *in_node_arg, int in_in_port, int in_out_port) {
	// Exactly one of the two ports is given.
	if (!in_node_arg || in_in_port == in_out_port || (in_in_port != -1 && in_out_port != -1)) {
		return;
	}
	connecting_valid = false;
	keyboard_connecting = true;
	const bool output = in_in_port == -1;
	_start_connection_at({ in_node_arg, output ? in_out_port : in_in_port, output });
}

void GraphEdit::end_keyboard_connecting(GraphNode *in_node_arg, int in_in_port, int in_out_port) {
	if (!in_node_arg) {
		return;
	}
	connecting_valid = true;
	connecting_target_valid = false;
	if (in_in_port != -1) {
		_aim_at({ in_node_arg, in_in_port, false });
	}
	if (in_out_port != -1) {
		_aim_at({ in_node_arg, in_out_port, true });
	}
	_report_connection_end(Vector2());

	keyboard_connecting = false;
	if (connecting) {
		force_connection_drag_end();
	}
}

void GraphEdit::_aim_at(const PortRef &in_port) {
	if (_accepts_connection(in_port)) {
		_set_connection_target(in_port);
	}
}

Dictionary GraphEdit::get_type_names() const {
	return type_names;
}

void GraphEdit::set_type_names(const Dictionary &in_names) {
	type_names = in_names;
}

/* Hit tests. */

// Whether this control or one inside it takes the mouse at the point.
bool GraphEdit::_check_clickable_control(Control *in_control, const Vector2 &in_mouse, const Vector2 &in_offset_arg) {
	if (in_control->is_set_as_top_level() || !in_control->is_visible() || !in_control->is_inside_stage()) {
		return false;
	}

	Rect2 area = in_control->get_rect();
	area.position *= zoom;
	area.size *= zoom;
	area.position += in_offset_arg;
	if (area.has_point(in_mouse) && in_control->get_mouse_filter_with_override() != MOUSE_FILTER_IGNORE) {
		return true;
	}

	for (int i = 0; i < in_control->get_child_count(); i++) {
		Control *child = Object::cast_to<Control>(in_control->get_child(i));
		if (child && _check_clickable_control(child, in_mouse, area.position)) {
			return true;
		}
	}
	return false;
}

bool GraphEdit::_is_over_node_control(const Vector2 &in_point) {
	for (int i = 0; i < get_child_count(); i++) {
		GraphNode *graph_node = Object::cast_to<GraphNode>(get_child(i));
		if (!graph_node) {
			continue;
		}
		const Rect2 area = graph_node->get_rect();
		if (!area.has_point(in_point * zoom)) {
			continue;
		}
		for (int j = 0; j < graph_node->get_child_count(); j++) {
			Control *content = Object::cast_to<Control>(graph_node->get_child(j));
			if (content && _check_clickable_control(content, in_point * zoom, area.position)) {
				return true;
			}
		}
	}
	return false;
}

bool GraphEdit::is_in_input_hotzone(GraphNode *in_graph_node, int in_port_idx, const Vector2 &in_mouse_pos, const Vector2i &in_port_size) {
	bool inside = false;
	if (ORBLIT_VIRTUAL_CALL(_is_in_input_hotzone, in_graph_node, in_port_idx, in_mouse_pos, inside)) {
		return inside;
	}
	const Vector2 port = _get_port_position({ in_graph_node, in_port_idx, false });
	return is_in_port_hotzone(port / zoom, in_mouse_pos, in_port_size, true);
}

bool GraphEdit::is_in_output_hotzone(GraphNode *in_graph_node, int in_port_idx, const Vector2 &in_mouse_pos, const Vector2i &in_port_size) {
	// The resize handle wins over a port in the same corner.
	if (in_graph_node->is_resizable()) {
		const Size2 handle = in_graph_node->theme_cache.resizer->get_size();
		const Rect2 corner(in_graph_node->get_position() / zoom + in_graph_node->get_size() - handle, handle);
		if (corner.has_point(in_mouse_pos)) {
			return false;
		}
	}

	bool inside = false;
	if (ORBLIT_VIRTUAL_CALL(_is_in_output_hotzone, in_graph_node, in_port_idx, in_mouse_pos, inside)) {
		return inside;
	}
	const Vector2 port = _get_port_position({ in_graph_node, in_port_idx, true });
	return is_in_port_hotzone(port / zoom, in_mouse_pos, in_port_size, false);
}

// The zone reaches further outward than into the node.
bool GraphEdit::is_in_port_hotzone(const Vector2 &in_pos_arg, const Vector2 &in_mouse_pos, const Vector2i &in_port_size, bool in_left_arg) {
	const float leftward = in_left_arg ? theme_cache.port_hotzone_outer_extent : theme_cache.port_hotzone_inner_extent;
	const float width = theme_cache.port_hotzone_inner_extent + theme_cache.port_hotzone_outer_extent;
	const Rect2 zone(in_pos_arg.x - leftward, in_pos_arg.y - in_port_size.height / 2.0, width, in_port_size.height);
	return zone.has_point(in_mouse_pos) && !_is_over_node_control(in_mouse_pos);
}

/* Connection lines. */

PackedVector2Array GraphEdit::get_connection_line(const Vector2 &in_from, const Vector2 &in_to) const {
	Vector<Vector2> line;
	if (ORBLIT_VIRTUAL_CALL(_get_connection_line, in_from, in_to, line)) {
		return line;
	}

	// Both handles point inward along x, longer the further apart the ends are.
	const float handle = Math::abs(in_to.x - in_from.x) * lines_curvature;
	Curve2D curve;
	curve.add_point(in_from);
	curve.set_point_out(0, Vector2(handle, 0));
	curve.add_point(in_to);
	curve.set_point_in(1, Vector2(-handle, 0));

	if (lines_curvature > 0) {
		return curve.tessellate(MAX_CONNECTION_LINE_CURVE_TESSELATION_STAGES, 2.0);
	}
	return curve.tessellate(1);
}

// The line as it is drawn at the current zoom.
Vector<Vector2> GraphEdit::_get_zoomed_line(const Connection &in_connection) const {
	return get_connection_line(in_connection._cache.from_pos * zoom, in_connection._cache.to_pos * zoom);
}

Ref<GraphEdit::Connection> GraphEdit::get_closest_connection_at_point(const Vector2 &in_point, float in_max_distance) const {
	const Vector2 point = in_point + get_scroll_offset();

	Ref<Connection> closest;
	float closest_distance = in_max_distance;
	for (const Ref<Connection> &conn : connections) {
		if (conn->_cache.aabb.distance_to(point) > in_max_distance) {
			continue;
		}
		const real_t distance = get_distance_to_line(_get_zoomed_line(**conn), point);
		if (distance <= lines_thickness * 0.5 + in_max_distance && distance < closest_distance) {
			closest = conn;
			closest_distance = distance;
		}
	}
	return closest;
}

List<Ref<GraphEdit::Connection>> GraphEdit::get_connections_intersecting_with_rect(const Rect2 &in_rect_arg) const {
	Rect2 area = in_rect_arg;
	area.position += get_scroll_offset();

	List<Ref<Connection>> found;
	for (const Ref<Connection> &conn : connections) {
		if (conn->_cache.aabb.intersects(area) && is_line_crossing_rect(_get_zoomed_line(**conn), area)) {
			found.push_back(conn);
		}
	}
	return found;
}

void GraphEdit::_draw_minimap_connection_line(const Vector2 &in_from_graph_position, const Vector2 &in_to_graph_position, const Color &in_from_color, const Color &in_to_color) {
	Vector<Vector2> points = get_connection_line(in_from_graph_position, in_to_graph_position);
	RETURN_IF_MSG(points.size() < 2, "\"_get_connection_line()\" returned an invalid line.");
	for (Vector2 &point : points) {
		point = minimap->_convert_from_graph_position(point) + minimap->minimap_offset;
	}

	// The color fades with the straight distance from the start.
	const Vector2 start = points[0];
	const float per_unit = 1.0 / start.distance_to(points[points.size() - 1]);
	Vector<Color> colors;
	for (const Vector2 &point : points) {
		colors.push_back(in_from_color.lerp(in_to_color, start.distance_to(point) * per_unit));
	}

	minimap->draw_polyline_colors(points, colors, 0.5, lines_antialiased);
}

void GraphEdit::_apply_activity(const Connection &in_connection, Color &io_from, Color &io_to) const {
	if (in_connection.activity > 0) {
		io_from = io_from.lerp(theme_cache.activity_color, in_connection.activity);
		io_to = io_to.lerp(theme_cache.activity_color, in_connection.activity);
	}
}

void GraphEdit::_set_line_shader(const Ref<ShaderMaterial> &in_material, int in_from_type, int in_to_type) {
	in_material->set_shader_parameter("line_width", _get_shader_line_width());
	in_material->set_shader_parameter("from_type", in_from_type);
	in_material->set_shader_parameter("to_type", in_to_type);
	in_material->set_shader_parameter("rim_color", theme_cache.connection_rim_color);
}

// Reads the ports again and lays the line out in graph space.
void GraphEdit::_rebuild_connection_line(Connection &io_connection, GraphNode *in_from, GraphNode *in_to) {
	const PortRef from = { in_from, io_connection.from_port, true };
	const PortRef to = { in_to, io_connection.to_port, false };
	Connection::Cache &cache = io_connection._cache;
	cache.from_pos = _get_port_offset(from) + in_from->get_position_offset();
	cache.to_pos = _get_port_offset(to) + in_to->get_position_offset();
	cache.from_color = _get_port_color(from);
	cache.to_color = _get_port_color(to);
	const int from_type = _get_port_type(from);
	const int to_type = _get_port_type(to);

	const PackedVector2Array points = _get_zoomed_line(io_connection);
	cache.line->set_points(points);

	Ref<ShaderMaterial> shader_material = cache.line->get_material();
	if (shader_material.is_null()) {
		shader_material.instantiate();
		cache.line->set_material(shader_material);
	}
	_set_line_shader(shader_material, from_type, to_type);

	// The bounds include the thickness of the line.
	cache.aabb = Rect2(points[0], Vector2());
	for (const Vector2 &point : points) {
		cache.aabb.expand_to(point);
	}
	cache.aabb.grow_by(lines_thickness * 0.5);
	cache.dirty = false;
}

// False when a node is missing. A connection that is not kept alive is then queued for removal,
// and one that is kept alive waits for its nodes to appear.
bool GraphEdit::_try_rebuild_connection(const Ref<Connection> &in_connection, LocalVector<Ref<Connection>> &io_dead) {
	GraphNode *from = Object::cast_to<GraphNode>(get_entity_or_null(EntityPath(in_connection->from_node)));
	GraphNode *to = Object::cast_to<GraphNode>(get_entity_or_null(EntityPath(in_connection->to_node)));
	if (from && to) {
		_rebuild_connection_line(**in_connection, from, to);
		return true;
	}
	if (!in_connection->keep_alive) {
		io_dead.push_back(in_connection);
	}
	return false;
}

// Color and width follow activity and hover, which change without a rebuild.
void GraphEdit::_paint_connection(const Ref<Connection> &in_connection) {
	Color from_color = in_connection->_cache.from_color;
	Color to_color = in_connection->_cache.to_color;
	_apply_activity(**in_connection, from_color, to_color);

	float width = _get_shader_line_width();
	if (in_connection == hovered_connection) {
		from_color = from_color.blend(theme_cache.connection_hover_tint_color);
		to_color = to_color.blend(theme_cache.connection_hover_tint_color);
		width *= 1.0f + (theme_cache.connection_hover_thickness / 100.0f);
	}

	in_connection->_cache.line->set_width(width);
	in_connection->_cache.line->set_gradient(make_line_gradient(from_color, to_color));
}

void GraphEdit::_update_connections() {
	LocalVector<Ref<Connection>> dead;

	for (const Ref<Connection> &conn : connections) {
		if (conn->_cache.dirty && !_try_rebuild_connection(conn, dead)) {
			continue;
		}

		// Lines out of view are left as they are.
		Rect2 view = get_viewport_rect();
		view.position += get_scroll_offset();
		if (conn->_cache.aabb.intersects(view)) {
			_paint_connection(conn);
		}
	}

	for (const Ref<Connection> &conn : dead) {
		_forget_connection(conn);
	}
}

void GraphEdit::_top_layer_draw() {
	// The focus frame draws above the nodes, so a node at the edge does not cover it.
	if (has_focus(true)) {
		top_layer->draw_style_box(theme_cache.panel_focus, Rect2(Point2(), top_layer->get_size()));
	}
	if (!box_selecting) {
		return;
	}

	top_layer->draw_rect(box_selecting_rect, theme_cache.selection_fill);
	top_layer->draw_rect(box_selecting_rect, theme_cache.selection_stroke, false);
}

void GraphEdit::_update_top_connection_layer() {
	_update_scrollbars();

	if (!connecting) {
		dragged_connection_line->clear_points();
		return;
	}

	GraphNode *source = Object::cast_to<GraphNode>(get_entity_or_null(EntityPath(connecting_from_node)));
	RETURN_IF_NULL(source);

	// The fixed end is the source port. The free end follows the cursor or the target port.
	const PortRef source_port = { source, connecting_from_port_index, connecting_from_output };
	LineEnd from;
	from.position = source->get_position() / zoom + _get_port_offset(source_port);
	from.type = _get_port_type(source_port);
	from.color = _get_port_color(source_port);
	LineEnd to = { connecting_to_point / zoom, connecting_type, connecting_color };

	if (connecting_target_valid) {
		GraphNode *target = Object::cast_to<GraphNode>(get_entity_or_null(EntityPath(connecting_target_node)));
		RETURN_IF_NULL(target);
		const PortRef target_port = { target, connecting_target_port_index, !connecting_from_output };
		to.type = _get_port_type(target_port);
		to.color = _get_port_color(target_port).blend(theme_cache.connection_valid_target_tint_color);
		from.color = from.color.blend(theme_cache.connection_valid_target_tint_color);
	}

	// Lines always run from an output to an input.
	if (connecting_from_output) {
		_draw_dragged_line(from, to);
	} else {
		_draw_dragged_line(to, from);
	}
}

void GraphEdit::_draw_dragged_line(const LineEnd &in_output, const LineEnd &in_input) {
	dragged_connection_line->set_points(get_connection_line(in_output.position * zoom, in_input.position * zoom));

	Ref<ShaderMaterial> shader_material = dragged_connection_line->get_material();
	if (shader_material.is_null()) {
		shader_material.instantiate();
		shader_material->set_shader(connections_shader);
		dragged_connection_line->set_material(shader_material);
	}
	_set_line_shader(shader_material, in_output.type, in_input.type);

	dragged_connection_line->set_width(_get_shader_line_width());
	dragged_connection_line->set_gradient(make_line_gradient(in_output.color, in_input.color));
}

/* Minimap drawing. */

Rect2 GraphEdit::_get_minimap_element_rect(GraphElement *in_element) {
	const Vector2 position = minimap->_convert_from_graph_position(in_element->get_position_offset() * zoom - minimap->_get_graph_offset()) + minimap->minimap_offset;
	return Rect2(position, minimap->_convert_from_graph_position(in_element->get_size() * zoom));
}

// The minimap's box style in the element's own color.
Ref<StyleBoxFlat> GraphEdit::_make_minimap_style(const Color &in_color) const {
	const Ref<StyleBoxFlat> base = minimap->theme_cache.node_style;
	Ref<StyleBoxFlat> style = base->duplicate();
	style->set_bg_color(in_color);
	return style;
}

void GraphEdit::_draw_minimap_frames() {
	for (int i = get_child_count() - 1; i >= 0; i--) {
		GraphFrame *frame = Object::cast_to<GraphFrame>(get_child(i));
		if (!frame || !frame->is_visible()) {
			continue;
		}
		Ref<StyleBoxFlat> style = minimap->theme_cache.node_style;
		const Ref<StyleBoxFlat> own = frame->get_theme_stylebox(frame->is_selected() ? CACHED_NAME("panel_selected") : SCENE_NAME(panel));
		if (own.is_valid()) {
			style = _make_minimap_style(frame->is_tint_color_enabled() ? frame->get_tint_color() : own->get_bg_color());
		}
		minimap->draw_style_box(style, _get_minimap_element_rect(frame));
	}
}

void GraphEdit::_draw_minimap_nodes() {
	for (int i = get_child_count() - 1; i >= 0; i--) {
		GraphNode *graph_node = Object::cast_to<GraphNode>(get_child(i));
		if (!graph_node || !graph_node->is_visible()) {
			continue;
		}
		Ref<StyleBoxFlat> style = minimap->theme_cache.node_style;
		const Ref<StyleBoxFlat> own = graph_node->is_selected() ? graph_node->theme_cache.panel_selected : graph_node->theme_cache.panel;
		if (own.is_valid()) {
			style = _make_minimap_style(own->get_bg_color());
		}
		minimap->draw_style_box(style, _get_minimap_element_rect(graph_node));
	}
}

void GraphEdit::_draw_minimap_connections() {
	const Vector2 graph_offset = minimap->_get_graph_offset();
	for (const Ref<Connection> &conn : connections) {
		Color from_color = conn->_cache.from_color;
		Color to_color = conn->_cache.to_color;
		_apply_activity(**conn, from_color, to_color);
		_draw_minimap_connection_line(conn->_cache.from_pos * zoom - graph_offset, conn->_cache.to_pos * zoom - graph_offset, from_color, to_color);
	}
}

void GraphEdit::_minimap_draw() {
	if (!is_minimap_enabled()) {
		return;
	}

	minimap->update_minimap();
	minimap->draw_style_box(minimap->theme_cache.panel, Rect2(Point2(), minimap->get_size()));

	// Later drawings cover earlier ones.
	_draw_minimap_frames();
	_draw_minimap_nodes();
	_draw_minimap_connections();

	minimap->draw_style_box(minimap->theme_cache.camera_style, minimap->get_camera_rect());
	minimap->draw_texture(minimap->theme_cache.resizer, Point2(), minimap->theme_cache.resizer_color);
}

/* Grid. */

void GraphEdit::_draw_grid() {
	GridSpan span;
	span.offset = get_scroll_offset() / zoom;
	span.step = snapping_distance * snapping_distance_scale;
	span.first = (span.offset / span.step).floor();
	span.count = (get_size() / zoom / span.step).floor() + Vector2(1, 1);

	switch (grid_pattern) {
		case GRID_PATTERN_LINES: {
			_draw_grid_lines(span);
		} break;
		case GRID_PATTERN_DOTS: {
			_draw_grid_dots(span);
		} break;
	}
}

Color GraphEdit::_get_grid_line_color(int in_line) const {
	return Math::abs(in_line) % GRID_MINOR_STEPS_PER_MAJOR_LINE == 0 ? theme_cache.grid_major : theme_cache.grid_minor;
}

void GraphEdit::_draw_grid_lines(const GridSpan &in_span) {
	for (int column = in_span.first.x; column < in_span.first.x + in_span.count.x; column++) {
		const float x = column * in_span.step * zoom - in_span.offset.x * zoom;
		draw_line(Vector2(x, 0), Vector2(x, get_size().height), _get_grid_line_color(column));
	}
	for (int row = in_span.first.y; row < in_span.first.y + in_span.count.y; row++) {
		const float y = row * in_span.step * zoom - in_span.offset.y * zoom;
		draw_line(Vector2(0, y), Vector2(get_size().width, y), _get_grid_line_color(row));
	}
}

void GraphEdit::_draw_grid_dot(const GridSpan &in_span, const Point2i &in_cell, const Color &in_color) {
	const float x = in_cell.x * in_span.step * zoom - in_span.offset.x * zoom;
	const float y = in_cell.y * in_span.step * zoom - in_span.offset.y * zoom;
	draw_rect(Rect2(x - 1, y - 1, 3, 3), in_color);
}

void GraphEdit::_draw_grid_dots(const GridSpan &in_span) {
	// Minor dots fade out as the view zooms away.
	Color minor = theme_cache.grid_minor;
	minor.a *= CLAMP(1.0 * (zoom - 0.4), 0, 1);
	if (minor.a != 0) {
		_draw_minor_dots(in_span, minor);
	}
	if (theme_cache.grid_major.a != 0) {
		_draw_major_dots(in_span);
	}
}

// Every cell that does not get a major dot.
void GraphEdit::_draw_minor_dots(const GridSpan &in_span, const Color &in_color) {
	for (int column = in_span.first.x; column < in_span.first.x + in_span.count.x; column++) {
		for (int row = in_span.first.y; row < in_span.first.y + in_span.count.y; row++) {
			if (Math::abs(column) % GRID_MINOR_STEPS_PER_MAJOR_DOT != 0 || Math::abs(row) % GRID_MINOR_STEPS_PER_MAJOR_DOT != 0) {
				_draw_grid_dot(in_span, Point2i(column, row), in_color);
			}
		}
	}
}

void GraphEdit::_draw_major_dots(const GridSpan &in_span) {
	const Point2i start(in_span.first.x - in_span.first.x % GRID_MINOR_STEPS_PER_MAJOR_DOT, in_span.first.y - in_span.first.y % GRID_MINOR_STEPS_PER_MAJOR_DOT);
	for (int column = start.x; column < in_span.first.x + in_span.count.x; column += GRID_MINOR_STEPS_PER_MAJOR_DOT) {
		for (int row = start.y; row < in_span.first.y + in_span.count.y; row += GRID_MINOR_STEPS_PER_MAJOR_DOT) {
			_draw_grid_dot(in_span, Point2i(column, row), theme_cache.grid_major);
		}
	}
}

void GraphEdit::set_selected(Entity *in_child) {
	for (int i = get_child_count() - 1; i >= 0; i--) {
		GraphElement *graph_element = Object::cast_to<GraphElement>(get_child(i));
		if (!graph_element) {
			continue;
		}

		graph_element->set_selected(graph_element == in_child);
	}
}

/* Input on the graph itself. */

void GraphEdit::gui_input(const Ref<InputEvent> &in_ev) {
	RETURN_IF_NULL_MSG(connections_layer, "connections_layer is missing.");

	RETURN_IF(in_ev.is_null());
	if (panner->gui_input(in_ev, get_global_rect())) {
		return;
	}

	Ref<InputEventMouseMotion> motion = in_ev;
	if (motion.is_valid()) {
		_handle_motion(motion);
	}

	// A press that belongs to a port or to the panner goes no further.
	Ref<InputEventMouseButton> button = in_ev;
	if (button.is_valid() && !_try_handle_button(button)) {
		return;
	}

	key_input(in_ev);
}

void GraphEdit::_handle_motion(const Ref<InputEventMouseMotion> &in_motion) {
	const Ref<Connection> under_cursor = get_closest_connection_at_point(in_motion->get_position());
	if (under_cursor != hovered_connection) {
		connections_layer->queue_redraw();
	}
	hovered_connection = under_cursor;

	if (dragging) {
		_drag_selection(in_motion->get_relative());
	}
	if (box_selecting) {
		_update_box_selection(in_motion->get_position());
	}
}

bool GraphEdit::_try_handle_button(const Ref<InputEventMouseButton> &in_button) {
	if (in_button->get_button_index() == MouseButton::RIGHT && in_button->is_pressed()) {
		_handle_right_press(in_button->get_position());
		return true;
	}
	if (in_button->get_button_index() != MouseButton::LEFT) {
		return true;
	}
	if (in_button->is_pressed()) {
		return _try_press_left(in_button);
	}
	if (dragging) {
		_finish_drag(in_button->get_position());
	}
	if (box_selecting) {
		_finish_box_selection();
	}
	return true;
}

// Cancels whatever is in progress, and otherwise asks for a context menu.
void GraphEdit::_handle_right_press(const Point2 &in_position) {
	if (box_selecting) {
		_cancel_box_selection();
	} else if (connecting) {
		force_connection_drag_end();
	} else {
		emit_signal(CACHED_NAME("popup_request"), in_position);
	}
}

GraphElement *GraphEdit::_find_element_at(const Point2 &in_position) const {
	for (int i = get_child_count() - 1; i >= 0; i--) {
		GraphElement *element = _get_element(i);
		if (!element || !element->is_visible() || element->is_resizing()) {
			continue;
		}
		if (element->has_point((in_position - element->get_position()) / zoom)) {
			return element;
		}
	}
	return nullptr;
}

bool GraphEdit::_try_press_left(const Ref<InputEventMouseButton> &in_button) {
	GraphElement *element = _find_element_at(in_button->get_position());
	if (_filter_input(in_button->get_position())) {
		return false;
	}
	if (element) {
		_press_element(element);
		return true;
	}
	if (panner->is_panning()) {
		return false;
	}
	_begin_box_selection(in_button);
	return true;
}

void GraphEdit::_press_element(GraphElement *in_element) {
	dragging = true;
	drag_accum = Vector2();
	just_selected = !in_element->is_selected();
	// Pressing an unselected element replaces the selection unless the modifier is held.
	if (!in_element->is_selected() && !Input::get_singleton()->is_key_pressed(Key::CMD_OR_CTRL)) {
		_select_only(in_element);
	}
	in_element->set_selected(true);
	_grab_selected_elements();
}

void GraphEdit::_select_only(GraphElement *in_element) {
	for (int i = 0; i < get_child_count(); i++) {
		GraphElement *element = _get_element(i);
		if (element) {
			element->set_selected(element == in_element);
		}
	}
}

// Notes where every selected element starts, so the drag can offset from there.
void GraphEdit::_grab_selected_elements() {
	for (int i = 0; i < get_child_count(); i++) {
		GraphElement *element = _get_element(i);
		if (!element || !element->is_selected()) {
			continue;
		}
		element->set_drag(true);
		GraphFrame *frame = Object::cast_to<GraphFrame>(element);
		if (frame) {
			_ensure_node_order_from(frame);
			_set_drag_frame_attached_nodes(frame, true);
		}
	}
}

void GraphEdit::_drag_selection(const Vector2 &in_relative) {
	if (!moving_selection) {
		emit_signal(CACHED_NAME("begin_node_move"));
		moving_selection = true;
	}

	just_selected = true;
	drag_accum += in_relative;
	for (int i = get_child_count() - 1; i >= 0; i--) {
		GraphElement *element = _get_element(i);
		if (element && element->is_selected() && element->is_draggable()) {
			_drag_element(element);
		}
	}
}

void GraphEdit::_drag_element(GraphElement *in_element) {
	in_element->set_position_offset(_get_drag_target(in_element, Key::CMD_OR_CTRL));
	_update_parent_frame(in_element->get_name());

	// A frame takes what it holds along.
	GraphFrame *frame = Object::cast_to<GraphFrame>(in_element);
	if (frame) {
		_set_position_of_frame_attached_nodes(frame);
	}
}

void GraphEdit::_deselect_elements_at(const Point2 &in_position) {
	for (int i = get_child_count() - 1; i >= 0; i--) {
		GraphElement *element = _get_element(i);
		if (element && element->get_rect().has_point(in_position)) {
			element->set_selected(false);
		}
	}
}

void GraphEdit::_release_dragged_elements() {
	for (int i = get_child_count() - 1; i >= 0; i--) {
		GraphElement *element = _get_element(i);
		if (!element || !element->is_selected()) {
			continue;
		}
		element->set_drag(false);
		GraphFrame *frame = Object::cast_to<GraphFrame>(element);
		if (frame) {
			_set_drag_frame_attached_nodes(frame, false);
		}
	}
}

// The topmost frame under the point that was not part of the drag.
GraphFrame *GraphEdit::_find_drop_frame(const Point2 &in_position, const Vector<GraphElement *> &in_dragged) const {
	for (int i = get_child_count() - 1; i >= 0; i--) {
		GraphFrame *frame = Object::cast_to<GraphFrame>(get_child(i));
		if (!frame || frame->is_resizing()) {
			continue;
		}
		if (frame->get_rect().has_point(in_position) && !in_dragged.has(frame)) {
			return frame;
		}
	}
	return nullptr;
}

// Ends a move, and asks to link what was dropped on a frame to it.
void GraphEdit::_finish_selection_move(const Point2 &in_position) {
	emit_signal(CACHED_NAME("end_node_move"));
	moving_selection = false;

	Vector<GraphElement *> dragged;
	for (int i = get_child_count() - 1; i >= 0; i--) {
		GraphElement *element = _get_element(i);
		if (element && element->is_selected() && element->is_draggable()) {
			dragged.push_back(element);
		}
	}

	GraphFrame *frame = _find_drop_frame(in_position, dragged);
	if (!frame) {
		return;
	}
	TypedArray<StringName> loose;
	for (GraphElement *element : dragged) {
		if (!linked_parent_map.has(element->get_name())) {
			loose.push_back(element->get_name());
		}
	}
	if (loose.size() > 0) {
		emit_signal(CACHED_NAME("graph_elements_linked_to_frame_request"), loose, frame->get_name());
	}
}

void GraphEdit::_finish_drag(const Point2 &in_position) {
	// A modified click that did not move takes the element out of the selection.
	if (!just_selected && drag_accum == Vector2() && Input::get_singleton()->is_key_pressed(Key::CMD_OR_CTRL)) {
		_deselect_elements_at(in_position);
	}
	if (drag_accum != Vector2()) {
		_release_dragged_elements();
	}
	if (moving_selection) {
		_finish_selection_move(in_position);
	}

	dragging = false;
	_queue_graph_redraw();
}

/* Box selection. */

// Command or control adds to the selection, shift takes away from it, neither starts afresh.
void GraphEdit::_begin_box_selection(const Ref<InputEventMouseButton> &in_button) {
	const bool adding = in_button->is_command_or_control_pressed();
	const bool removing = !adding && in_button->is_shift_pressed();
	box_selecting = true;
	box_selecting_from = in_button->get_position();
	box_selection_mode_additive = !removing;

	prev_selected.clear();
	if (adding || removing) {
		_remember_selection();
	} else {
		set_selected(nullptr);
	}
}

void GraphEdit::_remember_selection() {
	for (int i = get_child_count() - 1; i >= 0; i--) {
		GraphElement *element = _get_element(i);
		if (element && element->is_selected()) {
			prev_selected.push_back(element);
		}
	}
}

void GraphEdit::_update_box_selection(const Point2 &in_to) {
	box_selecting_to = in_to;
	box_selecting_rect = Rect2(box_selecting_from.min(box_selecting_to), (box_selecting_from - box_selecting_to).abs());

	for (int i = get_child_count() - 1; i >= 0; i--) {
		GraphElement *element = _get_element(i);
		if (!element || !element->is_visible()) {
			continue;
		}
		// A frame has to be inside the box. Anything else only has to touch it.
		const bool is_frame = Object::cast_to<GraphFrame>(element);
		const Rect2 area = element->get_rect();
		const bool boxed = is_frame ? box_selecting_rect.encloses(area) : box_selecting_rect.intersects(area);
		element->set_selected(boxed ? box_selection_mode_additive : prev_selected.find(element) != nullptr);
	}

	_queue_selection_redraw();
}

void GraphEdit::_cancel_box_selection() {
	box_selecting = false;
	for (int i = get_child_count() - 1; i >= 0; i--) {
		GraphElement *element = _get_element(i);
		if (element) {
			element->set_selected(prev_selected.find(element) != nullptr);
		}
	}
	_queue_selection_redraw();
}

void GraphEdit::_finish_box_selection() {
	// The elements were selected as the box moved.
	box_selecting = false;
	box_selecting_rect = Rect2();
	prev_selected.clear();
	_queue_selection_redraw();
}

/* Keys. */

bool GraphEdit::_try_request(const Ref<InputEvent> &in_ev, const StringName &in_action, const StringName &in_signal) {
	if (!in_ev->is_action(in_action, true)) {
		return false;
	}
	emit_signal(in_signal);
	accept_event();
	return true;
}

TypedArray<StringName> GraphEdit::_get_selected_names() const {
	TypedArray<StringName> names;
	for (int i = 0; i < get_child_count(); i++) {
		GraphElement *element = _get_element(i);
		if (element && element->is_selected()) {
			names.push_back(element->get_name());
		}
	}
	return names;
}

void GraphEdit::key_input(const Ref<InputEvent> &in_ev) {
	if (!in_ev->is_pressed()) {
		return;
	}
	if (_try_request(in_ev, "ui_graph_duplicate", CACHED_NAME("duplicate_nodes_request")) || _try_request(in_ev, "ui_copy", CACHED_NAME("copy_nodes_request")) || _try_request(in_ev, "ui_cut", CACHED_NAME("cut_nodes_request")) || _try_request(in_ev, "ui_paste", CACHED_NAME("paste_nodes_request"))) {
		return;
	}
	if (in_ev->is_action("ui_graph_delete", true)) {
		emit_signal(CACHED_NAME("delete_nodes_request"), _get_selected_names());
		accept_event();
	}
}

/* Panning and zooming. */

void GraphEdit::_pan_callback(Vector2 in_scroll_vec, Ref<InputEvent> in_event) {
	RETURN_IF_NULL_MSG(connections_layer, "connections_layer is missing.");

	scroll_offset = (scroll_offset - in_scroll_vec).clamp(min_scroll_offset, max_scroll_offset - get_size());

	if (!awaiting_scroll_offset_update) {
		member_callable(this, &GraphEdit::_update_scroll_offset).call_deferred();
		awaiting_scroll_offset_update = true;
	}
	minimap->queue_redraw();
	queue_redraw();
	member_callable(this, &GraphEdit::_update_top_connection_layer).call_deferred();
	connections_layer->queue_redraw();
}

void GraphEdit::_zoom_callback(float in_zoom_factor, Vector2 in_origin, Ref<InputEvent> in_event) {
	// We need to invalidate all connections since we don't know whether
	// the user is zooming/panning at the same time.
	_invalidate_connection_line_cache();

	set_zoom_custom(zoom * in_zoom_factor, in_origin);
}

void GraphEdit::set_connection_activity(const StringName &in_from, int in_from_port, const StringName &in_to, int in_to_port, float in_activity) {
	RETURN_IF_NULL_MSG(connections_layer, "connections_layer is missing.");

	for (const Ref<Connection> &conn : connection_map[in_from]) {
		if (!conn->joins(in_from, in_from_port, in_to, in_to_port)) {
			continue;
		}
		if (!Math::is_equal_approx(conn->activity, in_activity)) {
			minimap->queue_redraw();
			conn->_cache.dirty = true;
			connections_layer->queue_redraw();
			_queue_top_connection_update();
		}
		conn->activity = in_activity;
		return;
	}
}

void GraphEdit::reset_all_connection_activity() {
	RETURN_IF_NULL_MSG(connections_layer, "connections_layer is missing.");

	bool changed = false;
	for (Ref<Connection> &conn : connections) {
		if (conn->activity > 0) {
			changed = true;
			conn->_cache.dirty = true;
		}
		conn->activity = 0;
	}
	if (changed) {
		connections_layer->queue_redraw();
	}
}

void GraphEdit::clear_connections() {
	RETURN_IF_NULL_MSG(connections_layer, "connections_layer is missing.");

	for (Ref<Connection> &conn : connections) {
		conn->_cache.line->queue_destroy();
	}

	connections.clear();
	connection_map.clear();

	minimap->queue_redraw();
	queue_redraw();
	connections_layer->queue_redraw();
}

void GraphEdit::force_connection_drag_end() {
	RETURN_IF_NULL_MSG(connections_layer, "connections_layer is missing.");
	RETURN_IF_MSG(!connecting, "Drag end requested without active drag!");

	connecting = false;
	connecting_valid = false;
	keyboard_connecting = false;
	_queue_graph_redraw();
	emit_signal(CACHED_NAME("connection_drag_ended"));
}

bool GraphEdit::is_node_hover_valid(const StringName &in_from, const int in_from_port, const StringName &in_to, const int in_to_port) {
	bool valid = true;
	ORBLIT_VIRTUAL_CALL(_is_node_hover_valid, in_from, in_from_port, in_to, in_to_port, valid);
	return valid;
}

void GraphEdit::set_panning_scheme(PanningScheme in_scheme) {
	panning_scheme = in_scheme;
	panner->set_control_scheme((ViewPanner::ControlScheme)in_scheme);
}

GraphEdit::PanningScheme GraphEdit::get_panning_scheme() const {
	return panning_scheme;
}

void GraphEdit::set_zoom(float in_zoom) {
	set_zoom_custom(in_zoom, get_size() / 2);
}

void GraphEdit::set_zoom_custom(float in_zoom, const Vector2 &in_center) {
	RETURN_IF_NULL_MSG(connections_layer, "connections_layer is missing.");

	in_zoom = CLAMP(in_zoom, zoom_min, zoom_max);
	if (zoom == in_zoom) {
		return;
	}

	// The graph point under in_center stays where it is.
	const Point2 anchor = (scroll_offset + in_center) / zoom;
	zoom = in_zoom;
	_queue_top_connection_update();
	zoom_minus_button->set_disabled(zoom == zoom_min);
	zoom_plus_button->set_disabled(zoom == zoom_max);

	_update_scrollbars();
	minimap->queue_redraw();
	connections_layer->queue_redraw();

	if (is_visible_in_stage()) {
		scroll_offset = anchor * zoom - in_center;
	}

	_update_zoom_label();
	queue_redraw();
}

float GraphEdit::get_zoom() const {
	return zoom;
}

void GraphEdit::set_zoom_step(float in_zoom_step) {
	in_zoom_step = std::abs(in_zoom_step);
	RETURN_IF(!std::isfinite(in_zoom_step));
	if (zoom_step == in_zoom_step) {
		return;
	}

	zoom_step = in_zoom_step;
	panner->set_scroll_zoom_factor(zoom_step);
}

float GraphEdit::get_zoom_step() const {
	return zoom_step;
}

void GraphEdit::set_zoom_min(float in_zoom_min) {
	RETURN_IF_MSG(in_zoom_min > zoom_max, "Cannot set min zoom level greater than max zoom level.");

	if (zoom_min == in_zoom_min) {
		return;
	}

	zoom_min = in_zoom_min;
	set_zoom(zoom);
}

float GraphEdit::get_zoom_min() const {
	return zoom_min;
}

void GraphEdit::set_zoom_max(float in_zoom_max) {
	RETURN_IF_MSG(in_zoom_max < zoom_min, "Cannot set max zoom level lesser than min zoom level.");

	if (zoom_max == in_zoom_max) {
		return;
	}

	zoom_max = in_zoom_max;
	set_zoom(zoom);
}

float GraphEdit::get_zoom_max() const {
	return zoom_max;
}

void GraphEdit::set_right_disconnects(bool in_enable) {
	right_disconnects = in_enable;
}

bool GraphEdit::is_right_disconnects_enabled() const {
	return right_disconnects;
}

void GraphEdit::add_valid_right_disconnect_type(int in_type_arg) {
	valid_right_disconnect_types.insert(in_type_arg);
}

void GraphEdit::remove_valid_right_disconnect_type(int in_type_arg) {
	valid_right_disconnect_types.erase(in_type_arg);
}

void GraphEdit::add_valid_left_disconnect_type(int in_type_arg) {
	valid_left_disconnect_types.insert(in_type_arg);
}

void GraphEdit::remove_valid_left_disconnect_type(int in_type_arg) {
	valid_left_disconnect_types.erase(in_type_arg);
}

void GraphEdit::set_connections(const TypedArray<Dictionary> &in_connections) {
	clear_connections();

	bool is_editor = Engine::get_singleton()->is_editor_hint();

	for (const Dictionary d : in_connections) {
		// Always keep the connection alive in case it is created using the inspector.
		bool keep_alive = (is_editor && d.is_empty()) || d["keep_alive"];
		connect_node(d["from_node"], d["from_port"], d["to_node"], d["to_port"], keep_alive);
	}
}

Dictionary GraphEdit::_describe_connection(const Connection &in_connection) {
	Dictionary description;
	description["from_node"] = in_connection.from_node;
	description["from_port"] = in_connection.from_port;
	description["to_node"] = in_connection.to_node;
	description["to_port"] = in_connection.to_port;
	description["keep_alive"] = in_connection.keep_alive;
	return description;
}

TypedArray<Dictionary> GraphEdit::_get_connection_list() const {
	TypedArray<Dictionary> list;
	for (const Ref<Connection> &conn : connections) {
		list.push_back(_describe_connection(**conn));
	}
	return list;
}

Dictionary GraphEdit::_get_closest_connection_at_point(const Vector2 &in_point, float in_max_distance) const {
	const Ref<Connection> closest = get_closest_connection_at_point(in_point, in_max_distance);
	return closest.is_valid() ? _describe_connection(**closest) : Dictionary();
}

TypedArray<Dictionary> GraphEdit::_get_connections_intersecting_with_rect(const Rect2 &in_rect_arg) const {
	TypedArray<Dictionary> list;
	for (const Ref<Connection> &conn : get_connections_intersecting_with_rect(in_rect_arg)) {
		list.push_back(_describe_connection(**conn));
	}
	return list;
}

TypedArray<Dictionary> GraphEdit::_get_connection_list_from_node(const StringName &in_node_arg) const {
	RETURN_VALUE_IF(!connection_map.has(in_node_arg), TypedArray<Dictionary>());

	TypedArray<Dictionary> list;
	for (const Ref<Connection> &conn : connection_map.get(in_node_arg)) {
		list.push_back(_describe_connection(**conn));
	}
	return list;
}

void GraphEdit::_zoom_minus() {
	set_zoom(zoom / zoom_step);
}

void GraphEdit::_zoom_reset() {
	set_zoom(1);
}

void GraphEdit::_zoom_plus() {
	set_zoom(zoom * zoom_step);
}

void GraphEdit::_update_zoom_label() {
	zoom_label->set_text(itos(static_cast<int>(Math::round(zoom * 100))) + "%");
}

void GraphEdit::_invalidate_connection_line_cache() {
	for (Ref<Connection> &conn : connections) {
		conn->_cache.dirty = true;
	}
}

float GraphEdit::_get_shader_line_width() {
	return lines_thickness * theme_cache.base_scale + 4.0;
}

void GraphEdit::add_valid_connection_type(int in_type_arg, int in_with_type) {
	ConnectionType ct(in_type_arg, in_with_type);
	valid_connection_types.insert(ct);
}

void GraphEdit::remove_valid_connection_type(int in_type_arg, int in_with_type) {
	ConnectionType ct(in_type_arg, in_with_type);
	valid_connection_types.erase(ct);
}

bool GraphEdit::is_valid_connection_type(int in_type_arg, int in_with_type) const {
	ConnectionType ct(in_type_arg, in_with_type);
	return valid_connection_types.has(ct);
}

void GraphEdit::attach_graph_element_to_frame(const StringName &in_graph_element, const StringName &in_parent_frame) {
	GraphFrame *frame = Object::cast_to<GraphFrame>(get_entity(EntityPath(in_parent_frame)));
	RETURN_IF_NULL_MSG(frame, "Frame does not exist or is not of type GraphFrame.");
	GraphElement *graph_element = Object::cast_to<GraphElement>(get_entity(EntityPath(in_graph_element)));
	RETURN_IF_NULL_MSG(graph_element, "Graph element to attach does not exist or is not of type GraphElement.");
	RETURN_IF_MSG(frame == graph_element, "Cannot attach a frame to itself.");

	linked_parent_map.insert(in_graph_element, in_parent_frame);
	frame_attached_nodes[in_parent_frame].insert(in_graph_element);

	_ensure_node_order_from_root(in_graph_element);
	_update_graph_frame(frame);
}

void GraphEdit::detach_graph_element_from_frame(const StringName &in_graph_element) {
	if (!linked_parent_map.has(in_graph_element)) {
		return;
	}
	GraphFrame *frame = Object::cast_to<GraphFrame>(get_entity(EntityPath(linked_parent_map[in_graph_element])));
	RETURN_IF_NULL_MSG(frame, "Frame does not exist or is not of type GraphFrame.");
	GraphElement *graph_element = Object::cast_to<GraphElement>(get_entity(EntityPath(in_graph_element)));
	RETURN_IF_NULL_MSG(graph_element, "Graph element to detach does not exist or is not of type GraphElement.");

	frame_attached_nodes.get(frame->get_name()).erase(in_graph_element);
	linked_parent_map.erase(in_graph_element);

	_update_graph_frame(frame);
}

GraphFrame *GraphEdit::get_element_frame(const StringName &in_attached_graph_element) {
	if (!linked_parent_map.has(in_attached_graph_element)) {
		return nullptr;
	}

	Entity *parent = get_entity_or_null(EntityPath(linked_parent_map[in_attached_graph_element]));

	return Object::cast_to<GraphFrame>(parent);
}

TypedArray<StringName> GraphEdit::get_attached_nodes_of_frame(const StringName &in_graph_frame) {
	if (!frame_attached_nodes.has(in_graph_frame)) {
		return TypedArray<StringName>();
	}

	TypedArray<StringName> attached_nodes;
	for (const StringName &node : frame_attached_nodes.get(in_graph_frame)) {
		attached_nodes.push_back(node);
	}

	return attached_nodes;
}

void GraphEdit::set_snapping_enabled(bool in_enable) {
	if (snapping_enabled == in_enable) {
		return;
	}

	snapping_enabled = in_enable;
	toggle_snapping_button->set_pressed(in_enable);
	queue_redraw();
}

bool GraphEdit::is_snapping_enabled() const {
	return snapping_enabled;
}

void GraphEdit::set_snapping_distance(int in_snapping_distance) {
	RETURN_IF_MSG(in_snapping_distance < GRID_MIN_SNAPPING_DISTANCE * snapping_distance_scale || in_snapping_distance > GRID_MAX_SNAPPING_DISTANCE * snapping_distance_scale,
			vformat("GraphEdit's snapping distance must be between %d and %d (inclusive)", GRID_MIN_SNAPPING_DISTANCE * snapping_distance_scale, GRID_MAX_SNAPPING_DISTANCE * snapping_distance_scale));
	snapping_distance = in_snapping_distance;
	snapping_distance_spinbox->set_value(in_snapping_distance);
	queue_redraw();
}

int GraphEdit::get_snapping_distance() const {
	return snapping_distance;
}

void GraphEdit::set_snapping_distance_scale(float in_snapping_distance_scale) {
	snapping_distance_scale = in_snapping_distance_scale;
	queue_redraw();
}

float GraphEdit::get_snapping_distance_scale() const {
	return snapping_distance_scale;
}

void GraphEdit::set_show_grid(bool in_show) {
	if (show_grid == in_show) {
		return;
	}

	show_grid = in_show;
	toggle_grid_button->set_pressed(in_show);
	queue_redraw();
}

bool GraphEdit::is_showing_grid() const {
	return show_grid;
}

void GraphEdit::set_grid_pattern(GridPattern in_pattern) {
	if (grid_pattern == in_pattern) {
		return;
	}

	grid_pattern = in_pattern;
	queue_redraw();
}

GraphEdit::GridPattern GraphEdit::get_grid_pattern() const {
	return grid_pattern;
}

void GraphEdit::_snapping_toggled() {
	snapping_enabled = toggle_snapping_button->is_pressed();
}

void GraphEdit::_snapping_distance_changed(double) {
	snapping_distance = snapping_distance_spinbox->get_value();
	queue_redraw();
}

void GraphEdit::_show_grid_toggled() {
	show_grid = toggle_grid_button->is_pressed();
	queue_redraw();
}

void GraphEdit::set_minimap_size(Vector2 in_size_arg) {
	minimap->set_size(in_size_arg);
	// The minimum size may have changed what was asked for.
	const Vector2 size = minimap->get_size();

	// Held in the bottom right corner.
	minimap->set_anchors_preset(Control::PRESET_BOTTOM_RIGHT);
	const Vector2 corner(-MINIMAP_OFFSET, -MINIMAP_OFFSET);
	const Vector4 offsets(corner.x - size.width, corner.y - size.height, corner.x, corner.y);
	for (int side = 0; side < 4; side++) {
		minimap->set_offset(Side(side), offsets[side]);
	}
	minimap->queue_redraw();
}

Vector2 GraphEdit::get_minimap_size() const {
	return minimap->get_size();
}

void GraphEdit::set_minimap_opacity(float in_opacity) {
	if (minimap->get_modulate().a == in_opacity) {
		return;
	}
	minimap->set_modulate(Color(1, 1, 1, in_opacity));
	minimap->queue_redraw();
}

float GraphEdit::get_minimap_opacity() const {
	Color minimap_modulate = minimap->get_modulate();
	return minimap_modulate.a;
}

void GraphEdit::set_minimap_enabled(bool in_enable) {
	if (minimap_button->is_pressed() == in_enable) {
		return;
	}
	minimap_button->set_pressed(in_enable);
	_minimap_toggled();
	minimap->queue_redraw();
}

bool GraphEdit::is_minimap_enabled() const {
	return minimap_button->is_pressed();
}

void GraphEdit::set_show_menu(bool in_hidden) {
	show_menu = in_hidden;
	menu_panel->set_visible(show_menu);
}

bool GraphEdit::is_showing_menu() const {
	return show_menu;
}

void GraphEdit::set_show_zoom_label(bool in_hidden) {
	show_zoom_label = in_hidden;
	zoom_label->set_visible(show_zoom_label);
}

bool GraphEdit::is_showing_zoom_label() const {
	return show_zoom_label;
}

void GraphEdit::set_show_zoom_buttons(bool in_hidden) {
	show_zoom_buttons = in_hidden;
	for (Button *button : { zoom_minus_button, zoom_reset_button, zoom_plus_button }) {
		button->set_visible(show_zoom_buttons);
	}
}

bool GraphEdit::is_showing_zoom_buttons() const {
	return show_zoom_buttons;
}

void GraphEdit::set_show_grid_buttons(bool in_hidden) {
	show_grid_buttons = in_hidden;

	toggle_grid_button->set_visible(show_grid_buttons);
	toggle_snapping_button->set_visible(show_grid_buttons);
	snapping_distance_spinbox->set_visible(show_grid_buttons);
}

bool GraphEdit::is_showing_grid_buttons() const {
	return show_grid_buttons;
}

void GraphEdit::set_show_minimap_button(bool in_hidden) {
	show_minimap_button = in_hidden;
	minimap_button->set_visible(show_minimap_button);
}

bool GraphEdit::is_showing_minimap_button() const {
	return show_minimap_button;
}

void GraphEdit::set_show_arrange_button(bool in_hidden) {
	show_arrange_button = in_hidden;
	arrange_button->set_visible(show_arrange_button);
}

bool GraphEdit::is_showing_arrange_button() const {
	return show_arrange_button;
}

void GraphEdit::override_connections_shader(const Ref<Shader> &in_shader) {
	RETURN_IF_NULL_MSG(connections_layer, "connections_layer is missing.");

	connections_shader = in_shader;

	_invalidate_connection_line_cache();
	connections_layer->queue_redraw();
	minimap->queue_redraw();
	member_callable(this, &GraphEdit::_update_top_connection_layer).call_deferred();
}

void GraphEdit::_minimap_toggled() {
	minimap->set_visible(is_minimap_enabled());
	if (is_minimap_enabled()) {
		minimap->queue_redraw();
	}
}

void GraphEdit::set_connection_lines_curvature(float in_curvature) {
	RETURN_IF_NULL_MSG(connections_layer, "connections_layer is missing.");

	lines_curvature = in_curvature;
	_invalidate_connection_line_cache();
	connections_layer->queue_redraw();
	queue_redraw();
}

float GraphEdit::get_connection_lines_curvature() const {
	return lines_curvature;
}

void GraphEdit::set_connection_lines_thickness(float in_thickness) {
	RETURN_IF_NULL_MSG(connections_layer, "connections_layer is missing.");
	RETURN_IF_MSG(in_thickness < 0, "Connection lines thickness must be greater than or equal to 0.");

	if (lines_thickness == in_thickness) {
		return;
	}
	lines_thickness = in_thickness;
	_invalidate_connection_line_cache();
	connections_layer->queue_redraw();
	queue_redraw();
}

float GraphEdit::get_connection_lines_thickness() const {
	return lines_thickness;
}

void GraphEdit::set_connection_lines_antialiased(bool in_antialiased) {
	RETURN_IF_NULL_MSG(connections_layer, "connections_layer is missing.");

	if (lines_antialiased == in_antialiased) {
		return;
	}
	lines_antialiased = in_antialiased;
	_invalidate_connection_line_cache();
	connections_layer->queue_redraw();
	queue_redraw();
}

bool GraphEdit::is_connection_lines_antialiased() const {
	return lines_antialiased;
}

HBoxContainer *GraphEdit::get_menu_hbox() {
	return menu_hbox;
}

Ref<ViewPanner> GraphEdit::get_panner() {
	return panner;
}

void GraphEdit::set_warped_panning(bool in_warped) {
	warped_panning = in_warped;
	update_warped_panning();
}

void GraphEdit::update_warped_panning() {
	panner->setup_warped_panning(this, warped_panning);
}

void GraphEdit::arrange_nodes() {
	arranger->arrange_nodes();
}

void GraphEdit::register_members() {
	ClassRegistry::bind_method(D_METHOD("connect_node", "from_node", "from_port", "to_node", "to_port", "keep_alive"), &GraphEdit::connect_node, DEFVAL(false));
	ClassRegistry::bind_method(D_METHOD("is_node_connected", "from_node", "from_port", "to_node", "to_port"), &GraphEdit::is_node_connected);
	ClassRegistry::bind_method(D_METHOD("disconnect_node", "from_node", "from_port", "to_node", "to_port"), &GraphEdit::disconnect_node);
	ClassRegistry::bind_method(D_METHOD("set_connection_activity", "from_node", "from_port", "to_node", "to_port", "amount"), &GraphEdit::set_connection_activity);
	ClassRegistry::bind_method(D_METHOD("set_connections", "connections"), &GraphEdit::set_connections);
	ClassRegistry::bind_method(D_METHOD("get_connection_list"), &GraphEdit::_get_connection_list);
	ClassRegistry::bind_method(D_METHOD("get_connection_count", "from_node", "from_port"), &GraphEdit::get_connection_count);
	ClassRegistry::bind_method(D_METHOD("get_closest_connection_at_point", "point", "max_distance"), &GraphEdit::_get_closest_connection_at_point, DEFVAL(4.0));
	ClassRegistry::bind_method(D_METHOD("get_connection_list_from_node", "node"), &GraphEdit::_get_connection_list_from_node);
	ClassRegistry::bind_method(D_METHOD("get_connections_intersecting_with_rect", "rect"), &GraphEdit::_get_connections_intersecting_with_rect);
	ClassRegistry::bind_method(D_METHOD("clear_connections"), &GraphEdit::clear_connections);
	ClassRegistry::bind_method(D_METHOD("force_connection_drag_end"), &GraphEdit::force_connection_drag_end);
	ClassRegistry::bind_method(D_METHOD("get_scroll_offset"), &GraphEdit::get_scroll_offset);
	ClassRegistry::bind_method(D_METHOD("set_scroll_offset", "offset"), &GraphEdit::set_scroll_offset);

	ClassRegistry::bind_method(D_METHOD("add_valid_right_disconnect_type", "type"), &GraphEdit::add_valid_right_disconnect_type);
	ClassRegistry::bind_method(D_METHOD("remove_valid_right_disconnect_type", "type"), &GraphEdit::remove_valid_right_disconnect_type);
	ClassRegistry::bind_method(D_METHOD("add_valid_left_disconnect_type", "type"), &GraphEdit::add_valid_left_disconnect_type);
	ClassRegistry::bind_method(D_METHOD("remove_valid_left_disconnect_type", "type"), &GraphEdit::remove_valid_left_disconnect_type);
	ClassRegistry::bind_method(D_METHOD("add_valid_connection_type", "from_type", "to_type"), &GraphEdit::add_valid_connection_type);
	ClassRegistry::bind_method(D_METHOD("remove_valid_connection_type", "from_type", "to_type"), &GraphEdit::remove_valid_connection_type);
	ClassRegistry::bind_method(D_METHOD("is_valid_connection_type", "from_type", "to_type"), &GraphEdit::is_valid_connection_type);
	ClassRegistry::bind_method(D_METHOD("get_connection_line", "from_node", "to_node"), &GraphEdit::get_connection_line);

	ClassRegistry::bind_method(D_METHOD("attach_graph_element_to_frame", "element", "frame"), &GraphEdit::attach_graph_element_to_frame);
	ClassRegistry::bind_method(D_METHOD("detach_graph_element_from_frame", "element"), &GraphEdit::detach_graph_element_from_frame);
	ClassRegistry::bind_method(D_METHOD("get_element_frame", "element"), &GraphEdit::get_element_frame);
	ClassRegistry::bind_method(D_METHOD("get_attached_nodes_of_frame", "frame"), &GraphEdit::get_attached_nodes_of_frame);

	ClassRegistry::bind_method(D_METHOD("set_panning_scheme", "scheme"), &GraphEdit::set_panning_scheme);
	ClassRegistry::bind_method(D_METHOD("get_panning_scheme"), &GraphEdit::get_panning_scheme);

	ClassRegistry::bind_method(D_METHOD("set_zoom", "zoom"), &GraphEdit::set_zoom);
	ClassRegistry::bind_method(D_METHOD("get_zoom"), &GraphEdit::get_zoom);

	ClassRegistry::bind_method(D_METHOD("set_zoom_min", "zoom_min"), &GraphEdit::set_zoom_min);
	ClassRegistry::bind_method(D_METHOD("get_zoom_min"), &GraphEdit::get_zoom_min);

	ClassRegistry::bind_method(D_METHOD("set_zoom_max", "zoom_max"), &GraphEdit::set_zoom_max);
	ClassRegistry::bind_method(D_METHOD("get_zoom_max"), &GraphEdit::get_zoom_max);

	ClassRegistry::bind_method(D_METHOD("set_zoom_step", "zoom_step"), &GraphEdit::set_zoom_step);
	ClassRegistry::bind_method(D_METHOD("get_zoom_step"), &GraphEdit::get_zoom_step);

	ClassRegistry::bind_method(D_METHOD("set_show_grid", "enable"), &GraphEdit::set_show_grid);
	ClassRegistry::bind_method(D_METHOD("is_showing_grid"), &GraphEdit::is_showing_grid);

	ClassRegistry::bind_method(D_METHOD("set_grid_pattern", "pattern"), &GraphEdit::set_grid_pattern);
	ClassRegistry::bind_method(D_METHOD("get_grid_pattern"), &GraphEdit::get_grid_pattern);

	ClassRegistry::bind_method(D_METHOD("set_snapping_enabled", "enable"), &GraphEdit::set_snapping_enabled);
	ClassRegistry::bind_method(D_METHOD("is_snapping_enabled"), &GraphEdit::is_snapping_enabled);

	ClassRegistry::bind_method(D_METHOD("set_snapping_distance", "pixels"), &GraphEdit::set_snapping_distance);
	ClassRegistry::bind_method(D_METHOD("get_snapping_distance"), &GraphEdit::get_snapping_distance);

	ClassRegistry::bind_method(D_METHOD("set_connection_lines_curvature", "curvature"), &GraphEdit::set_connection_lines_curvature);
	ClassRegistry::bind_method(D_METHOD("get_connection_lines_curvature"), &GraphEdit::get_connection_lines_curvature);

	ClassRegistry::bind_method(D_METHOD("set_connection_lines_thickness", "pixels"), &GraphEdit::set_connection_lines_thickness);
	ClassRegistry::bind_method(D_METHOD("get_connection_lines_thickness"), &GraphEdit::get_connection_lines_thickness);

	ClassRegistry::bind_method(D_METHOD("set_connection_lines_antialiased", "pixels"), &GraphEdit::set_connection_lines_antialiased);
	ClassRegistry::bind_method(D_METHOD("is_connection_lines_antialiased"), &GraphEdit::is_connection_lines_antialiased);

	ClassRegistry::bind_method(D_METHOD("set_minimap_size", "size"), &GraphEdit::set_minimap_size);
	ClassRegistry::bind_method(D_METHOD("get_minimap_size"), &GraphEdit::get_minimap_size);
	ClassRegistry::bind_method(D_METHOD("set_minimap_opacity", "opacity"), &GraphEdit::set_minimap_opacity);
	ClassRegistry::bind_method(D_METHOD("get_minimap_opacity"), &GraphEdit::get_minimap_opacity);

	ClassRegistry::bind_method(D_METHOD("set_minimap_enabled", "enable"), &GraphEdit::set_minimap_enabled);
	ClassRegistry::bind_method(D_METHOD("is_minimap_enabled"), &GraphEdit::is_minimap_enabled);

	ClassRegistry::bind_method(D_METHOD("set_show_menu", "hidden"), &GraphEdit::set_show_menu);
	ClassRegistry::bind_method(D_METHOD("is_showing_menu"), &GraphEdit::is_showing_menu);

	ClassRegistry::bind_method(D_METHOD("set_show_zoom_label", "enable"), &GraphEdit::set_show_zoom_label);
	ClassRegistry::bind_method(D_METHOD("is_showing_zoom_label"), &GraphEdit::is_showing_zoom_label);

	ClassRegistry::bind_method(D_METHOD("set_show_grid_buttons", "hidden"), &GraphEdit::set_show_grid_buttons);
	ClassRegistry::bind_method(D_METHOD("is_showing_grid_buttons"), &GraphEdit::is_showing_grid_buttons);

	ClassRegistry::bind_method(D_METHOD("set_show_zoom_buttons", "hidden"), &GraphEdit::set_show_zoom_buttons);
	ClassRegistry::bind_method(D_METHOD("is_showing_zoom_buttons"), &GraphEdit::is_showing_zoom_buttons);

	ClassRegistry::bind_method(D_METHOD("set_show_minimap_button", "hidden"), &GraphEdit::set_show_minimap_button);
	ClassRegistry::bind_method(D_METHOD("is_showing_minimap_button"), &GraphEdit::is_showing_minimap_button);

	ClassRegistry::bind_method(D_METHOD("set_show_arrange_button", "hidden"), &GraphEdit::set_show_arrange_button);
	ClassRegistry::bind_method(D_METHOD("is_showing_arrange_button"), &GraphEdit::is_showing_arrange_button);

	ClassRegistry::bind_method(D_METHOD("set_right_disconnects", "enable"), &GraphEdit::set_right_disconnects);
	ClassRegistry::bind_method(D_METHOD("is_right_disconnects_enabled"), &GraphEdit::is_right_disconnects_enabled);

	ClassRegistry::bind_method(D_METHOD("set_type_names", "type_names"), &GraphEdit::set_type_names);
	ClassRegistry::bind_method(D_METHOD("get_type_names"), &GraphEdit::get_type_names);

	ORBLIT_VIRTUAL_BIND(_is_in_input_hotzone, "in_node", "in_port", "mouse_position");
	ORBLIT_VIRTUAL_BIND(_is_in_output_hotzone, "in_node", "in_port", "mouse_position");

	ClassRegistry::bind_method(D_METHOD("get_menu_hbox"), &GraphEdit::get_menu_hbox);

	ClassRegistry::bind_method(D_METHOD("arrange_nodes"), &GraphEdit::arrange_nodes);

	ClassRegistry::bind_method(D_METHOD("set_selected", "node"), &GraphEdit::set_selected);

	ORBLIT_VIRTUAL_BIND(_get_connection_line, "from_position", "to_position")
	ORBLIT_VIRTUAL_BIND(_is_node_hover_valid, "from_node", "from_port", "to_node", "to_port");

	ADD_PROPERTY(PropertyInfo(Variant::VECTOR2, "scroll_offset", PROPERTY_HINT_NONE, "suffix:px"), "set_scroll_offset", "get_scroll_offset");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "show_grid"), "set_show_grid", "is_showing_grid");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "grid_pattern", PROPERTY_HINT_ENUM, "Lines,Dots"), "set_grid_pattern", "get_grid_pattern");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "snapping_enabled"), "set_snapping_enabled", "is_snapping_enabled");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "snapping_distance", PROPERTY_HINT_NONE, "suffix:px"), "set_snapping_distance", "get_snapping_distance");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "panning_scheme", PROPERTY_HINT_ENUM, "Scroll Zooms,Scroll Pans"), "set_panning_scheme", "get_panning_scheme");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "right_disconnects"), "set_right_disconnects", "is_right_disconnects_enabled");

	ADD_PROPERTY(PropertyInfo(Variant::DICTIONARY, "type_names", PROPERTY_HINT_DICTIONARY_TYPE, "int;String"), "set_type_names", "get_type_names");

	ADD_GROUP("Connection Lines", "connection_lines");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "connection_lines_curvature"), "set_connection_lines_curvature", "get_connection_lines_curvature");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "connection_lines_thickness", PROPERTY_HINT_RANGE, "0,100,0.1,suffix:px"), "set_connection_lines_thickness", "get_connection_lines_thickness");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "connection_lines_antialiased"), "set_connection_lines_antialiased", "is_connection_lines_antialiased");
	ADD_PROPERTY(PropertyInfo(Variant::ARRAY, "connections", PROPERTY_HINT_ARRAY_TYPE, vformat("%s/%s:%s", Variant::DICTIONARY, PROPERTY_HINT_NONE, String())), "set_connections", "get_connection_list");

	ADD_GROUP("Zoom", "");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "zoom"), "set_zoom", "get_zoom");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "zoom_min"), "set_zoom_min", "get_zoom_min");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "zoom_max"), "set_zoom_max", "get_zoom_max");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "zoom_step"), "set_zoom_step", "get_zoom_step");

	ADD_GROUP("Minimap", "minimap_");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "minimap_enabled", PROPERTY_HINT_GROUP_ENABLE), "set_minimap_enabled", "is_minimap_enabled");
	ADD_PROPERTY(PropertyInfo(Variant::VECTOR2, "minimap_size", PROPERTY_HINT_NONE, "suffix:px"), "set_minimap_size", "get_minimap_size");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "minimap_opacity"), "set_minimap_opacity", "get_minimap_opacity");

	ADD_GROUP("Toolbar Menu", "");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "show_menu"), "set_show_menu", "is_showing_menu");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "show_zoom_label"), "set_show_zoom_label", "is_showing_zoom_label");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "show_zoom_buttons"), "set_show_zoom_buttons", "is_showing_zoom_buttons");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "show_grid_buttons"), "set_show_grid_buttons", "is_showing_grid_buttons");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "show_minimap_button"), "set_show_minimap_button", "is_showing_minimap_button");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "show_arrange_button"), "set_show_arrange_button", "is_showing_arrange_button");

	ADD_SIGNAL(MethodInfo("connection_request", PropertyInfo(Variant::STRING_NAME, "from_node"), PropertyInfo(Variant::INT, "from_port"), PropertyInfo(Variant::STRING_NAME, "to_node"), PropertyInfo(Variant::INT, "to_port")));
	ADD_SIGNAL(MethodInfo("disconnection_request", PropertyInfo(Variant::STRING_NAME, "from_node"), PropertyInfo(Variant::INT, "from_port"), PropertyInfo(Variant::STRING_NAME, "to_node"), PropertyInfo(Variant::INT, "to_port")));
	ADD_SIGNAL(MethodInfo("connection_to_empty", PropertyInfo(Variant::STRING_NAME, "from_node"), PropertyInfo(Variant::INT, "from_port"), PropertyInfo(Variant::VECTOR2, "release_position")));
	ADD_SIGNAL(MethodInfo("connection_from_empty", PropertyInfo(Variant::STRING_NAME, "to_node"), PropertyInfo(Variant::INT, "to_port"), PropertyInfo(Variant::VECTOR2, "release_position")));
	ADD_SIGNAL(MethodInfo("connection_drag_started", PropertyInfo(Variant::STRING_NAME, "from_node"), PropertyInfo(Variant::INT, "from_port"), PropertyInfo(Variant::BOOL, "is_output")));
	ADD_SIGNAL(MethodInfo("connection_drag_ended"));

	ADD_SIGNAL(MethodInfo("copy_nodes_request"));
	ADD_SIGNAL(MethodInfo("cut_nodes_request"));
	ADD_SIGNAL(MethodInfo("paste_nodes_request"));
	ADD_SIGNAL(MethodInfo("duplicate_nodes_request"));
	ADD_SIGNAL(MethodInfo("delete_nodes_request", PropertyInfo(Variant::ARRAY, "nodes", PROPERTY_HINT_ARRAY_TYPE, "StringName")));

	ADD_SIGNAL(MethodInfo("node_selected", PropertyInfo(Variant::OBJECT, "node", PROPERTY_HINT_RESOURCE_TYPE, Entity::get_static_class_name())));
	ADD_SIGNAL(MethodInfo("node_deselected", PropertyInfo(Variant::OBJECT, "node", PROPERTY_HINT_RESOURCE_TYPE, Entity::get_static_class_name())));
	ADD_SIGNAL(MethodInfo("frame_rect_changed", PropertyInfo(Variant::OBJECT, "frame", PROPERTY_HINT_RESOURCE_TYPE, GraphFrame::get_static_class_name()), PropertyInfo(Variant::RECT2, "new_rect")));

	ADD_SIGNAL(MethodInfo("popup_request", PropertyInfo(Variant::VECTOR2, "at_position")));

	ADD_SIGNAL(MethodInfo("begin_node_move"));
	ADD_SIGNAL(MethodInfo("end_node_move"));
	ADD_SIGNAL(MethodInfo("graph_elements_linked_to_frame_request", PropertyInfo(Variant::ARRAY, "elements"), PropertyInfo(Variant::STRING_NAME, "frame")));
	ADD_SIGNAL(MethodInfo("scroll_offset_changed", PropertyInfo(Variant::VECTOR2, "offset")));

	BIND_ENUM_VALUE(SCROLL_ZOOMS);
	BIND_ENUM_VALUE(SCROLL_PANS);

	BIND_ENUM_VALUE(GRID_PATTERN_LINES);
	BIND_ENUM_VALUE(GRID_PATTERN_DOTS);

	BIND_THEME_ITEM(Theme::DATA_TYPE_STYLEBOX, GraphEdit, panel);
	BIND_THEME_ITEM(Theme::DATA_TYPE_STYLEBOX, GraphEdit, panel_focus);
	BIND_THEME_ITEM(Theme::DATA_TYPE_COLOR, GraphEdit, grid_major);
	BIND_THEME_ITEM(Theme::DATA_TYPE_COLOR, GraphEdit, grid_minor);

	BIND_THEME_ITEM_CUSTOM(Theme::DATA_TYPE_COLOR, GraphEdit, activity_color, "activity");
	BIND_THEME_ITEM(Theme::DATA_TYPE_COLOR, GraphEdit, connection_hover_tint_color);
	BIND_THEME_ITEM(Theme::DATA_TYPE_CONSTANT, GraphEdit, connection_hover_thickness);
	BIND_THEME_ITEM(Theme::DATA_TYPE_COLOR, GraphEdit, connection_valid_target_tint_color);
	BIND_THEME_ITEM(Theme::DATA_TYPE_COLOR, GraphEdit, connection_rim_color);
	BIND_THEME_ITEM(Theme::DATA_TYPE_COLOR, GraphEdit, selection_fill);
	BIND_THEME_ITEM(Theme::DATA_TYPE_COLOR, GraphEdit, selection_stroke);

	BIND_THEME_ITEM(Theme::DATA_TYPE_STYLEBOX, GraphEdit, menu_panel);

	BIND_THEME_ITEM(Theme::DATA_TYPE_ICON, GraphEdit, zoom_in);
	BIND_THEME_ITEM(Theme::DATA_TYPE_ICON, GraphEdit, zoom_out);
	BIND_THEME_ITEM(Theme::DATA_TYPE_ICON, GraphEdit, zoom_reset);

	BIND_THEME_ITEM(Theme::DATA_TYPE_ICON, GraphEdit, snapping_toggle);
	BIND_THEME_ITEM(Theme::DATA_TYPE_ICON, GraphEdit, grid_toggle);
	BIND_THEME_ITEM(Theme::DATA_TYPE_ICON, GraphEdit, minimap_toggle);
	BIND_THEME_ITEM(Theme::DATA_TYPE_ICON, GraphEdit, layout);

	BIND_THEME_ITEM(Theme::DATA_TYPE_CONSTANT, GraphEdit, port_hotzone_inner_extent);
	BIND_THEME_ITEM(Theme::DATA_TYPE_CONSTANT, GraphEdit, port_hotzone_outer_extent);

	ADD_CLASS_DEPENDENCY("Button");
	ADD_CLASS_DEPENDENCY("GraphFrame");
	ADD_CLASS_DEPENDENCY("GraphNode");
	ADD_CLASS_DEPENDENCY("HScrollBar");
	ADD_CLASS_DEPENDENCY("SpinBox");
	ADD_CLASS_DEPENDENCY("VScrollBar");
}

/* Construction. */

// Back to front: grid, frames, connection lines, nodes, the dragged line, then the top layer.
void GraphEdit::_create_layers() {
	top_layer = heap_new(Control);
	top_layer->set_name(StringName("_top_layer"));
	add_child(top_layer, false, INTERNAL_MODE_BACK);
	top_layer->set_mouse_filter(MOUSE_FILTER_IGNORE);
	top_layer->set_anchors_and_offsets_preset(Control::PRESET_FULL_RECT);
	top_layer->set_use_parent_material(true);
	top_layer->connect(SCENE_NAME(draw), member_callable(this, &GraphEdit::_top_layer_draw));
	top_layer->connect(SCENE_NAME(focus_exited), member_callable(panner.ptr(), &ViewPanner::release_pan_key));

	// Not internal, so frames can be ordered below it.
	connections_layer = heap_new(Control);
	add_child(connections_layer, false);
	connections_layer->connect(SCENE_NAME(draw), member_callable(this, &GraphEdit::_update_connections));
	connections_layer->set_name(StringName("_connection_layer"));
	// The layer moves with the scroll offset and draws far outside its own rect.
	connections_layer->set_disable_visibility_clip(true);
	connections_layer->set_mouse_filter(MOUSE_FILTER_IGNORE);

	// A layer of its own, because the line shader cannot be applied to the whole top layer.
	connections_shader = default_connections_shader;
	top_connection_layer = heap_new(GraphEditFilter(this));
	add_child(top_connection_layer, false, INTERNAL_MODE_BACK);
	top_connection_layer->set_mouse_filter(MOUSE_FILTER_PASS);
	top_connection_layer->set_anchors_and_offsets_preset(Control::PRESET_FULL_RECT);
	top_connection_layer->connect(SCENE_NAME(gui_input), member_callable(this, &GraphEdit::_top_connection_layer_input));

	dragged_connection_line = heap_new(Line2D);
	dragged_connection_line->set_texture_mode(Line2D::LINE_TEXTURE_STRETCH);
	top_connection_layer->add_child(dragged_connection_line);
}

void GraphEdit::_create_scrollbars() {
	h_scrollbar = heap_new(HScrollBar);
	h_scrollbar->set_name(StringName("_h_scroll"));
	v_scrollbar = heap_new(VScrollBar);
	v_scrollbar->set_name(StringName("_v_scroll"));

	for (ScrollBar *bar : { static_cast<ScrollBar *>(h_scrollbar), static_cast<ScrollBar *>(v_scrollbar) }) {
		bar->set_use_parent_material(true);
		top_layer->add_child(bar);
		bar->set_min(-INITIAL_SCROLL_LIMIT);
		bar->set_max(INITIAL_SCROLL_LIMIT);
		bar->connect(SCENE_NAME(value_changed), member_callable(this, &GraphEdit::_scrollbar_moved));
	}
}

Button *GraphEdit::_add_menu_button(const StringName &in_name, const String &in_tooltip, const Callable &in_action) {
	Button *button = heap_new(Button);
	button->set_name(in_name);
	button->set_theme_type_variation(SCENE_NAME(FlatButton));
	button->set_tooltip_text(in_tooltip);
	button->set_focus_mode(FOCUS_ACCESSIBILITY);
	button->set_use_parent_material(true);
	menu_hbox->add_child(button);
	button->connect(SCENE_NAME(pressed), in_action);
	return button;
}

void GraphEdit::_create_zoom_controls() {
	zoom_label = heap_new(Label);
	zoom_label->set_name(StringName("_zoom_label"));
	zoom_label->set_visible(show_zoom_label);
	zoom_label->set_v_size_flags(Control::SIZE_SHRINK_CENTER);
	zoom_label->set_horizontal_alignment(HORIZONTAL_ALIGNMENT_CENTER);
	zoom_label->set_custom_minimum_size(Size2(48, 0));
	zoom_label->set_use_parent_material(true);
	menu_hbox->add_child(zoom_label);
	_update_zoom_label();

	zoom_minus_button = _add_menu_button("_zoom_minus_button", ETR("Zoom Out"), member_callable(this, &GraphEdit::_zoom_minus));
	zoom_reset_button = _add_menu_button("_zoom_reset_button", ETR("Zoom Reset"), member_callable(this, &GraphEdit::_zoom_reset));
	zoom_plus_button = _add_menu_button("_zoom_plus_button", ETR("Zoom In"), member_callable(this, &GraphEdit::_zoom_plus));
	set_show_zoom_buttons(show_zoom_buttons);
}

void GraphEdit::_create_grid_controls() {
	toggle_grid_button = _add_menu_button("_toggle_grid_button", ETR("Toggle the visual grid."), member_callable(this, &GraphEdit::_show_grid_toggled));
	toggle_grid_button->set_toggle_mode(true);
	toggle_grid_button->set_pressed(true);

	toggle_snapping_button = _add_menu_button("_toggle_snapping_button", ETR("Toggle snapping to the grid."), member_callable(this, &GraphEdit::_snapping_toggled));
	toggle_snapping_button->set_toggle_mode(true);
	toggle_snapping_button->set_pressed(snapping_enabled);
	// Unlike its neighbors, this button keeps its own material.
	toggle_snapping_button->set_use_parent_material(false);

	snapping_distance_spinbox = heap_new(SpinBox);
	snapping_distance_spinbox->set_name(StringName("_snapping_distance_spinbox"));
	snapping_distance_spinbox->set_min(GRID_MIN_SNAPPING_DISTANCE);
	snapping_distance_spinbox->set_max(GRID_MAX_SNAPPING_DISTANCE);
	snapping_distance_spinbox->set_step(1);
	snapping_distance_spinbox->set_value(snapping_distance);
	snapping_distance_spinbox->set_tooltip_text(ETR("Change the snapping distance."));
	snapping_distance_spinbox->set_use_parent_material(true);
	menu_hbox->add_child(snapping_distance_spinbox);
	snapping_distance_spinbox->connect(SCENE_NAME(value_changed), member_callable(this, &GraphEdit::_snapping_distance_changed));
	set_show_grid_buttons(show_grid_buttons);
}

void GraphEdit::_create_menu() {
	menu_panel = heap_new(PanelContainer);
	menu_panel->set_visible(show_menu);
	menu_panel->set_use_parent_material(true);
	top_layer->add_child(menu_panel);
	menu_panel->set_position(Vector2(10, 10));

	menu_hbox = heap_new(HBoxContainer);
	menu_hbox->set_name(StringName("_menu_hbox"));
	menu_panel->add_child(menu_hbox);

	// Buttons appear in the order they are made.
	_create_zoom_controls();
	_create_grid_controls();

	minimap_button = _add_menu_button("_minimap_button", ETR("Toggle the graph minimap."), member_callable(this, &GraphEdit::_minimap_toggled));
	minimap_button->set_toggle_mode(true);
	minimap_button->set_pressed(true);
	set_show_minimap_button(show_minimap_button);

	arrange_button = _add_menu_button("_arrange_button", ETR("Automatically arrange selected nodes."), member_callable(this, &GraphEdit::arrange_nodes));
	set_show_arrange_button(show_arrange_button);
}

void GraphEdit::_create_minimap() {
	minimap = heap_new(GraphEditMinimap(this));
	minimap->set_name(StringName("_minimap"));
	top_layer->add_child(minimap);
	minimap->set_modulate(Color(1, 1, 1, 0.65));
	minimap->set_mouse_filter(MOUSE_FILTER_PASS);
	minimap->set_custom_minimum_size(Vector2(50, 50));
	set_minimap_size(Vector2(240, 160));
	minimap->set_use_parent_material(true);
	minimap->connect(SCENE_NAME(draw), member_callable(this, &GraphEdit::_minimap_draw));
}

GraphEdit::GraphEdit() {
	set_focus_mode(FOCUS_ALL);

	// Eight steps out and four steps in. Text is unreadable far out, but the overview still helps.
	zoom_min = (1 / Math::pow(zoom_step, 8));
	zoom_max = (1 * Math::pow(zoom_step, 4));

	panner.instantiate();
	panner->set_callbacks(member_callable(this, &GraphEdit::_pan_callback), member_callable(this, &GraphEdit::_zoom_callback));

	_create_layers();
	_create_scrollbars();
	_create_menu();
	_create_minimap();

	set_clip_contents(true);

	arranger.instantiate(this);
}
