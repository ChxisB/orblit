/**************************************************************************/
/*  entity_spatial_editor_viewport_state.cpp                              */

#include "core/math/math_funcs.h"
#include "core/object/callable_mp.h"
#include "core/string/translation_system.h"
#include "editor/editor_node.h"
#include "editor/scene/spatial/entity_spatial_editor_constants.h"
#include "editor/scene/spatial/entity_spatial_editor_plugin.h"
#include "editor/scene/spatial/entity_spatial_editor_viewport.h"
#include "editor/scene/spatial/entity_spatial_focus_rules.h"
#include "scene/spatial/camera_spatial.h"
#include "scene/spatial/visual_instance_spatial.h"
#include "scene/stage/entity.h"
#include "scene/stage/stage.h"
#include "scene/ui/check_box.h"
#include "scene/ui/label.h"
#include "scene/ui/menu_button.h"
#include "scene/ui/popup_menu.h"
#include "systems/rendering/rendering_system.h"

using namespace Entity3DEditorConstants;

namespace {

bool is_unchecked_item(const PopupMenu *in_menu, int in_id) {
	const int index = in_menu->get_item_index(in_id);
	return index != -1 && !in_menu->is_item_checked(index);
}

int find_checked_item(const PopupMenu *in_menu, int in_first, int in_end, int in_fallback) {
	for (int id = in_first; id < in_end; id++) {
		if (in_menu->is_item_checked(in_menu->get_item_index(id))) {
			return id;
		}
	}
	return in_fallback;
}

// The point a node adds to the focus of a selection. A node with a gizmo adds the points of its sub-gizmos instead.
void add_focus_points(Entity3D *in_node, Entity3DEditorSelectedItem *in_data, EntityFocusRules::PointAverage &io_average) {
	if (in_data->gizmo.is_null()) {
		io_average.add(in_node->get_global_gizmo_transform().origin);
		return;
	}
	for (const KeyValue<int, Transform3D> &entry : in_data->subgizmos) {
		io_average.add(in_node->get_global_gizmo_transform().xform(in_data->gizmo->get_subgizmo_transform(entry.key).origin));
	}
}

// Walks the nodes below the selection. A node that is not spatial ends its branch.
EntityFocusRules::FocusBounds collect_focus_bounds(const List<Entity *> &in_selection) {
	EntityFocusRules::FocusBounds bounds;
	LocalVector<Entity *> pending;
	pending.reserve(in_selection.size());
	for (Entity *node : in_selection) {
		pending.push_back(node);
	}

	while (!pending.is_empty()) {
		Entity *node = pending[pending.size() - 1];
		pending.resize(pending.size() - 1);

		if (VisualInstance3D *visual = Object::cast_to<VisualInstance3D>(node)) {
			const AABB local_box = visual->get_aabb();
			if (local_box.has_volume()) {
				bounds.add_box(visual->get_global_transform().xform(local_box));
			}
		} else if (Entity3D *spatial = Object::cast_to<Entity3D>(node)) {
			bounds.add_point(spatial->get_global_position());
		} else {
			continue;
		}

		for (Entity *child : node->iterate_children()) {
			pending.push_back(child);
		}
	}
	return bounds;
}

} //namespace

void Entity3DEditorViewport::_apply_cursor_state(const Dictionary &in_state) {
	View3DController::Cursor &cursor = view_3d_controller->cursor;
	if (in_state.has("position")) {
		_set_cursor_position(in_state["position"]);
	}
	if (in_state.has("x_rotation")) {
		cursor.x_rot = in_state["x_rotation"];
		cursor.unsnapped_x_rot = cursor.x_rot;
	}
	if (in_state.has("y_rotation")) {
		cursor.y_rot = in_state["y_rotation"];
		cursor.unsnapped_y_rot = cursor.y_rot;
	}
	if (in_state.has("distance")) {
		cursor.distance = in_state["distance"];
	}
}

void Entity3DEditorViewport::_apply_projection_state(const Dictionary &in_state) {
	if (in_state.has("orthogonal")) {
		const bool orthogonal = in_state["orthogonal"];
		_menu_option(orthogonal ? VIEW_ORTHOGONAL : VIEW_PERSPECTIVE);
	}
	if (in_state.has("view_type")) {
		view_3d_controller->set_view_type(View3DController::ViewType(in_state["view_type"].operator int()));
	}
	if (in_state.has("auto_orthogonal_enabled")) {
		const bool enabled = in_state["auto_orthogonal_enabled"];
		_set_view_item_checked(VIEW_AUTO_ORTHOGONAL, enabled);
		view_3d_controller->set_auto_orthogonal_allowed(enabled);
	}
	if (in_state.has("auto_orthogonal") && in_state["auto_orthogonal"]) {
		view_3d_controller->force_auto_orthogonal();
		_update_name();
	}
}

void Entity3DEditorViewport::_apply_display_state(const Dictionary &in_state) {
	if (in_state.has("display_mode")) {
		const int display = in_state["display_mode"];
		if (is_unchecked_item(view_display_menu->get_popup(), display) || is_unchecked_item(display_submenu, display)) {
			_menu_option(display);
		}
	}
	if (in_state.has("lock_rotation")) {
		_set_lock_view_rotation(in_state["lock_rotation"]);
	}
	if (in_state.has("use_environment")) {
		const bool use_environment = in_state["use_environment"];
		if (use_environment != camera->get_environment().is_valid()) {
			_menu_option(VIEW_ENVIRONMENT);
		}
	}
	if (in_state.has("listener")) {
		const bool listener = in_state["listener"];
		viewport->set_as_audio_listener_3d(listener);
		_set_view_item_checked(VIEW_AUDIO_LISTENER, listener);
	}
	if (in_state.has("doppler")) {
		const bool doppler = in_state["doppler"];
		camera->set_doppler_tracking(doppler ? Camera3D::DOPPLER_TRACKING_IDLE_STEP : Camera3D::DOPPLER_TRACKING_DISABLED);
		_set_view_item_checked(VIEW_AUDIO_DOPPLER, doppler);
	}
}

void Entity3DEditorViewport::_apply_overlay_state(const Dictionary &in_state) {
	// Each of these has a menu command that flips it, so it runs only when the saved value differs.
	static const struct {
		const char *key;
		int item;
	} TOGGLES[] = {
		{ "gizmos", VIEW_GIZMOS },
		{ "transform_gizmo", VIEW_TRANSFORM_GIZMO },
		{ "grid", VIEW_GRID },
		{ "information", VIEW_INFORMATION },
		{ "frame_time", VIEW_FRAME_TIME },
	};
	for (const auto &toggle : TOGGLES) {
		if (in_state.has(toggle.key) && _is_view_item_checked(toggle.item) != bool(in_state[toggle.key])) {
			_menu_option(toggle.item);
		}
	}

	if (in_state.has("half_res")) {
		_set_view_item_checked(VIEW_HALF_RESOLUTION, in_state["half_res"]);
		_update_shrink();
	}
	if (in_state.has("guides")) {
		_set_guides(in_state["guides"], in_state.get("guide_frame", 0));
	}
	if (in_state.has("cinematic_preview")) {
		_apply_cinematic_state(in_state["cinematic_preview"]);
	}
}

void Entity3DEditorViewport::_apply_cinematic_state(bool in_enabled) {
	previewing_cinema = in_enabled;
	_set_view_item_checked(VIEW_CINEMATIC_PREVIEW, in_enabled);
	cinema_label->set_visible(in_enabled);
	if (!in_enabled) {
		return;
	}
	_update_centered_labels();
	surface->queue_redraw();
}

void Entity3DEditorViewport::_apply_preview_state(const Dictionary &in_state) {
	// The button stays disconnected so restoring the state does not run its toggle handler.
	if (preview_camera->is_connected(SCENE_NAME(toggled), member_callable(this, &Entity3DEditorViewport::_toggle_camera_preview))) {
		preview_camera->disconnect(SCENE_NAME(toggled), member_callable(this, &Entity3DEditorViewport::_toggle_camera_preview));
	}
	if (in_state.has("previewing")) {
		Camera3D *saved_camera = Object::cast_to<Camera3D>(EditorNode::get_singleton()->get_edited_scene()->get_entity(in_state["previewing"]));
		if (saved_camera) {
			// The editor camera takes the pose of the cursor before the cursor moves to the scene camera.
			camera->set_global_transform(view_3d_controller->to_camera_transform());
			previewing_camera = true;
			_update_navigation_controls_visibility();
			preview_camera->set_pressed(true);
			preview_camera->show();
			pilot_camera->show();
			_attach_preview_camera(saved_camera);
			surface->queue_redraw();
		}
	}
	preview_camera->connect(SCENE_NAME(toggled), member_callable(this, &Entity3DEditorViewport::_toggle_camera_preview));
}

void Entity3DEditorViewport::set_state(const Dictionary &in_state_arg) {
	_apply_cursor_state(in_state_arg);
	_apply_projection_state(in_state_arg);
	_apply_display_state(in_state_arg);
	_apply_overlay_state(in_state_arg);
	_apply_preview_state(in_state_arg);
	spatial_editor->update_view_fill();
}

int Entity3DEditorViewport::_get_display_mode() const {
	const int basic_mode = find_checked_item(view_display_menu->get_popup(), VIEW_DISPLAY_NORMAL, VIEW_DISPLAY_ADVANCED, VIEW_DISPLAY_NORMAL);
	return find_checked_item(display_submenu, VIEW_DISPLAY_ADVANCED + 1, VIEW_DISPLAY_MAX, basic_mode);
}

Dictionary Entity3DEditorViewport::get_state() const {
	const View3DController::Cursor &cursor = view_3d_controller->cursor;
	Dictionary state;
	state["position"] = Vector3(cursor.pos_x, cursor.pos_y, cursor.pos_z);
	state["x_rotation"] = cursor.x_rot;
	state["y_rotation"] = cursor.y_rot;
	state["distance"] = cursor.distance;
	state["use_environment"] = camera->get_environment().is_valid();
	state["orthogonal"] = camera->get_projection() == Camera3D::PROJECTION_ORTHOGONAL;
	state["view_type"] = view_3d_controller->get_view_type();
	state["auto_orthogonal"] = view_3d_controller->get_orthogonal_mode() == View3DController::ORTHOGONAL_AUTO;
	state["auto_orthogonal_enabled"] = _is_view_item_checked(VIEW_AUTO_ORTHOGONAL);
	state["display_mode"] = _get_display_mode();
	state["listener"] = viewport->is_audio_listener_3d();
	state["doppler"] = _is_view_item_checked(VIEW_AUDIO_DOPPLER);
	state["gizmos"] = _is_view_item_checked(VIEW_GIZMOS);
	state["transform_gizmo"] = _is_view_item_checked(VIEW_TRANSFORM_GIZMO);
	state["grid"] = _is_view_item_checked(VIEW_GRID);
	state["information"] = _is_view_item_checked(VIEW_INFORMATION);
	state["frame_time"] = _is_view_item_checked(VIEW_FRAME_TIME);
	state["half_res"] = _is_view_item_checked(VIEW_HALF_RESOLUTION);
	state["cinematic_preview"] = _is_view_item_checked(VIEW_CINEMATIC_PREVIEW);
	state["guides"] = guide_flags;
	state["guide_frame"] = guide_frame;
	if (previewing) {
		state["previewing"] = EditorNode::get_singleton()->get_edited_scene()->get_path_to(previewing);
	}
	state["lock_rotation"] = view_3d_controller->is_locking_rotation();
	return state;
}

void Entity3DEditorViewport::register_members() {
	ADD_SIGNAL(MethodInfo("toggle_maximize_view", PropertyInfo(Variant::OBJECT, "viewport")));
	ADD_SIGNAL(MethodInfo("clicked"));
}

void Entity3DEditorViewport::reset() {
	message = "";
	last_message = "";
	message_time = 0;
	view_3d_controller->set_orthogonal(false);
	view_3d_controller->set_view_type(View3DController::VIEW_TYPE_USER);
	view_3d_controller->cursor = View3DController::Cursor();
}

void Entity3DEditorViewport::focus_selection() {
	const List<Entity *> &selection = editor_selection->get_top_selected_node_list();
	focused_node_id = selection.is_empty() ? ObjectID() : selection.front()->get()->get_instance_id();

	EntityFocusRules::PointAverage average;
	for (Entity *node : selection) {
		Entity3D *spatial = Object::cast_to<Entity3D>(node);
		Entity3DEditorSelectedItem *selected_item = spatial ? editor_selection->get_node_editor_data<Entity3DEditorSelectedItem>(spatial) : nullptr;
		if (selected_item) {
			add_focus_points(spatial, selected_item, average);
		}
	}

	_set_cursor_position(average.get_center());
}

void Entity3DEditorViewport::_set_cursor_position(const Vector3 &in_position) {
	View3DController::Cursor &cursor = view_3d_controller->cursor;
	cursor.pos_x = in_position.x;
	cursor.pos_y = in_position.y;
	cursor.pos_z = in_position.z;
}

void Entity3DEditorViewport::focus_aabb() {
	const List<Entity *> &selection = editor_selection->get_top_selected_node_list();
	if (!selection.is_empty()) {
		focused_node_id = selection.front()->get()->get_instance_id();
	}

	const EntityFocusRules::FocusBounds bounds = collect_focus_bounds(selection);
	if (!bounds.is_valid()) {
		focus_selection();
		return;
	}

	_set_cursor_position(bounds.get_box().get_center());
	view_3d_controller->cursor.distance = EntityFocusRules::get_focus_distance(bounds.get_box(), get_fov(), get_znear(), get_zfar());
}
