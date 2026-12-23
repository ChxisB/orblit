/**************************************************************************/
/*  graph_node.h                                                          */

#pragma once

#include "scene/ui/graph_element.h"

class HBoxContainer;

class GraphNode : public GraphElement {
	ORBLIT_CLASS(GraphNode, GraphElement);

	friend class GraphEdit;

	struct Slot {
		bool enable_left = false;
		int type_left = 0;
		Color color_left = Color(1, 1, 1, 1);
		Ref<Texture2D> custom_port_icon_left;
		Variant metadata_left;

		bool enable_right = false;
		int type_right = 0;
		Color color_right = Color(1, 1, 1, 1);
		Ref<Texture2D> custom_port_icon_right;
		Variant metadata_right;

		bool draw_stylebox = true;

		// A default slot is not worth keeping in the table.
		bool is_default() const {
			return !enable_left && type_left == 0 && color_left == Color(1, 1, 1, 1) && custom_port_icon_left.is_null() && metadata_left.get_type() == Variant::NIL &&
					!enable_right && type_right == 0 && color_right == Color(1, 1, 1, 1) && custom_port_icon_right.is_null() && metadata_right.get_type() == Variant::NIL &&
					draw_stylebox;
		}
	};

	struct PortCache {
		Vector2 pos;
		int slot_index;
		int type = 0;
		Color color;
	};

	// A child that fills one slot, while the node shares out its height.
	struct Row {
		Control *control = nullptr;
		bool boxed = true;
		bool stretches = false;
		float stretch_ratio = 0;
		int min_height = 0;
		int max_height = -1; // No limit when negative.
		int height = 0;
	};

	enum CustomAccessibilityAction {
		ACTION_CONNECT_INPUT,
		ACTION_CONNECT_OUTPUT,
		ACTION_FOLLOW_INPUT,
		ACTION_FOLLOW_OUTPUT,
	};
	void _accessibility_action_slot(const Variant &in_data_arg);

	HBoxContainer *titlebar_hbox = nullptr;
	Label *title_label = nullptr;

	String title;

	Vector<PortCache> left_port_cache;
	Vector<PortCache> right_port_cache;

	HashMap<int, Slot> slot_table;
	Vector<int> slot_y_cache;

	Control::FocusMode slots_focus_mode = Control::FOCUS_ACCESSIBILITY;
	int slot_count = 0;
	int selected_slot = -1;

	struct ThemeCache {
		Ref<StyleBox> panel;
		Ref<StyleBox> panel_selected;
		Ref<StyleBox> panel_focus;
		Ref<StyleBox> titlebar;
		Ref<StyleBox> titlebar_selected;
		Ref<StyleBox> slot;
		Ref<StyleBox> slot_selected;

		int separation = 0;
		int port_h_offset = 0;

		Ref<Texture2D> port;
		Ref<Texture2D> resizer;
		Color resizer_color;
	} theme_cache;

	bool port_pos_dirty = true;

	bool ignore_invalid_connection_type = false;

	LocalVector<Control *> _get_rows() const;
	Slot _get_slot(int in_slot_index) const;
	void _store_slot(int in_slot_index, const Slot &in_slot);
	template <typename T>
	void _change_slot(int in_slot_index, T Slot::*in_field, const T &in_value);
	void _slot_changed(int in_slot_index);

	LocalVector<Row> _measure_rows() const;
	static void _stretch_rows(LocalVector<Row> &io_rows, float in_spare);
	void _place_rows(const LocalVector<Row> &in_rows, int in_top);

	void _ensure_ports();
	void _port_pos_update();
	Size2 _get_minimum_size(bool in_use_desired_sizes) const;

	void _draw_node();
	void _draw_slot(int in_slot_index, const Control *in_row);
	void _draw_slot_box(const Control *in_row);
	void _draw_port_selection(const Ref<Texture2D> &in_custom_icon, const Point2 &in_center);

	int _find_selected_port(Side in_side) const;
	bool _toggle_keyboard_connection(Side in_side);
	bool _focus_connected_node(Side in_side);
	bool _focus_selected_row();
	void _move_selection(const Ref<InputEvent> &in_event);
	void _run_slot_command(const Ref<InputEvent> &in_event);
	String _describe_port(Side in_side, int in_type) const;
	void _describe_to_accessibility();

protected:
	void _notification(int in_what);
	static void register_members();

	virtual void _resort() override;

	virtual void draw_port(int in_slot_index, Point2i in_pos_arg, bool in_left_arg, const Color &in_color);
	ORBLIT_VIRTUAL4(_draw_port, int, Point2i, bool, const Color &);

	bool _set(const StringName &in_name_arg, const Variant &in_value);
	bool _get(const StringName &in_name_arg, Variant &out_ret) const;
	void _get_property_list(List<PropertyInfo> *in_list_arg) const;

	virtual String _get_accessibility_name() const override;

public:
	virtual String get_accessibility_container_name(const Entity *in_node_arg) const override;
	virtual void gui_input(const Ref<InputEvent> &in_event) override;

	void set_title(const String &in_title);
	String get_title() const;

	HBoxContainer *get_titlebar_hbox();

	void set_slot(int in_slot_index, bool in_enable_left, int in_type_left, const Color &in_color_left, bool in_enable_right, int in_type_right, const Color &in_color_right, const Ref<Texture2D> &in_custom_left = Ref<Texture2D>(), const Ref<Texture2D> &in_custom_right = Ref<Texture2D>(), bool in_draw_stylebox = true);
	void clear_slot(int in_slot_index);
	void clear_all_slots();

	bool is_slot_enabled_left(int in_slot_index) const;
	void set_slot_enabled_left(int in_slot_index, bool in_enable);

	void set_slot_type_left(int in_slot_index, int in_type_arg);
	int get_slot_type_left(int in_slot_index) const;

	void set_slot_color_left(int in_slot_index, const Color &in_color);
	Color get_slot_color_left(int in_slot_index) const;

	void set_slot_custom_icon_left(int in_slot_index, const Ref<Texture2D> &in_custom_icon);
	Ref<Texture2D> get_slot_custom_icon_left(int in_slot_index) const;

	void set_slot_metadata_left(int in_slot_index, const Variant &in_value);
	Variant get_slot_metadata_left(int in_slot_index) const;

	bool is_slot_enabled_right(int in_slot_index) const;
	void set_slot_enabled_right(int in_slot_index, bool in_enable);

	void set_slot_type_right(int in_slot_index, int in_type_arg);
	int get_slot_type_right(int in_slot_index) const;

	void set_slot_color_right(int in_slot_index, const Color &in_color);
	Color get_slot_color_right(int in_slot_index) const;

	void set_slot_custom_icon_right(int in_slot_index, const Ref<Texture2D> &in_custom_icon);
	Ref<Texture2D> get_slot_custom_icon_right(int in_slot_index) const;

	void set_slot_metadata_right(int in_slot_index, const Variant &in_value);
	Variant get_slot_metadata_right(int in_slot_index) const;

	bool is_slot_draw_stylebox(int in_slot_index) const;
	void set_slot_draw_stylebox(int in_slot_index, bool in_enable);

	void set_ignore_invalid_connection_type(bool in_ignore);
	bool is_ignoring_valid_connection_type() const;

	int get_input_port_count();
	Vector2 get_input_port_position(int in_port_idx);
	int get_input_port_type(int in_port_idx);
	Color get_input_port_color(int in_port_idx);
	int get_input_port_slot(int in_port_idx);

	int get_output_port_count();
	Vector2 get_output_port_position(int in_port_idx);
	int get_output_port_type(int in_port_idx);
	Color get_output_port_color(int in_port_idx);
	int get_output_port_slot(int in_port_idx);

	void set_slots_focus_mode(Control::FocusMode in_focus_mode);
	Control::FocusMode get_slots_focus_mode() const;

	virtual Size2 get_minimum_size() const override;
	virtual Size2 get_desired_size() const override;

	virtual CursorShape get_cursor_shape(const Point2 &in_pos_arg = Point2i()) const override;

	virtual Vector<int> get_allowed_size_flags_horizontal() const override;
	virtual Vector<int> get_allowed_size_flags_vertical() const override;

	GraphNode();
};
