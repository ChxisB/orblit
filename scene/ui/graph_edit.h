/**************************************************************************/
/*  graph_edit.h                                                          */

#pragma once

#include "scene/resources/shader.h"
#include "scene/ui/box_container.h"
#include "scene/ui/graph_frame.h"
#include "scene/ui/graph_node.h"

class Button;
class GraphEdit;
class GraphEditArranger;
class HScrollBar;
class Label;
class Line2D;
class PanelContainer;
class ScrollBar;
class ShaderMaterial;
class SpinBox;
class StyleBoxFlat;
class ViewPanner;
class VScrollBar;

class GraphEditFilter : public Control {
	ORBLIT_CLASS(GraphEditFilter, Control);

	friend class GraphEdit;
	friend class GraphEditMinimap;

	GraphEdit *ge = nullptr;

	virtual bool has_point(const Point2 &in_point) const override;

public:
	GraphEditFilter(GraphEdit *in_edit);
};

class GraphEditMinimap : public Control {
	ORBLIT_CLASS(GraphEditMinimap, Control);

	friend class GraphEdit;
	friend class GraphEditFilter;

	GraphEdit *ge = nullptr;

	Vector2 minimap_padding;
	Vector2 minimap_offset;
	Vector2 graph_proportions = Vector2(1, 1);
	Vector2 graph_padding = Vector2(0, 0);
	Vector2 camera_position = Vector2(100, 50);
	Vector2 camera_size = Vector2(200, 200);

	bool is_pressing = false;
	bool is_resizing = false;

	struct ThemeCache {
		Ref<StyleBox> panel;
		Ref<StyleBox> node_style;
		Ref<StyleBox> camera_style;

		Ref<Texture2D> resizer;
		Color resizer_color;
	} theme_cache;

	Vector2 _get_render_size();
	Vector2 _get_graph_offset();
	Vector2 _get_graph_size();

	Vector2 _convert_from_graph_position(const Vector2 &in_position);
	Vector2 _convert_to_graph_position(const Vector2 &in_position);

	virtual void gui_input(const Ref<InputEvent> &in_ev) override;

	void _adjust_graph_scroll(const Vector2 &in_offset_arg);
	void _press(const Point2 &in_position);
	void _scroll_to(const Point2 &in_position);
	void _resize_by(const Vector2 &in_relative);

protected:
	static void register_members();

public:
	virtual CursorShape get_cursor_shape(const Point2 &in_pos_arg = Point2i()) const override;

	void update_minimap();
	Rect2 get_camera_rect();

	GraphEditMinimap(GraphEdit *in_edit);
};

class GraphEdit : public Control {
	ORBLIT_CLASS(GraphEdit, Control);

public:
	struct Connection : RefCounted {
		StringName from_node;
		StringName to_node;
		int from_port = 0;
		int to_port = 0;
		float activity = 0.0;
		bool keep_alive = true;

		bool starts_at(const StringName &in_node, int in_port) const;
		bool ends_at(const StringName &in_node, int in_port) const;
		bool joins(const StringName &in_from, int in_from_port, const StringName &in_to, int in_to_port) const;

	private:
		struct Cache {
			bool dirty = true;
			Vector2 from_pos; // In graph space.
			Vector2 to_pos; // In graph space.
			Color from_color;
			Color to_color;
			Rect2 aabb; // In local screen space.
			Line2D *line = nullptr; // In local screen space.
		} _cache;

		friend class GraphEdit;
	};

	// Should be in sync with ControlScheme in ViewPanner.
	enum PanningScheme {
		SCROLL_ZOOMS,
		SCROLL_PANS,
	};

	enum GridPattern {
		GRID_PATTERN_LINES,
		GRID_PATTERN_DOTS
	};

private:
	struct ConnectionType {
		union {
			uint64_t key = 0;
			struct {
				uint32_t type_a;
				uint32_t type_b;
			};
		};

		static uint32_t hash(const ConnectionType &in_conn) {
			return hash_one_uint64(in_conn.key);
		}
		bool operator==(const ConnectionType &in_type_arg) const {
			return key == in_type_arg.key;
		}

		ConnectionType(uint32_t a = 0, uint32_t b = 0) {
			type_a = a;
			type_b = b;
		}
	};

	Label *zoom_label = nullptr;
	Button *zoom_minus_button = nullptr;
	Button *zoom_reset_button = nullptr;
	Button *zoom_plus_button = nullptr;

	Button *toggle_snapping_button = nullptr;
	SpinBox *snapping_distance_spinbox = nullptr;
	Button *toggle_grid_button = nullptr;
	Button *minimap_button = nullptr;
	Button *arrange_button = nullptr;

	HScrollBar *h_scrollbar = nullptr;
	VScrollBar *v_scrollbar = nullptr;

	Ref<ViewPanner> panner;
	bool warped_panning = true;

	bool show_menu = true;
	bool show_zoom_label = false;
	bool show_grid_buttons = true;
	bool show_zoom_buttons = true;
	bool show_minimap_button = true;
	bool show_arrange_button = true;

	bool snapping_enabled = true;
	int snapping_distance = 20;
	float snapping_distance_scale = 1;
	bool show_grid = true;
	GridPattern grid_pattern = GRID_PATTERN_LINES;

	bool keyboard_connecting = false;
	bool connecting = false;
	StringName connecting_from_node;
	bool connecting_from_output = false;
	int connecting_type = 0;
	Color connecting_color;
	Vector2 connecting_to_point; // In local screen space.
	bool connecting_target_valid = false;
	StringName connecting_target_node;
	int connecting_from_port_index = 0;
	int connecting_target_port_index = 0;

	bool just_disconnected = false;
	bool connecting_valid = false;

	Vector2 click_pos;

	PanningScheme panning_scheme = SCROLL_ZOOMS;
	bool dragging = false;
	bool just_selected = false;
	bool moving_selection = false;
	Vector2 drag_accum;

	float zoom = 1.0;
	float zoom_step = 1.2;
	// Proper values set in constructor.
	float zoom_min = 0.0;
	float zoom_max = 0.0;

	Vector2 min_scroll_offset;
	Vector2 max_scroll_offset;
	Vector2 scroll_offset;

	bool box_selecting = false;
	bool box_selection_mode_additive = false;
	Point2 box_selecting_from;
	Point2 box_selecting_to;
	Rect2 box_selecting_rect;
	List<GraphElement *> prev_selected;

	bool setting_scroll_offset = false;
	bool right_disconnects = false;
	bool updating = false;
	bool awaiting_scroll_offset_update = false;

	Vector<Ref<Connection>> connections;
	HashMap<StringName, List<Ref<Connection>>> connection_map;
	Ref<Connection> hovered_connection;

	float lines_thickness = 4.0f;
	float lines_curvature = 0.5f;
	bool lines_antialiased = true;

	PanelContainer *menu_panel = nullptr;
	HBoxContainer *menu_hbox = nullptr;
	Control *connections_layer = nullptr;

	GraphEditFilter *top_connection_layer = nullptr; // Draws a dragged connection. Necessary since the connection line shader can't be applied to the whole top layer.
	Line2D *dragged_connection_line = nullptr;
	Control *top_layer = nullptr; // Used for drawing the box selection rect. Contains the minimap, menu panel and the scrollbars.

	GraphEditMinimap *minimap = nullptr;

	static Ref<Shader> default_connections_shader;
	Ref<Shader> connections_shader;

	Ref<GraphEditArranger> arranger;

	HashSet<ConnectionType, ConnectionType> valid_connection_types;
	HashSet<int> valid_left_disconnect_types;
	HashSet<int> valid_right_disconnect_types;

	struct ThemeCache {
		float base_scale = 1.0;

		Ref<StyleBox> panel;
		Ref<StyleBox> panel_focus;
		Color grid_major;
		Color grid_minor;

		Color activity_color;
		Color connection_hover_tint_color;
		int connection_hover_thickness;
		Color connection_valid_target_tint_color;
		Color connection_rim_color;

		Color selection_fill;
		Color selection_stroke;

		Ref<StyleBox> menu_panel;

		Ref<Texture2D> zoom_in;
		Ref<Texture2D> zoom_out;
		Ref<Texture2D> zoom_reset;

		Ref<Texture2D> snapping_toggle;
		Ref<Texture2D> grid_toggle;
		Ref<Texture2D> minimap_toggle;
		Ref<Texture2D> layout;

		float port_hotzone_inner_extent = 0.0;
		float port_hotzone_outer_extent = 0.0;
	} theme_cache;

	// This separates the children in two layers to ensure the order
	// of both background nodes (e.g frame nodes) and foreground nodes (connectable nodes).
	int background_nodes_separator_idx = 0;

	HashMap<StringName, HashSet<StringName>> frame_attached_nodes;
	HashMap<StringName, StringName> linked_parent_map;

	Dictionary type_names;

	// One side of one port. No node means no port.
	struct PortRef {
		GraphNode *node = nullptr;
		int index = 0;
		bool output = false;
	};

	// An end of the line being dragged, in graph space.
	struct LineEnd {
		Vector2 position;
		int type = 0;
		Color color;
	};

	struct GridSpan {
		Vector2 offset;
		float step = 0;
		Point2i first;
		Point2i count;
	};

	void _create_layers();
	void _create_scrollbars();
	void _create_menu();
	void _create_zoom_controls();
	void _create_grid_controls();
	void _create_minimap();
	Button *_add_menu_button(const StringName &in_name, const String &in_tooltip, const Callable &in_action);

	GraphElement *_get_element(int in_child) const;
	GraphElement *_find_element_at(const Point2 &in_position) const;
	GraphFrame *_find_drop_frame(const Point2 &in_position, const Vector<GraphElement *> &in_dragged) const;
	TypedArray<StringName> _get_selected_names() const;
	Rect2 _get_scrollable_rect() const;

	void _queue_scroll_offset_update();
	void _queue_top_connection_update();
	void _queue_graph_redraw();
	void _queue_selection_redraw();
	void _queue_top_layer_raise();

	void _adopt_element(GraphElement *in_element);
	void _adopt_node(GraphNode *in_node);
	void _adopt_frame(GraphFrame *in_frame);
	void _release_element(GraphElement *in_element);
	void _release_node(GraphNode *in_node);
	void _leave_parent_frame(const StringName &in_element);
	void _orphan_attached_elements(const StringName &in_frame);
	void _raise_frame_tree(GraphFrame *in_root);
	void _update_parent_frame(const StringName &in_element);
	void _fit_frame(GraphFrame *in_frame, const Rect2 &in_content);

	void _apply_theme();
	void _anchor_scrollbars();

	void _handle_motion(const Ref<InputEventMouseMotion> &in_motion);
	bool _try_handle_button(const Ref<InputEventMouseButton> &in_button);
	void _handle_right_press(const Point2 &in_position);
	bool _try_press_left(const Ref<InputEventMouseButton> &in_button);
	bool _try_request(const Ref<InputEvent> &in_ev, const StringName &in_action, const StringName &in_signal);
	void _press_element(GraphElement *in_element);
	void _select_only(GraphElement *in_element);
	void _grab_selected_elements();
	Vector2 _get_drag_target(GraphElement *in_element, Key in_snap_key) const;
	void _drag_selection(const Vector2 &in_relative);
	void _drag_element(GraphElement *in_element);
	void _finish_drag(const Point2 &in_position);
	void _deselect_elements_at(const Point2 &in_position);
	void _release_dragged_elements();
	void _finish_selection_move(const Point2 &in_position);
	void _begin_box_selection(const Ref<InputEventMouseButton> &in_button);
	void _remember_selection();
	void _update_box_selection(const Point2 &in_to);
	void _cancel_box_selection();
	void _finish_box_selection();

	Vector2i _get_port_hit_size(GraphNode *in_node, int in_slot) const;
	int _get_port_count(GraphNode *in_node, bool in_output) const;
	int _get_port_type(const PortRef &in_port) const;
	Color _get_port_color(const PortRef &in_port) const;
	Vector2 _get_port_offset(const PortRef &in_port) const;
	Vector2 _get_port_position(const PortRef &in_port) const;
	bool _is_over_port(const PortRef &in_port, const Vector2 &in_point);
	int _find_port_on(GraphNode *in_node, bool in_output, const Vector2 &in_point);
	PortRef _find_port_at(const Vector2 &in_point);
	bool _is_over_node_control(const Vector2 &in_point);

	void _press_port(const Point2 &in_position);
	void _start_connection_at(const PortRef &in_port);
	void _set_connection_source(const PortRef &in_port, const Vector2 &in_to_point);
	bool _try_pick_up_connection(const PortRef &in_port, const Vector2 &in_at);
	void _pick_up_connection(const Ref<Connection> &in_connection, const PortRef &in_far_end, const Vector2 &in_at);
	void _drag_connection_to(const Point2 &in_position);
	void _snap_to_target_port(const Point2 &in_position);
	int _find_target_port(GraphNode *in_node, bool in_output, const Vector2 &in_point);
	bool _accepts_connection(const PortRef &in_port) const;
	bool _is_hover_allowed(const PortRef &in_port);
	void _set_connection_target(const PortRef &in_port);
	void _aim_at(const PortRef &in_port);
	void _release_connection(const Point2 &in_position);
	void _report_connection_end(const Vector2 &in_release_position);
	void _draw_dragged_line(const LineEnd &in_output, const LineEnd &in_input);

	Line2D *_add_connection_line(const Connection &in_connection);
	void _forget_connection(const Ref<Connection> &in_connection);
	void _mark_connections_dirty(const StringName &in_node);
	void _append_connection_text(String &io_text, const StringName &in_other, const String &in_format, int in_other_port) const;
	static Dictionary _describe_connection(const Connection &in_connection);
	Vector<Vector2> _get_zoomed_line(const Connection &in_connection) const;
	void _rebuild_connection_line(Connection &io_connection, GraphNode *in_from, GraphNode *in_to);
	bool _try_rebuild_connection(const Ref<Connection> &in_connection, LocalVector<Ref<Connection>> &io_dead);
	void _paint_connection(const Ref<Connection> &in_connection);
	void _apply_activity(const Connection &in_connection, Color &io_from, Color &io_to) const;
	void _set_line_shader(const Ref<ShaderMaterial> &in_material, int in_from_type, int in_to_type);

	Rect2 _get_minimap_element_rect(GraphElement *in_element);
	Ref<StyleBoxFlat> _make_minimap_style(const Color &in_color) const;
	void _draw_minimap_frames();
	void _draw_minimap_nodes();
	void _draw_minimap_connections();

	Color _get_grid_line_color(int in_line) const;
	void _draw_grid_lines(const GridSpan &in_span);
	void _draw_grid_dots(const GridSpan &in_span);
	void _draw_grid_dot(const GridSpan &in_span, const Point2i &in_cell, const Color &in_color);
	void _draw_minor_dots(const GridSpan &in_span, const Color &in_color);
	void _draw_major_dots(const GridSpan &in_span);

	void _pan_callback(Vector2 in_scroll_vec, Ref<InputEvent> in_event);
	void _zoom_callback(float in_zoom_factor, Vector2 in_origin, Ref<InputEvent> in_event);

	void _zoom_minus();
	void _zoom_reset();
	void _zoom_plus();
	void _update_zoom_label();

	void _graph_element_selected(Entity *in_node_arg);
	void _graph_element_deselected(Entity *in_node_arg);
	void _graph_element_visibility_changed(GraphElement *in_graph_element);
	void _graph_element_resize_request(const Vector2 &in_new_minsize, Entity *in_node_arg);
	void _graph_frame_autoshrink_changed(const Vector2 &in_new_minsize, GraphFrame *in_frame_arg);
	void _graph_element_moved(Entity *in_node_arg);
	void _graph_node_slot_updated(int in_index, Entity *in_node_arg);
	void _graph_node_rect_changed(GraphNode *in_node_arg);

	void _ensure_node_order_from_root(const StringName &in_node_arg);
	void _ensure_node_order_from(Entity *in_node_arg);

	void _update_scrollbars();
	void _update_scroll_offset();
	void _scrollbar_moved(double);
	virtual void gui_input(const Ref<InputEvent> &in_ev) override;
	void _top_connection_layer_input(const Ref<InputEvent> &in_ev);

	float _get_shader_line_width();
	void _draw_minimap_connection_line(const Vector2 &in_from_graph_position, const Vector2 &in_to_graph_position, const Color &in_from_color, const Color &in_to_color);
	void _invalidate_connection_line_cache();
	void _update_top_connection_layer();
	void _update_connections();

	void _top_layer_draw();
	void _minimap_draw();
	void _draw_grid();

	bool is_in_port_hotzone(const Vector2 &in_pos_arg, const Vector2 &in_mouse_pos, const Vector2i &in_port_size, bool in_left_arg);

	void set_connections(const TypedArray<Dictionary> &in_connections);
	TypedArray<Dictionary> _get_connection_list() const;
	Dictionary _get_closest_connection_at_point(const Vector2 &in_point, float in_max_distance = 4.0) const;
	TypedArray<Dictionary> _get_connections_intersecting_with_rect(const Rect2 &in_rect_arg) const;
	TypedArray<Dictionary> _get_connection_list_from_node(const StringName &in_node_arg) const;

	Rect2 _compute_shrinked_frame_rect(const GraphFrame *in_frame_arg);
	void _set_drag_frame_attached_nodes(GraphFrame *in_frame_arg, bool in_drag);
	void _set_position_of_frame_attached_nodes(GraphFrame *in_frame_arg);

	friend class GraphEditFilter;
	bool _filter_input(const Point2 &in_point);
	void _snapping_toggled();
	void _snapping_distance_changed(double);
	void _show_grid_toggled();

	friend class GraphEditMinimap;
	void _minimap_toggled();

	bool _check_clickable_control(Control *in_control, const Vector2 &out_mouse_pos, const Vector2 &in_offset_arg);

protected:
	virtual void _update_theme_item_cache() override;

	virtual void add_child_notify(Entity *in_child) override;
	virtual void remove_child_notify(Entity *in_child) override;

	void _notification(int in_what);
	static void register_members();

	virtual bool is_in_input_hotzone(GraphNode *in_graph_node, int in_port_idx, const Vector2 &in_mouse_pos, const Vector2i &in_port_size);
	virtual bool is_in_output_hotzone(GraphNode *in_graph_node, int in_port_idx, const Vector2 &in_mouse_pos, const Vector2i &in_port_size);

	ORBLIT_VIRTUAL2RC(Vector<Vector2>, _get_connection_line, Vector2, Vector2)
	ORBLIT_VIRTUAL3R(bool, _is_in_input_hotzone, Object *, int, Vector2)
	ORBLIT_VIRTUAL3R(bool, _is_in_output_hotzone, Object *, int, Vector2)
	ORBLIT_VIRTUAL4R(bool, _is_node_hover_valid, StringName, int, StringName, int);

public:
	static void init_shaders();
	static void finish_shaders();

	virtual CursorShape get_cursor_shape(const Point2 &in_pos_arg = Point2i()) const override;

	void key_input(const Ref<InputEvent> &in_ev);

	// Public because undo and redo call it.
	void _update_graph_frame(GraphFrame *in_frame_arg);

	// Connection related methods.
	Error connect_node(const StringName &in_from, int in_from_port, const StringName &in_to, int in_to_port, bool keep_alive = false);
	bool is_node_connected(const StringName &in_from, int in_from_port, const StringName &in_to, int in_to_port);
	int get_connection_count(const StringName &in_node_arg, int in_port_arg);
	GraphNode *get_input_connection_target(const StringName &in_node_arg, int in_port_arg);
	GraphNode *get_output_connection_target(const StringName &in_node_arg, int in_port_arg);
	String get_connections_description(const StringName &in_node_arg, int in_port_arg);
	void disconnect_node(const StringName &in_from, int in_from_port, const StringName &in_to, int in_to_port);

	void force_connection_drag_end();
	const Vector<Ref<Connection>> &get_connections() const;
	void clear_connections();
	virtual PackedVector2Array get_connection_line(const Vector2 &in_from, const Vector2 &in_to) const;
	Ref<Connection> get_closest_connection_at_point(const Vector2 &in_point, float in_max_distance = 4.0) const;
	List<Ref<Connection>> get_connections_intersecting_with_rect(const Rect2 &in_rect_arg) const;

	bool is_keyboard_connecting() const { return keyboard_connecting; }
	void start_keyboard_connecting(GraphNode *in_node_arg, int in_in_port, int in_out_port);
	void end_keyboard_connecting(GraphNode *in_node_arg, int in_in_port, int in_out_port);

	Dictionary get_type_names() const;
	void set_type_names(const Dictionary &in_names);

	virtual bool is_node_hover_valid(const StringName &in_from, int in_from_port, const StringName &in_to, int in_to_port);

	void set_connection_activity(const StringName &in_from, int in_from_port, const StringName &in_to, int in_to_port, float in_activity);
	void reset_all_connection_activity();

	void add_valid_connection_type(int in_type_arg, int in_with_type);
	void remove_valid_connection_type(int in_type_arg, int in_with_type);
	bool is_valid_connection_type(int in_type_arg, int in_with_type) const;

	// GraphFrame related methods.
	void attach_graph_element_to_frame(const StringName &in_graph_element, const StringName &in_parent_frame);
	void detach_graph_element_from_frame(const StringName &in_graph_element);
	GraphFrame *get_element_frame(const StringName &in_attached_graph_element);
	TypedArray<StringName> get_attached_nodes_of_frame(const StringName &in_graph_frame);

	void set_panning_scheme(PanningScheme in_scheme);
	PanningScheme get_panning_scheme() const;

	void set_zoom(float in_zoom);
	void set_zoom_custom(float in_zoom, const Vector2 &in_center);
	float get_zoom() const;

	void set_zoom_min(float in_zoom_min);
	float get_zoom_min() const;

	void set_zoom_max(float in_zoom_max);
	float get_zoom_max() const;

	void set_zoom_step(float in_zoom_step);
	float get_zoom_step() const;

	void set_minimap_size(Vector2 in_size_arg);
	Vector2 get_minimap_size() const;
	void set_minimap_opacity(float in_opacity);
	float get_minimap_opacity() const;

	void set_minimap_enabled(bool in_enable);
	bool is_minimap_enabled() const;

	void set_show_menu(bool in_hidden);
	bool is_showing_menu() const;
	void set_show_zoom_label(bool in_hidden);
	bool is_showing_zoom_label() const;
	void set_show_grid_buttons(bool in_hidden);
	bool is_showing_grid_buttons() const;
	void set_show_zoom_buttons(bool in_hidden);
	bool is_showing_zoom_buttons() const;
	void set_show_minimap_button(bool in_hidden);
	bool is_showing_minimap_button() const;
	void set_show_arrange_button(bool in_hidden);
	bool is_showing_arrange_button() const;

	Control *get_top_layer() const { return top_layer; }
	GraphEditMinimap *get_minimap() const { return minimap; }

	void override_connections_shader(const Ref<Shader> &in_shader);

	void set_right_disconnects(bool in_enable);
	bool is_right_disconnects_enabled() const;

	void add_valid_right_disconnect_type(int in_type_arg);
	void remove_valid_right_disconnect_type(int in_type_arg);

	void add_valid_left_disconnect_type(int in_type_arg);
	void remove_valid_left_disconnect_type(int in_type_arg);

	void set_scroll_offset(const Vector2 &in_ofs);
	Vector2 get_scroll_offset() const;

	void set_selected(Entity *in_child);

	void set_snapping_enabled(bool in_enable);
	bool is_snapping_enabled() const;

	void set_snapping_distance(int in_snapping_distance);
	int get_snapping_distance() const;

	void set_snapping_distance_scale(float in_snapping_distance_scale);
	float get_snapping_distance_scale() const;

	void set_show_grid(bool in_enable);
	bool is_showing_grid() const;

	void set_grid_pattern(GridPattern in_pattern);
	GridPattern get_grid_pattern() const;

	void set_connection_lines_curvature(float in_curvature);
	float get_connection_lines_curvature() const;

	void set_connection_lines_thickness(float in_thickness);
	float get_connection_lines_thickness() const;

	void set_connection_lines_antialiased(bool in_antialiased);
	bool is_connection_lines_antialiased() const;

	HBoxContainer *get_menu_hbox();
	Ref<ViewPanner> get_panner();
	void set_warped_panning(bool in_warped);
	void update_warped_panning();

	void arrange_nodes();

	GraphEdit();
};

DECLARE_VARIANT_ENUM(GraphEdit::PanningScheme);
DECLARE_VARIANT_ENUM(GraphEdit::GridPattern);
