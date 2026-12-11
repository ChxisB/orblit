/**************************************************************************/
/*  grid_map_editor_plugin.h                                              */

#pragma once

#include "../grid_map.h"
#include "grid_map_editor_rules.h"

#include "editor/docks/editor_dock.h"
#include "editor/plugins/editor_plugin.h"
#include "scene/ui/box_container.h"

class EditorUndoRedoManager;
class EditorZoomWidget;
class Entity3DEditorViewport;
class FilterLineEdit;
class MenuButton;
class ItemList;
class SpinBox;
class TreeItem;
class Tree;
class ConfirmationDialog;
class ButtonGroup;
class Button;
class BaseButton;

class GridMapEditor : public EditorDock {
	ORBLIT_CLASS(GridMapEditor, EditorDock);

	// The grid is drawn this many cells out from the cursor.
	static constexpr int32_t GRID_CURSOR_SIZE = 50;

	enum InputAction {
		INPUT_NONE,
		INPUT_SELECT,
		INPUT_PASTE,
		INPUT_PICK,
		INPUT_ERASE,
		INPUT_TRANSFORM,
		INPUT_PAINT,
	};

	enum DisplayMode {
		DISPLAY_LIST,
		DISPLAY_THUMBNAIL,
	};

	// The rotate entries and the axis entries are consecutive, because the menu code works with their offsets.
	enum Menu {
		MENU_OPTION_GRIDMAP_SETTINGS,
		MENU_OPTION_SELECTION_FILL,
		MENU_OPTION_SELECTION_CLEAR,
		MENU_OPTION_SELECTION_MOVE,
		MENU_OPTION_SELECTION_DUPLICATE,
		MENU_OPTION_PASTE_SELECTS,
		MENU_OPTION_CURSOR_CLEAR_ROTATION,
		MENU_OPTION_CURSOR_ROTATE_X,
		MENU_OPTION_CURSOR_ROTATE_Y,
		MENU_OPTION_CURSOR_ROTATE_Z,
		MENU_OPTION_CURSOR_BACK_ROTATE_X,
		MENU_OPTION_CURSOR_BACK_ROTATE_Y,
		MENU_OPTION_CURSOR_BACK_ROTATE_Z,
		MENU_OPTION_VIEWPORT_OVERRIDE,
		MENU_OPTION_PREV_LEVEL,
		MENU_OPTION_NEXT_LEVEL,
		MENU_OPTION_X_AXIS,
		// Y and Z follow X.
		MENU_OPTION_Y_AXIS,
		MENU_OPTION_Z_AXIS,
	};

	// One cell that a stroke changed, with what it held before, for the undo.
	struct SetItem {
		int old_value = 0;
		int old_orientation = 0;
		int new_value = 0;
		int new_orientation = 0;
		Vector3i position;
	};

	// One cell of the copied selection, with the preview that follows the cursor.
	struct ClipboardItem {
		RID instance;
		int orientation = 0;
		Vector3 grid_offset;
		int cell_item = 0;
	};

	struct Selection {
		bool active = false;
		Vector3 end;
		Vector3 begin;
		Vector3 current;
		Vector3 click;
	};

	struct PasteIndicator {
		int orientation = 0;
		Vector3 distance_from_cursor;
		Vector3 end;
		Vector3 begin;
		Vector3 current;
		Vector3 click;
	};

	// What is being edited.
	GridMap *node = nullptr;
	Ref<MeshLibrary> mesh_library = nullptr;

	// The interaction in progress.
	InputAction input_action = INPUT_NONE;
	bool valid_mb_press = false;
	bool updating = false;
	double accumulated_floor_delta = 0.0;
	LocalVector<SetItem> set_items;
	LocalVector<ClipboardItem> clipboard_items;
	bool clipboard_is_move = false;
	Selection selection;
	Selection last_selection;
	PasteIndicator paste_indicator;

	// The cursor and the grid it moves on.
	int display_mode = DISPLAY_THUMBNAIL;
	int selected_palette = -1;
	int cursor_rot = 0;
	Vector3i cursor_gridpos;
	Vector3 cursor_origin;
	Transform3D cursor_transform;
	bool cursor_visible = false;

	Viewport *last_viewport = nullptr;
	bool allow_viewport_override = true;
	Vector3 grid_ofs;
	int edit_floor[3];
	Vector3::Axis edit_axis_select = Vector3::AXIS_Y;
	Vector3::Axis viewport_axis = edit_axis_select;
	Transform3D edit_grid_xform;
	Transform3D grid_xform;

	// Rendering handles.
	RID paste_instance;
	RID paste_mesh;
	RID selection_level_instance[3];
	RID selection_level_mesh[3];
	RID selection_instance;
	RID selection_mesh;
	RID cursor_instance;
	RID cursor_mesh;
	RID grid_instance[3];
	RID grid[3];

	Ref<StandardMaterial3D> selection_floor_mat;
	Ref<StandardMaterial3D> outer_mat;
	Ref<StandardMaterial3D> inner_mat;
	Ref<StandardMaterial3D> cursor_outer_mat;
	Ref<StandardMaterial3D> cursor_inner_mat;
	Ref<StandardMaterial3D> indicator_mat;
	Color pick_color;
	Color erase_color;
	Color default_color;

	// Controls.
	Label *info_message = nullptr;
	ItemList *mesh_library_palette = nullptr;
	MarginContainer *item_palette_mc = nullptr;
	Tree *categories = nullptr;
	SpinBox *settings_pick_distance = nullptr;
	VBoxContainer *settings_vbc = nullptr;
	ConfirmationDialog *settings_dialog = nullptr;
	FilterLineEdit *search_box = nullptr;
	EditorZoomWidget *zoom_widget = nullptr;
	Button *mode_list = nullptr;
	Button *mode_thumbnail = nullptr;
	Button *clear_rotation_button = nullptr;
	Button *rotate_z_button = nullptr;
	Button *rotate_y_button = nullptr;
	Button *rotate_x_button = nullptr;
	Button *delete_action_button = nullptr;
	Button *duplicate_action_button = nullptr;
	Button *move_action_button = nullptr;
	Button *fill_action_button = nullptr;
	Button *pick_mode_button = nullptr;
	Button *paint_mode_button = nullptr;
	Button *erase_mode_button = nullptr;
	Button *select_mode_button = nullptr;
	Button *transform_mode_button = nullptr;
	Ref<ButtonGroup> mode_buttons_group;
	TightLocalVector<BaseButton *> viewport_shortcut_buttons;
	HBoxContainer *toolbar = nullptr;
	SpinBox *floor = nullptr;
	MenuButton *options = nullptr;

	friend class GridMapEditorPlugin;

	// Building the dock.
	void _build_settings_dialog();
	Button *_add_tool_button(HBoxContainer *in_row, const Ref<Shortcut> &in_shortcut, const char *in_label);
	void _build_toolbar(VBoxContainer *in_column);
	void _build_mode_buttons(HBoxContainer *in_toolbar);
	void _build_action_buttons(HBoxContainer *in_toolbar);
	void _build_rotation_buttons(HBoxContainer *in_toolbar);
	void _build_floor_and_search(HBoxContainer *in_toolbar);
	void _build_view_controls(HBoxContainer *in_toolbar);
	void _build_options_menu(HBoxContainer *in_toolbar);
	void _build_palette(VBoxContainer *in_column);
	void _build_cursor_meshes();
	void _build_materials();
	void _register_shortcuts();
	void _update_theme();

	// The floor and the axis that is edited.
	void update_grid(); // Change which and where the grid is displayed.
	void _draw_grids(const Vector3 &cell_size);
	void _update_edit_axis();
	Vector3::Axis _get_edit_axis() const { return allow_viewport_override ? viewport_axis : edit_axis_select; }
	void _view_state_changed(Entity3DEditorViewport *in_viewport);
	void _floor_changed(float in_value);
	void _floor_mouse_exited();
	void _show_viewports_transform_gizmo(bool in_value);
	void _on_tool_mode_changed();

	// The cursor.
	void _update_cursor_transform();
	void _update_cursor_instance();
	void _move_cursor_to(const Vector3 &in_hit);
	RID _create_cursor_instance(const RID &in_scenario);
	Vector3 _compute_cursor_origin() const;
	bool _find_cursor_hit(Camera3D *in_camera, const Point2 &in_point, Vector3 &out_hit) const;
	String _get_cursor_coordinates() const;

	// The menu.
	void _menu_option(int);
	void _step_level(int in_delta);
	void _pick_edit_axis(int in_axis);
	void _toggle_viewport_override();
	void _rotate_cursor(int in_option);
	void _turn_selected_cells(const Vector3 &in_turn);
	int _get_turned_orientation(int in_orientation, const Vector3 &in_turn) const;
	void _clear_cursor_rotation();
	void _toggle_paste_selects();
	void _copy_selection(bool in_move);

	// The selection.
	void _update_selection_transform();
	void _validate_selection();
	void _set_selection(bool in_active, const Vector3 &in_begin = Vector3(), const Vector3 &in_end_arg = Vector3());
	Array _get_selected_cells() const;
	LocalVector<Vector3i> _get_selection_cells() const;
	bool _has_selection() const;
	AABB _get_selection() const;
	void _finish_selection_action(EditorUndoRedoManager *in_history);
	void _delete_selection();
	void _delete_selection_with_undo();
	void _clear_selection_with_undo();
	void _fill_selection();

	// The clipboard and the paste.
	void _setup_paste_mode();
	void _update_paste_indicator();
	void _set_clipboard_data();
	void _clear_clipboard_data();
	void _cancel_pending_move();
	void _do_paste();
	const ClipboardItem *_find_item_at_origin(const Vector3 &in_position) const;
	void _record_pasted_cell(EditorUndoRedoManager *in_history, const ClipboardItem &in_item, const Basis &in_turn);

	// Input.
	bool do_input_action(Camera3D *in_camera, const Point2 &in_point, bool in_click);
	bool _can_apply_action() const;
	void _select_to_cursor(bool in_click);
	void _pick_at_cursor();
	void _stroke_to_cursor();
	void _record_cell(const Vector3i &in_cell, int in_value, int in_orientation);
	void _commit_stroke();
	bool _on_key_pressed(const Ref<InputEventKey> &in_key, const Ref<InputEvent> &in_event, EditorPlugin::AfterGUIInput &out_result);
	void _on_escape();
	bool _on_menu_shortcut(const Ref<InputEvent> &in_event);
	bool _on_mouse_button(Camera3D *in_camera, const Ref<InputEventMouseButton> &in_button, EditorPlugin::AfterGUIInput &out_result);
	bool _on_button_pressed(Camera3D *in_camera, const Ref<InputEventMouseButton> &in_button, EditorPlugin::AfterGUIInput &out_result);
	bool _on_button_released(const Ref<InputEventMouseButton> &in_button, EditorPlugin::AfterGUIInput &out_result);
	void _begin_left_press();
	void _scroll_floor(double in_amount);

	// The palette of the mesh library.
	void update_palette();
	void _update_resource_preview(const String &in_path, const Ref<Texture2D> &in_preview, const Ref<Texture2D> &in_small_preview, int in_idx_arg);
	void _update_mesh_library();
	void _watch_mesh_library(bool in_watch);
	void _set_display_mode(int in_mode);
	void _item_selected_cbk(int idx);
	void _text_changed(const String &in_text);
	void _mesh_library_palette_input(const Ref<InputEvent> &in_ie);
	void _icon_size_changed(float in_value);
	void _set_palette_columns(float in_min_size);
	void _add_palette_item(int in_item_id, const String &in_name);
	void _set_palette_usable(bool in_usable);
	void _on_categories_item_activated();
	void _rebuild_categories();
	void _add_child_categories_recursive(Tree *in_categories, TreeItem *in_ti_parent, const StringName &in_category, const GridMapEditorRules::CategoryMap &in_mapping);

	void _attach_node();
	void _detach_node();

protected:
	void _notification(int in_what);
	static void register_members();

	virtual void update_layout(EditorDock::DockLayout in_layout, int in_slot) override;

public:
	EditorPlugin::AfterGUIInput forward_spatial_input_event(Camera3D *in_camera, const Ref<InputEvent> &in_event);

	void edit(GridMap *in_gridmap);
	~GridMapEditor();
	GridMapEditor();
};

class GridMapEditorPlugin : public EditorPlugin {
	ORBLIT_CLASS(GridMapEditorPlugin, EditorPlugin);

	GridMapEditor *grid_map_editor = nullptr;

protected:
	void _notification(int in_what);
	static void register_members();

public:
	virtual void forward_3d_draw_over_viewport(Control *in_overlay) override;
	virtual EditorPlugin::AfterGUIInput forward_3d_gui_input(Camera3D *in_camera, const Ref<InputEvent> &in_event) override { return grid_map_editor->forward_spatial_input_event(in_camera, in_event); }
	virtual String get_plugin_name() const override { return "GridMap"; }
	virtual void edit(Object *in_object) override;
	virtual bool handles(Object *in_object) const override;
	virtual void make_visible(bool in_visible) override;

	GridMap *get_current_grid_map() const;
	void set_selection(const Vector3i &in_begin, const Vector3i &in_end_arg);
	Array get_selected_cells() const;
	bool has_selection() const;
	AABB get_selection() const;
	void clear_selection();
	void set_selected_palette_item(int in_item) const;
	int get_selected_palette_item() const;
};
