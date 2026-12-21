/**************************************************************************/
/*  entity_spatial_editor_viewport_input.cpp                              */

#include "core/input/input.h"
#include "core/math/math_funcs.h"
#include "core/object/class_registry.h"
#include "core/string/translation_system.h"
#include "editor/animation/animation_player_editor_plugin.h"
#include "editor/editor_data.h"
#include "editor/editor_node.h"
#include "editor/editor_string_names.h"
#include "editor/plugins/editor_plugin_list.h"
#include "editor/scene/spatial/entity_spatial_editor_constants.h"
#include "editor/scene/spatial/entity_spatial_editor_plugin.h"
#include "editor/scene/spatial/entity_spatial_editor_viewport.h"
#include "editor/settings/editor_settings.h"
#include "scene/resources/immediate_mesh.h"
#include "scene/spatial/camera_spatial.h"
#include "scene/stage/stage.h"
#include "scene/ui/label.h"

using namespace Entity3DEditorConstants;

namespace {

Key read_modifier_setting(const String &in_property) {
	switch (GET_EDITOR_SETTING(in_property).operator int()) {
		case 1:
			return Key::SHIFT;
		case 2:
			return Key::ALT;
		case 3:
			return Key::META;
		case 4:
			return Key::CTRL;
		default:
			return Key::NONE;
	}
}

Key get_pressed_modifier(const Ref<InputEventWithModifiers> &in_event) {
	if (in_event->is_shift_pressed()) {
		return Key::SHIFT;
	}
	if (in_event->is_alt_pressed()) {
		return Key::ALT;
	}
	if (in_event->is_ctrl_pressed()) {
		return Key::CTRL;
	}
	if (in_event->is_meta_pressed()) {
		return Key::META;
	}
	return Key::NONE;
}

// While a freelook view has captured the mouse, every other viewport hands its mouse events to that view.
bool redirect_freelook_input(const Ref<InputEvent> &in_event, const Entity3DEditorViewport *in_exclude) {
	if (Input::get_singleton()->get_mouse_mode() != Input::MouseMode::MOUSE_MODE_CAPTURED) {
		return false;
	}
	Entity3DEditorViewport *freelook = Entity3DEditor::get_singleton()->get_freelook_viewport();
	if (!freelook || freelook == in_exclude) {
		return false;
	}
	const Ref<InputEventMouse> mouse_event = in_event;
	if (!mouse_event.is_valid()) {
		return false;
	}
	freelook->get_surface()->emit_signal(SCENE_NAME(gui_input), in_event);
	return true;
}

// The numpad keys act as the digit row keys in the view shortcuts. The event copy leaves the real event alone.
Ref<InputEvent> with_numpad_keycode(View3DController *in_controller, const Ref<InputEventKey> &in_key, const Ref<InputEvent> &in_event) {
	const Key code = in_controller->emulate_numpad_key(in_key->get_physical_keycode());
	if (code == in_key->get_physical_keycode()) {
		return in_event;
	}
	Ref<InputEvent> copy = in_event->duplicate();
	Ref<InputEventKey> copy_key = copy;
	copy_key->set_keycode(code);
	return copy;
}

// The closest ancestor of a hit that belongs to the edited scene, or null when the hit is outside it.
Entity3D *find_scene_level_node(Entity3D *in_hit, Entity *in_scene) {
	for (Entity3D *node = in_hit; node && node != in_scene->get_parent(); node = Object::cast_to<Entity3D>(node->get_parent())) {
		const Entity *owner = node->get_owner();
		if (node == in_scene || owner == in_scene || (owner && in_scene->is_editable_instance(owner))) {
			return node;
		}
	}
	return nullptr;
}

bool is_inside_group(const Entity3D *in_node, const Entity *in_scene) {
	for (const Entity *node = in_node; node && node != in_scene->get_parent(); node = node->get_parent()) {
		if (Object::cast_to<Entity3D>(node) && node->has_meta("_edit_group_")) {
			return true;
		}
	}
	return false;
}

String describe_lock_state(const Entity3D *in_node, bool in_locked, const Entity *in_scene) {
	if (in_locked) {
		return " (" + TTR("Locked") + ")";
	}
	if (is_inside_group(in_node, in_scene)) {
		return " (" + TTR("Grouped") + ")";
	}
	return String();
}

// A tool turns a drag of the selection into the matching kind of edit.
EntityTransformRules::Kind get_tool_kind(Entity3DEditor::ToolMode in_tool) {
	switch (in_tool) {
		case Entity3DEditor::TOOL_MODE_ROTATE:
			return EntityTransformRules::Kind::ROTATE;
		case Entity3DEditor::TOOL_MODE_MOVE:
			return EntityTransformRules::Kind::TRANSLATE;
		case Entity3DEditor::TOOL_MODE_SCALE:
			return EntityTransformRules::Kind::SCALE;
		default:
			return EntityTransformRules::Kind::NONE;
	}
}

} //namespace

void Entity3DEditorViewport::input(const Ref<InputEvent> &in_event) {
	// Only an instant transform asks for events outside the control, so the mouse can wrap around.
	RETURN_IF(!_edit.instant);
	const Ref<InputEventMouseMotion> motion = in_event;
	if (motion.is_valid()) {
		_edit.mouse_pos += view_3d_controller->get_warped_mouse_motion(in_event, surface->get_global_rect());
		update_transform(get_pressed_modifier(motion) == Key::SHIFT);
	}
}

void Entity3DEditorViewport::_sinput(const Ref<InputEvent> &in_event) {
	const Ref<InputEventKey> key = in_event;
	if (key.is_valid() && key->is_pressed()) {
		const Key code = view_3d_controller->emulate_numpad_key(key->get_physical_keycode());
		if (code != key->get_physical_keycode()) {
			key->set_keycode(code);
		}
	}

	if (get_viewport()->gui_get_drag_data()) {
		return;
	}
	if (key.is_valid() && _handle_vertex_snap_key(key)) {
		return;
	}
	if (redirect_freelook_input(in_event, this)) {
		return;
	}
	const Ref<InputEventMouseButton> button = in_event;
	if (button.is_valid() && _handle_vertex_snap_click(button)) {
		return;
	}

	EditorPlugin::AfterGUIInput after = EditorPlugin::AFTER_GUI_INPUT_PASS;
	if (!_forward_to_plugins(in_event, after)) {
		return;
	}

	// Several parts of the 3D navigation are handled here.
	const bool was_navigating = view_3d_controller->is_navigating();
	view_3d_controller->gui_input(in_event, surface->get_global_rect());
	if (was_navigating && !view_3d_controller->is_navigating()) {
		return;
	}

	if (button.is_valid() && _handle_mouse_button(button, after)) {
		return;
	}
	// Instant transforms read mouse motion in input(), which wraps the mouse at the screen edge.
	const Ref<InputEventMouseMotion> motion = in_event;
	if (motion.is_valid() && !_edit.instant && _handle_mouse_motion(motion)) {
		return;
	}
	if (key.is_valid() && _handle_key_press(key, in_event)) {
		return;
	}

	// Freelook uses most of the useful shortcuts, like save, so it ends the line for later handlers.
	if (view_3d_controller->is_freelook_enabled()) {
		accept_event();
	}
}

bool Entity3DEditorViewport::_forward_to_plugins(const Ref<InputEvent> &in_event, EditorPlugin::AfterGUIInput &io_after) {
	Camera3D *input_camera = previewing ? previewing : camera;
	const auto forward = [&](EditorPluginList *in_list, bool in_force) {
		const EditorPlugin::AfterGUIInput result = in_list->forward_3d_gui_input(input_camera, in_event, in_force);
		if (result == EditorPlugin::AFTER_GUI_INPUT_CUSTOM) {
			io_after = result;
		}
		return result != EditorPlugin::AFTER_GUI_INPUT_STOP;
	};

	EditorNode *editor = EditorNode::get_singleton();
	return forward(editor->get_editor_plugins_force_input_forwarding(), true) && forward(editor->get_editor_plugins_over(), false);
}

bool Entity3DEditorViewport::_is_nav_button_chord(View3DController::NavigationMouseButton in_button) {
	struct Gesture {
		const char *setting;
		const char *modifier_1;
		const char *modifier_2;
	};
	static const Gesture GESTURES[] = {
		{ "editors/spatial/navigation/orbit_mouse_button", "spatial_editor/viewport_orbit_modifier_1", "spatial_editor/viewport_orbit_modifier_2" },
		{ "editors/spatial/navigation/pan_mouse_button", "spatial_editor/viewport_pan_modifier_1", "spatial_editor/viewport_pan_modifier_2" },
		{ "editors/spatial/navigation/zoom_mouse_button", "spatial_editor/viewport_zoom_modifier_1", "spatial_editor/viewport_zoom_modifier_2" },
	};

	for (const Gesture &gesture : GESTURES) {
		const auto preference = (View3DController::NavigationMouseButton)GET_EDITOR_SETTING(gesture.setting).operator int();
		if (preference == in_button && _is_nav_modifier_pressed(gesture.modifier_1) && _is_nav_modifier_pressed(gesture.modifier_2)) {
			return true;
		}
	}
	return false;
}

void Entity3DEditorViewport::_restore_gizmo_handle() {
	_edit.gizmo->commit_handle(_edit.gizmo_handle, _edit.gizmo_handle_secondary, _edit.gizmo_initial_value, true);
	_edit.gizmo = Ref<EditorEntity3DGizmo>();
	set_message("");
}

bool Entity3DEditorViewport::_handle_mouse_button(const Ref<InputEventMouseButton> &in_button, EditorPlugin::AfterGUIInput in_after) {
	emit_signal(CACHED_NAME("clicked"));

	switch (in_button->get_button_index()) {
		case MouseButton::RIGHT:
			return _handle_right_button(in_button);
		case MouseButton::MIDDLE:
			_handle_middle_button(in_button);
			break;
		case MouseButton::LEFT:
			if (in_button->is_pressed()) {
				_press_left_button(in_button, in_after);
			} else {
				_release_left_button(in_after);
			}
			break;
		default:
			break;
	}
	return false;
}

// Returns true when the event is fully handled.
bool Entity3DEditorViewport::_handle_right_button(const Ref<InputEventMouseButton> &in_button) {
	if (in_button->is_pressed()) {
		if (_edit.gizmo.is_valid()) {
			_restore_gizmo_handle();
		}
		if (_edit.mode == TRANSFORM_NONE && _is_nav_button_chord(View3DController::NAV_MOUSE_BUTTON_RIGHT)) {
			return false;
		}
		if (in_button->is_alt_pressed()) {
			_list_select(in_button);
			return true;
		}
		if (_edit.mode != TRANSFORM_NONE) {
			cancel_transform();
			return false;
		}
		const bool can_freelook = !view_3d_controller->is_orthogonal() && !(previewing && !pilot_preview_enabled);
		if (can_freelook && get_pressed_modifier(in_button) == read_modifier_setting("editors/spatial/freelook/freelook_activation_modifier")) {
			view_3d_controller->set_freelook_enabled(true);
		}
	} else {
		view_3d_controller->set_freelook_enabled(false);
	}

	// A right click does not focus by itself. Keyboard navigation needs the focus while looking around.
	if (view_3d_controller->is_freelook_enabled() && !surface->has_focus()) {
		surface->grab_focus();
	}
	return false;
}

void Entity3DEditorViewport::_handle_middle_button(const Ref<InputEventMouseButton> &in_button) {
	if (!in_button->is_pressed() || _edit.mode == TRANSFORM_NONE) {
		return;
	}
	if (_is_nav_button_chord(View3DController::NAV_MOUSE_BUTTON_MIDDLE)) {
		return;
	}

	switch (_edit.plane) {
		case TRANSFORM_VIEW:
			_edit.plane = TRANSFORM_X_AXIS;
			set_message(TTR("X-Axis Transform."), 2);
			view_3d_controller->set_view_type(View3DController::VIEW_TYPE_USER);
			break;
		case TRANSFORM_X_AXIS:
			_edit.plane = TRANSFORM_Y_AXIS;
			set_message(TTR("Y-Axis Transform."), 2);
			break;
		case TRANSFORM_Y_AXIS:
			_edit.plane = TRANSFORM_Z_AXIS;
			set_message(TTR("Z-Axis Transform."), 2);
			break;
		case TRANSFORM_Z_AXIS:
			_edit.plane = TRANSFORM_VIEW;
			// TRANSLATORS: This refers to the transform of the view plane.
			set_message(TTR("View Plane Transform."), 2);
			break;
		case TRANSFORM_YZ:
		case TRANSFORM_XZ:
		case TRANSFORM_XY:
			break;
	}
}

bool Entity3DEditorViewport::_is_view_item_checked(int in_item) const {
	PopupMenu *menu = view_display_menu->get_popup();
	return menu->is_item_checked(menu->get_item_index(in_item));
}

void Entity3DEditorViewport::_press_left_button(const Ref<InputEventMouseButton> &in_button, EditorPlugin::AfterGUIInput in_after) {
	clicked_wants_append = in_button->is_shift_pressed();

	if (_edit.mode != TRANSFORM_NONE && (_edit.instant || collision_reposition)) {
		// The click only commits the edit. It must not reach the selection below.
		commit_transform();
		return;
	}
	if (_is_nav_button_chord(View3DController::NAV_MOUSE_BUTTON_LEFT)) {
		return;
	}

	const Entity3DEditor::ToolMode tool = spatial_editor->get_tool_mode();
	if (tool == Entity3DEditor::TOOL_RULER) {
		_start_ruler();
		return;
	}
	if (tool == Entity3DEditor::TOOL_MODE_LIST_SELECT) {
		_list_select(in_button);
		return;
	}

	_edit.mouse_pos = in_button->get_position();
	_edit.original_mouse_pos = in_button->get_position();
	_edit.mode = TRANSFORM_NONE;
	_edit.original = spatial_editor->get_gizmo_transform(); // Keeps the edit stable when the scale flips.

	transform_gizmo_visible = _is_view_item_checked(VIEW_TRANSFORM_GIZMO);
	const bool can_select_gizmos = spatial_editor->get_single_selected_node() && _is_view_item_checked(VIEW_GIZMOS);
	if (can_select_gizmos && _press_gizmo_handle(in_button)) {
		return;
	}
	if (transform_gizmo_visible && _transform_gizmo_select(_edit.mouse_pos)) {
		return;
	}
	if (can_select_gizmos && _press_subgizmo(in_button)) {
		return;
	}

	clicked = ObjectID();
	const bool node_selected = get_selected_count() > 0;
	if (in_after != EditorPlugin::AFTER_GUI_INPUT_CUSTOM && _press_scene_item(in_button, node_selected)) {
		return;
	}

	if (clicked.is_valid() && !clicked_wants_append) {
		const TransformMode mode = _get_click_transform_mode(in_button, node_selected);
		if (mode != TRANSFORM_NONE) {
			begin_transform(mode, false);
			return;
		}
	}
	surface->queue_redraw();
}

bool Entity3DEditorViewport::_press_gizmo_handle(const Ref<InputEventMouseButton> &in_button) {
	const Vector<Ref<Entity3DGizmo>> gizmos = spatial_editor->get_single_selected_node()->get_gizmos();
	for (const Ref<Entity3DGizmo> &gizmo : gizmos) {
		const Ref<EditorEntity3DGizmo> editor_gizmo = gizmo;
		if (editor_gizmo.is_null()) {
			continue;
		}

		int handle = -1;
		bool secondary = false;
		editor_gizmo->handles_intersect_ray(camera, _edit.mouse_pos, in_button->is_shift_pressed(), handle, secondary);
		if (handle != -1) {
			_edit.gizmo = editor_gizmo;
			editor_gizmo->begin_handle_action(handle, secondary);
			_edit.gizmo_handle = handle;
			_edit.gizmo_handle_secondary = secondary;
			_edit.gizmo_initial_value = editor_gizmo->get_handle_value(handle, secondary);
			return true;
		}
	}
	return false;
}

bool Entity3DEditorViewport::_press_subgizmo(const Ref<InputEventMouseButton> &in_button) {
	Entity3D *selected = spatial_editor->get_single_selected_node();
	Entity3DEditorSelectedItem *item = editor_selection->get_node_editor_data<Entity3DEditorSelectedItem>(selected);

	const Vector<Ref<Entity3DGizmo>> gizmos = selected->get_gizmos();
	for (const Ref<Entity3DGizmo> &gizmo : gizmos) {
		const Ref<EditorEntity3DGizmo> editor_gizmo = gizmo;
		if (editor_gizmo.is_null()) {
			continue;
		}
		const int id = editor_gizmo->subgizmos_intersect_ray(camera, _edit.mouse_pos);
		if (id == -1 || !item) {
			continue;
		}

		// Shift toggles a subgizmo in the selection. Without Shift the hit replaces the selection.
		const bool toggle_off = in_button->is_shift_pressed() && item->subgizmos.has(id);
		if (!in_button->is_shift_pressed()) {
			item->subgizmos.clear();
		}
		if (toggle_off) {
			item->subgizmos.erase(id);
		} else {
			item->subgizmos.insert(id, editor_gizmo->get_subgizmo_transform(id));
		}
		item->gizmo = item->subgizmos.is_empty() ? Ref<EditorEntity3DGizmo>() : editor_gizmo;

		editor_gizmo->redraw();
		spatial_editor->update_transform_gizmo();
		_reset_follow_mode_count();
		return true;
	}
	return false;
}

// Returns true when the press was used up by selecting, region select or the start of a transform.
bool Entity3DEditorViewport::_press_scene_item(const Ref<InputEventMouseButton> &in_button, bool in_node_selected) {
	clicked = _select_ray(in_button->get_position());

	const bool alt = in_button->is_alt_pressed();
	const bool transform_tool = spatial_editor->get_tool_mode() == Entity3DEditor::TOOL_MODE_TRANSFORM;
	if (clicked.is_valid() && !editor_selection->is_selected(ObjectRegistry::get_instance<Entity>(clicked))) {
		if (!in_node_selected || (!alt && !(transform_tool && in_button->is_command_or_control_pressed()))) {
			selection_in_progress = true;
			return true;
		}
	}
	if (clicked.is_valid()) {
		return false;
	}

	const TransformMode mode = in_node_selected ? _get_empty_click_transform_mode(in_button) : TRANSFORM_NONE;
	if (mode != TRANSFORM_NONE) {
		begin_transform(mode, false);
	} else if (!previewing) {
		// Default to region select.
		view_3d_controller->cursor.region_select = true;
		view_3d_controller->cursor.region_begin = in_button->get_position();
		view_3d_controller->cursor.region_end = in_button->get_position();
	}
	return true;
}

Entity3DEditorViewport::TransformMode Entity3DEditorViewport::_get_empty_click_transform_mode(const Ref<InputEventMouseButton> &in_button) const {
	const Entity3DEditor::ToolMode tool = spatial_editor->get_tool_mode();
	if (tool == Entity3DEditor::TOOL_MODE_TRANSFORM) {
		if (in_button->is_command_or_control_pressed()) {
			return TRANSFORM_ROTATE;
		}
		return in_button->is_alt_pressed() ? TRANSFORM_TRANSLATE : TRANSFORM_NONE;
	}
	if (!in_button->is_alt_pressed()) {
		return TRANSFORM_NONE;
	}
	return static_cast<TransformMode>(get_tool_kind(tool));
}

Entity3DEditorViewport::TransformMode Entity3DEditorViewport::_get_click_transform_mode(const Ref<InputEventMouseButton> &in_button, bool in_node_selected) const {
	const Entity3DEditor::ToolMode tool = spatial_editor->get_tool_mode();
	const bool clicked_is_selected = editor_selection->is_selected(ObjectRegistry::get_instance<Entity>(clicked));

	if (tool == Entity3DEditor::TOOL_MODE_TRANSFORM) {
		if (in_node_selected && in_button->is_command_or_control_pressed()) {
			return TRANSFORM_ROTATE;
		}
		if (in_node_selected && in_button->is_alt_pressed()) {
			return TRANSFORM_TRANSLATE;
		}
		return clicked_is_selected ? TRANSFORM_TRANSLATE : TRANSFORM_NONE;
	}
	if (clicked_is_selected || (in_button->is_alt_pressed() && in_node_selected)) {
		return static_cast<TransformMode>(get_tool_kind(tool));
	}
	return TRANSFORM_NONE;
}

void Entity3DEditorViewport::_release_left_button(EditorPlugin::AfterGUIInput in_after) {
	if (ruler->is_inside_stage()) {
		_stop_ruler();
		return;
	}

	if (_edit.gizmo.is_valid()) {
		// Certain gizmo plugins should be able to commit handles without dragging them.
		if (_edit.original_mouse_pos != _edit.mouse_pos || _edit.gizmo->get_plugin()->can_commit_handle_on_click()) {
			_edit.gizmo->commit_handle(_edit.gizmo_handle, _edit.gizmo_handle_secondary, _edit.gizmo_initial_value, false);
		}
		if (Entity3D *selected = spatial_editor->get_single_selected_node()) {
			selected->update_gizmos();
		}
		_edit.gizmo = Ref<EditorEntity3DGizmo>();
		set_message("");
		return;
	}

	if (in_after != EditorPlugin::AFTER_GUI_INPUT_CUSTOM) {
		selection_in_progress = false;
		if (clicked.is_valid() && _edit.mode == TRANSFORM_NONE) {
			_select_clicked(false);
		} else if (view_3d_controller->cursor.region_select) {
			_select_region();
			surface->queue_redraw();
		}
		movement_threshold_passed = false;
		view_3d_controller->cursor.region_select = false;
	}

	if (!_edit.instant && _edit.mode != TRANSFORM_NONE) {
		_finish_dragged_transform();
	}
}

void Entity3DEditorViewport::_finish_dragged_transform() {
	Entity3D *selected = spatial_editor->get_single_selected_node();
	Entity3DEditorSelectedItem *item = selected ? editor_selection->get_node_editor_data<Entity3DEditorSelectedItem>(selected) : nullptr;

	if (item && item->gizmo.is_valid()) {
		Vector<int> ids;
		Vector<Transform3D> restore;
		for (const KeyValue<int, Transform3D> &entry : item->subgizmos) {
			ids.push_back(entry.key);
			restore.push_back(entry.value);
		}
		item->gizmo->commit_subgizmos(ids, restore, false);
		finish_transform();
	} else if (_edit.original_mouse_pos != _edit.mouse_pos) {
		commit_transform();
	}

	_edit.mode = TRANSFORM_NONE;
	set_message("");
	spatial_editor->update_transform_gizmo();
}

// Returns true when nothing else should handle the event.
bool Entity3DEditorViewport::_handle_mouse_motion(const Ref<InputEventMouseMotion> &in_motion) {
	_edit.mouse_pos = in_motion->get_position();

	if (vertex_snap_mode || vertex_snap_dragging) {
		_vertex_snap_move(in_motion->get_position());
		return true;
	}

	const bool freelook = view_3d_controller->is_freelook_enabled();
	if (!freelook && spatial_editor->get_single_selected_node()) {
		_update_gizmo_hover();
	}
	const bool left_down = in_motion->get_button_mask().has_flag(MouseButtonMask::LEFT);
	if (!freelook && transform_gizmo_visible && spatial_editor->get_current_hover_gizmo().is_null() && !left_down && _edit.gizmo.is_null()) {
		_transform_gizmo_select(_edit.mouse_pos, true);
	}

	if (_edit.gizmo.is_valid()) {
		_edit.gizmo->set_handle(_edit.gizmo_handle, _edit.gizmo_handle_secondary, camera, in_motion->get_position());
		const Variant value = _edit.gizmo->get_handle_value(_edit.gizmo_handle, _edit.gizmo_handle_secondary);
		const String name = _edit.gizmo->get_handle_name(_edit.gizmo_handle, _edit.gizmo_handle_secondary);
		set_message(name + ": " + String(value));
		return false;
	}
	return left_down && _drag_with_left_button(in_motion);
}

void Entity3DEditorViewport::_update_gizmo_hover() {
	Entity3D *selected = spatial_editor->get_single_selected_node();

	Ref<EditorEntity3DGizmo> found_gizmo;
	int found_handle = -1;
	bool found_secondary = false;
	const Vector<Ref<Entity3DGizmo>> gizmos = selected->get_gizmos();
	for (const Ref<Entity3DGizmo> &gizmo : gizmos) {
		const Ref<EditorEntity3DGizmo> editor_gizmo = gizmo;
		if (editor_gizmo.is_null()) {
			continue;
		}
		editor_gizmo->handles_intersect_ray(camera, _edit.mouse_pos, false, found_handle, found_secondary);
		if (found_handle != -1) {
			found_gizmo = editor_gizmo;
			break;
		}
	}

	if (found_gizmo.is_valid()) {
		spatial_editor->select_gizmo_highlight_axis(-1);
	}

	bool hover_secondary = false;
	const int hover_handle = spatial_editor->get_current_hover_gizmo_handle(hover_secondary);
	if (found_gizmo != spatial_editor->get_current_hover_gizmo() || found_handle != hover_handle || found_secondary != hover_secondary) {
		spatial_editor->set_current_hover_gizmo(found_gizmo);
		spatial_editor->set_current_hover_gizmo_handle(found_handle, found_secondary);
		selected->update_gizmos();
	}
}

// Returns true when the motion was used up by region select or by waiting for more input.
bool Entity3DEditorViewport::_drag_with_left_button(const Ref<InputEventMouseMotion> &in_motion) {
	movement_threshold_passed = _edit.original_mouse_pos.distance_to(_edit.mouse_pos) > 8 * EDSCALE;

	const Entity3DEditor::ToolMode tool = spatial_editor->get_tool_mode();
	const bool may_region_select = selection_in_progress || clicked_wants_append || tool == Entity3DEditor::TOOL_MODE_SELECT;
	if (may_region_select && movement_threshold_passed && clicked.is_valid() && !previewing) {
		view_3d_controller->cursor.region_select = true;
		view_3d_controller->cursor.region_begin = _edit.original_mouse_pos;
		clicked = ObjectID();
	}
	if (view_3d_controller->cursor.region_select) {
		view_3d_controller->cursor.region_end = in_motion->get_position();
		surface->queue_redraw();
		return true;
	}

	if (clicked.is_valid() && movement_threshold_passed && (tool == Entity3DEditor::TOOL_MODE_TRANSFORM || tool == Entity3DEditor::TOOL_MODE_MOVE)) {
		const bool is_select_mode = tool == Entity3DEditor::TOOL_MODE_TRANSFORM;
		const bool is_clicked_selected = editor_selection->is_selected(ObjectRegistry::get_instance<Entity>(clicked));
		if (_edit.mode == TRANSFORM_NONE && (is_select_mode || is_clicked_selected) && _has_unlocked_selection()) {
			_compute_edit(_edit.original_mouse_pos);
			clicked = ObjectID();
			_edit.mode = TRANSFORM_TRANSLATE;
		}
	}

	if (_edit.mode == TRANSFORM_NONE || _edit.numeric_input != 0 || _edit.numeric_next_decimal != 0) {
		return true;
	}
	if (!selection_in_progress) {
		update_transform(get_pressed_modifier(in_motion) == Key::SHIFT);
	}
	return false;
}

// Returns true when nothing else should handle the key.
bool Entity3DEditorViewport::_handle_key_press(const Ref<InputEventKey> &in_key, const Ref<InputEvent> &in_event) {
	if (!in_key->is_pressed()) {
		return true;
	}
	if (_edit.instant && _handle_numeric_key(in_key)) {
		return true;
	}

	const Ref<InputEvent> event = with_numpad_keycode(view_3d_controller.ptr(), in_key, in_event);
	const bool stop = _edit.mode == TRANSFORM_NONE ? _handle_idle_key(in_key) : _handle_plane_lock_key(event);
	if (stop) {
		return true;
	}

	_handle_view_shortcuts(event);
	_handle_focus_shortcuts(event);
	if (ED_IS_SHORTCUT("spatial_editor/insert_anim_key", event) && !_insert_animation_keys()) {
		return true;
	}
	_handle_transform_shortcuts(in_key, event);

	// Freelook doesn't work in orthogonal mode or when previewing without pilot mode.
	if (!view_3d_controller->is_orthogonal() && !(previewing && !pilot_preview_enabled) && ED_IS_SHORTCUT("spatial_editor/freelook_toggle", event)) {
		view_3d_controller->set_freelook_enabled(!view_3d_controller->is_freelook_enabled());
	} else if (in_key->get_keycode() == Key::ESCAPE) {
		view_3d_controller->set_freelook_enabled(false);
	}
	return false;
}

// In a Blender-style transform, numbers set the magnitude of the transform.
// E.g. pressing g4.5x means "translate 4.5 units along the X axis".
bool Entity3DEditorViewport::_handle_numeric_key(const Ref<InputEventKey> &in_key) {
	const Key keycode = in_key->get_keycode();
	const Key physical_keycode = in_key->get_physical_keycode();

	// The digit row is read by physical key so layouts like AZERTY work. The keypad uses the keycode.
	const bool row_digit = physical_keycode >= Key::KEY_0 && physical_keycode <= Key::KEY_9;
	if (row_digit || (keycode >= Key::KP_0 && keycode <= Key::KP_9)) {
		const uint32_t value = row_digit ? uint32_t(physical_keycode - Key::KEY_0) : uint32_t(keycode - Key::KP_0);
		if (_edit.numeric_next_decimal < 0) {
			_edit.numeric_input = _edit.numeric_input + value * Math::pow(10.0, _edit.numeric_next_decimal--);
		} else {
			_edit.numeric_input = _edit.numeric_input * 10 + value;
		}
		update_transform_numeric();
	} else if (keycode == Key::MINUS || keycode == Key::KP_SUBTRACT) {
		_edit.numeric_negate = !_edit.numeric_negate;
		update_transform_numeric();
	} else if (keycode == Key::PERIOD || physical_keycode == Key::KP_PERIOD) {
		// The keypad period uses the physical key so it works on layouts such as the Nordic ones.
		if (_edit.numeric_next_decimal == 0) {
			_edit.numeric_next_decimal = -1;
		}
	} else if (keycode == Key::ENTER || keycode == Key::KP_ENTER || keycode == Key::SPACE) {
		commit_transform();
	} else {
		return false;
	}

	// Ignore mouse inputs once we receive a numeric input.
	set_input_enabled(false);
	accept_event();
	return true;
}

bool Entity3DEditorViewport::_handle_idle_key(const Ref<InputEventKey> &in_key) {
	const bool escape = in_key->get_keycode() == Key::ESCAPE;
	if (_edit.gizmo.is_null() && view_3d_controller->is_freelook_enabled() && escape) {
		view_3d_controller->set_freelook_enabled(false);
		return true;
	}
	if (_edit.gizmo.is_valid() && (escape || in_key->get_keycode() == Key::BACKSPACE)) {
		_restore_gizmo_handle();
	}
	if (escape && !view_3d_controller->cursor.region_select && !in_key->is_echo()) {
		_clear_selected();
		return true;
	}
	return false;
}

Entity3DEditorViewport::TransformPlane Entity3DEditorViewport::_get_locked_plane(const Ref<InputEvent> &in_event) const {
	struct PlaneLock {
		const char *shortcut;
		TransformPlane plane;
		bool is_flat;
	};
	static const PlaneLock LOCKS[] = {
		{ "spatial_editor/lock_transform_x", TRANSFORM_X_AXIS, false },
		{ "spatial_editor/lock_transform_y", TRANSFORM_Y_AXIS, false },
		{ "spatial_editor/lock_transform_z", TRANSFORM_Z_AXIS, false },
		{ "spatial_editor/lock_transform_yz", TRANSFORM_YZ, true },
		{ "spatial_editor/lock_transform_xz", TRANSFORM_XZ, true },
		{ "spatial_editor/lock_transform_xy", TRANSFORM_XY, true },
	};

	for (const PlaneLock &lock : LOCKS) {
		// Rotating on a plane doesn't make sense.
		if (lock.is_flat && _edit.mode == TRANSFORM_ROTATE) {
			continue;
		}
		if (ED_IS_SHORTCUT(lock.shortcut, in_event)) {
			return lock.plane;
		}
	}
	return TRANSFORM_VIEW;
}

bool Entity3DEditorViewport::_handle_plane_lock_key(const Ref<InputEvent> &in_event) {
	const TransformPlane new_plane = _get_locked_plane(in_event);
	if (new_plane == TRANSFORM_VIEW) {
		return false;
	}

	if (new_plane != _edit.plane) {
		// Lock once and get a global constraint.
		_edit.plane = new_plane;
		spatial_editor->set_local_coords_enabled(false);
	} else if (!spatial_editor->are_local_coords_enabled()) {
		// Lock twice and get a local constraint.
		spatial_editor->set_local_coords_enabled(true);
	} else {
		// Lock a third time and the constraint is gone.
		_edit.plane = TRANSFORM_VIEW;
		spatial_editor->set_local_coords_enabled(false);
	}

	if (_edit.numeric_input != 0 || _edit.numeric_next_decimal != 0) {
		update_transform_numeric();
	} else {
		update_transform(Input::get_singleton()->is_key_pressed(Key::SHIFT));
	}
	accept_event();
	return true;
}

void Entity3DEditorViewport::_handle_view_shortcuts(const Ref<InputEvent> &in_event) {
	struct ViewShortcut {
		const char *shortcut;
		int option;
	};
	static const ViewShortcut VIEWS[] = {
		{ "spatial_editor/bottom_view", VIEW_BOTTOM },
		{ "spatial_editor/top_view", VIEW_TOP },
		{ "spatial_editor/rear_view", VIEW_REAR },
		{ "spatial_editor/front_view", VIEW_FRONT },
		{ "spatial_editor/left_view", VIEW_LEFT },
		{ "spatial_editor/right_view", VIEW_RIGHT },
	};
	for (const ViewShortcut &view : VIEWS) {
		if (ED_IS_SHORTCUT(view.shortcut, in_event)) {
			_menu_option(view.option);
		}
	}

	struct OrbitStep {
		const char *shortcut;
		bool is_pitch;
		double radians;
	};
	static const OrbitStep ORBITS[] = {
		{ "spatial_editor/orbit_view_down", true, -Math::PI / 12.0 },
		{ "spatial_editor/orbit_view_up", true, Math::PI / 12.0 },
		{ "spatial_editor/orbit_view_right", false, -Math::PI / 12.0 },
		{ "spatial_editor/orbit_view_left", false, Math::PI / 12.0 },
		{ "spatial_editor/orbit_view_180", false, Math::PI },
	};
	for (const OrbitStep &orbit : ORBITS) {
		if (!ED_IS_SHORTCUT(orbit.shortcut, in_event)) {
			continue;
		}
		if (orbit.is_pitch) {
			// Pitch stays within about 90 degrees so the view never turns upside down.
			view_3d_controller->cursor.x_rot = CLAMP(view_3d_controller->cursor.x_rot + orbit.radians, -1.57, 1.57);
			view_3d_controller->cursor.unsnapped_x_rot = view_3d_controller->cursor.x_rot;
		} else {
			view_3d_controller->cursor.y_rot += orbit.radians;
			view_3d_controller->cursor.unsnapped_y_rot = view_3d_controller->cursor.y_rot;
		}
		view_3d_controller->set_view_type(View3DController::VIEW_TYPE_USER);
	}
}

void Entity3DEditorViewport::_handle_focus_shortcuts(const Ref<InputEvent> &in_event) {
	if (ED_IS_SHORTCUT("spatial_editor/focus_origin", in_event)) {
		_menu_option(VIEW_CENTER_TO_ORIGIN);
	}
	if (ED_IS_SHORTCUT("spatial_editor/focus_selection", in_event)) {
		_menu_option(VIEW_CENTER_TO_SELECTION);
		times_focused_consecutively += 1;
		follow_mode_uses_aabb = false;
	}
	if (ED_IS_SHORTCUT("spatial_editor/focus_aabb", in_event)) {
		_menu_option(VIEW_CENTER_TO_AABB);
		times_focused_consecutively += 1;
		follow_mode_uses_aabb = true;
	}
	if (ED_IS_SHORTCUT("spatial_editor/align_transform_with_view", in_event)) {
		_menu_option(VIEW_ALIGN_TRANSFORM_WITH_VIEW);
	}
	if (ED_IS_SHORTCUT("spatial_editor/align_rotation_with_view", in_event)) {
		_menu_option(VIEW_ALIGN_ROTATION_WITH_VIEW);
	}
}

// Returns false when there was nothing to key, and the key press is finished.
bool Entity3DEditorViewport::_insert_animation_keys() {
	if (!get_selected_count() || _edit.mode != TRANSFORM_NONE) {
		return false;
	}
	if (!AnimationPlayerEditor::get_singleton()->get_track_editor()->has_keying()) {
		set_message(TTR("Keying is disabled (no key inserted)."));
		return false;
	}

	for (Entity *node : editor_selection->get_top_selected_node_list()) {
		if (Entity3D *spatial = Object::cast_to<Entity3D>(node)) {
			spatial_editor->emit_signal(CACHED_NAME("transform_3d_key_request"), spatial, "", spatial->get_transform());
		}
	}
	set_message(TTR("Animation Key Inserted."));
	return true;
}

void Entity3DEditorViewport::_start_instant_transform(TransformMode in_mode) {
	if (_edit.mode == TRANSFORM_NONE) {
		begin_transform(in_mode, true);
	} else if (_edit.instant || collision_reposition) {
		commit_transform();
		begin_transform(in_mode, true);
	}
}

void Entity3DEditorViewport::_toggle_trackball() {
	_edit.is_trackball = !_edit.is_trackball;
	_edit.show_rotation_line = !_edit.is_trackball;
	_edit.plane = TRANSFORM_VIEW;
	_edit.original_mouse_pos = _edit.mouse_pos;
	if (_edit.is_trackball) {
		set_message(TTR("Trackball Rotation"));
	} else {
		_reset_drag_progress();
		set_message(vformat(TTR("Rotating %s degrees."), String::num(0, 0)));
	}
	surface->queue_redraw();
}

void Entity3DEditorViewport::_start_collision_reposition() {
	if (_edit.mode != TRANSFORM_NONE) {
		if (!_edit.instant) {
			return;
		}
		commit_transform();
	}
	_compute_edit(_edit.mouse_pos);
	_edit.mode = TRANSFORM_TRANSLATE;
	collision_reposition = true;
}

void Entity3DEditorViewport::_handle_transform_shortcuts(const Ref<InputEventKey> &in_key, const Ref<InputEvent> &in_event) {
	if (ED_IS_SHORTCUT("spatial_editor/cancel_transform", in_event) && _edit.mode != TRANSFORM_NONE) {
		cancel_transform();
	}
	if (view_3d_controller->is_freelook_enabled() || in_key->is_echo()) {
		return;
	}

	struct ResetShortcut {
		const char *shortcut;
		TransformType type;
	};
	static const ResetShortcut RESETS[] = {
		{ "spatial_editor/reset_transform_position", TransformType::POSITION },
		{ "spatial_editor/reset_transform_rotation", TransformType::ROTATION },
		{ "spatial_editor/reset_transform_scale", TransformType::SCALE },
	};
	for (const ResetShortcut &reset : RESETS) {
		if (ED_IS_SHORTCUT(reset.shortcut, in_event)) {
			_reset_transform(reset.type);
		}
	}

	if (ED_IS_SHORTCUT("spatial_editor/instant_translate", in_event) && (_edit.mode != TRANSFORM_TRANSLATE || collision_reposition)) {
		_start_instant_transform(TRANSFORM_TRANSLATE);
	}
	if (ED_IS_SHORTCUT("spatial_editor/instant_rotate", in_event)) {
		if (_edit.mode == TRANSFORM_ROTATE && _edit.instant) {
			_toggle_trackball();
		} else if (_edit.mode != TRANSFORM_ROTATE) {
			_start_instant_transform(TRANSFORM_ROTATE);
		}
	}
	if (ED_IS_SHORTCUT("spatial_editor/instant_scale", in_event) && _edit.mode != TRANSFORM_SCALE) {
		_start_instant_transform(TRANSFORM_SCALE);
	}
	if (ED_IS_SHORTCUT("spatial_editor/collision_reposition", in_event) && editor_selection->get_top_selected_node_list().size() == 1 && !collision_reposition && _has_unlocked_selection()) {
		_start_collision_reposition();
	}
}

void Entity3DEditorViewport::_list_select(Ref<InputEventMouseButton> b) {
	Vector<_RayResult> hits;
	_find_items_at_pos(b->get_position(), hits, b->is_alt_pressed());

	// Only nodes of the edited scene, or nodes it owns, may be picked. A hit outside it counts as its closest ancestor inside.
	Entity *edited_scene = EditorNode::get_singleton()->get_edited_scene();
	for (const _RayResult &hit : hits) {
		Entity3D *node = find_scene_level_node(hit.item, edited_scene);
		if (node && !selection_results.has(node)) {
			selection_results.append(node);
		}
	}

	clicked_wants_append = b->is_shift_pressed();

	if (selection_results.size() == 1) {
		clicked = selection_results[0]->get_instance_id();
		selection_results.clear();
		if (clicked.is_valid()) {
			_select_clicked(b->is_alt_pressed());
		}
	} else if (!selection_results.is_empty()) {
		_show_selection_menu(b->get_position());
	}
}

void Entity3DEditorViewport::_show_selection_menu(const Point2 &in_pos) {
	const EntityPath root_path = get_stage()->get_edited_scene_root()->get_path();
	const StringName root_name = root_path.get_name(root_path.get_name_count() - 1);
	const int icon_max_width = EditorNode::get_singleton()->get_editor_theme()->get_constant(CACHED_NAME("class_icon_size"), EditorStringName(Editor));
	const Entity *edited_scene = EditorNode::get_singleton()->get_edited_scene();

	for (int i = 0; i < selection_results.size(); i++) {
		Entity3D *spatial = selection_results[i];
		const String node_path = "/" + root_name + "/" + String(root_path.rel_path_to(spatial->get_path()));
		const String suffix = describe_lock_state(spatial, _is_node_locked(spatial), edited_scene);

		selection_menu->add_item((String)spatial->get_name() + suffix);
		selection_menu->set_item_icon(i, EditorNode::get_singleton()->get_object_icon(spatial));
		selection_menu->set_item_icon_max_width(i, icon_max_width);
		selection_menu->set_item_metadata(i, node_path);
		selection_menu->set_item_tooltip(i, String(spatial->get_name()) + "\nType: " + spatial->get_class() + "\nPath: " + node_path);
	}

	selection_results_menu = selection_results;
	selection_menu->set_position(get_screen_position() + in_pos);
	selection_menu->reset_size();
	selection_menu->popup();
}
