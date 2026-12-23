/**************************************************************************/
/*  polygon_planar_editor_plugin.h                                        */

#pragma once

#include "editor/scene/planar/abstract_polygon_planar_editor.h"
#include "editor/scene/planar/polygon_edit_rules.h"
#include "scene/planar/polygon_planar.h"

// Dialogs and the dock.
class AcceptDialog;
class EditorDock;

// The toolbar.
class ButtonGroup;
class MenuButton;
class HSlider;
class SpinBox;
class Label;
class HBoxContainer;
class VBoxContainer;

// The canvas, its scrolling and its zoom.
class Panel;
class HSplitContainer;
class ViewPanner;
class EditorZoomWidget;
class ScrollBar;
class HScrollBar;
class VScrollBar;
class ScrollContainer;

// The dock that edits the points, the UV map, the custom polygons and the bone weights of a Polygon2D.
// The input handling is in polygon_planar_editor_input.cpp, the drawing in polygon_planar_editor_draw.cpp
// and the building of the widgets in polygon_planar_editor_ui.cpp.
class Polygon2DEditor : public AbstractPolygon2DEditor {
	ORBLIT_CLASS(Polygon2DEditor, AbstractPolygon2DEditor);

	// The ids of the Edit menu.
	enum {
		MENU_POLYGON_TO_UV, // Copy the points over the UV.
		MENU_UV_TO_POLYGON, // Copy the UV over the points.
		MENU_UV_CLEAR,
		MENU_GRID_SETTINGS,
	};

	// What the canvas edits. Each mode has its own set of tools.
	enum Mode {
		MODE_POINTS, // The outline and the internal vertices.
		MODE_POLYGONS, // The custom polygons that join the points.
		MODE_UV,
		MODE_BONES, // The weights of the bones.
		MODE_MAX
	};

	// The tool buttons, in the order they sit in the toolbar.
	enum Action {
		ACTION_CREATE, // Draws a new outline.
		ACTION_CREATE_INTERNAL,
		ACTION_REMOVE_INTERNAL,
		ACTION_EDIT_POINT, // Moves one point, or the whole polygon with a modifier key.
		ACTION_MOVE, // Moves all points together.
		ACTION_ROTATE, // Turns all points around their center.
		ACTION_SCALE, // Grows or shrinks all points around their center.
		ACTION_ADD_POLYGON, // Joins points into a custom polygon.
		ACTION_REMOVE_POLYGON,
		ACTION_PAINT_WEIGHT, // Adds weight to the chosen bone.
		ACTION_CLEAR_WEIGHT, // Takes weight away.
		ACTION_MAX
	};

	// What the polygon looked like before an edit began. Undo and a cancel put it back.
	struct Snapshot {
		Vector<Vector2> uv;
		Vector<Vector2> polygon;
		Vector<Color> colors;
		int internal_vertices = 0;
		Array bones;
		Array polygons;

		void capture(Polygon2D *in_node);
		void restore(Polygon2D *in_node) const;
	};

	Polygon2D *node = nullptr; // The polygon in the dock.
	Polygon2D *previous_node = nullptr; // The one before it. Opening the same polygon again keeps the view.

	EditorDock *polygon_edit = nullptr;
	Mode current_mode = MODE_MAX; // Not chosen yet.
	Button *mode_buttons[MODE_MAX];
	Action selected_action = ACTION_CREATE; // The tool button that is on.
	Button *action_buttons[ACTION_MAX]; // One per Action.
	Button *b_snap_enable = nullptr; // Snaps the pointer to the grid.
	Button *b_snap_grid = nullptr; // Shows the grid on the canvas.
	MenuButton *edit_menu = nullptr; // Copies and clears the UV, and opens the grid settings.

	Control *canvas = nullptr; // Draws the handles and takes the pointer input.
	Panel *canvas_background = nullptr; // The panel behind the canvas.
	Polygon2D *preview_polygon = nullptr; // Draws the polygon as the game does, behind the handles.
	EditorZoomWidget *zoom_widget = nullptr;
	HScrollBar *hscroll = nullptr; // The bars hold the scroll position of the canvas.
	VScrollBar *vscroll = nullptr;
	bool center_view_on_draw = false; // True until the next draw has centered the view.

	Ref<ViewPanner> panner; // Pans and zooms with the mouse.
	Vector2 draw_offset; // Scroll position in polygon space.
	real_t draw_zoom = 1.0; // Pixels per unit of polygon space.

	VBoxContainer *bone_scroll_main_vb = nullptr; // The bone panel: the sync button above the list.
	ScrollContainer *bone_scroll = nullptr;
	VBoxContainer *bone_scroll_vb = nullptr; // One check box per bone.
	Button *sync_bones = nullptr; // Takes the bones of the skeleton and keeps the weights it knows.
	HSlider *bone_paint_strength = nullptr; // How much one stroke adds or removes.
	SpinBox *bone_paint_radius = nullptr; // The brush radius in canvas pixels.
	Label *bone_paint_radius_label = nullptr;
	bool bone_painting = false; // A stroke is going on.
	int bone_painting_bone = 0; // The bone of that stroke.
	Vector<float> prev_weights; // The weights when the stroke began.
	Vector2 bone_paint_pos;

	Vector<Vector2> editing_points; // The points when the drag began.
	Snapshot previous;

	Vector2 create_to; // The far end of the line that follows the pointer.
	Vector2 drag_from;
	int point_drag_index = -1;
	int hovered_point = -1;
	bool is_dragging = false;
	bool is_creating = false;
	Vector<int> polygon_create; // Vertices of the custom polygon that is being drawn.
	Action current_action = ACTION_CREATE; // The tool of the drag. A modifier key can change it.

	AcceptDialog *grid_settings = nullptr;
	AcceptDialog *error = nullptr;

	bool use_snap = false; // The snap values live in the project metadata.
	bool snap_show_grid = false;
	Vector2 snap_offset; // Where the grid lines start, in polygon space.
	Vector2 snap_step; // The cell size.

	// Lifecycle and mode.
	void _update_available_modes();
	void _update_polygon_editing_state();
	void _cancel_editing();
	void _show_error(const String &in_text);
	void _watch_node(Polygon2D *in_node, bool in_watch);
	void _select_mode(int in_mode);
	void _show_actions(std::initializer_list<Action> in_actions);
	void _show_bone_tools(bool in_visible);
	void _set_action(int in_mode);
	void _edit_menu_option(int in_option);
	void _replace_polygon_data(const String &in_name, const StringName &in_property, const Vector<Vector2> &in_new, const Vector<Vector2> &in_old);

	// Bones.
	void _sync_bones();
	void _update_bone_list(const Polygon2D *in_for_node);
	void _bone_paint_selected(int in_index);
	int _get_selected_bone() const;

	// View.
	void _setup_panner();
	void _place_scroll_bars();
	void _pan_callback(Vector2 in_scroll_vec, Ref<InputEvent> in_event);
	void _zoom_callback(float in_zoom_factor, Vector2 in_origin, Ref<InputEvent> in_event);
	void _center_view();
	void _scroll_to(const Vector2 &in_position);
	Vector2 _get_texture_size() const;
	void _update_zoom_and_pan(bool in_zoom_at_center);
	void _set_scroll_range(ScrollBar *in_bar, real_t in_min, real_t in_max, real_t in_page, real_t in_value);
	void _center_view_on_draw(bool in_enabled = true);
	PolygonEditRules::CanvasView _get_view() const;

	// Snapping settings.
	void _set_use_snap(bool in_use_arg);
	void _set_show_grid(bool in_show);
	void _store_snap_vector(const char *in_key, const Vector2 &in_value);
	void _set_snap_off_x(real_t in_val);
	void _set_snap_off_y(real_t in_val);
	void _set_snap_step_x(real_t in_val);
	void _set_snap_step_y(real_t in_val);

	// Input.
	void _canvas_input(const Ref<InputEvent> &in_input);
	void _press_button(const Ref<InputEventMouseButton> &in_event, const Transform2D &in_xform);
	void _release_button();
	void _press_create(const Ref<InputEventMouseButton> &in_event, const Transform2D &in_xform);
	void _start_polygon(const Vector2 &in_point);
	void _add_polygon_point(const Vector2 &in_point);
	void _close_new_polygon();
	void _press_create_internal(const Ref<InputEventMouseButton> &in_event, const Transform2D &in_xform);
	void _press_remove_internal(const Ref<InputEventMouseButton> &in_event, const Transform2D &in_xform);
	void _press_edit_point(const Ref<InputEventMouseButton> &in_event, const Transform2D &in_xform);
	void _press_add_polygon(const Ref<InputEventMouseButton> &in_event, const Transform2D &in_xform);
	void _press_remove_polygon(const Ref<InputEventMouseButton> &in_event, const Transform2D &in_xform);
	void _press_paint_weight();
	void _move_pointer(const Ref<InputEventMouseMotion> &in_event, const Transform2D &in_xform);
	void _update_hover(const Ref<InputEventMouseMotion> &in_event, const Transform2D &in_xform);
	void _drag_pointer(const Ref<InputEventMouseMotion> &in_event, const Transform2D &in_xform);
	void _apply_points(const Vector<Vector2> &in_points);
	void _paint_bone_weights(const Transform2D &in_xform);

	// Drawing.
	void _canvas_draw();
	void _draw_background(const Transform2D &in_xform);
	void _draw_snap_grid(const Transform2D &in_xform);
	void _draw_outline(const Transform2D &in_xform, const Vector<Vector2> &in_points, int in_outline_count);
	void _draw_custom_polygons(const Transform2D &in_xform, const Vector<Vector2> &in_points);
	void _draw_handles(const Transform2D &in_xform, const Vector<Vector2> &in_points, int in_outline_count);
	void _draw_weights(const Transform2D &in_xform, const Vector<Vector2> &in_points, const float *in_weights);
	void _draw_bone_overlay(const Transform2D &in_xform);
	void _draw_bone_line(const Transform2D &in_xform, const Transform2D &in_from, const Transform2D &in_to, bool in_current);

	// Building the widgets.
	void _load_snap_state();
	VBoxContainer *_build_dock();
	void _add_mode_buttons(HBoxContainer *in_toolbar);
	void _add_action_buttons(HBoxContainer *in_toolbar);
	void _add_bone_paint_controls(HBoxContainer *in_toolbar);
	void _build_canvas(HSplitContainer *in_split);
	void _add_edit_menu_and_snap_buttons(HBoxContainer *in_toolbar);
	void _build_grid_settings();
	void _build_canvas_controls();
	void _build_bone_panel(HSplitContainer *in_split);

	int _get_polygon_count() const override;

protected:
	virtual Entity2D *_get_node() const override;
	virtual void _set_node(Entity *in_polygon) override;

	virtual Vector2 _get_offset(int in_idx_arg) const override;

	virtual bool _has_uv() const override { return true; }
	virtual void _commit_action() override;

	void _notification(int in_what);
	static void register_members();

	Vector2 snap_point(Vector2 in_target) const;

public:
	Polygon2DEditor();
};

class Polygon2DEditorPlugin : public AbstractPolygon2DEditorPlugin {
	ORBLIT_CLASS(Polygon2DEditorPlugin, AbstractPolygon2DEditorPlugin);

public:
	Polygon2DEditorPlugin();
};
