/**************************************************************************/
/*  canvas_item_manipulator.h                                             */

#pragma once

#ifdef DEBUG_ENABLED
#include "core/input/input.h"
#include "core/object/ref_counted.h"
#include "scene/debugger/debugger_helpers.h"

#include <initializer_list>

class CanvasItem;
class Control;
class InputEvent;
class Entity;
class Shortcut;
class Viewport;

// Selects and reshapes planar items with the mouse and keyboard.
//
// The editor canvas and the running game share this class. It owns no nodes and
// draws nothing. It reports what the user asked for through signals, and reads
// the scene through the callbacks its owner passes to `set_callbacks`.
class CanvasItemManipulator : public RefCounted {
	ORBLIT_CLASS(CanvasItemManipulator, RefCounted);

public:
	enum Tool {
		TOOL_SELECT,
		TOOL_SCENE_PAINT,
		TOOL_LIST_SELECT,
		TOOL_MOVE,
		TOOL_SCALE,
		TOOL_ROTATE,
		TOOL_EDIT_PIVOT,
		TOOL_PAN,
		TOOL_RULER,
		TOOL_MAX,
	};

	enum DragType {
		DRAG_NONE,
		DRAG_BOX_SELECTION,
		DRAG_LEFT,
		DRAG_TOP_LEFT,
		DRAG_TOP,
		DRAG_TOP_RIGHT,
		DRAG_RIGHT,
		DRAG_BOTTOM_RIGHT,
		DRAG_BOTTOM,
		DRAG_BOTTOM_LEFT,
		DRAG_ANCHOR_TOP_LEFT,
		DRAG_ANCHOR_TOP_RIGHT,
		DRAG_ANCHOR_BOTTOM_RIGHT,
		DRAG_ANCHOR_BOTTOM_LEFT,
		DRAG_ANCHOR_ALL,
		DRAG_QUEUED,
		DRAG_MOVE,
		DRAG_MOVE_X,
		DRAG_MOVE_Y,
		DRAG_SCALE_X,
		DRAG_SCALE_Y,
		DRAG_SCALE_BOTH,
		DRAG_ROTATE,
		DRAG_PIVOT,
		DRAG_TEMP_PIVOT,
		DRAG_V_GUIDE,
		DRAG_H_GUIDE,
		DRAG_DOUBLE_GUIDE,
		DRAG_KEY_MOVE,
	};

	// How far a press may travel and still count as a click, before scaling.
	constexpr static real_t DRAG_THRESHOLD = 8;
#ifdef TOOLS_ENABLED
	constexpr static real_t GIZMO_HANDLE_DISTANCE = 25;
	constexpr static Rect2 GIZMO_HANDLE_X_RECT = Rect2(GIZMO_HANDLE_DISTANCE, -5, 10, 10);
	constexpr static Rect2 GIZMO_HANDLE_Y_RECT = Rect2(-5, GIZMO_HANDLE_DISTANCE, 10, 10);

	constexpr static real_t RESIZE_HANDLE_DIAMETER = 10;

	constexpr static Size2 ANCHOR_HANDLE_SIZE = Size2(16, 16);

	enum ShortcutName {
		SHORTCUT_CANCEL_TRANSFORM,
		SHORTCUT_MAX,
	};

	enum SnapTarget {
		SNAP_TARGET_NONE,
		SNAP_TARGET_PARENT,
		SNAP_TARGET_SELF_ANCHORS,
		SNAP_TARGET_SELF,
		SNAP_TARGET_OTHER_NODE,
		SNAP_TARGET_GUIDE,
		SNAP_TARGET_GRID,
		SNAP_TARGET_PIXEL,
	};

	enum SnapMode {
		SNAP_GRID = 1 << 0,
		SNAP_GUIDES = 1 << 1,
		SNAP_PIXEL = 1 << 2,
		SNAP_NODE_PARENT = 1 << 3,
		SNAP_NODE_ANCHORS = 1 << 4,
		SNAP_NODE_SIDES = 1 << 5,
		SNAP_NODE_CENTER = 1 << 6,
		SNAP_OTHER_NODES = 1 << 7,

		SNAP_DEFAULT = SNAP_GRID | SNAP_GUIDES | SNAP_PIXEL,
	};
#endif

private:
	// One input event, cast once to the kinds the tool reacts to.
	struct ToolEvent {
		const Ref<InputEvent> &raw;
		Ref<InputEventMouseButton> button;
		Ref<InputEventMouseMotion> motion;
		Ref<InputEventKey> key;

		bool is_press(MouseButton in_button) const {
			return button.is_valid() && button->is_pressed() && button->get_button_index() == in_button;
		}
		bool is_release(MouseButton in_button) const {
			return button.is_valid() && !button->is_pressed() && button->get_button_index() == in_button;
		}

		explicit ToolEvent(const Ref<InputEvent> &in_event) :
				raw(in_event), button(in_event), motion(in_event), key(in_event) {}
	};

	Tool tool = TOOL_SELECT;
	DragType drag_type = DRAG_NONE;
	Input::CursorShape cursor_shape = Input::CursorShape::CURSOR_ARROW;
	// Set by hand rather than read from the engine hint, so the editor can be
	// debugged with the tool itself.
	bool editor_mode = false;

	real_t grab_distance = 1;
	real_t scale = 1;
	real_t zoom = 1;
	Point2 view_offset;
	Viewport *viewport = nullptr;

	Point2 box_selecting_to;
	Point2 drag_start_origin;

	// The pointer at the start and end of a drag, in canvas space.
	Point2 drag_from;
	Point2 drag_to;
	Point2 drag_rotation_center;
	// A pivot the user placed for one transform. Infinite while there is none.
	Point2 temp_pivot = Point2(Math::INF, Math::INF);
	Array drag_selection;

	Callable find_items_start_callback;
	Callable point_selected_callback;
	Callable get_selection_callback;
	Callable global_transform_callback;

	Point2 _to_canvas(const Point2 &in_screen_position) const {
		return Transform2D(global_transform_callback.call()).affine_inverse().xform(in_screen_position);
	}
	// The box around several items, in canvas space.
	Rect2 _get_bounds(const Array &in_items) const;

	bool _open_instance_on_double_click(const ToolEvent &in_event);
	bool _handle_selection(const ToolEvent &in_event);
	bool _handle_click(const ToolEvent &in_event);
	bool _open_selection_menu(const ToolEvent &in_event);
	bool _open_tool_menu(const ToolEvent &in_event);
	bool _click_select(const ToolEvent &in_event);
	bool _follow_queued_drag(const ToolEvent &in_event);
	bool _follow_box_selection(const ToolEvent &in_event);
	void _end_box_selection();

	Input::CursorShape _find_cursor_shape() const;
	Input::CursorShape _get_tool_cursor() const;

	bool _try_enter_canvas(const Entity *in_node, Transform2D &r_canvas_xform) const;
	bool _follows_camera(const CanvasItem *in_item) const;
	bool _try_check_editable(const Entity *in_node, bool &r_editable) const;
	bool _is_inside_box(const CanvasItem *in_item, const Transform2D &in_to_canvas, const Rect2 &in_box) const;
	CanvasItem *_resolve_pick(Entity *in_node, Entity *in_start, bool in_allow_locked) const;

#ifdef TOOLS_ENABLED
	struct SnapSettings {
		int mode = SNAP_DEFAULT;
		bool smart = false;
		bool relative = false;
		bool rotation = false;
		real_t rotation_step = 0;
		real_t rotation_offset = 0;
		bool scale = false;
		real_t scale_step = 0;
	};

	struct GridSettings {
		bool enabled = false;
		Point2 step;
		Point2 offset;
		int step_multiplier = 0;

		Point2 get_cell() const { return step * Math::pow(2.0, step_multiplier); }
	};

	struct RulerState {
		bool visible = false;
		bool guides_visible = false;
		real_t width = 0;
		bool hovering_h_guide = false;
		bool hovering_v_guide = false;
		Point2 dragged_guide_position;
		int dragged_guide_index = -1;
		bool measuring = false;
		Point2 measure_origin;
	};

	// The point being snapped, and the best place found for it so far.
	struct SnapSearch {
		Point2 target;
		Point2 best;
	};

	// A place the point could snap to.
	struct SnapOffer {
		Point2 point;
		SnapTarget kind = SNAP_TARGET_NONE;
		// The offer is compared along axes turned by this angle.
		real_t rotation = 0;
		// Reach in pixels. Negative takes the offer at any distance.
		real_t radius = 10;
	};

	struct ScaleStep {
		// The transform the scale pivots on, in the parent's space.
		Transform2D pose;
		// The largest scale in the selection, for single axis drags.
		Size2 largest;
		bool uniform = false;
		bool snapped = false;
	};

	bool local_space = false;
	bool show_transformation_gizmos = false;
	bool anchors_mode = false;

	SnapSettings snapping;
	GridSettings grid;
	RulerState rulers;
	Transform2D snap_transform;
	SnapTarget snap_target[2] = { SNAP_TARGET_NONE, SNAP_TARGET_NONE };

	HashMap<int, Ref<Shortcut>> inputs;

	Callable local_transform_callback;
	Callable local_mouse_pos_callback;
	Callable plugin_input_callback;

	Input::CursorShape _get_drag_cursor() const;
	Input::CursorShape _get_resize_cursor() const;

	bool _handle_editing(const ToolEvent &in_event);
	bool _handle_measuring(const ToolEvent &in_event);
	bool _handle_transform(const ToolEvent &in_event);

	bool _handle_guides(const ToolEvent &in_event);
	bool _try_grab_guide(const ToolEvent &in_event);
	bool _follow_guide_drag(const ToolEvent &in_event);
	void _commit_guides(const Point2 &in_screen_position);

	bool _try_start_drag(const ToolEvent &in_event);
	bool _try_start_scale(const ToolEvent &in_event);
	bool _try_start_pivot(const ToolEvent &in_event);
	bool _try_start_resize(const ToolEvent &in_event);
	bool _try_start_rotate(const ToolEvent &in_event);
	bool _try_start_move(const ToolEvent &in_event);
	bool _try_start_anchors(const ToolEvent &in_event);
	bool _try_collect_movable(bool &r_press_used);
	void _keep_movable(const Array &in_selection);

	bool _follow_drag(const ToolEvent &in_event);
	bool _follow_temp_pivot(const ToolEvent &in_event);
	bool _ends_pivot_drag(const ToolEvent &in_event) const;
	bool _try_cancel_drag(const ToolEvent &in_event);
	bool _handle_arrow_keys(const ToolEvent &in_event);
	void _start_key_move();
	Point2 _get_nudged_position(const InputEventKey &in_key, const Point2 &in_previous) const;
	void _nudge_selection(const InputEventKey &in_key);
	bool _validate_drag_selection();
	String _get_undo_label() const;
	String _get_move_label() const;
	String _get_resize_label(const CanvasItem *in_item) const;
	String _get_scale_label(const CanvasItem *in_item) const;

	void _apply_drag(const InputEventMouseMotion &in_motion);
	void _scale_selection(const InputEventMouseMotion &in_motion);
	Size2 _get_largest_scale() const;
	Transform2D _get_scale_space(const Transform2D &in_parent_xform, const Transform2D &in_pose) const;
	void _scale_item(CanvasItem *in_item, const ScaleStep &in_step);
	Size2 _get_snapped_scale(const Size2 &in_scale, const Size2 &in_original) const;
	void _rotate_selection(bool in_toggle_snap);
	void _move_selection(bool in_single_axis);
	void _resize_item(const InputEventMouseMotion &in_motion);
	void _move_anchors(bool in_single_axis);
	void _set_pivots(const Point2 &in_canvas_position);
	Point2 _snap_pivot(const Point2 &in_target, const Array &in_exceptions);

	bool _has_temp_pivot() const { return !Math::is_inf(temp_pivot.x) || !Math::is_inf(temp_pivot.y); }
	Transform2D _get_gizmo_frame(const Transform2D &in_pose) const;
	Vector2 _lock_to_drag_axis(const Vector2 &in_delta) const;
	Side _get_anchor_side(int in_axis) const;

	void _clear_snap_targets() {
		snap_target[0] = SNAP_TARGET_NONE;
		snap_target[1] = SNAP_TARGET_NONE;
	}
	void _offer_snap_axis(SnapSearch &r_search, int in_axis, const SnapOffer &in_offer);
	void _offer_snap(SnapSearch &r_search, const SnapOffer &in_offer);
	void _offer_snap_points(SnapSearch &r_search, std::initializer_list<Point2> in_points, SnapTarget in_kind, real_t in_rotation);
	void _snap_to_parent(SnapSearch &r_search, const CanvasItem *in_self);
	void _snap_to_self(SnapSearch &r_search, const CanvasItem *in_self, unsigned int in_wanted);
	void _snap_to_others(SnapSearch &r_search, const CanvasItem *in_self, const Array &in_exceptions);
	void _snap_to_items(SnapSearch &r_search, const Entity *in_node, const Transform2D &in_reference, const Array &in_exceptions);
	void _snap_to_guides(SnapSearch &r_search);
	void _snap_to_grid(SnapSearch &r_search);

	bool _try_warn_locked(bool in_has_locked);
#endif

protected:
	static void register_members();

public:
	bool gui_input(const Ref<InputEvent> &in_event);

	void get_canvas_items_at_pos(const Point2 &in_pos_arg, Vector<DebuggerHelpers::SelectResult> &out_items, bool in_allow_locked = false);
	void find_canvas_items_at_pos(const Point2 &in_pos_arg, Entity *in_node_arg, Vector<DebuggerHelpers::SelectResult> &out_items, const Transform2D &in_parent_xform = Transform2D(), const Transform2D &in_canvas_xform = Transform2D());
	void find_canvas_items_in_rect(const Rect2 &in_rect_arg, Entity *in_node_arg, Vector<DebuggerHelpers::SelectResult> &out_items, const Transform2D &in_parent_xform = Transform2D(), const Transform2D &in_canvas_xform = Transform2D());

	Input::CursorShape get_cursor_shape() const { return cursor_shape; }

	void reset_drag();

	void set_editor_mode_enabled(bool in_enabled) { editor_mode = in_enabled; }

	void set_tool(Tool in_tool);
	void set_drag_type(DragType in_type_arg) { drag_type = in_type_arg; }
	void set_grab_distance(const real_t in_distance) { grab_distance = in_distance; }
	void set_scale(const real_t in_scale) { scale = in_scale; }
	void set_zoom(const real_t in_zoom) { zoom = in_zoom; }
	void set_view_offset(const Point2 in_offset_arg) { view_offset = in_offset_arg; }
	void set_viewport(Viewport *in_viewport) { viewport = in_viewport; }

	void set_callbacks(const Callable &in_find_items_start, const Callable &in_point_selected, const Callable &in_get_selection, const Callable &in_local_xform, const Callable &in_global_xform, const Callable &in_local_mouse_pos, const Callable &in_plugin_input);

	static bool is_node_locked(const Entity *in_node_arg);

	Tool get_tool() const { return tool; }
	DragType get_drag_type() const { return drag_type; }

	Point2 get_drag_from() const { return drag_from; }

#ifdef TOOLS_ENABLED
	Point2 snap_point(Point2 in_target, unsigned int in_modes = SNAP_DEFAULT, unsigned int in_forced_modes = 0, const CanvasItem *in_self_canvas_item = nullptr, const Array &in_other_nodes_exceptions = Array());
	static Point2 anchor_to_position(const Control *in_control, const Point2 in_anchor);
	static Point2 position_to_anchor(const Control *in_control, const Point2 &in_position);

	void commit_drag();

	bool reset_temp_pivot();
	void center_temp_pivot_on_selection();

	void set_local_space_enabled(bool in_enabled) { local_space = in_enabled; }
	void set_anchors_mode_enabled(bool in_enabled) { anchors_mode = in_enabled; }

	void set_grid_snap_enabled(bool in_enabled) { grid.enabled = in_enabled; }
	void set_grid_step(const Point2 &in_step_arg) { grid.step = in_step_arg; }
	void set_grid_step_multiplier(const int &in_multiplier) { grid.step_multiplier = in_multiplier; }
	void set_grid_offset(const Point2 in_offset_arg) { grid.offset = in_offset_arg; }

	void set_snap_mode(const int in_modes) { snapping.mode = in_modes; }
	void set_smart_snap_enabled(bool in_enabled) { snapping.smart = in_enabled; }
	void set_snap_relative_enabled(bool in_enabled) { snapping.relative = in_enabled; }
	void set_snap_rotation_enabled(bool in_enabled) { snapping.rotation = in_enabled; }
	void set_snap_rotation_step(const real_t in_step_arg) { snapping.rotation_step = in_step_arg; }
	void set_snap_rotation_offset(const real_t in_offset_arg) { snapping.rotation_offset = in_offset_arg; }
	void set_snap_scale_enabled(bool in_enabled) { snapping.scale = in_enabled; }
	void set_snap_scale_step(const real_t in_step_arg) { snapping.scale_step = in_step_arg; }

	void set_show_transformation_gizmos(bool in_enabled) { show_transformation_gizmos = in_enabled; }
	void set_show_guides(bool in_show) { rulers.guides_visible = in_show; }
	void set_show_rulers(bool in_show) { rulers.visible = in_show; }
	void set_ruler_width(const real_t in_width_arg) { rulers.width = in_width_arg; }

	void set_shortcut(const ShortcutName in_name_arg, const Ref<Shortcut> &in_shortcut);

	bool is_node_movable(const Entity *in_node_arg, bool in_popup_warning = false);

	Point2 get_drag_to() const { return drag_to; }
	Point2 get_drag_rotation_center() const { return drag_rotation_center; }
	Array get_drag_selection() const { return drag_selection.duplicate(); }

	bool is_local_space_enabled() { return local_space; }

	Point2 get_temp_pivot() const { return temp_pivot; }

	bool is_grid_snap_enabled() { return grid.enabled; }
	Point2 get_grid_step() const { return grid.step; }
	Point2 get_grid_offset() const { return grid.offset; }
	int get_grid_step_multiplier() const { return grid.step_multiplier; }

	int get_snap_mode() const { return snapping.mode; }
	bool is_smart_snap_enabled() { return snapping.smart; }
	bool is_snap_relative_enabled() { return snapping.relative; }
	bool is_snap_rotation_enabled() { return snapping.rotation; }
	real_t get_snap_rotation_step() { return snapping.rotation_step; }
	real_t get_snap_rotation_offset() { return snapping.rotation_offset; }
	bool is_snap_scale_enabled() { return snapping.scale; }
	real_t get_snap_scale_step() { return snapping.scale_step; }
	Transform2D get_snap_transform() const { return snap_transform; }
	Pair<SnapTarget, SnapTarget> get_snap_target() const { return Pair(snap_target[0], snap_target[1]); }

	Point2 get_dragged_guide_position() const { return rulers.dragged_guide_position; }
	int get_dragged_guide_index() const { return rulers.dragged_guide_index; }

	bool is_showing_transformation_gizmos() { return show_transformation_gizmos; }
	bool is_showing_guides() { return rulers.guides_visible; }
	bool is_showing_rulers() { return rulers.visible; }
	real_t get_ruler_width() const { return rulers.width; }

	bool is_ruler_tool_active() { return rulers.measuring; }
	Point2 get_ruler_tool_origin() const { return rulers.measure_origin; }
#endif
};
#endif // DEBUG_ENABLED
