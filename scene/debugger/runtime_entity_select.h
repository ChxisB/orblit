/**************************************************************************/
/*  runtime_entity_select.h                                               */

#pragma once

#ifdef DEBUG_ENABLED

#include "core/object/ref_counted.h"
#include "scene/debugger/canvas_item_manipulator.h"

#ifndef SPATIAL_DISABLED
#include "scene/debugger/view_spatial_controller.h"
#include "scene/resources/mesh.h"
#endif // SPATIAL_DISABLED

class PopupMenu;
class Texture2D;
class ViewPanner;
class Window;

#ifndef SPATIAL_DISABLED
class ArrayMesh;
#endif

// Lets the Game view pick and move nodes in the running game.
class RuntimeEntitySelect : public Object {
	ORBLIT_CLASS(RuntimeEntitySelect, Object);

public:
	enum NodeType {
		NODE_TYPE_NONE,
		NODE_TYPE_2D,
		NODE_TYPE_3D,
		NODE_TYPE_MAX,
	};

	enum SelectMode {
		SELECT_MODE_SINGLE,
		SELECT_MODE_LIST,
		SELECT_MODE_MAX,
	};

	[[nodiscard]] static RuntimeEntitySelect *get_singleton() { return singleton; }

	~RuntimeEntitySelect();

private:
	// The debugger forwards the Game view's messages to this class.
	friend class SceneDebugger;

	enum SelectionDragState {
		SELECTION_DRAG_NONE,
		SELECTION_DRAG_MOVE,
		SELECTION_DRAG_END,
	};

	// Turns input on for as long as it lives. Selecting switches input off, and
	// the manipulator and the shortcuts read the input state.
	struct InputEnabledScope {
		const bool was_disabled;

		InputEnabledScope();
		~InputEnabledScope();
		InputEnabledScope(const InputEnabledScope &) = delete;
		InputEnabledScope &operator=(const InputEnabledScope &) = delete;
	};

	static constexpr int SELECTION_MIN_AREA = 8 * 8;
	// The same limits as the editor's zoom widget.
	static constexpr float VIEW_2D_MIN_ZOOM = 1.0 / 128;
	static constexpr float VIEW_2D_MAX_ZOOM = 128;

	inline static RuntimeEntitySelect *singleton = nullptr;

	// Settings sent by the editor.
	NodeType node_select_type = NODE_TYPE_NONE;
	SelectMode node_select_mode = SELECT_MODE_SINGLE;
	bool avoid_locked_nodes = false;
	bool prefer_group_selection = false;
	int max_selection = 1;
	float scale = 1;

	// What is selected.
	HashMap<ObjectID, Dictionary> selected_ci_nodes; // Each node's canvas state.
	bool has_selection = false;
	bool selection_visible = true;
	bool selection_update_queued = false;

	// The click or box selection in progress.
	SelectionDragState selection_drag_state = SELECTION_DRAG_NONE;
	Point2 selection_position = Point2(Math::INF, Math::INF); // Infinite when no click is pending.
	Rect2 selection_drag_area;
	bool multi_shortcut_pressed = false;
	bool list_shortcut_pressed = false;

	// The popup that asks which of several overlapping nodes to take.
	PopupMenu *selection_list = nullptr;
	bool selection_list_appending = false;

	// Canvas items drawn over the game.
	RID draw_canvas;
	RID sel_drag_ci;
	RID srect_ci;
	int sel_2d_scale = 1;
	Color selection_area_fill;
	Color selection_area_outline;
	Color srect_color;
	Color srect_locked_color;

	// Camera override.
	bool camera_override = false;
	bool camera_first_override = true;
	bool is_panning = false;
	Ref<ViewPanner> panner;
	Vector2 view_2d_offset;
	real_t view_2d_zoom = 1.0;
	Ref<Shortcut> pan_shortcut;

	Ref<CanvasItemManipulator> ci_manipulator;
#ifdef TOOLS_ENABLED
	Color accent_color;
	Color axis_x_color;
	Color axis_y_color;
	Ref<Texture2D> pivot_icon;
	Ref<Texture2D> resize_icon;
	Ref<Texture2D> anchor_icon;
#endif

#ifndef SPATIAL_DISABLED
	Ref<View3DController> view_3d_controller;
	real_t camera_fov = 0;
	real_t camera_znear = 0;
	real_t camera_zfar = 0;
	Key freelook_modifier = Key::NONE;
	Ref<Shortcut> freelook_toggle;

	// Two wire boxes around a 3D node, each with a see through copy. The second
	// pair is a little larger, so the lines look thicker.
	struct SelectionBox : public RefCounted {
		RID instances[2];
		RID xray_instances[2];

		Transform3D transform;
		AABB bounds;

		~SelectionBox();
	};
	HashMap<ObjectID, Ref<SelectionBox>> selected_3d_nodes;
	Ref<ArrayMesh> sbox_mesh;
	Ref<ArrayMesh> sbox_mesh_xray;
#endif // SPATIAL_DISABLED

	RuntimeEntitySelect() { singleton = this; }

	// runtime_entity_select.cpp
	void _setup(const Dictionary &in_settings);
#ifdef TOOLS_ENABLED
	void _read_editor_look(const Dictionary &in_settings);
#endif
	void _setup_panner(const Dictionary &in_settings, Window *in_root);
	void _setup_manipulator(const Dictionary &in_settings, Window *in_root);
	void _connect_manipulator();
	void _setup_overlay(const Dictionary &in_settings, Window *in_root);
	void _set_node_type(NodeType in_type_arg);
	void _set_ci_tool(CanvasItemManipulator::Tool in_tool, bool in_shift_pressed);
#ifdef TOOLS_ENABLED
	void _set_ci_local_space(bool in_enabled);
#endif
	void _set_n3d_tool(SelectMode in_tool) { node_select_mode = in_tool; }
	void _set_avoid_locked(bool in_enabled) { avoid_locked_nodes = in_enabled; }
	void _set_prefer_group(bool in_enabled) { prefer_group_selection = in_enabled; }
	void _update_input_state();
	void _update_cursor_shape();
	void _show_toaster(const String &in_message, int in_level);
	void _show_camera_override_message();
	void _show_limit_warning();
	void _scene_double_clicked(const String &in_path);
	void _process_frame();

	// runtime_entity_select_input.cpp
	[[nodiscard]] static Point2 _to_game_position(const Point2 &in_window_pos);
	void _root_window_input(const Ref<InputEvent> &in_event);
	void _forward_to_selection_list(const Ref<InputEvent> &in_event);
#ifdef TOOLS_ENABLED
	void _queue_update_on_modifier_key(const Ref<InputEvent> &in_event);
#endif
	bool _handle_camera_input(const Ref<InputEvent> &in_event);
	[[nodiscard]] bool _is_pan_key_held() const;
	bool _warn_pan_without_override(const Ref<InputEventMouseButton> &in_button);
	bool _continue_box_drag(const Ref<InputEvent> &in_event);
	void _track_mouse_button(const Ref<InputEventMouseButton> &in_button);
	void _release_3d_box_drag(const Point2 &in_window_pos);
	void _forward_to_manipulator(const Ref<InputEvent> &in_event);

	// runtime_entity_select_selection.cpp
	void _send_ids(const Vector<Entity *> &in_picked_nodes, bool in_append = false, bool in_invert = false);
	void _replace_selection(const Vector<Entity *> &in_picked_nodes);
	void _add_to_selection(const Vector<Entity *> &in_picked_nodes, bool in_invert);
	void _set_selected_nodes(const Vector<Entity *> &in_nodes);
	[[nodiscard]] LocalVector<ObjectID> _selected_ids() const; // CanvasItems first.
	[[nodiscard]] bool _drop_freed_nodes(); // Returns whether any had been freed.
	void _report_selection() const;
	void _clear_selection(bool in_send_msg = true);
	void _queue_selection_update();
	void _set_selection_visible(bool in_visible);
	void _update_selection_drag(const Point2 &in_end_pos = Point2());
	void _set_selection_area(const Rect2 &in_area);
	void _open_selection_list(const Array &in_selection, const Point2 &in_pos_arg, bool in_append);
	void _popup_selection_list(const Window *in_root, const Point2 &in_pos_arg);
	void _close_selection_list();
	void _items_popup_index_pressed(int in_index, PopupMenu *in_popup);
	[[nodiscard]] Variant _find_ci_start_callback() const;
	bool _point_selected_ci_callback(const Variant &in_node_arg, bool in_append);
	bool _get_selection_ci_callback(Array out_selection);
	[[nodiscard]] Transform2D _local_transform_callback() const { return Transform2D(); }
	[[nodiscard]] Point2 _local_mouse_pos_callback() const;
	bool _plugin_input_callback(const Ref<InputEvent> &in_event) { return false; }
	void _box_selected_ci(const Array &in_selection);
#ifdef TOOLS_ENABLED
	void _save_canvas_state_requested(const Array &in_selection, bool in_save_bones);
	void _restore_canvas_state_requested(const Array &in_selection, bool in_restore_bones);
	void _commit_canvas_state_requested(const Array &in_selection, const String &in_message, bool in_commit_bones);
#endif

	// runtime_entity_select_overlay.cpp
	void _update_selection();
	void _draw_ci_marks(CanvasItem *in_ci);
	void _draw_outline(const CanvasItem *in_ci, const Transform2D &in_xform, bool in_locked);
#ifdef TOOLS_ENABLED
	void _draw_edit_handles(CanvasItem *in_ci, const Transform2D &in_xform, bool in_locked);
	void _draw_pivot(const CanvasItem *in_ci, const Transform2D &in_xform);
	void _draw_anchor_handles(Control *in_control, const Transform2D &in_xform);
	void _draw_resize_handles(const Rect2 &in_rect, const Transform2D &in_xform);
	void _draw_2d_selection_overlay();
	[[nodiscard]] CanvasItem *_first_movable_ci() const;
	void _draw_gizmos(const CanvasItem *in_ci, const Point2 &in_temp_pivot);
	void _draw_move_handles();
	void _draw_scale_handles(const Transform2D &in_handle_xform);
#endif

#ifndef SPATIAL_DISABLED
	// runtime_entity_select_boxes.cpp
	void _create_box_meshes(const Color &in_color);
	[[nodiscard]] Ref<SelectionBox> _create_selection_box(RID in_scenario) const;
	void _box_3d_node(Entity *in_node, HashMap<ObjectID, Ref<SelectionBox>> &r_boxes) const;
	void _update_selection_boxes();

	// runtime_entity_select_picking.cpp
	void _physics_frame();
	void _find_3d_items_at_pos(const Point2 &in_pos_arg, Vector<DebuggerHelpers::SelectResult> &out_items) const;
	void _find_3d_items_at_rect(const Rect2 &in_rect_arg, Vector<DebuggerHelpers::SelectResult> &out_items) const;
	void _apply_group_and_lock_rules(const Window *in_root, Vector<DebuggerHelpers::SelectResult> &r_items) const;
	bool _finish_3d_box_drag(const Vector<DebuggerHelpers::SelectResult> &in_items);
	bool _start_3d_box_drag(const Vector<DebuggerHelpers::SelectResult> &in_items);
	void _take_3d_click(const Vector<DebuggerHelpers::SelectResult> &in_items);
#endif // SPATIAL_DISABLED

	// runtime_entity_select_camera.cpp
	void _set_camera_override_enabled(bool in_enabled);
	void _reset_cameras();
	void _restore_cameras();
	void _pan_callback(Vector2 in_scroll_vec, Ref<InputEvent> in_event);
	void _zoom_callback(float in_zoom_factor, Vector2 in_origin, Ref<InputEvent> in_event);
#ifndef PLANAR_DISABLED
	void _reset_camera_2d();
	void _update_view_2d();
#endif
#ifndef SPATIAL_DISABLED
	void _setup_3d_view(const Dictionary &in_settings);
	void _apply_freelook_settings(const Dictionary &in_settings);
	void _apply_navigation_settings(const Dictionary &in_settings);
	void _apply_3d_shortcuts(const Dictionary &in_settings);
	void _reset_camera_3d();
	void _place_override_camera_3d(Window *in_root);
	void _move_override_camera_3d();
	void _fov_scaled();
	void _cursor_interpolated();
	bool _handle_3d_input(const Ref<InputEvent> &in_event);
	bool _navigate_3d(const Window *in_root, const Ref<InputEvent> &in_event);
	bool _set_freelook_from_button(const Ref<InputEventMouseButton> &in_button);
	bool _handle_freelook_key(const Ref<InputEvent> &in_event);
	[[nodiscard]] bool _is_freelook_toggle(const Ref<InputEvent> &in_event) const;
#endif // SPATIAL_DISABLED
};
#endif // DEBUG_ENABLED
