/**************************************************************************/
/*  canvas_item_editor_plugin.h                                           */

#pragma once

#include "editor/docks/editor_dock.h"
#include "editor/plugins/editor_plugin.h"
#include "scene/debugger/canvas_item_manipulator.h"
#include "scene/ui/box_container.h"

class AcceptDialog;
class Button;
class ButtonGroup;
class CanvasItemEditorViewport;
class ConfirmationDialog;
class CreateDialog;
class EditorData;
class EditorSelection;
class EditorZoomWidget;
class Gradient;
class HFlowContainer;
class HScrollBar;
class HSplitContainer;
class MenuButton;
class PanelContainer;
class PopupMenu;
class RichTextLabel;
class StyleBoxTexture;
class Timer;
class ViewPanner;
class VScrollBar;
class VSeparator;
class VSplitContainer;

class CanvasItemEditorSelectedItem : public Object {
	ORBLIT_CLASS(CanvasItemEditorSelectedItem, Object);

public:
	Transform2D prev_xform;
	Rect2 prev_rect;
	Vector2 prev_pivot;
	Vector2 prev_pivot_ratio;
	real_t prev_anchors[4] = { (real_t)0.0 };

	Transform2D pre_drag_xform;
	Rect2 pre_drag_rect;

	List<real_t> pre_drag_bones_length;
	List<Dictionary> pre_drag_bones_undo_state;

	Dictionary undo_state;
};

class CanvasItemEditor : public EditorDock {
	ORBLIT_CLASS(CanvasItemEditor, EditorDock);

public:
	enum AddNodeOption {
		ADD_NODE,
		ADD_INSTANCE,
		ADD_PASTE,
		ADD_MOVE,
	};

private:
	enum MenuOption {
		SNAP_USE,
		SNAP_USE_NODE_PARENT,
		SNAP_USE_NODE_ANCHORS,
		SNAP_USE_NODE_SIDES,
		SNAP_USE_NODE_CENTER,
		SNAP_USE_OTHER_NODES,
		SNAP_USE_GRID,
		SNAP_USE_GUIDES,
		SNAP_USE_ROTATION,
		SNAP_USE_SCALE,
		SNAP_RELATIVE,
		SNAP_CONFIGURE,
		SNAP_USE_PIXEL,
		SHOW_HELPERS,
		SHOW_RULERS,
		SHOW_GUIDES,
		SHOW_ORIGIN,
		SHOW_VIEWPORT,
		SHOW_INFORMATION,
		SHOW_FRAME_TIME,
		SHOW_POSITION_GIZMOS,
		SHOW_LOCK_GIZMOS,
		SHOW_GROUP_GIZMOS,
		SHOW_TRANSFORMATION_GIZMOS,
		LOCK_SELECTED,
		UNLOCK_SELECTED,
		GROUP_SELECTED,
		UNGROUP_SELECTED,
		ANIM_INSERT_KEY,
		ANIM_INSERT_KEY_EXISTING,
		ANIM_INSERT_POS,
		ANIM_INSERT_ROT,
		ANIM_INSERT_SCALE,
		ANIM_COPY_POSE,
		ANIM_PASTE_POSE,
		ANIM_CLEAR_POSE,
		CLEAR_GUIDES,
		VIEW_CENTER_TO_SELECTION,
		VIEW_FRAME_TO_SELECTION,
		PREVIEW_CANVAS_SCALE,
		SKELETON_MAKE_BONES,
		SKELETON_SHOW_BONES,
		AUTO_RESAMPLE_CANVAS_ITEMS,
	};

	enum GridVisibility {
		GRID_VISIBILITY_SHOW,
		GRID_VISIBILITY_SHOW_WHEN_SNAPPING,
		GRID_VISIBILITY_HIDE,
	};

	enum TransformType {
		POSITION,
		ROTATION,
		SCALE,
	};

	bool selection_menu_additive_selection = false;

	CanvasItemEditorViewport *viewport = nullptr;
	Control *viewport_scrollable = nullptr;

	HScrollBar *h_scroll = nullptr;
	VScrollBar *v_scroll = nullptr;

	// Used for secondary menu items which are displayed depending on the currently selected node
	// (such as MeshInstance's "Mesh" menu).
	PanelContainer *context_toolbar_panel = nullptr;
	HBoxContainer *context_toolbar_hbox = nullptr;
	HashMap<Control *, VSeparator *> context_toolbar_separators;

	void _update_context_toolbar();

	Transform2D transform;
	GridVisibility grid_visibility = GRID_VISIBILITY_SHOW_WHEN_SNAPPING;
	bool show_origin = true;
	bool show_viewport = true;
	bool show_helpers = false;
	bool show_position_gizmos = true;
	bool show_lock_gizmos = true;
	bool show_group_gizmos = true;

	real_t zoom = 1.0;
	Point2 view_offset;
	Point2 previous_update_view_offset;

	Timer *resample_timer = nullptr;
	bool auto_resampling_enabled = true;
	real_t resample_delay = 0.3;

	bool selected_from_canvas = false;
	bool had_visible_selection = false;

	// Default is defined in `clear()`.
	Vector2i primary_grid_step;

	Color selection_rectangle_color;
	Color locked_selection_rectangle_color;

	bool key_pos = true;
	bool key_rot = true;
	bool key_scale = false;

	bool pan_pressed = false;

	int ruler_font_size = 8;
	Point2 node_create_position;
	bool simple_panning = false;

	MenuOption last_option = SNAP_USE;

private:
	Ref<CanvasItemManipulator> ci_manipulator;

	Array selection_results_menu;

	struct _HoverResult {
		Point2 position;
		Ref<Texture2D> icon;
		String name;
	};
	Vector<_HoverResult> hovering_results;

	struct BoneList {
		Transform2D xform;
		real_t length = 0;
		uint64_t last_pass = 0;
	};

	uint64_t bone_last_frame = 0;

	struct BoneKey {
		ObjectID from;
		ObjectID to;
		_FORCE_INLINE_ bool operator<(const BoneKey &in_key) const {
			if (from == in_key.from) {
				return to < in_key.to;
			} else {
				return from < in_key.from;
			}
		}
	};

	HashMap<BoneKey, BoneList> bone_list;
	MenuButton *skeleton_menu = nullptr;

	struct PoseClipboard {
		Vector2 pos;
		Vector2 scale;
		real_t rot = 0;
		ObjectID id;
	};
	List<PoseClipboard> pose_clipboard;

	Button *select_button = nullptr;

	Button *move_button = nullptr;
	Button *scene_paint_button = nullptr;
	Button *scale_button = nullptr;
	Button *rotate_button = nullptr;

	Button *list_select_button = nullptr;
	Button *pivot_button = nullptr;
	Button *pan_button = nullptr;

	Button *ruler_button = nullptr;

	Button *local_space_button = nullptr;
	Button *smart_snap_button = nullptr;
	Button *grid_snap_button = nullptr;
	MenuButton *snap_config_menu = nullptr;
	PopupMenu *smartsnap_config_popup = nullptr;

	Button *lock_button = nullptr;
	Button *unlock_button = nullptr;

	Button *group_button = nullptr;
	Button *ungroup_button = nullptr;

	MenuButton *view_menu = nullptr;
	PopupMenu *grid_menu = nullptr;
	PopupMenu *theme_menu = nullptr;
	PopupMenu *gizmos_menu = nullptr;
	HBoxContainer *animation_hb = nullptr;
	MenuButton *animation_menu = nullptr;

	Button *key_loc_button = nullptr;
	Button *key_rot_button = nullptr;
	Button *key_scale_button = nullptr;
	Button *key_insert_button = nullptr;
	Button *key_auto_insert_button = nullptr;

	PopupMenu *selection_menu = nullptr;
	PopupMenu *add_node_menu = nullptr;
	CreateDialog *add_node_dialog = nullptr;

	Control *top_ruler = nullptr;
	Control *left_ruler = nullptr;

	bool updating_value_dialog = false;
	Transform2D original_transform;

	Rect2 box_selection_rect;
	CursorShape cursor_shape_override = CURSOR_ARROW;

	Ref<StyleBoxTexture> select_sb;
	Ref<Texture2D> select_handle;
	Ref<Texture2D> anchor_handle;

	Ref<Shortcut> drag_pivot_shortcut;
	Ref<Shortcut> set_pivot_shortcut;
	Ref<Shortcut> multiply_grid_step_shortcut;
	Ref<Shortcut> divide_grid_step_shortcut;
	Ref<Shortcut> reset_transform_position_shortcut;
	Ref<Shortcut> reset_transform_rotation_shortcut;
	Ref<Shortcut> reset_transform_scale_shortcut;

	Ref<ViewPanner> panner;
	void _pan_callback(Vector2 in_scroll_vec, Ref<InputEvent> in_event);
	void _zoom_callback(float in_zoom_factor, Vector2 in_origin, Ref<InputEvent> in_event);

	Dictionary _get_context_data();

	bool _select_click_on_item(const Variant &in_node_arg, bool in_append);

	ConfirmationDialog *snap_dialog = nullptr;

	CanvasItem *ref_item = nullptr;

	bool _get_selection_callback(Array out_selection);
	void _box_selection_updated(const Rect2 &in_rect_arg);

	void _box_selected(const Array &in_selection);
	void _clear_selection_requested(bool in_selected_from_canvas);
	void _selection_menu_requested(const Array &in_selection, const Point2 &in_pos_arg, bool in_append);
	void _tool_menu_requested(const Point2 &in_pos_arg);
	void _commit_guide_meta_requested(const String &in_msg_arg, const Dictionary &in_meta);

	void _save_canvas_state_requested(const Array &in_selection, bool in_save_bones);
	void _restore_canvas_state_requested(const Array &in_selection, bool in_restore_bones);
	void _commit_canvas_state_requested(const Array &in_selection, const String &in_message, bool in_commit_bones);

	Vector2 _anchor_to_position(const Control *in_control, Vector2 anchor);
	Vector2 _position_to_anchor(const Control *in_control, Vector2 position);

	void _prepare_view_menu();
	void _popup_callback(int in_op);
	// A plain bool setting of the editor, how it is saved and which menu shows its checkmark.
	struct ViewFlag {
		const char *key;
		int menu_id;
		bool CanvasItemEditor::*flag;
		bool in_gizmos_menu;
	};
	static const ViewFlag view_flags[6];

	// One bit of the manipulator's snap mode, how it is saved and which menu shows its checkmark.
	struct SnapBit {
		const char *key;
		int menu_id;
		int mask;
		bool in_smart_popup;
	};
	static const SnapBit snap_bits[7];

	static void _set_item_checked(PopupMenu *in_menu, int in_id, bool in_checked);
	void _restore_view_state(const Dictionary &in_state, bool &out_rescroll);
	void _restore_snap_state(const Dictionary &in_state);
	void _restore_visibility_state(const Dictionary &in_state, bool &out_rescroll);

	bool _toggle_view_flag(int in_op);
	bool _toggle_overlay_option(int in_op);
	bool _toggle_snap_option(int in_op);
	void _edit_selection_meta(int in_op);
	void _copy_pose();
	void _paste_pose();
	void _clear_pose();
	void _clear_guides();
	void _toggle_bone_gizmos();
	void _make_bones_from_selection();
	void _toggle_auto_resampling();

	HFlowContainer *_build_frame();
	void _define_zoom_shortcuts();
	void _build_view_controls();
	void _build_viewport();
	void _build_manipulator();
	void _build_tool_buttons(BoxContainer *in_hbox);
	void _build_selection_buttons(BoxContainer *in_hbox);
	void _build_snap_toolbar(HFlowContainer *in_flow);
	void _build_skeleton_menu(HFlowContainer *in_flow);
	void _build_view_menu(HFlowContainer *in_flow);
	void _build_animation_controls(HFlowContainer *in_flow);
	void _build_popups();
	void _wire_action_popup(PopupMenu *in_popup, bool in_stay_open);

	struct AnchorSet;
	AnchorSet _collect_anchors(const Control *in_control, const Transform2D &in_xform);
	void _draw_anchor_drag_guides(const Control *in_control, const AnchorSet &in_anchors, int in_dragged_corner, const Transform2D &in_xform);
	void _draw_side_margins(Control *in_control, const Transform2D &in_xform);
	void _draw_pre_drag_outline(CanvasItem *in_item);
	void _draw_item_marker(CanvasItem *in_item, const Transform2D &in_xform);
	void _draw_item_handles(CanvasItem *in_item, const Transform2D &in_xform);
	void _draw_resize_handles(CanvasItem *in_item, const Transform2D &in_xform);
	void _draw_move_handles(CanvasItem *in_item, const Transform2D &in_xform);
	void _draw_scale_handles(CanvasItem *in_item, const Transform2D &in_xform);
	void _draw_drag_overlays();
	void _draw_dragged_guide(bool in_vertical, const Color &in_guide_color);
	Transform2D _ruler_unit_transform(real_t in_tick_scale);
	void _update_drag_message();
	bool updating_scroll = false;
	void _update_scroll(real_t);
	void _update_scrollbars();
	void _place_overlay_panels();
	void _update_scroll_ranges();
	void _place_scrollbars();
	Rect2 _get_scrollable_area();
	void _snap_changed();
	void _selection_result_pressed(int);
	void _selection_menu_hide();
	void _add_node_pressed(int in_result);
	void _paste_nodes_at_click();
	void _move_nodes_to_click();
	void _step_grid_by_shortcut(const Ref<InputEvent> &in_ev);
	void _reset_by_shortcut(const Ref<InputEvent> &in_ev);
	Transform2D _get_paste_parent_inverse() const;
	void _create_node();
	void _instantiate_scene(const String &in_path);
	void _update_editor_settings();
	void _prepare_grid_menu();
	void _on_grid_menu_id_pressed(int in_id_arg);
	void _reset_transform(TransformType in_type_arg);
	GridVisibility _toggled_grid_visibility() const;
	void _update_oversampling();

public:
	enum ThemePreviewMode {
		THEME_PREVIEW_PROJECT,
		THEME_PREVIEW_EDITOR,
		THEME_PREVIEW_DEFAULT,

		THEME_PREVIEW_MAX // The number of options for enumerating.
	};

private:
	ThemePreviewMode theme_preview = THEME_PREVIEW_PROJECT;
	void _switch_theme_preview(int in_mode);

	List<CanvasItem *> _get_edited_canvas_items(bool in_retrieve_locked = false, bool in_remove_canvas_item_if_parent_in_selection = true, bool *out_has_locked_items = nullptr) const;
	Rect2 _get_encompassing_rect_from_list(const List<CanvasItem *> &in_list_arg);
	void _expand_encompassing_rect_using_children(Rect2 &out_rect_arg, const Entity *in_node_arg, bool &out_first, const Transform2D &in_parent_xform = Transform2D(), const Transform2D &in_canvas_xform = Transform2D(), bool include_locked_nodes = true);
	Rect2 _get_encompassing_rect(const Entity *in_node_arg);

	Object *_get_editor_data(Object *in_what);

	void _insert_animation_keys(bool in_location, bool in_rotation, bool in_scale, bool in_on_existing);

	void _keying_changed();

	virtual void shortcut_input(const Ref<InputEvent> &in_ev) override;

	void _draw_text_at_position(Point2 in_position, const String &in_string_arg, Side in_side);
	void _draw_margin_at_position(int in_value, Point2 in_position, Side in_side);
	void _draw_percentage_at_position(real_t in_value, Point2 in_position, Side in_side);
	void _draw_straight_line(Point2 in_from, Point2 in_to, Color in_color);

	void _draw_smart_snapping();
	void _draw_rulers();
	void _draw_guides();
	void _draw_focus();
	void _draw_grid();
	void _draw_ruler_tool();
	void _draw_control_anchors(Control *control);
	void _draw_control_helpers(Control *control);
	void _draw_selection();
	void _draw_axis();
	void _draw_invisible_nodes_positions(Entity *in_node_arg, const Transform2D &in_parent_xform = Transform2D(), const Transform2D &in_canvas_xform = Transform2D());
	void _draw_locks_and_groups(Entity *in_node_arg, const Transform2D &in_parent_xform = Transform2D(), const Transform2D &in_canvas_xform = Transform2D());
	void _draw_hover();
	void _draw_message();

	void _draw_viewport();

	bool _gui_input_zoom_or_pan(const Ref<InputEvent> &in_event, bool in_already_accepted);
	bool _gui_input_hover(const Ref<InputEvent> &in_event);

	void _gui_input_viewport(const Ref<InputEvent> &in_event);
	void _update_cursor();
	void _update_lock_and_group_button();

	void _selection_changed();
	bool _has_visible_selection();
	void _update_tool_tooltips();
	void _on_start();
	void _on_frame();
	void _redraw_if_item_changed(CanvasItem *in_item);
	void _redraw_if_control_changed(Control *in_control, CanvasItemEditorSelectedItem *io_data);
	void _redraw_if_bones_changed();
	void _apply_stage_visibility();
	void _focus_selection(int in_op);
	Rect2 _get_selection_screen_rect();
	List<CanvasItem *> _modified_canvas_items(const Array &in_selection);
	void _add_commit_steps(const List<CanvasItem *> &in_items, bool in_commit_bones);
	void _record_drags(const List<CanvasItem *> &in_items, bool in_commit_bones);
	Vector<_HoverResult> _collect_hover_results(const Point2 &in_click);
	bool _hover_results_changed(const Vector<_HoverResult> &in_found) const;

	void _project_settings_changed();

	VBoxContainer *controls_vb = nullptr;
	Control *info_panel_container = nullptr;
	Control *frame_time_panel_container = nullptr;
	Button *button_center_view = nullptr;
	EditorZoomWidget *zoom_widget = nullptr;
	void _update_zoom(real_t in_zoom);
	void _shortcut_zoom_set(real_t in_zoom);
	void _zoom_on_position(real_t in_zoom, Point2 in_position = Point2());
	void _button_toggle_local_space(bool in_status);
	void _button_toggle_smart_snap(bool in_status);
	void _button_toggle_grid_snap(bool in_status);
	void _button_tool_select(int in_index);

	HSplitContainer *left_panel_split = nullptr;
	HSplitContainer *right_panel_split = nullptr;
	VSplitContainer *bottom_split = nullptr;

	void _set_owner_for_node_and_children(Entity *in_node_arg, Entity *in_owner);

	friend class CanvasItemEditorPlugin;

protected:
	void _notification(int in_what);

	static void register_members();

	static CanvasItemEditor *singleton;

public:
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

	String message;

	Transform2D get_canvas_transform() const { return transform; }

	static CanvasItemEditor *get_singleton() { return singleton; }
	Dictionary get_state() const;
	void set_state(const Dictionary &in_state_arg);
	void clear();

	void add_control_to_menu_panel(Control *in_control);
	void remove_control_from_menu_panel(Control *in_control);

	void add_control_to_left_panel(Control *in_control);
	void remove_control_from_left_panel(Control *in_control);

	void add_control_to_right_panel(Control *in_control);
	void remove_control_from_right_panel(Control *in_control);

	VSplitContainer *get_bottom_split();

	CanvasItemEditorViewport *get_viewport_control() { return viewport; }

	Control *get_controls_container() { return controls_vb; }
	Control *get_info_panel_container() { return info_panel_container; }
	Control *get_frame_time_panel_container() { return frame_time_panel_container; }

	void update_viewport();

	Ref<CanvasItemManipulator> get_canvas_item_manipulator() { return ci_manipulator; }
	CanvasItemManipulator::Tool get_current_tool() { return ci_manipulator->get_tool(); }
	void set_current_tool(CanvasItemManipulator::Tool in_tool);

	bool is_grid_visible() const;

	double get_zoom() const { return zoom; }
	Point2 get_view_offset() const { return view_offset; }

	void edit(CanvasItem *in_canvas_item);

	void focus_selection();
	void center_at(const Point2 &in_pos_arg);

	void set_cursor_shape_override(CursorShape in_shape = CURSOR_ARROW);
	virtual CursorShape get_cursor_shape(const Point2 &in_pos_arg) const override;

	ThemePreviewMode get_theme_preview() const { return theme_preview; }

	bool cyclical_dependency_exists(const String &in_target_scene_path, Entity *in_desired_node) const;
	void add_node_to_scene(Entity *in_parent, Entity *in_child, const Vector2 &in_target_position);

	EditorSelection *editor_selection = nullptr;

	CanvasItemEditor();
};

class CanvasItemEditorPlugin : public EditorPlugin {
	ORBLIT_CLASS(CanvasItemEditorPlugin, EditorPlugin);

	CanvasItemEditor *canvas_item_editor = nullptr;

protected:
	void _notification(int in_what);

public:
	virtual String get_plugin_name() const override { return "2D"; }
	virtual void edit(Object *in_object) override;
	virtual bool handles(Object *in_object) const override;
	virtual void make_visible(bool in_visible) override;
	virtual Dictionary get_state() const override;
	virtual void set_state(const Dictionary &in_state_arg) override;
	virtual void clear() override;

	CanvasItemEditor *get_canvas_item_editor() { return canvas_item_editor; }

	CanvasItemEditorPlugin();
};

class CanvasItemEditorViewport : public Control {
	ORBLIT_CLASS(CanvasItemEditorViewport, Control);

	static constexpr int32_t FRAME_TIME_HISTORY = 20;
	double cpu_time_history[FRAME_TIME_HISTORY];
	int cpu_time_history_index;
	double gpu_time_history[FRAME_TIME_HISTORY];
	int gpu_time_history_index;

	// The type of node that will be created when dropping texture into the viewport.
	String default_texture_node_type;
	// Entity types that are available to select from when dropping texture into viewport.
	Vector<String> texture_node_types;

	Vector<String> selected_files;
	Entity *target_node = nullptr;
	Point2 drop_pos;

	CanvasItemEditor *canvas_item_editor = nullptr;
	Control *preview_node = nullptr;
	AcceptDialog *accept = nullptr;
	AcceptDialog *texture_node_type_selector = nullptr;
	RichTextLabel *tooltip_panel = nullptr;
	Ref<ButtonGroup> button_group;

	PanelContainer *info_panel = nullptr;
	Label *info_label = nullptr;

	Ref<Gradient> frame_time_gradient;
	PanelContainer *frame_time_panel = nullptr;
	VBoxContainer *frame_time_vbox = nullptr;
	Label *cpu_time_label = nullptr;
	Label *gpu_time_label = nullptr;
	Label *fps_label = nullptr;

	bool show_information = false;
	bool show_frame_time = false;

	void _on_mouse_exit();
	void _on_select_texture_node_type(Object *selected);
	void _on_change_type_confirmed();

	void _create_preview(const Vector<String> &files) const;
	bool _add_preview_children(const Ref<Resource> &in_res) const;
	void _remove_preview();

	bool _is_any_texture_selected() const;
	void _add_named_node(Entity *in_parent, Entity *in_child, const String &in_path, const Point2 &in_scene_pos);
	void _create_texture_node(Entity *in_parent, Entity *in_child, const String &in_path, const Point2 &in_point);
	void _create_audio_node(Entity *in_parent, const String &in_path, const Point2 &in_point);
	bool _create_instance(Entity *in_parent, const String &in_path, const Point2 &in_point);
	void _create_mesh_node(Entity *in_parent, const String &in_path, const Point2 &in_point);
	void _create_script_node(Entity *in_parent, const String &in_path, const Point2 &in_point);
	bool _open_dropped_scene();
	void _drop_file(const String &in_path, PackedStringArray &out_error_files);
	void _perform_drop_data();
	void _show_texture_node_type_selector();
	void _update_theme();

	void _build_type_selector();
	void _build_tooltip_panel();
	void _build_info_panel();
	void _build_frame_time_panel();
	void _update_info_text();
	void _update_frame_time();

protected:
	void _notification(int in_what);

public:
	virtual bool can_drop_data(const Point2 &in_point, const Variant &in_data_arg) const override;
	virtual void drop_data(const Point2 &in_point, const Variant &in_data_arg) override;

	void set_hint_label(const String &in_title, const String &in_description) const;

	void set_show_information(bool in_enabled);
	bool is_showing_information() const;

	void set_show_frame_time(bool in_enabled);
	bool is_showing_frame_time() const;

	CanvasItemEditorViewport(CanvasItemEditor *in_canvas_item_editor);
	~CanvasItemEditorViewport();
};
