/**************************************************************************/
/*  entity_spatial_editor_viewport.h                                           */

#pragma once

#include "editor/plugins/editor_plugin.h"
#include "editor/scene/spatial/entity_spatial_editor_gizmos.h"
#include "editor/scene/spatial/entity_spatial_gizmo_layout.h"
#include "editor/scene/spatial/entity_spatial_gizmo_picking.h"
#include "editor/scene/spatial/entity_spatial_navigation_rules.h"
#include "editor/scene/spatial/entity_spatial_overlay_math.h"
#include "editor/scene/spatial/entity_spatial_ruler_layout.h"
#include "editor/scene/spatial/entity_spatial_transform_rules.h"
#include "editor/themes/editor_scale.h"
#include "scene/debugger/view_spatial_controller.h"
#include "scene/ui/margin_container.h"

class AcceptDialog;
class CheckBox;
class EditorSelection;
class Gradient;
class Prefab;
class ImmediateMesh;
class MenuButton;
class MeshInstance3D;
class Entity3DEditor;
class Entity3DEditorViewport;
class HBoxContainer;
class PanelContainer;
class RichTextLabel;
class SplitContainer;
class SubViewport;
class SubViewportContainer;
class TriangleMesh;
class VBoxContainer;

class Entity3DEditorSelectedItem : public Object {
	ORBLIT_CLASS(Entity3DEditorSelectedItem, Object);

public:
	AABB aabb;
	Transform3D original; // original location when moving
	Transform3D original_local;
	Transform3D last_xform; // last transform
	bool last_xform_dirty;
	Entity3D *sp = nullptr;
	RID sbox_instance;
	RID sbox_instance_offset;
	RID sbox_instance_xray;
	RID sbox_instance_xray_offset;
	Ref<EditorEntity3DGizmo> gizmo;
	HashMap<int, Transform3D> subgizmos; // Key: Subgizmo ID, Value: Initial subgizmo transform.

	Entity3DEditorSelectedItem() {
		sp = nullptr;
		last_xform_dirty = true;
	}
	~Entity3DEditorSelectedItem();
};

class ViewportNavigationControl : public Control {
	ORBLIT_CLASS(ViewportNavigationControl, Control);

	Entity3DEditorViewport *viewport = nullptr;
	Vector2i focused_mouse_start;
	Vector2 focused_pos;
	bool hovered = false;
	int focused_index = -1;
	View3DController::NavigationMode nav_mode = View3DController::NavigationMode::NAV_MODE_NONE;

	const float AXIS_CIRCLE_RADIUS = 30.0f * EDSCALE;

protected:
	void _notification(int in_what);
	virtual void gui_input(const Ref<InputEvent> &in_event) override;
	void _draw();
	void _process_click(int in_index, Vector2 in_position, bool in_pressed);
	void _process_drag(int in_index, Vector2 in_position, Vector2 in_relative_position);
	void _update_navigation();
	void _move_cursor(const Vector2 &in_direction, real_t in_speed);

public:
	void set_navigation_mode(View3DController::NavigationMode in_nav_mode);
	void set_viewport(Entity3DEditorViewport *in_viewport);
};

class ViewportRotationControl : public Control {
	ORBLIT_CLASS(ViewportRotationControl, Control);

	using Axis2D = EntityNavigationRules::AxisPoint;

	Entity3DEditorViewport *viewport = nullptr;
	Vector<Color> axis_colors;
	Vector<int> axis_menu_options;
	Vector2i orbiting_mouse_start;
	Point2 original_mouse_pos;
	View3DController::Cursor saved_cursor;
	int orbiting_index = -1;
	int focused_axis = -2;
	bool gizmo_activated = false;

	const float AXIS_CIRCLE_RADIUS = 8.0f * EDSCALE;

protected:
	void _notification(int in_what);
	virtual void gui_input(const Ref<InputEvent> &in_event) override;
	void _draw();
	void _draw_axis(const Axis2D &in_axis);
	void _draw_positive_axis(const Axis2D &in_axis, const EntityNavigationRules::AxisPalette &in_palette);
	void _draw_negative_axis(const Axis2D &in_axis, const EntityNavigationRules::AxisPalette &in_palette);
	Vector<Axis2D> _get_sorted_axis() const;
	void _refresh_axis_data();
	void _cancel_orbit();
	void _handle_button(const Ref<InputEventMouseButton> &in_button);
	void _update_focus();
	void _process_click(int in_index, Vector2 in_position, bool in_pressed);
	void _process_drag(Ref<InputEventWithModifiers> in_event, int in_index, Vector2 in_position, Vector2 in_relative_position);

public:
	void set_viewport(Entity3DEditorViewport *in_viewport);
};

class Entity3DEditorViewport : public Control {
	ORBLIT_CLASS(Entity3DEditorViewport, Control);
	friend class Entity3DEditor;
	friend class ViewportNavigationControl;
	friend class ViewportRotationControl;
	enum {
		VIEW_TOP,
		VIEW_BOTTOM,
		VIEW_LEFT,
		VIEW_RIGHT,
		VIEW_FRONT,
		VIEW_REAR,
		VIEW_CENTER_TO_ORIGIN,
		VIEW_CENTER_TO_SELECTION,
		VIEW_CENTER_TO_AABB,
		VIEW_ALIGN_TRANSFORM_WITH_VIEW,
		VIEW_ALIGN_ROTATION_WITH_VIEW,
		VIEW_PERSPECTIVE,
		VIEW_ENVIRONMENT,
		VIEW_ORTHOGONAL,
		VIEW_SWITCH_PERSPECTIVE_ORTHOGONAL,
		VIEW_HALF_RESOLUTION,
		VIEW_AUDIO_LISTENER,
		VIEW_AUDIO_DOPPLER,
		VIEW_GIZMOS,
		VIEW_TRANSFORM_GIZMO,
		VIEW_GRID,
		VIEW_INFORMATION,
		VIEW_FRAME_TIME,

		// < Keep in sync with menu.
		VIEW_DISPLAY_NORMAL,
		VIEW_DISPLAY_WIREFRAME,
		VIEW_DISPLAY_OVERDRAW,
		VIEW_DISPLAY_LIGHTING,
		VIEW_DISPLAY_UNSHADED,
		VIEW_DISPLAY_ADVANCED,
		// Advanced menu:
		VIEW_DISPLAY_DEBUG_PSSM_SPLITS,
		VIEW_DISPLAY_NORMAL_BUFFER,
		VIEW_DISPLAY_DEBUG_SHADOW_ATLAS,
		VIEW_DISPLAY_DEBUG_DIRECTIONAL_SHADOW_ATLAS,
		VIEW_DISPLAY_DEBUG_DECAL_ATLAS,
		VIEW_DISPLAY_DEBUG_AREA_LIGHT_ATLAS,
		VIEW_DISPLAY_DEBUG_VOXEL_GI_ALBEDO,
		VIEW_DISPLAY_DEBUG_VOXEL_GI_LIGHTING,
		VIEW_DISPLAY_DEBUG_VOXEL_GI_EMISSION,
		VIEW_DISPLAY_DEBUG_SDFGI,
		VIEW_DISPLAY_DEBUG_SDFGI_PROBES,
		VIEW_DISPLAY_DEBUG_SCENE_LUMINANCE,
		VIEW_DISPLAY_DEBUG_SSAO,
		VIEW_DISPLAY_DEBUG_SSIL,
		VIEW_DISPLAY_DEBUG_GI_BUFFER,
		VIEW_DISPLAY_DEBUG_DISABLE_LOD,
		VIEW_DISPLAY_DEBUG_CLUSTER_OMNI_LIGHTS,
		VIEW_DISPLAY_DEBUG_CLUSTER_SPOT_LIGHTS,
		VIEW_DISPLAY_DEBUG_CLUSTER_AREA_LIGHTS,
		VIEW_DISPLAY_DEBUG_CLUSTER_DECALS,
		VIEW_DISPLAY_DEBUG_CLUSTER_REFLECTION_PROBES,
		VIEW_DISPLAY_DEBUG_OCCLUDERS,
		VIEW_DISPLAY_MOTION_VECTORS,
		VIEW_DISPLAY_INTERNAL_BUFFER,
		VIEW_DISPLAY_MAX,
		// > Keep in sync with menu.

		VIEW_LOCK_ROTATION,
		VIEW_CINEMATIC_PREVIEW,
		VIEW_AUTO_ORTHOGONAL,
		VIEW_GUIDES,
		VIEW_MAX
	};

public:
	static constexpr int32_t GIZMO_BASE_LAYER = 27;
	static constexpr int32_t GIZMO_EDIT_LAYER = 26;
	static constexpr int32_t GIZMO_GRID_LAYER = 25;
	static constexpr int32_t MISC_TOOL_LAYER = 24;

	static constexpr int32_t FRAME_TIME_HISTORY = 20;

private:
	double cpu_time_history[FRAME_TIME_HISTORY];
	int cpu_time_history_index = 0;
	double gpu_time_history[FRAME_TIME_HISTORY];
	int gpu_time_history_index = 0;

	Entity *ruler = nullptr;
	Entity3D *ruler_start_point = nullptr;
	Entity3D *ruler_end_point = nullptr;
	Ref<ImmediateMesh> geometry;
	Ref<ImmediateMesh> geometry_xray;
	Ref<ImmediateMesh> triangle_mesh;
	Ref<ImmediateMesh> triangle_mesh_xray;
	MeshInstance3D *ruler_line = nullptr;
	MeshInstance3D *ruler_line_xray = nullptr;
	Label *ruler_label = nullptr;
	Ref<StandardMaterial3D> ruler_material;
	Ref<StandardMaterial3D> ruler_material_xray;
	Ref<StandardMaterial3D> ruler_triangle_material;
	Ref<StandardMaterial3D> ruler_triangle_material_xray;
	MeshInstance3D *ruler_triangle_lines = nullptr;
	MeshInstance3D *ruler_triangle_lines_xray = nullptr;
	Label *ruler_label_x = nullptr;
	Label *ruler_label_y = nullptr;
	Label *ruler_label_z = nullptr;

	int index;
	void _menu_option(int in_option);
	void _guides_option(int in_id_arg);
	void _set_guides(int in_flags_arg, int in_frame_arg);
	real_t _get_guide_frame_ratio() const;
	void _draw_guides();
	Entity3D *preview_node = nullptr;
	bool update_preview_node = false;
	Point2 preview_node_viewport_pos;
	Vector3 preview_node_pos;
	AABB *preview_bounds = nullptr;
	Vector<String> selected_files;
	AcceptDialog *accept = nullptr;

	Entity *target_node = nullptr;

	ObjectID focused_node_id;

	EditorSelection *editor_selection = nullptr;

	Button *translation_preview_button = nullptr;
	Button *follow_mode = nullptr;
	CheckBox *preview_camera = nullptr;
	CheckBox *pilot_camera = nullptr;
	SubViewportContainer *subviewport_container = nullptr;

	MenuButton *view_display_menu = nullptr;
	PopupMenu *display_submenu = nullptr;
	PopupMenu *guides_submenu = nullptr;
	int guide_flags = 0; // A bit per CompositionGuides::Guide.
	int guide_frame = 0; // 0 is no frame, 1 the project window, then CompositionGuides::FRAME_RATIOS.

	Control *surface = nullptr;
	Control *overlay = nullptr;
	SubViewport *viewport = nullptr;
	Camera3D *camera = nullptr;
	bool transforming = false;
	bool transform_gizmo_visible = true;
	bool collision_reposition = false;
	real_t gizmo_scale = 1.0;

	bool vertex_snap_mode = false;
	Key vertex_snap_keycode = Key::NONE;
	bool vertex_snap_dragging = false;
	Vector3 vertex_snap_source;
	Plane vertex_snap_drag_plane;
	Vector3 vertex_snap_target;
	bool vertex_snap_has_target = false;
	bool vertex_snap_has_source = false;
	HashMap<ObjectID, Vector3> vertex_snap_original_positions;

	PanelContainer *info_panel = nullptr;
	Label *info_label = nullptr;
	Label *cinema_label = nullptr;
	Label *locked_label = nullptr;
	Label *zoom_limit_label = nullptr;

	RichTextLabel *tooltip_panel = nullptr;

	VBoxContainer *top_right_vbox = nullptr;
	VBoxContainer *bottom_center_vbox = nullptr;
	ViewportNavigationControl *position_control = nullptr;
	ViewportNavigationControl *look_control = nullptr;
	ViewportRotationControl *rotation_control = nullptr;
	Ref<Gradient> frame_time_gradient;
	PanelContainer *frame_time_panel = nullptr;
	VBoxContainer *frame_time_vbox = nullptr;
	Label *cpu_time_label = nullptr;
	Label *gpu_time_label = nullptr;
	Label *fps_label = nullptr;

	struct _RayResult {
		Entity3D *item = nullptr;
		real_t depth = 0;
		_FORCE_INLINE_ bool operator<(const _RayResult &in_rr) const { return depth < in_rr.depth; }
	};

	void _view_state_changed();

	void _update_name();
	void _compute_edit(const Point2 &in_point);
	void _clear_selected();
	bool _is_rotation_arc_visible() const;
	void _select_clicked(bool in_allow_locked);
	ObjectID _select_ray(const Point2 &in_pos_arg) const;
	void _find_items_at_pos(const Point2 &in_pos_arg, Vector<_RayResult> &out_results, bool in_include_locked);

	float _min_screen_dist_to_aabb(const AABB &in_aabb_arg, const Transform3D &in_transform, const Point2 &in_cursor) const;
	bool _find_closest_vertex_on_node(const Point2 &in_screen_pos, Entity3D *in_node_arg, float &out_closest_screen_dist, Vector3 &out_vertex_world) const;
	bool _find_closest_vertex_in_selection(const Point2 &in_screen_pos, float &io_threshold, Vector3 &out_vertex_world, bool &out_has_snap_source) const;
	bool _snap_to_vertex(const Vector3 &in_world_vertex, const Point2 &in_screen_pos, float &io_closest_screen_dist, Vector3 &out_vertex_world) const;
	bool _snap_to_mesh_vertices(const TriangleMesh &in_mesh, const Transform3D &in_global, const Point2 &in_screen_pos, float &io_closest_screen_dist, Vector3 &out_vertex_world) const;
	bool _intersect_gizmo(const Ref<EditorEntity3DGizmo> &in_gizmo, const Point2 &in_screen_pos, const Vector3 &in_origin, real_t &out_distance) const;
	bool _find_closest_vertex_in_scene(const Point2 &in_screen_pos, float in_threshold, Vector3 &out_vertex_world, const HashMap<ObjectID, Vector3> *in_exclude = nullptr);
	void _vertex_snap_update_source(const Point2 &in_screen_pos);
	void _vertex_snap_commit();
	void _vertex_snap_cancel();
	bool _is_vertex_occluded(const Vector3 &in_world_pos, const Vector2 &in_screen_pos) const;

	Transform3D _get_camera_transform() const;
	int get_selected_count() const;
	bool _has_unlocked_selection() const;
	void cancel_transform();
	void _update_shrink();

	Vector3 _get_camera_position() const;
	Vector3 _get_camera_normal() const;
	Vector3 _get_screen_to_space(const Vector3 &in_vector3);
	Vector<Plane> _build_screen_frustum(const Point2 &in_min, const Point2 &in_max);

	void _select_region();
	bool _select_subgizmos_in_frustum(const Vector<Plane> &in_frustum);
	void _select_nodes_in_frustum(const Vector<Plane> &in_frustum);
	bool _transform_gizmo_select(const Vector2 &in_screenpos, bool in_highlight_only = false);
	bool _pick_grab_handle(const EntityGizmoPicking::GizmoFrame &in_frame, const EntityGizmoPicking::PickRay &in_ray, const Point2 &in_screen_pos, bool in_highlight_only, bool in_scale);
	bool _pick_rotation_handle(const EntityGizmoPicking::GizmoFrame &in_frame, const EntityGizmoPicking::PickRay &in_ray, const Point2 &in_screen_pos, bool in_highlight_only);
	void _transform_gizmo_apply(Entity3D *in_node_arg, const Transform3D &in_transform, bool in_local);

	bool _is_shortcut_empty(const String &in_name_arg);
	bool _is_nav_modifier_pressed(const String &in_name_arg);

	float get_znear() const;
	float get_zfar() const;
	float get_fov() const;

	void _show_tooltip(const String &in_title, const String &in_description) const;

	ObjectID clicked;
	ObjectID material_target;
	Vector<Entity3D *> selection_results;
	Vector<Entity3D *> selection_results_menu;
	bool clicked_wants_append = false;
	bool selection_in_progress = false;
	bool movement_threshold_passed = false;

	PopupMenu *selection_menu = nullptr;

	enum TransformMode {
		TRANSFORM_NONE,
		TRANSFORM_ROTATE,
		TRANSFORM_TRANSLATE,
		TRANSFORM_SCALE
	};
	enum TransformPlane {
		TRANSFORM_VIEW,
		TRANSFORM_X_AXIS,
		TRANSFORM_Y_AXIS,
		TRANSFORM_Z_AXIS,
		TRANSFORM_YZ,
		TRANSFORM_XZ,
		TRANSFORM_XY,
	};
	enum TransformType {
		POSITION,
		ROTATION,
		SCALE,
	};

	struct EditData {
		TransformMode mode = TRANSFORM_NONE;
		TransformPlane plane = TRANSFORM_VIEW;
		Transform3D original;
		Vector3 click_ray;
		Vector3 click_ray_pos;
		Vector3 center;
		Point2 mouse_pos;
		Point2 original_mouse_pos;
		bool show_rotation_line = true;
		bool is_trackball = false;
		Ref<EditorEntity3DGizmo> gizmo;
		int gizmo_handle = -1;
		bool gizmo_handle_secondary = false;
		Variant gizmo_initial_value;
		bool original_local = false;
		bool instant = false;

		// Numeric blender-style transforms (e.g. 'g5x').
		// numeric_input tracks the current input value, e.g. 1.23.
		// numeric_negate indicates whether '-' has been pressed to negate the value
		// while numeric_next_decimal is 0, numbers are input before the decimal point
		// after pressing '.', numeric next decimal changes to -1, and decrements after each press.
		double numeric_input = 0.0;
		bool numeric_negate = false;
		int numeric_next_decimal = 0;

		Vector3 rotation_axis;
		Vector3 view_axis_local;
		double accumulated_rotation_angle = 0.0;
		double rotation_angle = 0.0;
		Vector3 initial_click_vector;
		Vector3 previous_rotation_vector;
		bool gizmo_initiated = false;

		HashMap<Entity3D *, Transform3D> children_original_globals;
	} _edit;

	Ref<View3DController> view_3d_controller;
	void _update_view_3d_controller(bool in_update_all = true);
	void _load_navigation_settings();
	void _load_freelook_settings();

	void _cursor_interpolated();
	void _cursor_distance_scaled();

	void _freelook_changed();
	void _freelook_speed_scaled();

	real_t zoom_indicator_delay = 0.0;
	int zoom_failed_attempts_count = 0;

	RID move_gizmo_instance[3], move_plane_gizmo_instance[3], rotate_gizmo_instance[4], scale_gizmo_instance[3], scale_plane_gizmo_instance[3], axis_gizmo_instance[3];
	RID trackball_sphere_instance;

	String last_message;
	String message;
	double message_time = 0;

	void set_message(const String &in_message, float in_time = 5);

	void _view_settings_confirmed(real_t in_interp_delta);
	void _update_navigation_controls_visibility();
	void _draw();

	// These allow tool scripts to set the 3D cursor location by updating the camera transform.
	Transform3D last_camera_transform;
	bool _camera_moved_externally() const;
	void _apply_camera_transform_to_cursor();

	void _surface_mouse_enter();
	void _surface_mouse_exit();
	void _surface_focus_enter();
	void _surface_focus_exit();

	void input(const Ref<InputEvent> &in_event) override;
	void _sinput(const Ref<InputEvent> &in_event);
	bool _forward_to_plugins(const Ref<InputEvent> &in_event, EditorPlugin::AfterGUIInput &io_after);
	bool _is_nav_button_chord(View3DController::NavigationMouseButton in_button);
	bool _is_view_item_checked(int in_item) const;
	void _restore_gizmo_handle();
	bool _handle_mouse_button(const Ref<InputEventMouseButton> &in_button, EditorPlugin::AfterGUIInput in_after);
	bool _handle_right_button(const Ref<InputEventMouseButton> &in_button);
	void _handle_middle_button(const Ref<InputEventMouseButton> &in_button);
	void _press_left_button(const Ref<InputEventMouseButton> &in_button, EditorPlugin::AfterGUIInput in_after);
	void _release_left_button(EditorPlugin::AfterGUIInput in_after);
	void _start_ruler();
	void _stop_ruler();
	bool _press_gizmo_handle(const Ref<InputEventMouseButton> &in_button);
	bool _press_subgizmo(const Ref<InputEventMouseButton> &in_button);
	bool _press_scene_item(const Ref<InputEventMouseButton> &in_button, bool in_node_selected);
	void _finish_dragged_transform();
	bool _handle_mouse_motion(const Ref<InputEventMouseMotion> &in_motion);
	void _update_gizmo_hover();
	bool _drag_with_left_button(const Ref<InputEventMouseMotion> &in_motion);
	bool _handle_key_press(const Ref<InputEventKey> &in_key, const Ref<InputEvent> &in_event);
	bool _handle_numeric_key(const Ref<InputEventKey> &in_key);
	bool _handle_idle_key(const Ref<InputEventKey> &in_key);
	bool _handle_plane_lock_key(const Ref<InputEvent> &in_event);
	void _handle_view_shortcuts(const Ref<InputEvent> &in_event);
	void _handle_focus_shortcuts(const Ref<InputEvent> &in_event);
	bool _insert_animation_keys();
	void _handle_transform_shortcuts(const Ref<InputEventKey> &in_key, const Ref<InputEvent> &in_event);
	void _start_instant_transform(TransformMode in_mode);
	void _toggle_trackball();
	void _start_collision_reposition();
	void _show_selection_menu(const Point2 &in_pos);
	TransformMode _get_empty_click_transform_mode(const Ref<InputEventMouseButton> &in_button) const;
	TransformMode _get_click_transform_mode(const Ref<InputEventMouseButton> &in_button, bool in_node_selected) const;
	TransformPlane _get_locked_plane(const Ref<InputEvent> &in_event) const;
	bool _handle_vertex_snap_key(const Ref<InputEventKey> &in_key);
	bool _handle_vertex_snap_click(const Ref<InputEventMouseButton> &in_button);
	void _vertex_snap_press(const Point2 &in_pos);
	void _snap_selection_to_source();
	void _vertex_snap_move(const Point2 &in_pos);
	Entity3DEditor *spatial_editor = nullptr;

	Camera3D *previewing = nullptr;
	Camera3D *preview = nullptr;

	bool previewing_camera = false;
	bool previewing_cinema = false;
	int times_focused_consecutively = 0;
	bool follow_mode_uses_aabb = false;
	bool pilot_preview_enabled = false;

	bool pilot_undo_session_active = false;
	real_t pilot_undo_idle_time = 0.0;
	Transform3D pilot_undo_initial_transform;
	void _pilot_ensure_undo_session();
	void _pilot_commit_undo_session();
	void _pilot_tick_undo_session(real_t in_delta_arg);

	bool _is_node_locked(const Entity *in_node_arg) const;
	void _preview_exited_scene();
	void _preview_camera_property_changed();
	void _sync_cursor_from_transform(const Transform3D &in_transform);
	void _update_centered_labels();
	void _disable_follow_mode();
	void _reset_follow_mode_count();
	void _toggle_camera_preview(bool);
	void _toggle_pilot_preview(bool);
	void _toggle_cinema_preview(bool);
	void _drive_camera_from_cursor();
	void _update_camera_projection();
	void _watch_preview_camera(Camera3D *in_camera);
	void _unwatch_preview_camera(Camera3D *in_camera);
	void _attach_preview_camera(Camera3D *in_camera);
	void _enter_camera_preview();
	void _leave_camera_preview();
	void _apply_cursor_state(const Dictionary &in_state);
	void _apply_projection_state(const Dictionary &in_state);
	void _apply_display_state(const Dictionary &in_state);
	void _apply_overlay_state(const Dictionary &in_state);
	void _apply_cinematic_state(bool in_enabled);
	void _apply_preview_state(const Dictionary &in_state);
	void _set_cursor_position(const Vector3 &in_position);
	void _attach_editor_camera();
	[[nodiscard]] int _get_display_mode() const;
	void _init_gizmo_instance(int in_idx_arg);
	void _finish_gizmo_instances();
	void _hide_gizmo_instances();
	[[nodiscard]] real_t _get_gizmo_pixel_span(const Transform3D &in_xform, const Transform3D &in_camera_xform) const;
	[[nodiscard]] EntityGizmoLayout::GizmoInput _get_gizmo_layout_input() const;
	[[nodiscard]] EntityTransformRules::Handle _get_edit_handle() const;
	void _place_gizmo_axes(const Transform3D &in_xform, const Transform3D &in_camera_xform, const EntityGizmoLayout::GizmoParts &in_parts);
	void _place_gizmo_view_parts(const Transform3D &in_xform, const EntityGizmoLayout::GizmoParts &in_parts);
	void _selection_result_pressed(int);
	void _selection_menu_hide();
	void _list_select(Ref<InputEventMouseButton> b);

	Vector3 _get_instance_position(const Point2 &in_pos_arg, Entity3D *in_node_arg) const;
	static AABB _calculate_spatial_bounds(const Entity3D *in_parent, bool in_omit_top_level = false, const Transform3D *in_bounds_orientation = nullptr);

	Entity *_sanitize_preview_node(Entity *in_node_arg) const;

	void _create_preview_node(const Vector<String> &files) const;
	void _remove_preview_node();
	bool _apply_preview_material(ObjectID in_target, const Point2 &in_point) const;
	void _reset_preview_material() const;
	void _remove_preview_material();
	bool _cyclical_dependency_exists(const String &in_target_scene_path, Entity *in_desired_node) const;
	bool _create_instance(Entity *in_parent, const String &in_path);
	bool _create_audio_node(Entity *in_parent, const String &in_path);
	bool _create_script_node(Entity *in_parent, const String &in_path);

	struct DropScan {
		int kinds = 0;
		bool is_cyclical = false;
		String error_file;
		String error_message;
		StringName script_node_type;
	};
	void _collect_drop_exclusions(HashSet<RID> &out_rids) const;
	Vector3 _get_surface_rest_position(const Vector3 &in_hit, const Vector3 &in_normal, Entity3D *in_node) const;
	bool _add_preview_content(const Ref<Resource> &in_resource) const;
	int _find_surface_under_ray(const MeshInstance3D &in_mesh_instance, const Point2 &in_point) const;
	String _add_dropped_node_steps(Entity *in_parent, Entity *in_node);
	void _add_live_debug_steps(Entity *in_parent, const char *in_create_method, const Variant &in_source, const String &in_new_name);
	void _add_dropped_placement_step(Entity *in_parent, Entity *in_node, const Transform3D &in_local, bool in_top_level);
	void _drop_material();
	void _scan_dropped_files(const Vector<String> &in_files, DropScan &out_scan);
	bool _scan_dropped_scene(const Ref<Prefab> &in_scene, const String &in_file, DropScan &io_scan);
	bool _scan_dropped_other(const Ref<Resource> &in_resource, DropScan &io_scan);
	void _show_drop_help(int in_file_count, const DropScan &in_scan) const;
	Entity *_get_drop_target();
	void _perform_drop_data();

	bool can_drop_data_fw(const Point2 &in_point, const Variant &in_data_arg, Control *in_from);
	void drop_data_fw(const Point2 &in_point, const Variant &in_data_arg, Control *in_from);

	void _project_settings_changed();

	// The enums above list the modes and planes in the order of EntityTransformRules::Kind and Handle.
	void _begin_rotation_edit(const Point2 &in_screen_pos, TransformPlane in_plane, const Vector3 &in_axis);
	EntityTransformRules::DragContext _get_drag_context() const;
	void _reset_drag_progress();
	bool _drag_uses_local_coords() const;
	bool _intersect_drag_plane(const Plane &in_plane, Vector3 &out_click, Vector3 &out_point) const;
	void _update_scale_drag(bool in_shift, double in_default_step);
	void _update_translate_drag(double in_default_step);
	void _update_rotate_drag(double in_default_step);
	void _update_trackball_drag();
	void _track_rotation_angle(const EntityTransformRules::RotationAxes &in_axes, const Plane &in_plane, const Vector3 &in_click, const Vector3 &in_point, double in_default_step);
	void _apply_subgizmo_transforms(Entity3DEditorSelectedItem &in_item, const EntityTransformRules::TransformRequest &in_request);

	void _reset_transform(TransformType in_type_arg);

	void begin_transform(TransformMode in_mode, bool instant);
	void commit_transform();
	void apply_transform(Vector3 in_motion, double in_snap);
	void update_transform(bool in_shift);
	void update_transform_numeric();
	void finish_transform();

	struct OverlayRows {
		VBoxContainer *column = nullptr;
		HBoxContainer *menu_row = nullptr;
	};
	void _build_render_nodes();
	OverlayRows _build_overlay_rows();
	void _build_view_menu(HBoxContainer *in_row);
	void _fill_view_basic_items(PopupMenu *in_popup);
	void _fill_display_mode_items(PopupMenu *in_popup);
	void _fill_advanced_display_menu(PopupMenu *in_popup);
	void _fill_overlay_items(PopupMenu *in_popup);
	void _fill_guides_menu(PopupMenu *in_popup);
	void _fill_focus_items(PopupMenu *in_popup);
	void _build_preview_widgets(const OverlayRows &in_rows);
	void _build_status_labels();
	void _build_tooltip_panel(VBoxContainer *in_column);
	ViewportNavigationControl *_make_navigation_control(View3DController::NavigationMode in_mode, bool in_on_left);
	void _build_navigation_controls();
	void _build_selection_menu();
	void _build_ruler();
	void _build_view_controller();
	void _load_viewport_inputs();
	void register_shortcut_action(const String &in_path, const String &in_name_arg, Key in_keycode, bool in_physical = false);
	void shortcut_changed_callback(const Ref<Shortcut> in_shortcut, const String &in_shortcut_path);

	// Supported rendering methods for advanced debug draw mode items.
	enum SupportedRenderingMethods {
		ALL,
		FORWARD_PLUS,
		FORWARD_PLUS_MOBILE,
	};

	void _set_lock_view_rotation(bool in_lock_rotation);
	void _add_advanced_debug_draw_mode_item(const String &in_name_arg, int in_value, SupportedRenderingMethods in_rendering_methods = SupportedRenderingMethods::ALL, const String &in_tooltip = "");

	real_t _screen_space_selection_cost(const Vector3 &in_center, const float in_radius, const Vector3 &in_pos_arg);

	void _set_view_item_checked(int in_item, bool in_checked);
	void _set_cull_layer_visible(int in_layer, bool in_visible);
	void _set_standard_view(real_t in_pitch, real_t in_yaw, const String &in_message, View3DController::ViewType in_type);
	void _set_projection_orthogonal(bool in_orthogonal);
	void _align_selection_transform_with_view();
	void _align_selection_rotation_with_view();
	void _toggle_cinematic_preview();
	void _select_display_mode(int in_option);

	void _draw_region_select();
	void _draw_message();
	void _draw_vertex_snap_markers();
	void _draw_snap_marker(const Vector3 &in_world_pos, const Color &in_color);
	Color _get_rotation_handle_color() const;
	void _draw_rotation_feedback();
	void _draw_rotation_arc(const Color &in_handle_color);
	void _draw_rotation_fan(const Point2 &in_center, const EntityOverlayMath::ArcFrame &in_frame, real_t in_extent, const EntityOverlayMath::DisplayAngle &in_display);
	void _draw_preview_frame();
	void _draw_speed_indicator();
	void _draw_zoom_indicator();

	void _on_translation_changed();
	void _refresh_display_item(int in_index, const Array &in_item_data);
	void _on_visibility_changed();
	void _on_frame();
	void _tick_zoom_indicator(real_t in_delta);
	void _tick_follow_mode();
	void _tick_cinema_preview();
	void _tick_camera(real_t in_delta);
	void _update_selection_boxes();
	void _tick_message();
	void _update_info_panel();
	String _build_info_text(const Camera3D &in_camera) const;
	void _update_frame_time_panel();
	void _set_timing_label(Label *in_label, const String &in_text, double in_gradient_offset);
	void _on_focus_out();
	void _on_theme_changed();

	Color _get_ruler_axis_color(EntityRulerLayout::Axis in_axis) const;
	void _update_ruler();
	void _update_ruler_elbow(const Vector3 &in_start, const Vector3 &in_end, const Vector3 &in_delta, const Vector3 &in_shift);
	void _update_ruler_component_labels(const Vector3 &in_start, const Vector3 &in_end, const Vector3 &in_delta);
	Entity3D *_get_reposition_target() const;
	void _step_collision_reposition();
	void _step_preview_node();
	void _style_ruler_labels();

protected:
	void _notification(int in_what);
	static void register_members();

public:
	void update_surface() { surface->queue_redraw(); }
	void update_transform_gizmo_view();
	void update_transform_gizmo_highlight();

	void set_can_preview(Camera3D *in_preview);
	void switch_preview_camera(Camera3D *in_new_camera);
	void set_state(const Dictionary &in_state_arg);
	Dictionary get_state() const;
	void reset();

	Vector3 get_ray_pos(const Vector2 &in_pos_arg) const;
	Vector3 get_ray(const Vector2 &in_pos_arg) const;
	Point2 point_to_screen(const Vector3 &in_point);

	void focus_selection();
	void focus_aabb();

	void assign_pending_data_pointers(
			Entity3D *in_preview_node,
			AABB *in_preview_bounds,
			AcceptDialog *in_accept);

	SubViewport *get_viewport_node() { return viewport; }
	Camera3D *get_camera_3d() { return camera; } // return the default camera object.
	Control *get_surface() { return surface; }

	// Keeps the corner items this far in from a side, clear of whatever lies over the view there.
	void set_overlay_margin(Side in_side, int in_margin);
	// Guides and camera previews are drawn to the whole view, so all of it must be in sight.
	[[nodiscard]] bool is_framing() const { return guide_flags || guide_frame || previewing || previewing_cinema; }
	Ref<View3DController> get_controller() { return view_3d_controller; }

	Entity3DEditorViewport(Entity3DEditor *in_spatial_editor, int in_index);
	~Entity3DEditorViewport();
};

class Entity3DEditorViewportContainer : public MarginContainer {
	ORBLIT_CLASS(Entity3DEditorViewportContainer, MarginContainer);

public:
	enum View {
		VIEW_USE_1_VIEWPORT,
		VIEW_USE_2_VIEWPORTS,
		VIEW_USE_2_VIEWPORTS_ALT,
		VIEW_USE_3_VIEWPORTS,
		VIEW_USE_3_VIEWPORTS_ALT,
		VIEW_USE_4_VIEWPORTS,
	};

private:
	View view = VIEW_USE_1_VIEWPORT;
	SplitContainer *main_split = nullptr;
	SplitContainer *first_split = nullptr;
	SplitContainer *second_split = nullptr;

	struct SplitOffsets {
		float horizontal = 0;
		float vertical = 0;
	};

	void _update_split_drag_margin();
	[[nodiscard]] SplitOffsets _get_split_offsets() const;
	void _layout_one_viewport(Entity3DEditorViewport *const *in_viewports);
	void _layout_two_viewports(Entity3DEditorViewport *const *in_viewports, const SplitOffsets &in_offsets);
	void _layout_three_viewports(Entity3DEditorViewport *const *in_viewports, const SplitOffsets &in_offsets);
	void _layout_four_viewports(Entity3DEditorViewport *const *in_viewports, const SplitOffsets &in_offsets);

protected:
	void _notification(int in_what);

public:
	void set_view(View in_view);
	View get_view();

	void add_viewport(Entity3DEditorViewport *in_viewport, int in_index);

	Dictionary get_split_state() const;
	void set_split_state(const Dictionary &in_state_arg);

	Entity3DEditorViewportContainer();
};
