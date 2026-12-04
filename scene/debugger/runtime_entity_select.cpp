/**************************************************************************/
/*  runtime_entity_select.cpp                                             */

#ifdef DEBUG_ENABLED

#include "runtime_entity_select.h"

#include "core/config/project_settings.h"
#include "core/debugger/debugger_marshalls.h"
#include "core/debugger/engine_debugger.h"
#include "core/input/input.h"
#include "core/object/callable_mp.h"
#include "scene/stage/stage.h"
#include "scene/stage/window.h"
#include "scene/theme/theme_db.h"
#include "scene/ui/popup_menu.h"
#include "scene/ui/view_panner.h"
#include "systems/display/display_system.h"
#include "systems/rendering/rendering_system.h"

#ifdef TOOLS_ENABLED
#include "scene/resources/texture.h"
#endif

RuntimeEntitySelect::InputEnabledScope::InputEnabledScope() :
		was_disabled(Input::get_singleton()->is_input_disabled()) {
	Input::get_singleton()->set_disable_input(false);
}

RuntimeEntitySelect::InputEnabledScope::~InputEnabledScope() {
	Input::get_singleton()->set_disable_input(was_disabled);
}

RuntimeEntitySelect::~RuntimeEntitySelect() {
	// A visible list is a child of the root and is freed with the tree.
	if (selection_list && !selection_list->is_visible()) {
		heap_delete(selection_list);
	}

	if (draw_canvas.is_valid()) {
		RenderingSystem *rs = RS::get_singleton();
		rs->free_rid(sel_drag_ci);
		rs->free_rid(srect_ci);
		rs->free_rid(draw_canvas);
	}
}

void RuntimeEntitySelect::_setup(const Dictionary &in_settings) {
	Window *root = Stage::get_singleton()->get_root();
	RETURN_IF(root->is_connected(SCENE_NAME(window_input), member_callable(this, &RuntimeEntitySelect::_root_window_input)));

	root->connect(SCENE_NAME(window_input), member_callable(this, &RuntimeEntitySelect::_root_window_input));
	root->connect("size_changed", member_callable(this, &RuntimeEntitySelect::_queue_selection_update), CONNECT_DEFERRED);

	max_selection = in_settings.get("debugger/max_node_selection", 1);
	scale = GET_PROJECT_SETTING("display/window/stretch/scale");

#ifdef TOOLS_ENABLED
	_read_editor_look(in_settings);
#endif
	_setup_panner(in_settings, root);
	_setup_manipulator(in_settings, root);
	_setup_overlay(in_settings, root);
#ifndef SPATIAL_DISABLED
	_setup_3d_view(in_settings);
	_create_box_meshes(in_settings.get("editors/spatial/selection_box_color", Color()));
#endif

	Stage::get_singleton()->connect("process_frame", member_callable(this, &RuntimeEntitySelect::_process_frame));
#ifndef SPATIAL_DISABLED
	Stage::get_singleton()->connect("physics_frame", member_callable(this, &RuntimeEntitySelect::_physics_frame));
#endif

	// The Game view sends its settings before the root is in the tree, so the
	// input state has to be applied once it is.
	root->connect(SCENE_NAME(stage_entered), member_callable(this, &RuntimeEntitySelect::_update_input_state), Object::CONNECT_ONE_SHOT);
}

#ifdef TOOLS_ENABLED
void RuntimeEntitySelect::_read_editor_look(const Dictionary &in_settings) {
	accent_color = in_settings.get("accent_color", Color());
	axis_x_color = in_settings.get("axis_x_color", Color());
	axis_y_color = in_settings.get("axis_y_color", Color());

	const Ref<Theme> theme = ThemeDB::get_singleton()->get_default_theme();
	pivot_icon = theme->get_icon(CACHED_NAME("pivot"), CACHED_NAME("Debug"));
	resize_icon = theme->get_icon(CACHED_NAME("resize"), CACHED_NAME("Debug"));
	anchor_icon = theme->get_icon(CACHED_NAME("anchor"), CACHED_NAME("Debug"));
}
#endif // TOOLS_ENABLED

void RuntimeEntitySelect::_setup_panner(const Dictionary &in_settings, Window *in_root) {
	panner.instantiate();
	panner->set_callbacks(member_callable(this, &RuntimeEntitySelect::_pan_callback), member_callable(this, &RuntimeEntitySelect::_zoom_callback));

	const int scheme = in_settings.get("editors/panning/planar_editor_panning_scheme", 0);
	const bool simple_panning = in_settings.get("editors/panning/simple_panning", false);
	const int pan_speed = in_settings.get("editors/panning/planar_editor_pan_speed", 20);
	pan_shortcut = DebuggerMarshalls::deserialize_key_shortcut(in_settings.get("canvas_item_editor/pan_view", Array()).operator Array());
	panner->setup((ViewPanner::ControlScheme)scheme, pan_shortcut, simple_panning);
	panner->setup_warped_panning(in_root, in_settings.get("editors/panning/warped_mouse_panning", true));
	panner->set_scroll_speed(pan_speed);
}

void RuntimeEntitySelect::_setup_manipulator(const Dictionary &in_settings, Window *in_root) {
	ci_manipulator.instantiate();
	ci_manipulator->set_grab_distance(in_settings.get("editors/polygon_editor/point_grab_radius", 1));
	ci_manipulator->set_scale(scale);
	ci_manipulator->set_viewport(in_root);
	ci_manipulator->set_callbacks(
			member_callable(this, &RuntimeEntitySelect::_find_ci_start_callback),
			member_callable(this, &RuntimeEntitySelect::_point_selected_ci_callback),
			member_callable(this, &RuntimeEntitySelect::_get_selection_ci_callback),
			member_callable(this, &RuntimeEntitySelect::_local_transform_callback),
			member_callable((Viewport *)in_root, &Viewport::get_screen_transform),
			member_callable(this, &RuntimeEntitySelect::_local_mouse_pos_callback),
			member_callable(this, &RuntimeEntitySelect::_plugin_input_callback));
	_connect_manipulator();

#ifdef TOOLS_ENABLED
	ci_manipulator->set_show_transformation_gizmos(true);
	ci_manipulator->set_shortcut(CanvasItemManipulator::SHORTCUT_CANCEL_TRANSFORM, DebuggerMarshalls::deserialize_key_shortcut(in_settings.get("canvas_item_editor/cancel_transform", Array())));
#endif
}

void RuntimeEntitySelect::_connect_manipulator() {
	const struct {
		const char *signal;
		Callable target;
	} links[] = {
		{ "box_selected", member_callable(this, &RuntimeEntitySelect::_box_selected_ci) },
		{ "box_selection_updated", member_callable(this, &RuntimeEntitySelect::_set_selection_area) },
		{ "clear_selection_requested", member_callable(this, &RuntimeEntitySelect::_clear_selection).bind(true).unbind(1) },
		{ "selection_menu_requested", member_callable(this, &RuntimeEntitySelect::_open_selection_list) },
		{ "scene_double_clicked", member_callable(this, &RuntimeEntitySelect::_scene_double_clicked) },
		{ "update_canvas_requested", member_callable(this, &RuntimeEntitySelect::_queue_selection_update) },
		{ "cursor_shape_changed", member_callable(this, &RuntimeEntitySelect::_update_cursor_shape) },
#ifdef TOOLS_ENABLED
		{ "save_canvas_state_requested", member_callable(this, &RuntimeEntitySelect::_save_canvas_state_requested) },
		{ "restore_canvas_state_requested", member_callable(this, &RuntimeEntitySelect::_restore_canvas_state_requested) },
		{ "commit_canvas_state_requested", member_callable(this, &RuntimeEntitySelect::_commit_canvas_state_requested) },
		{ "warning_emitted", member_callable(this, &RuntimeEntitySelect::_show_toaster).bind(1) },
#endif
	};
	for (const auto &link : links) {
		ci_manipulator->connect(link.signal, link.target);
	}
}

void RuntimeEntitySelect::_setup_overlay(const Dictionary &in_settings, Window *in_root) {
	// Outlines stay at least two screen pixels wide when the game is scaled down.
	sel_2d_scale = MAX(1, Math::ceil(2.0 / scale));

	selection_area_fill = in_settings.get("box_selection_fill_color", Color());
	selection_area_outline = in_settings.get("box_selection_stroke_color", Color());
	srect_color = in_settings.get("editors/planar/selection_rectangle_color", Color());
	srect_locked_color = in_settings.get("editors/planar/locked_selection_rectangle_color", Color());

	RenderingSystem *rs = RS::get_singleton();
	draw_canvas = rs->canvas_create();
	sel_drag_ci = rs->canvas_item_create();
	srect_ci = rs->canvas_item_create();
	rs->viewport_attach_canvas(in_root->get_viewport_rid(), draw_canvas);
	rs->canvas_item_set_parent(sel_drag_ci, draw_canvas);
	rs->canvas_item_set_parent(srect_ci, draw_canvas);
}

void RuntimeEntitySelect::_set_node_type(NodeType in_type_arg) {
	node_select_type = in_type_arg;
	_update_input_state();
}

void RuntimeEntitySelect::_set_ci_tool(CanvasItemManipulator::Tool in_tool, bool in_shift_pressed) {
	ci_manipulator->set_tool(in_tool);
#ifdef TOOLS_ENABLED
	if (in_shift_pressed && ci_manipulator->get_tool() == CanvasItemManipulator::TOOL_EDIT_PIVOT) {
		ci_manipulator->center_temp_pivot_on_selection();
	}
#endif

	panner->set_force_drag(in_tool == CanvasItemManipulator::TOOL_PAN);
	_queue_selection_update();
}

#ifdef TOOLS_ENABLED
void RuntimeEntitySelect::_set_ci_local_space(bool in_enabled) {
	ci_manipulator->set_local_space_enabled(in_enabled);
	_queue_selection_update();
}
#endif

void RuntimeEntitySelect::_update_input_state() {
	Stage *stage = Stage::get_singleton();
	Window *root = stage->get_root();
	// Settings can arrive before the root is in the tree.
	if (!root->is_inside_stage()) {
		return;
	}

	const bool disable_input = stage->is_suspended() || node_select_type != NODE_TYPE_NONE;
	Input::get_singleton()->set_disable_input(disable_input);
	Input::get_singleton()->set_mouse_mode_override_enabled(disable_input);
	root->set_disable_input_override(disable_input);
}

void RuntimeEntitySelect::_update_cursor_shape() {
	DisplaySystem *display = DisplaySystem::get_singleton();
	if (!display->has_feature(DisplaySystemEnums::FEATURE_CURSOR_SHAPE)) {
		return;
	}

	// Input is off while selecting, so the shape is set on the display itself.
	display->cursor_set_shape(panner->is_panning()
					? DisplaySystemEnums::CURSOR_DRAG
					: (DisplaySystemEnums::CursorShape)ci_manipulator->get_cursor_shape());
}

void RuntimeEntitySelect::_show_toaster(const String &in_message, int in_level) {
	// Levels are the ones in `EditorToaster`.
	EngineDebugger::get_singleton()->send_message("game_view:show_toaster", { in_message, in_level });
}

void RuntimeEntitySelect::_show_camera_override_message() {
	_show_toaster(RTR("Camera override must be enabled to allow panning."), 0);
}

void RuntimeEntitySelect::_show_limit_warning() {
	_show_toaster(vformat(RTR("Some remote nodes were not selected, as the configured maximum selection is %d. This can be changed at \"debugger/max_node_selection\" in the Editor Settings."), max_selection), 1);
}

void RuntimeEntitySelect::_scene_double_clicked(const String &in_path) {
	EngineDebugger::get_singleton()->send_message("game_view:open_scene", { in_path });
}

void RuntimeEntitySelect::_process_frame() {
#ifndef SPATIAL_DISABLED
	_move_override_camera_3d();
#endif

	// A suspended game only redraws the marks when something asked for it.
	if (selection_update_queued || !Stage::get_singleton()->is_suspended()) {
		selection_update_queued = false;
		if (has_selection && selection_visible) {
			_update_selection();
		}
	}
}

#endif // DEBUG_ENABLED
