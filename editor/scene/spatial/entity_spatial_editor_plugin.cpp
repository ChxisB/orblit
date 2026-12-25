/**************************************************************************/
/*  entity_spatial_editor_plugin.cpp                                      */

#include "entity_spatial_editor_plugin.h"

#include "core/config/project_settings.h"
#include "core/error/error_macros.h"
#include "core/input/input.h"
#include "core/object/callable_mp.h"
#include "core/object/class_registry.h"
#include "core/os/keyboard.h"
#include "editor/docks/editor_dock_manager.h"
#include "editor/docks/stage_dock.h"
#include "editor/editor_node.h"
#include "editor/editor_string_names.h"
#include "editor/scene/spatial/entity_spatial_editor_constants.h"
#include "editor/scene/spatial/entity_spatial_editor_viewport.h"
#include "editor/scene/spatial/gizmos/physics/collision_shape_spatial_gizmo_plugin.h"
#include "editor/settings/editor_settings.h"
#include "editor/widgets/editor_spin_slider.h"
#include "editor/widgets/editor_tool_shelf.h"
#include "editor/widgets/floating_view.h"
#include "editor/widgets/tool_dock.h"
#include "scene/spatial/light_spatial.h"
#include "scene/spatial/world_environment.h"
#include "scene/stage/stage.h"
#include "scene/ui/color_picker.h"
#include "scene/ui/flow_container.h"
#include "scene/ui/label.h"
#include "scene/ui/menu_button.h"
#include "scene/ui/panel_container.h"
#include "scene/ui/popup_menu.h"
#include "scene/ui/spin_box.h"
#include "systems/rendering/rendering_system.h"

#ifdef MODULE_TEXTURE_STREAMING_ENABLED
#include "modules/rendering/texture_streaming/texture_streaming.h"
#endif

using namespace Entity3DEditorConstants;

namespace {

void set_menu_item_checked(MenuButton *in_menu, int in_id, bool in_checked) {
	PopupMenu *popup = in_menu->get_popup();
	popup->set_item_checked(popup->get_item_index(in_id), in_checked);
}

// Holding Shift makes the snap steps finer.
real_t apply_fine_snap_key(real_t in_step, real_t in_divisor) {
	return Input::get_singleton()->is_key_pressed(Key::SHIFT) ? in_step / in_divisor : in_step;
}

} // namespace

Entity3DEditor *Entity3DEditor::singleton = nullptr;

Entity3DEditor::Entity3DEditor() {
	set_name(TTRC("3D"));
	set_icon_name("3D");
	set_available_layouts(DOCK_LAYOUT_MAIN_SCREEN | DOCK_LAYOUT_FLOATING);
	set_default_slot(DOCK_SLOT_MAIN_SCREEN);
	set_dock_shortcut(ED_GET_SHORTCUT("editor/editor_3d"));
	set_allow_switch_screen(true);

	gizmo.scale = 1.0;
	gizmo.visible = true;
	gizmo_view_rotation_scale = GIZMO_CIRCLE_SIZE * (float)GET_EDITOR_SETTING("editors/spatial/view_plane_rotation_gizmo_scale");

	viewport_environment.instantiate();
	VBoxContainer *content = heap_new(VBoxContainer);
	add_child(content);

	RETURN_IF_MSG(singleton != nullptr, "A Entity3DEditor singleton already exists.");
	editor_selection = EditorNode::get_singleton()->get_editor_selection();
	singleton = this;
	editor_selection->add_editor_plugin(this);

	// The toolbars float over the viewports against one side. They wrap as the space narrows.
	// It can float outside this editor, so it is the shortcut context of its own tools.
	// shortcut: the tool and view menu keys do nothing while focus is in an add-on's side panel.
	// Give the panel its own actions if an add-on needs them.
	tool_dock = heap_new(ToolDock);
	floating_view = heap_new(FloatingView(tool_dock));
	floating_view->set_v_size_flags(SIZE_EXPAND_FILL);
	floating_view->connect(SCENE_NAME(resized), member_callable(this, &Entity3DEditor::update_view_fill));
	FlowContainer *toolbar = tool_dock->get_flow();

	_build_tool_buttons(toolbar);
	_build_preview_buttons(toolbar);
	_build_view_menus(toolbar);
#ifdef MODULE_TEXTURE_STREAMING_ENABLED
	_build_textures_button(toolbar);
#endif
	_build_context_toolbar(toolbar);
	_build_view_popup();
	_build_viewports(content);
	_build_snap_dialog();
	_build_settings_dialog();
	_build_transform_dialog();

	selected = nullptr;
	add_to_group(SCENE_NAME(_spatial_editor_group));
	current_hover_gizmo_handle = -1;
	current_hover_gizmo_handle_secondary = false;

	_build_preview_popup();
#ifdef MODULE_TEXTURE_STREAMING_ENABLED
	_build_textures_popup();
#endif

	// Sets the values the dialogs start with, and calls _snap_update().
	clear();
}

Entity3DEditor::~Entity3DEditor() {
	singleton = nullptr;
	_finish_indicators();
	heap_delete(preview_node);
	if (preview_sun_dangling && preview_sun) {
		heap_delete(preview_sun);
	}
	if (preview_env_dangling && preview_environment) {
		heap_delete(preview_environment);
	}
}

void Entity3DEditor::register_members() {
	ClassRegistry::bind_method("_get_editor_data", &Entity3DEditor::_get_editor_data);
	ClassRegistry::bind_method("_request_gizmo", &Entity3DEditor::_request_gizmo);
	ClassRegistry::bind_method("_request_gizmo_for_id", &Entity3DEditor::_request_gizmo_for_id);
	ClassRegistry::bind_method("_set_subgizmo_selection", &Entity3DEditor::_set_subgizmo_selection);
	ClassRegistry::bind_method("_clear_subgizmo_selection", &Entity3DEditor::_clear_subgizmo_selection);
	ClassRegistry::bind_method("_refresh_menu_icons", &Entity3DEditor::_refresh_menu_icons);
	ClassRegistry::bind_method("_preview_settings_changed", &Entity3DEditor::_preview_settings_changed);

	ClassRegistry::bind_method("update_all_gizmos", &Entity3DEditor::update_all_gizmos);
	ClassRegistry::bind_method("update_transform_gizmo", &Entity3DEditor::update_transform_gizmo);

	for (const char *signal_name : { "transform_3d_key_request", "item_lock_status_changed", "item_group_status_changed" }) {
		ADD_SIGNAL(MethodInfo(signal_name));
	}
}

void Entity3DEditor::clear() {
	settings_fov->set_value(GET_EDITOR_SETTING("editors/spatial/default_fov"));
	settings_znear->set_value(GET_EDITOR_SETTING("editors/spatial/default_z_near"));
	settings_zfar->set_value(GET_EDITOR_SETTING("editors/spatial/default_z_far"));

	EditorSettings *settings = EditorSettings::get_singleton();
	snap_translate_value = settings->get_project_metadata("3d_editor", "snap_translate_value", 1);
	snap_rotate_value = settings->get_project_metadata("3d_editor", "snap_rotate_value", 15);
	snap_scale_value = settings->get_project_metadata("3d_editor", "snap_scale_value", 10);
	_snap_update();

	for (Entity3DEditorViewport *viewport : viewports) {
		viewport->reset();
	}

	if (origin_instance.is_valid()) {
		RenderingSystem::get_singleton()->instance_set_visible(origin_instance, true);
	}
	set_menu_item_checked(view_layout_menu, MENU_VIEW_ORIGIN, true);
	origin_enabled = true;
	for (int axis = 0; axis < 3; ++axis) {
		if (grid_enable[axis]) {
			grid_visible[axis] = true;
		}
	}

	// Only the first viewport listens to audio.
	for (uint32_t i = 0; i < VIEWPORTS_COUNT; i++) {
		set_menu_item_checked(viewports[i]->view_display_menu, Entity3DEditorViewport::VIEW_AUDIO_LISTENER, i == 0);
		viewports[i]->viewport->set_as_audio_listener_3d(i == 0);
	}

	set_menu_item_checked(view_layout_menu, MENU_VIEW_GRID, true);
	grid_enabled = true;
	grid_init_draw = false;
}

void Entity3DEditor::_update_theme() {
	const Ref<Font> title_font = get_theme_font(CACHED_NAME("title_font"), CACHED_NAME("Window"));
	sun_title->add_theme_font_override(SCENE_NAME(font), title_font);
	environ_title->add_theme_font_override(SCENE_NAME(font), title_font);

	const Size2 picker_size(0, get_theme_constant(CACHED_NAME("inspector_property_height"), EditorStringName(Editor)));
	for (ColorPickerButton *picker : { sun_color, environ_sky_color, environ_ground_color }) {
		picker->set_custom_minimum_size(picker_size);
	}

	context_toolbar_panel->add_theme_style_override(SCENE_NAME(panel), get_theme_stylebox(CACHED_NAME("ContextualToolbar"), EditorStringName(EditorStyles)));
}

void Entity3DEditor::_update_tool_tooltips() {
	const String list_hint = vformat(TTR("%s+RMB: Show list of all nodes at position clicked, including locked."), keycode_get_string((Key)KeyModifierMask::ALT));
	const String snap_hint = vformat(TTR("%s+Drag: Use snap."), keycode_get_string((Key)KeyModifierMask::CMD_OR_CTRL));
	const String pivot_hint = vformat(TTR("%s+Drag: Rotate selected node around pivot."), keycode_get_string((Key)KeyModifierMask::CMD_OR_CTRL));

	tool_button[TOOL_MODE_TRANSFORM]->set_tooltip_text(pivot_hint + "\n" + list_hint);
	for (const ToolMode mode : { TOOL_MODE_MOVE, TOOL_MODE_ROTATE, TOOL_MODE_SCALE }) {
		tool_button[mode]->set_tooltip_text(snap_hint + "\n" + list_hint);
	}
	tool_button[TOOL_MODE_SELECT]->set_tooltip_text(list_hint);
	tool_button[TOOL_MODE_LIST_SELECT]->set_tooltip_text(TTR("Show list of selectable nodes at position clicked.") + "\n" + list_hint);
	tool_button[TOOL_RULER]->set_tooltip_text(TTR("LMB+Drag: Measure the distance between two points in 3D space.") + "\n" + TTR("Shift+LMB+Drag: Show component measurements.") + "\n" + list_hint);

	_update_gizmos_menu();
	_update_vertex_snap_tooltips();
}

void Entity3DEditor::_on_editor_start() {
	_menu_item_pressed(MENU_VIEW_USE_1_VIEWPORT);
	_refresh_menu_icons();

	get_stage()->connect("entity_removed", member_callable(this, &Entity3DEditor::_node_removed));
	get_stage()->connect("entity_added", member_callable(this, &Entity3DEditor::_node_added));
	StageDock::get_singleton()->get_tree_editor()->connect("node_changed", member_callable(this, &Entity3DEditor::_refresh_menu_icons));
	editor_selection->connect("selection_changed", member_callable(this, &Entity3DEditor::_selection_changed));

#ifdef MODULE_TEXTURE_STREAMING_ENABLED
	_textures_button_update_state();
#endif
	_update_preview_environment();

	// The columns keep the width they have now, so the popup does not jump when a state text changes.
	sun_state->set_custom_minimum_size(sun_vb->get_combined_minimum_size());
	environ_state->set_custom_minimum_size(environ_vb->get_combined_minimum_size());

	ProjectSettings::get_singleton()->connect("settings_changed", member_callable(this, &Entity3DEditor::update_all_gizmos).bind(Variant()));
}

void Entity3DEditor::_on_editor_settings_changed() {
	EditorSettings *settings = EditorSettings::get_singleton();

	if (settings->check_changed_settings_in_group("editors/spatial")) {
		_update_selection_box_colors();
		gizmo_view_rotation_scale = GIZMO_CIRCLE_SIZE * (float)GET_EDITOR_SETTING("editors/spatial/view_plane_rotation_gizmo_scale");
		_apply_toolbar_side();
		tool_shelf->apply();

		// The grid color is part of the grid meshes, so they are built again.
		_finish_grid();
		_init_grid();

		for (Entity3DEditorViewport *viewport : viewports) {
			viewport->update_transform_gizmo_view();
		}
		update_gizmo_opacity();
	}
	if (settings->check_changed_settings_in_group("editors/spatial_gizmos/gizmo_settings")) {
		CollisionShape3DGizmoPlugin::set_show_only_when_selected(GET_EDITOR_SETTING("editors/spatial_gizmos/gizmo_settings/show_collision_shapes_only_when_selected"));
		update_all_gizmos();
	}
	_update_vertex_snap_tooltips();
}

void Entity3DEditor::_notification(int in_what) {
	switch (in_what) {
		case NOTIFICATION_TRANSLATION_CHANGED: {
			_update_tool_tooltips();
		} break;

		case NOTIFICATION_START: {
			_on_editor_start();
		} break;

		case NOTIFICATION_ENTER_STAGE: {
			_update_theme();
			// The gizmos and indicators are made once, when the editor enters the stage for the first time.
			if (move_gizmo[0].is_valid()) {
				break;
			}
			_register_all_gizmos();
			_init_indicators();
			update_all_gizmos();
		} break;

		case NOTIFICATION_FRAME: {
			// The tree is optimized one step per frame, and only when a node moved. The step is expensive.
			if (gizmo_bvh_needs_optimization) {
				gizmo_bvh_needs_optimization = false;
				gizmo_bvh.optimize_incremental(1);
			}
		} break;

		case NOTIFICATION_THEME_CHANGED: {
			_update_gizmos_menu_theme();
			_update_theme();
		} break;

		case NOTIFICATION_VISIBILITY_CHANGED: {
			const bool shown = is_visible_in_stage();
			set_frame_enabled(shown);
			set_step_enabled(shown);
			if (shown) {
				refresh_dirty_gizmos();
			}
		} break;

		case EditorSettings::NOTIFICATION_EDITOR_SETTINGS_CHANGED: {
			_on_editor_settings_changed();
		} break;

		case NOTIFICATION_STEP: {
			const bool floor_snap_requested = do_snap_selected_nodes_to_floor;
			if (floor_snap_requested) {
				_snap_selected_nodes_to_floor();
				do_snap_selected_nodes_to_floor = false;
			}
		} break;
	}
}

Size2i Entity3DEditor::get_camera_viewport_size(Camera3D *in_camera) {
	Viewport *target = in_camera->get_viewport();
	if (const Window *window = Object::cast_to<Window>(target)) {
		return window->get_size();
	}

	SubViewport *sub_viewport = Object::cast_to<SubViewport>(target);
	RETURN_VALUE_IF_NULL(sub_viewport, Size2i());

	// The edited scene is shown at the size of the game window.
	if (sub_viewport == EditorNode::get_singleton()->get_scene_root()) {
		return Size2(GET_PROJECT_SETTING("display/window/size/viewport_width"), GET_PROJECT_SETTING("display/window/size/viewport_height"));
	}
	return sub_viewport->get_size();
}

Vector3 Entity3DEditor::snap_point(Vector3 in_target, Vector3 in_start) const {
	if (is_snap_enabled()) {
		in_target.snapf(get_translate_snap());
	}
	return in_target;
}

float Entity3DEditor::get_znear() const {
	return settings_znear->get_value();
}

float Entity3DEditor::get_zfar() const {
	return settings_zfar->get_value();
}

float Entity3DEditor::get_fov() const {
	return settings_fov->get_value();
}

bool Entity3DEditor::is_gizmo_visible() const {
	return gizmo.visible && (!selected || selected->is_transform_gizmo_visible());
}

bool Entity3DEditor::are_local_coords_enabled() const {
	return tool_option_button[TOOL_OPT_LOCAL_COORDS]->is_pressed();
}

void Entity3DEditor::set_local_coords_enabled(bool on) const {
	tool_option_button[TOOL_OPT_LOCAL_COORDS]->set_pressed(on);
}

bool Entity3DEditor::is_preserve_children_transform_enabled() const {
	return tool_option_button[TOOL_OPT_PRESERVE_CHILDREN_TRANSFORM]->is_pressed();
}

bool Entity3DEditor::can_preserve_owned_children_transform(Entity *in_node_arg) const {
	return !in_node_arg->is_instance() || !in_node_arg->get_owner() || in_node_arg->get_owner()->is_editable_instance(in_node_arg);
}

bool Entity3DEditor::is_snap_enabled() const {
	// The Ctrl key flips the snap setting while it is held.
	return snap_enabled != Input::get_singleton()->is_key_pressed(Key::CMD_OR_CTRL);
}

bool Entity3DEditor::is_vertex_snap_use_collision() const {
	return vertex_snap_use_collision != Input::get_singleton()->is_key_pressed(Key::SHIFT);
}

real_t Entity3DEditor::get_translate_snap() const {
	return apply_fine_snap_key(snap_translate_value, 10.0f);
}

real_t Entity3DEditor::get_rotate_snap() const {
	return apply_fine_snap_key(snap_rotate_value, 3.0f);
}

real_t Entity3DEditor::get_scale_snap() const {
	return apply_fine_snap_key(snap_scale_value, 2.0f);
}

void Entity3DEditorPlugin::edited_scene_changed() {
	Entity3DEditor *editor = Entity3DEditor::get_singleton();
	for (uint32_t i = 0; i < Entity3DEditor::VIEWPORTS_COUNT; i++) {
		Entity3DEditorViewport *viewport = editor->get_editor_viewport(i);
		if (viewport->is_visible()) {
			viewport->notification(Control::NOTIFICATION_VISIBILITY_CHANGED);
		}
	}
}

void Entity3DEditorPlugin::make_visible(bool in_visible) {
	if (in_visible) {
		spatial_editor->make_visible();
	}
}

void Entity3DEditorPlugin::edit(Object *in_object) {
	spatial_editor->edit(Object::cast_to<Entity3D>(in_object));
}

bool Entity3DEditorPlugin::handles(Object *in_object) const {
	return Object::cast_to<Entity3D>(in_object);
}

Dictionary Entity3DEditorPlugin::get_state() const {
	return spatial_editor->get_state();
}

void Entity3DEditorPlugin::set_state(const Dictionary &in_state_arg) {
	spatial_editor->set_state(in_state_arg);
}

Entity3DEditorPlugin::Entity3DEditorPlugin() {
	spatial_editor = heap_new(Entity3DEditor);
	Entity3DEditor &dock = *spatial_editor;
	dock.set_v_size_flags(Control::SIZE_EXPAND_FILL);
	EditorDockManager::get_singleton()->add_dock(&dock);
	dock.hide();
}
