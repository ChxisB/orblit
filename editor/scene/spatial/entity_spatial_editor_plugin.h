/**************************************************************************/
/*  entity_spatial_editor_plugin.h                                        */

#pragma once

#include "core/math/dynamic_bvh.h"
#include "editor/docks/editor_dock.h"
#include "editor/plugins/editor_plugin.h"
#include "editor/scene/spatial/entity_spatial_editor_gizmos.h"
#include "editor/scene/spatial/entity_spatial_panel_rules.h"
#include "scene/debugger/view_spatial_controller.h"
#include "scene/ui/box_container.h"
#include "scene/ui/popup.h"

#include "modules/modules_enabled.gen.h"

// Buttons and menus.
class MenuButton;
class Button;
class OptionButton;
class CheckBox;
class ColorPickerButton;

// Fields and labels.
class LineEdit;
class SpinBox;
class EditorSpinSlider;
class Label;
class VSeparator;

// Containers and dialogs.
class PanelContainer;
class FlowContainer;
class HSplitContainer;
class VSplitContainer;
class EditorToolShelf;
class FloatingView;
class ToolDock;
class ConfirmationDialog;
class AcceptDialog;

// Scene nodes and editor classes.
class WorldEnvironment;
class DirectionalLight3D;
class ProceduralSkyMaterial;
class EditorSelection;
class Entity3DEditorSelectedItem;
class Entity3DEditorViewport;
class Entity3DEditorViewportContainer;

class Entity3DEditor : public EditorDock {
	ORBLIT_CLASS(Entity3DEditor, EditorDock);

public:
	static const unsigned int VIEWPORTS_COUNT = 4;

	// The values index the array of tool buttons. The first six also are the menu ids of the same tools.
	enum ToolMode {
		// Modes the user picks to work on the selection.
		TOOL_MODE_TRANSFORM,
		TOOL_MODE_MOVE,
		TOOL_MODE_ROTATE,
		TOOL_MODE_SCALE,
		TOOL_MODE_SELECT,
		TOOL_MODE_LIST_SELECT,
		// Buttons that act on the selection and leave the mode as it is.
		TOOL_LOCK_SELECTED,
		TOOL_UNLOCK_SELECTED,
		TOOL_GROUP_SELECTED,
		TOOL_UNGROUP_SELECTED,
		// Measuring has its own mode, apart from the transform tools.
		TOOL_RULER,
		TOOL_MAX
	};

	// Toggle buttons next to the tools.
	enum ToolOptions {
		TOOL_OPT_LOCAL_COORDS,
		TOOL_OPT_USE_SNAP,
		TOOL_OPT_USE_TRACKBALL,
		TOOL_OPT_PRESERVE_CHILDREN_TRANSFORM,
		TOOL_OPT_MAX
	};

	// Which space a transform is applied in.
	enum TransformMode {
		TRANSFORM_MODE_GLOBAL = 1,
		TRANSFORM_MODE_LOCAL = 2,
	};

	real_t gizmo_view_rotation_scale = 1.0;

private:
	// The ids of the toolbar buttons and of the entries in the popup menus.
	// The first six ids are the values of the matching ToolMode, and the six view layouts follow each other.
	enum MenuOption {
		// Tool modes.
		MENU_TOOL_TRANSFORM,
		MENU_TOOL_MOVE,
		MENU_TOOL_ROTATE,
		MENU_TOOL_SCALE,
		MENU_TOOL_SELECT,
		MENU_TOOL_LIST_SELECT,
		// Tool options.
		MENU_TOOL_LOCAL_COORDS,
		MENU_TOOL_USE_SNAP,
		MENU_TOOL_USE_TRACKBALL,
		MENU_TOOL_PRESERVE_CHILDREN_TRANSFORM,
		// Snap menu and transform dialog.
		MENU_TRANSFORM_CONFIGURE_SNAP,
		MENU_TRANSFORM_DIALOG,
		// Viewport layouts.
		MENU_VIEW_USE_1_VIEWPORT,
		MENU_VIEW_USE_2_VIEWPORTS,
		MENU_VIEW_USE_2_VIEWPORTS_ALT,
		MENU_VIEW_USE_3_VIEWPORTS,
		MENU_VIEW_USE_3_VIEWPORTS_ALT,
		MENU_VIEW_USE_4_VIEWPORTS,
		// Other entries of the View menu.
		MENU_VIEW_ORIGIN,
		MENU_VIEW_GRID,
		MENU_VIEW_GIZMOS_3D_ICONS,
		MENU_VIEW_CAMERA_SETTINGS,
		// Actions on the selection.
		MENU_LOCK_SELECTED,
		MENU_UNLOCK_SELECTED,
		MENU_GROUP_SELECTED,
		MENU_UNGROUP_SELECTED,
		MENU_SNAP_TO_FLOOR,
		MENU_RULER,
		// Vertex snapping.
		MENU_VERTEX_SNAP_BASE_VERTEX,
		MENU_VERTEX_SNAP_BASE_ORIGIN,
		MENU_VERTEX_SNAP_SOURCE_MESH,
		MENU_VERTEX_SNAP_SOURCE_COLLISION,
	};

	// What the toolbar builders need to know about one button. It is defined in the toolbar file.
	struct ToolButtonSpec;

	// The popup of the sun and environment preview. It passes undo and redo on to the editor.
	class PreviewSunEnvPopup : public PopupPanel {
		ORBLIT_CLASS(PreviewSunEnvPopup, PopupPanel);

	protected:
		virtual void shortcut_input(const Ref<InputEvent> &in_event) override;
	};

	static Entity3DEditor *singleton;

	struct Gizmo {
		Transform3D transform;
		real_t scale = 0;
		bool visible = false;
	} gizmo;

	// Selection and viewports.
	Entity3D *selected = nullptr;
	EditorSelection *editor_selection = nullptr;
	Ref<Environment> viewport_environment;
	Entity *custom_camera = nullptr;
	int last_used_viewport = 0;
	Entity3DEditorViewport *viewports[VIEWPORTS_COUNT];
	Entity3DEditorViewport *freelook_viewport = nullptr;
	Entity3DEditorViewportContainer *viewport_base = nullptr;
	HSplitContainer *left_panel_split = nullptr;
	HSplitContainer *right_panel_split = nullptr;
	VSplitContainer *shader_split = nullptr;

	// Tools and snapping.
	Button *tool_option_button[TOOL_OPT_MAX];
	Button *tool_button[TOOL_MAX];
	ToolMode tool_mode = TOOL_MODE_TRANSFORM;
	bool trackball_enabled = false;
	bool snap_enabled = false;
	bool vertex_snap_use_collision = false;
	bool vertex_snap_origin_mode = false;
	real_t snap_scale_value = 0;
	real_t snap_rotate_value = 0;
	real_t snap_translate_value = 0;
	bool do_snap_selected_nodes_to_floor = false;

	// The origin lines.
	RID origin_instance;
	RID origin_multimesh;
	RID origin_mesh;
	bool origin_enabled = false;
	Ref<ShaderMaterial> origin_mat;

	// The grid has one plane for each axis.
	RID grid[3];
	RID grid_instance[3];
	Ref<ShaderMaterial> grid_mat[3];
	bool grid_visible[3] = { false, false, false }; // Drawn now.
	bool grid_enable[3] = { false, false, false }; // Drawn whenever the grid is on.
	bool grid_enabled = false;
	bool grid_init_draw = false;
	// The grid is rebuilt when the camera moves far enough or switches projection.
	Camera3D::ProjectionType grid_camera_last_update_perspective = Camera3D::PROJECTION_PERSPECTIVE;
	Vector3 grid_camera_last_update_position;

	// The 3D cursor, and the parent of all indicator instances.
	RID cursor_instance;
	RID cursor_mesh;
	RID indicators_instance;
	RID indicators;
	Ref<StandardMaterial3D> cursor_material;

	// The transform manipulator. Highlighted handles swap to the "_hl" materials.
	Ref<StandardMaterial3D> gizmo_color[3];
	Ref<StandardMaterial3D> gizmo_color_hl[3];
	Ref<StandardMaterial3D> plane_gizmo_color[3];
	Ref<StandardMaterial3D> plane_gizmo_color_hl[3];
	Ref<ShaderMaterial> rotate_gizmo_color[4];
	Ref<StandardMaterial3D> trackball_sphere_material_hl;
	Ref<StandardMaterial3D> trackball_sphere_material;
	Ref<ShaderMaterial> rotate_gizmo_color_hl[4];
	Ref<ArrayMesh> move_gizmo[3], move_plane_gizmo[3], rotate_gizmo[4], scale_gizmo[3], scale_plane_gizmo[3], axis_gizmo[3];
	Ref<ArrayMesh> trackball_sphere_gizmo;

	// Selection boxes come in a normal and an x-ray version, for the selected nodes and the active one.
	Ref<StandardMaterial3D> selection_box_mat;
	Ref<StandardMaterial3D> active_selection_box_mat;
	Ref<StandardMaterial3D> selection_box_mat_xray;
	Ref<StandardMaterial3D> active_selection_box_mat_xray;
	Ref<ArrayMesh> selection_box;
	Ref<ArrayMesh> selection_box_xray;
	Ref<ArrayMesh> active_selection_box;
	Ref<ArrayMesh> active_selection_box_xray;

	// Gizmo plugins, hover state and the tree that finds gizmos in the 3D view.
	Vector<Ref<EditorEntity3DGizmoPlugin>> gizmo_plugins_by_priority;
	Vector<Ref<EditorEntity3DGizmoPlugin>> gizmo_plugins_by_name;
	Ref<Entity3DGizmo> current_hover_gizmo;
	bool current_hover_gizmo_handle_secondary;
	int current_hover_gizmo_handle;
	bool gizmos_dirty = false;
	DynamicBVH gizmo_bvh;
	bool gizmo_bvh_needs_optimization = true;

	// Drag and drop of scenes into the viewports.
	Entity3D *preview_node = nullptr;
	AABB preview_bounds;
	ObjectID preview_material_target;
	int preview_material_surface = -1;
	Ref<Material> preview_reset_material;
	Ref<Material> preview_material;

	// Toolbar and menus.
	ToolDock *tool_dock = nullptr;
	FloatingView *floating_view = nullptr;
	EditorToolShelf *tool_shelf = nullptr;
	MenuButton *view_layout_menu = nullptr;
	MenuButton *transform_menu = nullptr;
	MenuButton *snap_menu = nullptr;
	PopupMenu *toolbar_side_menu = nullptr;
	PopupMenu *gizmos_menu = nullptr;
	// Menus of the selected node (such as the "Mesh" menu of a mesh instance) are shown in this panel.
	HBoxContainer *context_toolbar_hbox = nullptr;
	PanelContainer *context_toolbar_panel = nullptr;
	HashMap<Control *, VSeparator *> context_toolbar_separators;

	// Dialogs. The transform dialog has a row of fields for each of translation, rotation and scale.
	AcceptDialog *accept = nullptr;
	ConfirmationDialog *xform_dialog = nullptr;
	OptionButton *xform_type = nullptr;
	LineEdit *xform_scale[3];
	LineEdit *xform_rotate[3];
	LineEdit *xform_translate[3];
	ConfirmationDialog *snap_dialog = nullptr;
	EditorSpinSlider *snap_scale = nullptr;
	EditorSpinSlider *snap_rotate = nullptr;
	EditorSpinSlider *snap_translate = nullptr;
	ConfirmationDialog *settings_dialog = nullptr;
	VBoxContainer *settings_vbc = nullptr;
	SpinBox *settings_fov = nullptr;
	SpinBox *settings_zfar = nullptr;
	SpinBox *settings_znear = nullptr;

	// Preview sun and environment. The preview nodes only live in the editor, until the user adds them to the scene.
	uint32_t world_env_count = 0;
	uint32_t directional_light_count = 0;
	bool sun_environ_updating = false;
	WorldEnvironment *preview_environment = nullptr;
	bool preview_env_dangling = false;
	DirectionalLight3D *preview_sun = nullptr;
	bool preview_sun_dangling = false;
	Ref<Environment> environment;
	Ref<ProceduralSkyMaterial> sky_material;
	Ref<CameraAttributesPractical> camera_attributes;

	Button *sun_button = nullptr;
	Button *environ_button = nullptr;
	Button *sun_environ_settings = nullptr;
	Popup *sun_environ_popup = nullptr;

	// The sun column of the popup.
	Label *sun_title = nullptr;
	Label *sun_state = nullptr;
	VBoxContainer *sun_vb = nullptr;
	Control *sun_direction = nullptr;
	Ref<Shader> sun_direction_shader;
	Ref<ShaderMaterial> sun_direction_material;
	Vector2 sun_rotation;
	EditorSpinSlider *sun_angle_azimuth = nullptr;
	EditorSpinSlider *sun_angle_altitude = nullptr;
	EditorSpinSlider *sun_energy = nullptr;
	EditorSpinSlider *sun_shadow_max_distance = nullptr;
	ColorPickerButton *sun_color = nullptr;
	Button *sun_add_to_scene = nullptr;

	// The environment column of the popup.
	Label *environ_title = nullptr;
	Label *environ_state = nullptr;
	VBoxContainer *environ_vb = nullptr;
	ColorPickerButton *environ_ground_color = nullptr;
	ColorPickerButton *environ_sky_color = nullptr;
	EditorSpinSlider *environ_energy = nullptr;
	Button *environ_ao_button = nullptr;
	Button *environ_gi_button = nullptr;
	Button *environ_glow_button = nullptr;
	Button *environ_tonemap_button = nullptr;
	Button *environ_add_to_scene = nullptr;

#ifdef MODULE_TEXTURE_STREAMING_ENABLED
	Button *textures_button = nullptr;
	VSeparator *textures_button_separator = nullptr;
	PopupPanel *textures_popup = nullptr;
	// One toggle per quality preset, from very low to max.
	Button *textures_presets[EntityPanelRules::TEXTURE_PRESET_COUNT] = {};
	EditorSpinSlider *textures_min_lod_slider = nullptr;
	EditorSpinSlider *textures_max_lod_slider = nullptr;
	CheckBox *textures_budget_enable = nullptr;
	EditorSpinSlider *textures_budget_slider = nullptr;
#endif

	// Building the editor, one part at a time.
	void _build_tool_buttons(FlowContainer *in_toolbar);
	void _add_tool_button(BoxContainer *in_group, const ToolButtonSpec &in_spec);
	void _build_snap_menu(BoxContainer *in_group);
	void _build_preview_buttons(FlowContainer *in_toolbar);
	Button *_make_preview_toggle(const char *in_tooltip, const char *in_label, const char *in_icon);
	void _register_view_shortcuts();
	void _build_view_menus(FlowContainer *in_toolbar);
	MenuButton *_make_menu_button(BoxContainer *in_group, const char *in_variation);
	void _build_context_toolbar(FlowContainer *in_toolbar);
	void _build_view_popup();
	void _build_viewports(VBoxContainer *in_parent);
	void _build_snap_dialog();
	void _build_settings_dialog();
	void _build_transform_dialog();
	void _build_preview_popup();
	void _build_sun_column(HBoxContainer *in_row);
	void _build_environ_column(HBoxContainer *in_row);
	void _init_preview_nodes();

	// Origin, grid and the manipulator meshes.
	void _init_indicators();
	void _init_origin_lines();
	void _init_grid_materials();
	void _init_grid();
	void _init_manipulator_gizmos();
	void _build_axis_handles(int in_axis, const Color &in_color, const Color &in_highlight);
	void _build_rotation_ring(int in_axis, const Color &in_color, const Color &in_highlight);
	void _init_trackball_gizmo();
	void _generate_selection_boxes();
	void _update_selection_box_colors();
	void _finish_indicators();
	void _finish_grid();
	Color _get_axis_theme_color(int in_axis) const;

	// Menus and the tool buttons.
	void _menu_item_pressed(int in_option);
	void _menu_item_toggled(bool pressed, int in_option);
	void _menu_gizmo_toggled(int in_option);
	void _press_tool_button(int in_option);
	void _select_tool_mode(int in_option);
	void _set_vertex_snap_base(bool in_origin_mode);
	void _set_vertex_snap_source(bool in_use_collision);
	void _open_transform_dialog();
	int _get_layout_menu_id(EntityPanelRules::ViewLayout in_layout) const;
	bool _find_checked_layout(EntityPanelRules::ViewLayout &r_layout) const;
	void _apply_view_layout(EntityPanelRules::ViewLayout in_layout);
	void _toggle_origin_view();
	void _toggle_grid_view();
	void _toggle_maximize_view(Object *in_viewport);
	void _viewport_clicked(int in_viewport_idx);
	void _update_gizmos_menu();
	void _update_gizmos_menu_theme();
	void _refresh_menu_icons();
	void _update_tool_tooltips();
	void _toolbar_side_chosen(int in_side);
	void _apply_toolbar_side();
	void _fill_tool_shelf();
	void _update_dock_inset();
	void _update_view_fill();
	void _update_context_toolbar();

	// Saved state, snapping and the transform dialog.
	Dictionary _get_preview_state() const;
	void _apply_snap_state(const Dictionary &in_state);
	void _apply_view_state(const Dictionary &in_state);
	void _apply_preview_state(const Dictionary &in_state);
	void _xform_dialog_action();
	void _update_vertex_snap_tooltips();
	void _snap_update();
	void _snap_changed();
	void _undo_redo_inspector_callback(Object *in_undo_redo, Object *in_edited, const String &in_property, const Variant &in_new_value);
	void _snap_selected_nodes_to_floor();

	// Gizmos and the selection.
	Object *_get_editor_data(Object *in_what);
	Entity3DEditorSelectedItem *_get_selected_item() const;
	void _forget_subgizmos(Entity3D *in_node);
	void _request_gizmo(Object *in_obj);
	void _request_gizmo_for_id(ObjectID in_id_arg);
	void _set_subgizmo_selection(Object *in_obj, Ref<Entity3DGizmo> in_gizmo, int in_id_arg, Transform3D in_transform = Transform3D());
	void _clear_subgizmo_selection(Object *in_obj = nullptr);
	void _register_all_gizmos();
	void _selection_changed();

	// Preview sun and environment.
	void _sun_environ_settings_pressed();
	void _sun_direction_draw();
	void _sun_direction_input(const Ref<InputEvent> &in_event);
	void _sun_direction_set_altitude(float in_altitude);
	void _sun_direction_set_azimuth(float in_azimuth);
	void _sun_set_color(const Color &in_color);
	void _sun_set_energy(float in_energy);
	void _sun_set_shadow_max_distance(float in_shadow_max_distance);
	void _environ_set_sky_color(const Color &in_color);
	void _environ_set_ground_color(const Color &in_color);
	void _environ_set_sky_energy(float in_energy);
	void _load_default_preview_settings();
	void _environ_set_ao();
	void _environ_set_gi();
	void _environ_set_glow();
	void _environ_set_tonemap();
	void _preview_settings_changed();
	void _update_preview_sun();
	void _update_preview_world();
	void _update_preview_environment();
	void _track_preview_blocker(Entity *in_node, bool in_added);
	void _node_added(Entity *in_node_arg);
	void _node_removed(Entity *in_node_arg);
	void _add_sun_to_scene(bool in_already_added_environment = false);
	void _add_environment_to_scene(bool in_already_added_sun = false);

#ifdef MODULE_TEXTURE_STREAMING_ENABLED
	void _build_textures_button(FlowContainer *in_toolbar);
	void _build_textures_popup();
	void _mark_texture_preset(int in_preset);
	void _textures_button_pressed();
	void _textures_button_update_state();
	void _textures_preset_pressed(int in_preset);
	void _textures_max_lod_changed(float in_value);
	void _textures_min_lod_changed(float in_value);
	void _textures_budget_toggled(bool in_enabled);
	void _textures_budget_changed(float in_value);
	void _textures_save_pressed();
	void _textures_apply_settings();
	void _textures_load_settings();
#endif

	void _update_theme();
	void _on_editor_start();
	void _on_editor_settings_changed();

protected:
	void _notification(int in_what);

	static void register_members();

public:
	static Entity3DEditor *get_singleton() { return singleton; }

	// The viewports and their toolbar, which the editor floats over a layer behind its panels.
	[[nodiscard]] FloatingView *get_floating_view() const { return floating_view; }

	static Size2i get_camera_viewport_size(Camera3D *in_camera);

	Vector3 snap_point(Vector3 in_target, Vector3 in_start = Vector3(0, 0, 0)) const;

	// Values of the settings dialog.
	float get_fov() const;
	float get_zfar() const;
	float get_znear() const;

	bool is_gizmo_visible() const;
	Transform3D get_gizmo_transform() const { return gizmo.transform; }

	ToolMode get_tool_mode() const { return tool_mode; }
	bool is_trackball_enabled() const { return trackball_enabled; }
	bool are_local_coords_enabled() const;
	void set_local_coords_enabled(bool on) const;
	bool can_preserve_owned_children_transform(Entity *in_node_arg) const;
	bool is_preserve_children_transform_enabled() const;

	bool is_snap_enabled() const;
	real_t get_scale_snap() const;
	real_t get_rotate_snap() const;
	real_t get_translate_snap() const;
	bool is_vertex_snap_use_collision() const;
	bool is_vertex_snap_origin_mode() const { return vertex_snap_origin_mode; }

	Ref<ArrayMesh> get_move_gizmo(int idx) const { return move_gizmo[idx]; }
	Ref<ArrayMesh> get_move_plane_gizmo(int idx) const { return move_plane_gizmo[idx]; }
	Ref<ArrayMesh> get_scale_gizmo(int idx) const { return scale_gizmo[idx]; }
	Ref<ArrayMesh> get_scale_plane_gizmo(int idx) const { return scale_plane_gizmo[idx]; }
	Ref<ArrayMesh> get_rotate_gizmo(int idx) const { return rotate_gizmo[idx]; }
	Ref<ArrayMesh> get_axis_gizmo(int idx) const { return axis_gizmo[idx]; }
	Ref<ArrayMesh> get_trackball_sphere_gizmo() const { return trackball_sphere_gizmo; }

	void update_transform_gizmo();
	void update_grid();
	void update_all_gizmos(Entity *in_node_arg = nullptr);
	void update_gizmo_opacity();
	void snap_selected_nodes_to_floor();
	void select_gizmo_highlight_axis(int in_axis);
	void set_custom_camera(Entity *in_camera) { custom_camera = in_camera; }

	Dictionary get_state() const;
	void set_state(const Dictionary &in_state_arg);

	Ref<Environment> get_viewport_environment() { return viewport_environment; }

	void add_control_to_menu_panel(Control *in_control);
	void remove_control_from_menu_panel(Control *in_control);

	void add_control_to_left_panel(Control *in_control);
	void remove_control_from_left_panel(Control *in_control);

	void add_control_to_right_panel(Control *in_control);
	void remove_control_from_right_panel(Control *in_control);

	void move_control_to_left_panel(Control *in_control);
	void move_control_to_right_panel(Control *in_control);

	VSplitContainer *get_shader_split();

	Entity3D *get_single_selected_node() { return selected; }
	bool is_current_selected_gizmo(const EditorEntity3DGizmo *in_gizmo);
	bool is_subgizmo_selected(int in_id_arg);
	Vector<int> get_subgizmo_selection();
	void clear_subgizmo_selection(Object *in_obj = nullptr);
	void refresh_dirty_gizmos();

	Ref<EditorEntity3DGizmo> get_current_hover_gizmo() const { return current_hover_gizmo; }
	void set_current_hover_gizmo(Ref<EditorEntity3DGizmo> in_gizmo) { current_hover_gizmo = in_gizmo; }

	void set_current_hover_gizmo_handle(int in_id_arg, bool in_secondary) {
		current_hover_gizmo_handle = in_id_arg;
		current_hover_gizmo_handle_secondary = in_secondary;
	}

	int get_current_hover_gizmo_handle(bool &out_secondary) const {
		out_secondary = current_hover_gizmo_handle_secondary;
		return current_hover_gizmo_handle;
	}

	void set_can_preview(Camera3D *in_preview);

	void set_preview_material(Ref<Material> in_material) { preview_material = in_material; }
	Ref<Material> get_preview_material() { return preview_material; }
	void set_preview_reset_material(Ref<Material> in_material) { preview_reset_material = in_material; }
	Ref<Material> get_preview_reset_material() const { return preview_reset_material; }
	void set_preview_material_target(ObjectID in_object_id) { preview_material_target = in_object_id; }
	ObjectID get_preview_material_target() const { return preview_material_target; }
	void set_preview_material_surface(int in_surface) { preview_material_surface = in_surface; }
	int get_preview_material_surface() const { return preview_material_surface; }

	Entity3DEditorViewport *get_editor_viewport(int in_idx_arg) {
		RETURN_VALUE_IF_BAD_INDEX(in_idx_arg, static_cast<int>(VIEWPORTS_COUNT), nullptr);
		return viewports[in_idx_arg];
	}
	Entity3DEditorViewport *get_last_used_viewport();

	void set_freelook_viewport(Entity3DEditorViewport *in_viewport);
	Entity3DEditorViewport *get_freelook_viewport() const;

	void add_gizmo_plugin(Ref<EditorEntity3DGizmoPlugin> in_plugin);
	void remove_gizmo_plugin(Ref<EditorEntity3DGizmoPlugin> in_plugin);

	DynamicBVH::ID insert_gizmo_bvh_node(Entity3D *in_node_arg, const AABB &in_aabb_arg);
	void update_gizmo_bvh_node(DynamicBVH::ID in_id_arg, const AABB &in_aabb_arg);
	void remove_gizmo_bvh_node(DynamicBVH::ID in_id_arg);
	Vector<Entity3D *> gizmo_bvh_ray_query(const Vector3 &in_ray_start, const Vector3 &in_ray_end);
	Vector<Entity3D *> gizmo_bvh_frustum_query(const Vector<Plane> &in_frustum_arg);

	void edit(Entity3D *in_spatial);
	void clear();

	Entity3DEditor();
	~Entity3DEditor();
};

class Entity3DEditorPlugin : public EditorPlugin {
	ORBLIT_CLASS(Entity3DEditorPlugin, EditorPlugin);

	Entity3DEditor *spatial_editor = nullptr;

public:
	Entity3DEditor *get_spatial_editor() { return spatial_editor; }
	virtual String get_plugin_name() const override { return "3D"; }
	virtual void make_visible(bool in_visible) override;
	virtual void edit(Object *in_object) override;
	virtual bool handles(Object *in_object) const override;

	virtual Dictionary get_state() const override;
	virtual void set_state(const Dictionary &in_state_arg) override;
	virtual void clear() override { spatial_editor->clear(); }

	virtual void edited_scene_changed() override;

	Entity3DEditorPlugin();
};
