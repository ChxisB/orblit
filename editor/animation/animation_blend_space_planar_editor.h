/**************************************************************************/
/*  animation_blend_space_planar_editor.h                                 */

#pragma once

#include "editor/animation/animation_blend_space_editor_common.h"
#include "editor/animation/animation_tree_editor_plugin.h"
#include "scene/animation/animation_blend_space_planar.h"

class AnimationNodeBlendSpace2DEditor : public AnimationTreeNodeEditorPlugin {
	ORBLIT_CLASS(AnimationNodeBlendSpace2DEditor, AnimationTreeNodeEditorPlugin);

	static AnimationNodeBlendSpace2DEditor *singleton;

	Ref<AnimationNodeBlendSpace2D> blend_space;
	bool read_only = false;
	bool updating = false;

	// Toolbar.
	Button *tool_select = nullptr;
	Button *tool_create = nullptr;
	Button *tool_blend = nullptr;
	Button *tool_triangle = nullptr;
	VSeparator *tool_erase_sep = nullptr;
	Button *tool_erase = nullptr;
	Button *auto_triangles = nullptr;
	Button *snap = nullptr;
	SpinBox *snap_x = nullptr;
	SpinBox *snap_y = nullptr;
	BlendSpaceEditing::MixControls mix;
	BlendSpaceEditing::PointRow point_row;
	SpinBox *edit_x = nullptr;
	SpinBox *edit_y = nullptr;

	// Canvas and the fields around it.
	BlendSpaceEditing::Surface surface;
	SpinBox *max_x_value = nullptr;
	SpinBox *min_x_value = nullptr;
	SpinBox *max_y_value = nullptr;
	SpinBox *min_y_value = nullptr;
	LineEdit *label_x = nullptr;
	LineEdit *label_y = nullptr;

	BlendSpaceEditing::AddMenu add_menu;
	BlendSpaceEditing::IndexHint index_hint;
	BlendSpaceEditing::NameEditor name_editor;

	// What the canvas drew last, for hit tests. Both are in canvas pixels.
	Vector<Vector2> points;
	Vector<Rect2> text_rects;

	int selected_point = -1;
	int selected_triangle = -1;
	Vector2 add_point_pos;
	Vector<int> making_triangle;

	bool dragging_selected_attempt = false;
	bool dragging_selected = false;
	bool dragging_blend_position = false;
	Vector2 drag_from;
	Vector2 drag_ofs;

	void _build_tools(Control *p_bar);
	void _build_snap(Control *p_bar);
	void _build_mix_controls(Control *p_bar);
	void _build_point_row(Control *p_bar);
	void _build_canvas();
	void _build_y_axis(Control *p_grid);
	void _build_x_axis(Control *p_grid);
	void _connect_axis_controls();
	void _build_popups();

	[[nodiscard]] BlendSpaceEditing::View2D _view() const;
	[[nodiscard]] BlendSpaceEditing::Bounds2D _bounds() const;
	[[nodiscard]] StringName get_blend_position_path() const;
	[[nodiscard]] int _point_at(const Vector2 &p_position) const;

	void _blend_space_gui_input(const Ref<InputEvent> &p_event);
	void _key_pressed(Key p_key);
	void _mouse_pressed(const Ref<InputEventMouseButton> &p_button, AnimationTree *p_tree);
	void _left_pressed(const Ref<InputEventMouseButton> &p_button, AnimationTree *p_tree);
	void _open_add_menu(const Vector2 &p_position, AnimationTree *p_tree);
	void _click_select(const Ref<InputEventMouseButton> &p_button);
	void _click_triangle(const Vector2 &p_position);
	void _click_triangle_corner(const Vector2 &p_position);
	void _add_pending_triangle();
	void _grab_point(const Vector2 &p_position);
	void _wheel_over_point(const Vector2 &p_position, int p_direction);
	void _mouse_released(const Vector2 &p_position);
	void _drop_dragged_point();
	void _mouse_moved(const Ref<InputEventMouseMotion> &p_motion, AnimationTree *p_tree);
	void _drag_point_to(const Vector2 &p_position);
	void _follow_with_triangle();
	void _move_blend_position(const Vector2 &p_position, AnimationTree *p_tree);

	void _blend_space_draw();
	void _draw_zero_lines(const BlendSpaceEditing::Style &p_style, const BlendSpaceEditing::View2D &p_view);
	void _draw_grid(const BlendSpaceEditing::Style &p_style, const BlendSpaceEditing::View2D &p_view);
	void _draw_triangles(const BlendSpaceEditing::Style &p_style, const BlendSpaceEditing::View2D &p_view);
	void _draw_points(const BlendSpaceEditing::Style &p_style, const BlendSpaceEditing::View2D &p_view);
	void _draw_point_label(const BlendSpaceEditing::Style &p_style, const BlendSpaceEditing::View2D &p_view, int p_point, const Vector2 &p_inner);
	void _draw_pending_triangle(const BlendSpaceEditing::Style &p_style, const BlendSpaceEditing::View2D &p_view);
	void _draw_cursor(const BlendSpaceEditing::Style &p_style, const BlendSpaceEditing::View2D &p_view, const Vector2 &p_blend_position);

	void _update_space();
	void _apply_read_only();
	void _apply_theme();
	void _blend_space_changed();
	void _config_changed(double);
	void _labels_changed(String);
	void _snap_toggled();
	void _auto_triangles_toggled();
	void _tool_switch(int p_tool);
	void _triangulate();

	void _add_point(const Ref<AnimationRootNode> &p_node, const String &p_name, const String &p_action_name);
	void _add_menu_type(int p_choice);
	void _add_animation_type(int p_index);
	void _file_opened(const String &p_path);
	void _move_point(int p_point, const Vector2 &p_to);

	void _erase_selected();
	void _erase_point();
	void _erase_triangle();
	void _restore_triangle(const BlendSpaceEditing::Action &p_action, int p_triangle);

	void _set_selected_point(int p_point);
	void _update_tool_erase();
	void _update_edited_point_pos();
	void _update_edited_point_name();
	void _edit_point_pos(double);
	void _edit_point_index(double p_index);
	void _edit_point_name(const String &p_name);
	void _open_editor();

	void _start_inline_edit(int p_point);
	void _finish_inline_edit();
	void _finish_inline_edit_with_text(const String &p_text);
	void _cancel_inline_edit();
	void _inline_editor_text_changed(const String &p_text);

	void _index_edit_focus_entered();
	void _index_edit_focus_exited();
	void _index_focus_cooldown_timeout();
	void _show_indices_with_cooldown();

protected:
	void _notification(int p_what);
	static void register_members();

public:
	static AnimationNodeBlendSpace2DEditor *get_singleton() { return singleton; }
	void refresh_editor() { _update_space(); }
	virtual bool can_edit(const Ref<AnimationNode> &p_node) override;
	virtual void edit(const Ref<AnimationNode> &p_node) override;
	AnimationNodeBlendSpace2DEditor();
};
