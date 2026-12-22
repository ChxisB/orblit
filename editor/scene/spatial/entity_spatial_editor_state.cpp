/**************************************************************************/
/*  entity_spatial_editor_state.cpp                                       */

#include "core/object/callable_mp.h"
#include "editor/editor_node.h"
#include "editor/editor_undo_redo_manager.h"
#include "editor/scene/spatial/entity_spatial_editor_plugin.h"
#include "editor/scene/spatial/entity_spatial_editor_viewport.h"
#include "editor/scene/spatial/entity_spatial_panel_rules.h"
#include "editor/settings/editor_settings.h"
#include "editor/widgets/editor_spin_slider.h"
#include "scene/ui/color_picker.h"
#include "scene/ui/menu_button.h"
#include "scene/ui/option_button.h"
#include "scene/ui/popup_menu.h"
#include "scene/ui/spin_box.h"
#include "systems/rendering/rendering_system.h"

namespace {

// Properties of a node that move it. A change to one of them can be made to leave the children in place.
const char *const TRANSFORM_PROPERTY_NAMES[] = { "position", "rotation", "scale", "quaternion", "basis", "transform" };

bool is_transform_property(const String &in_property) {
	for (const char *name : TRANSFORM_PROPERTY_NAMES) {
		if (in_property == name) {
			return true;
		}
	}
	return false;
}

} // namespace

Dictionary Entity3DEditor::_get_preview_state() const {
	Dictionary preview;

	preview["sun_rotation"] = sun_rotation;

	preview["environ_sky_color"] = environ_sky_color->get_pick_color();
	preview["environ_ground_color"] = environ_ground_color->get_pick_color();
	preview["environ_energy"] = environ_energy->get_value();
	preview["environ_glow_enabled"] = environ_glow_button->is_pressed();
	preview["environ_tonemap_enabled"] = environ_tonemap_button->is_pressed();
	preview["environ_ao_enabled"] = environ_ao_button->is_pressed();
	preview["environ_gi_enabled"] = environ_gi_button->is_pressed();
	preview["sun_shadow_max_distance"] = sun_shadow_max_distance->get_value();

	preview["sun_color"] = sun_color->get_pick_color();
	preview["sun_energy"] = sun_energy->get_value();

	preview["sun_enabled"] = sun_button->is_pressed();
	preview["environ_enabled"] = environ_button->is_pressed();
	return preview;
}

Dictionary Entity3DEditor::get_state() const {
	PopupMenu *view_popup = view_layout_menu->get_popup();

	Dictionary state;
	state["snap_enabled"] = snap_enabled;
	state["trackball_enabled"] = trackball_enabled;
	state["translate_snap"] = snap_translate_value;
	state["rotate_snap"] = snap_rotate_value;
	state["scale_snap"] = snap_scale_value;

	state["local_coords"] = tool_option_button[TOOL_OPT_LOCAL_COORDS]->is_pressed();
	state["preserve_children_transform"] = tool_option_button[TOOL_OPT_PRESERVE_CHILDREN_TRANSFORM]->is_pressed();

	EntityPanelRules::ViewLayout layout;
	state["viewport_mode"] = _find_checked_layout(layout) ? EntityPanelRules::get_layout_state_code(layout) : 0;
	state["viewport_splits"] = viewport_base->get_split_state();

	Array viewport_states;
	for (int i = 0; i < 4; i++) {
		viewport_states.push_back(viewports[i]->get_state());
	}
	state["viewports"] = viewport_states;

	state["vertex_snap_origin_mode"] = vertex_snap_origin_mode;
	state["vertex_snap_use_collision"] = vertex_snap_use_collision;
	state["show_grid"] = view_popup->is_item_checked(view_popup->get_item_index(MENU_VIEW_GRID));
	state["show_origin"] = view_popup->is_item_checked(view_popup->get_item_index(MENU_VIEW_ORIGIN));
	state["fov"] = get_fov();
	state["znear"] = get_znear();
	state["zfar"] = get_zfar();

	Dictionary gizmos_status;
	for (int i = 0; i < gizmo_plugins_by_name.size(); i++) {
		if (gizmo_plugins_by_name[i]->can_be_hidden()) {
			gizmos_status[gizmo_plugins_by_name[i]->get_gizmo_name()] = gizmos_menu->get_item_state(gizmos_menu->get_item_index(i));
		}
	}
	state["gizmos_status"] = gizmos_status;
	state["preview_sun_env"] = _get_preview_state();
	return state;
}

void Entity3DEditor::_apply_snap_state(const Dictionary &in_state) {
	if (in_state.has("snap_enabled")) {
		snap_enabled = in_state["snap_enabled"];
		tool_option_button[TOOL_OPT_USE_SNAP]->set_pressed(in_state["snap_enabled"]);
	}
	if (in_state.has("trackball_enabled")) {
		trackball_enabled = in_state["trackball_enabled"];
		tool_option_button[TOOL_OPT_USE_TRACKBALL]->set_pressed(in_state["trackball_enabled"]);
	}
	if (in_state.has("translate_snap")) {
		snap_translate_value = in_state["translate_snap"];
	}
	if (in_state.has("rotate_snap")) {
		snap_rotate_value = in_state["rotate_snap"];
	}
	if (in_state.has("scale_snap")) {
		snap_scale_value = in_state["scale_snap"];
	}
	_snap_update();

	if (in_state.has("preserve_children_transform")) {
		tool_option_button[TOOL_OPT_PRESERVE_CHILDREN_TRANSFORM]->set_pressed(in_state["preserve_children_transform"]);
	}
	if (in_state.has("vertex_snap_origin_mode")) {
		_set_vertex_snap_base(in_state["vertex_snap_origin_mode"]);
	}
	if (in_state.has("vertex_snap_use_collision")) {
		_set_vertex_snap_source(in_state["vertex_snap_use_collision"]);
	}
	if (in_state.has("local_coords")) {
		tool_option_button[TOOL_OPT_LOCAL_COORDS]->set_pressed(in_state["local_coords"]);
		update_transform_gizmo();
	}
}

void Entity3DEditor::_apply_view_state(const Dictionary &in_state) {
	EntityPanelRules::ViewLayout layout;
	if (in_state.has("viewport_mode") && EntityPanelRules::find_layout_for_state_code(in_state["viewport_mode"], layout)) {
		_menu_item_pressed(_get_layout_menu_id(layout));
	}

	if (in_state.has("zfar")) {
		settings_zfar->set_value(double(in_state["zfar"]));
	}
	if (in_state.has("znear")) {
		settings_znear->set_value(double(in_state["znear"]));
	}
	if (in_state.has("fov")) {
		settings_fov->set_value(double(in_state["fov"]));
	}
	if (in_state.has("viewport_splits")) {
		viewport_base->set_split_state(in_state["viewport_splits"]);
	}

	if (in_state.has("viewports")) {
		const Array saved = in_state["viewports"];
		uint32_t saved_count = static_cast<uint32_t>(saved.size());
		if (saved_count > VIEWPORTS_COUNT) {
			PRINT_WARNING("Ignoring superfluous viewport settings from spatial editor state.");
			saved_count = VIEWPORTS_COUNT;
		}
		for (uint32_t i = 0; i < saved_count; i++) {
			viewports[i]->set_state(saved[i]);
		}
	}

	PopupMenu *view_popup = view_layout_menu->get_popup();
	if (in_state.has("show_grid")) {
		const bool wanted = in_state["show_grid"];
		if (wanted != view_popup->is_item_checked(view_popup->get_item_index(MENU_VIEW_GRID))) {
			_menu_item_pressed(MENU_VIEW_GRID);
		}
	}
	if (in_state.has("show_origin")) {
		const bool wanted = in_state["show_origin"];
		const int origin_index = view_popup->get_item_index(MENU_VIEW_ORIGIN);
		if (wanted != view_popup->is_item_checked(origin_index)) {
			view_popup->set_item_checked(origin_index, wanted);
			RenderingSystem::get_singleton()->instance_set_visible(origin_instance, wanted);
		}
	}

	if (in_state.has("gizmos_status")) {
		const Dictionary saved_states = in_state["gizmos_status"];
		for (int i = 0; i < gizmo_plugins_by_name.size(); ++i) {
			if (!gizmo_plugins_by_name[i]->can_be_hidden()) {
				continue;
			}
			// A gizmo that the state does not mention is shown.
			int gizmo_state = EditorEntity3DGizmoPlugin::VISIBLE;
			for (const KeyValue<Variant, Variant> &entry : saved_states) {
				if (gizmo_plugins_by_name[i]->get_gizmo_name() == String(entry.key)) {
					gizmo_state = entry.value;
					break;
				}
			}
			gizmo_plugins_by_name.write[i]->set_state(gizmo_state);
		}
		_update_gizmos_menu();
	}
}

void Entity3DEditor::_apply_preview_state(const Dictionary &in_state) {
	if (in_state.has("preview_sun_env")) {
		sun_environ_updating = true;
		const Dictionary preview = in_state["preview_sun_env"];
		sun_rotation = preview["sun_rotation"];

		environ_sky_color->set_pick_color(preview["environ_sky_color"]);
		environ_ground_color->set_pick_color(preview["environ_ground_color"]);
		environ_energy->set_value_no_signal(preview["environ_energy"]);
		environ_glow_button->set_pressed_no_signal(preview["environ_glow_enabled"]);
		environ_tonemap_button->set_pressed_no_signal(preview["environ_tonemap_enabled"]);
		environ_ao_button->set_pressed_no_signal(preview["environ_ao_enabled"]);
		environ_gi_button->set_pressed_no_signal(preview["environ_gi_enabled"]);
		sun_shadow_max_distance->set_value_no_signal(preview["sun_shadow_max_distance"]);

		sun_color->set_pick_color(preview["sun_color"]);
		sun_energy->set_value_no_signal(preview["sun_energy"]);

		sun_button->set_pressed(preview["sun_enabled"]);
		environ_button->set_pressed(preview["environ_enabled"]);
		sun_environ_updating = false;
	} else {
		for (Button *toggle : { sun_button, environ_button }) {
			toggle->set_pressed(true);
		}
		_load_default_preview_settings();
	}

	_preview_settings_changed();
	// The preview nodes join the scene last, so they arrive with the settings applied.
	_update_preview_environment();
}

void Entity3DEditor::set_state(const Dictionary &in_state_arg) {
	_apply_snap_state(in_state_arg);
	_apply_view_state(in_state_arg);
	_apply_preview_state(in_state_arg);
}

void Entity3DEditor::_snap_changed() {
	snap_scale_value = snap_scale->get_value();
	snap_rotate_value = snap_rotate->get_value();
	snap_translate_value = snap_translate->get_value();

	EditorSettings *settings = EditorSettings::get_singleton();
	settings->set_project_metadata("3d_editor", "snap_translate_value", snap_translate_value);
	settings->set_project_metadata("3d_editor", "snap_rotate_value", snap_rotate_value);
	settings->set_project_metadata("3d_editor", "snap_scale_value", snap_scale_value);
}

void Entity3DEditor::_snap_update() {
	snap_scale->set_value(snap_scale_value);
	snap_rotate->set_value(snap_rotate_value);
	snap_translate->set_value(snap_translate_value);
}

void Entity3DEditor::_update_vertex_snap_tooltips() {
	const String key_name = ED_GET_SHORTCUT("spatial_editor/vertex_snap")->get_as_text();
	PopupMenu *popup = snap_menu->get_popup();
	popup->set_item_tooltip(popup->get_item_index(MENU_VERTEX_SNAP_BASE_VERTEX),
			vformat(TTR("Hold %s to highlight a vertex on the currently selected node,\nthen drag to move the node and snap it to vertices on neighboring nodes.\n\nFor nodes without a vertex-based representation,\nSnap Origin to Vertex is always used instead."), key_name));
	popup->set_item_tooltip(popup->get_item_index(MENU_VERTEX_SNAP_BASE_ORIGIN),
			vformat(TTR("Hold %s to highlight another node's vertex,\nthen click to teleport the selected node to the highlighted vertex."), key_name));
	popup->set_item_tooltip(popup->get_item_index(MENU_VERTEX_SNAP_SOURCE_MESH),
			TTR("Snap to vertices of visual meshes.\nHold Shift while vertex snapping to temporarily snap to collision shapes instead."));
	popup->set_item_tooltip(popup->get_item_index(MENU_VERTEX_SNAP_SOURCE_COLLISION),
			TTR("Snap to vertices of collision shapes.\nHold Shift while vertex snapping to temporarily snap to mesh vertices instead."));
}

void Entity3DEditor::_xform_dialog_action() {
	Vector3 translate;
	Vector3 rotate;
	Vector3 scale;
	for (int axis = 0; axis < 3; axis++) {
		scale[axis] = xform_scale[axis]->get_text().to_float();
		rotate[axis] = Math::deg_to_rad(xform_rotate[axis]->get_text().to_float());
		translate[axis] = xform_translate[axis]->get_text().to_float();
	}

	Transform3D change;
	change.basis.scale(scale);
	change.basis.rotate(rotate);
	change.origin = translate;
	const bool apply_after = xform_type->get_selected() > 0;

	EditorUndoRedoManager *undo_redo = EditorUndoRedoManager::get_singleton();
	undo_redo->create_action(TTR("XForm Dialog"));

	for (Entity *entity : editor_selection->get_top_selected_node_list()) {
		Entity3D *node = Object::cast_to<Entity3D>(entity);
		if (!node || !editor_selection->get_node_editor_data<Entity3DEditorSelectedItem>(node)) {
			continue;
		}

		Transform3D global = node->get_global_gizmo_transform();
		if (apply_after) {
			global = global * change;
		} else {
			global.basis = change.basis * global.basis;
			global.origin += change.origin;
		}

		Entity3D *parent = node->get_parent_entity_3d();
		const Transform3D local = parent ? parent->get_global_transform().affine_inverse() * global : global;
		undo_redo->add_do_method(node, "set_transform", local);
		undo_redo->add_undo_method(node, "set_transform", node->get_transform());
	}
	undo_redo->commit_action();
}

void Entity3DEditor::_undo_redo_inspector_callback(Object *in_undo_redo, Object *in_edited, const String &in_property, const Variant &in_new_value) {
	Entity3D *node = Object::cast_to<Entity3D>(in_edited);
	if (!node || !is_transform_property(in_property)) {
		return;
	}

	EditorUndoRedoManager *undo_redo = Object::cast_to<EditorUndoRedoManager>(in_undo_redo);
	RETURN_IF_NULL(undo_redo);

	// Both directions store the same global transform, so the children stay where they were.
	const bool keeps_owned_children = can_preserve_owned_children_transform(node);
	for (Entity *entity : node->iterate_children()) {
		Entity3D *child = Object::cast_to<Entity3D>(entity);
		if (child && (keeps_owned_children || child->get_owner() != node)) {
			const Transform3D child_global = child->get_global_transform();
			undo_redo->add_do_method(child, "set_global_transform", child_global);
			undo_redo->add_undo_method(child, "set_global_transform", child_global);
		}
	}
}
