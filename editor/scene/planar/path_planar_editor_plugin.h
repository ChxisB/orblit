/**************************************************************************/
/*  path_planar_editor_plugin.h                                           */

#pragma once

#include "editor/plugins/editor_plugin.h"
#include "editor/scene/planar/path_planar_handles.h"
#include "scene/planar/path_planar.h"
#include "scene/ui/box_container.h"

class Button;
class CanvasItemEditor;
class ConfirmationDialog;
class InputEventMouseButton;
class InputEventMouseMotion;
class MenuButton;

// The toolbar for the selected Path2D, and the editing of its curve in the
// 2D viewport.
class Path2DEditor : public HBoxContainer {
	ORBLIT_CLASS(Path2DEditor, HBoxContainer);

	friend class Path2DEditorPlugin;

	// The first four are the toggle buttons, in toolbar order.
	enum Mode {
		MODE_CREATE,
		MODE_EDIT,
		MODE_EDIT_CURVE,
		MODE_DELETE,
		MODE_CLOSE,
		MODE_CLEAR_POINTS,
	};

	enum HandleOption {
		HANDLE_OPTION_ANGLE,
		HANDLE_OPTION_LENGTH,
	};

	enum Action {
		ACTION_NONE,
		ACTION_MOVING_POINT,
		ACTION_MOVING_NEW_POINT,
		ACTION_MOVING_NEW_POINT_FROM_SPLIT,
		ACTION_MOVING_IN,
		ACTION_MOVING_OUT,
	};

	// Where the mouse is, in the terms the curve is edited in.
	struct Pointer {
		Transform2D to_screen;
		Vector2 screen;
		// Snapped, and in the space of the curve.
		Vector2 curve;
		real_t grab_radius = 0;

		[[nodiscard]] bool touches(const Vector2 &p_at) const { return screen.distance_to(to_screen.xform(p_at)) < grab_radius; }
	};

	CanvasItemEditor *canvas_item_editor = nullptr;
	Path2D *node = nullptr;

	HBoxContainer *toolbar = nullptr;
	Button *curve_edit = nullptr;
	Button *curve_edit_curve = nullptr;
	Button *curve_create = nullptr;
	Button *curve_del = nullptr;
	Button *curve_close = nullptr;
	Button *curve_clear_points = nullptr;
	Button *create_curve_button = nullptr;
	MenuButton *handle_menu = nullptr;
	ConfirmationDialog *clear_points_dialog = nullptr;

	Mode mode = MODE_EDIT;
	bool mirror_handle_angle = true;
	bool mirror_handle_length = true;

	Action action = ACTION_NONE;
	int action_point = 0;
	// What is dragged, and the handle across from it, as the drag found them.
	Vector2 moving_from;
	Vector2 opposite_from;
	Vector2 moving_screen_from;
	Vector2 original_mouse_pos;
	// A click on two overlapping handles takes both until the drag picks one.
	int control_points_in_range = 0;

	bool on_edge = false;
	Vector2 edge_point;

	Path2DHandles handles;
	Path2DHandlePainter painter;

	[[nodiscard]] bool _can_edit_curve() const;
	[[nodiscard]] Transform2D _curve_to_screen() const;
	Pointer _snap_pointer(const Vector2 &p_screen) const;

	void _build_toolbar();
	void _build_options_menu();
	Button *_add_button(const String &p_tooltip);
	Button *_add_mode_button(const String &p_tooltip, Mode p_mode);
	void _apply_icons();

	void _mode_selected(int p_mode);
	void _close_curve();
	void _commit_clear_points();
	void _handle_option_pressed(int p_option);
	void _node_visibility_changed();
	void _update_toolbar();
	void _create_curve();
	void _confirm_clear_points();
	void _clear_curve_points(Path2D *p_path);
	void _restore_curve_points(Path2D *p_path, const PackedVector2Array &p_points);

	bool _on_button(const Ref<InputEventMouseButton> &p_button);
	bool _on_press(const Ref<InputEventMouseButton> &p_button, const Pointer &p_pointer);
	bool _press_on_point(const Ref<InputEventMouseButton> &p_button, const Pointer &p_pointer);
	bool _start_drag_at(int p_index, const Pointer &p_pointer, bool p_shift);
	bool _delete_at(int p_index, const Pointer &p_pointer);
	void _remove_point(int p_index);
	void _remove_handle(int p_index, Action p_side);
	void _take_handle(int p_index, Action p_side);
	void _add_point(const Pointer &p_pointer);
	void _split_segment(const Pointer &p_pointer);
	void _drag_new_point(int p_index, Action p_action, const Vector2 &p_screen);

	bool _on_motion(const Ref<InputEventMouseMotion> &p_motion);
	void _pick_overlapping_handle(const Vector2 &p_relative);
	bool _follow_edge(const Vector2 &p_screen);
	void _drag_to(const Pointer &p_pointer);
	[[nodiscard]] Vector2 _dragged_value(const Pointer &p_pointer) const;
	[[nodiscard]] Vector2 _mirrored(const Vector2 &p_handle) const;

	void _finish_drag(const Pointer &p_pointer);
	void _commit_point_move(const Vector2 &p_to);
	void _commit_new_point(const Vector2 &p_at);
	void _commit_split(const Vector2 &p_at);
	void _commit_handle_move(const Vector2 &p_to);
	void _commit_with_refresh(bool p_execute);
	void _cancel_current_action();

protected:
	void _notification(int p_what);
	static void register_members();

public:
	bool forward_gui_input(const Ref<InputEvent> &p_event);
	void forward_canvas_draw_over_viewport(Control *p_overlay);
	void edit(Entity *p_path);

	Path2DEditor();
};

class Path2DEditorPlugin : public EditorPlugin {
	ORBLIT_CLASS(Path2DEditorPlugin, EditorPlugin);

	Path2DEditor *path2d_editor = nullptr;

public:
	bool forward_canvas_gui_input(const Ref<InputEvent> &p_event) override;
	void forward_canvas_draw_over_viewport(Control *p_overlay) override;
	String get_plugin_name() const override;
	bool handles(Object *p_object) const override;
	void edit(Object *p_object) override;
	void make_visible(bool p_visible) override;

	Path2DEditorPlugin();
};
