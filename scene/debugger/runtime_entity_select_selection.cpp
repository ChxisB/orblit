/**************************************************************************/
/*  runtime_entity_select_selection.cpp                                   */

#ifdef DEBUG_ENABLED

#include "core/debugger/debugger_marshalls.h"
#include "core/debugger/engine_debugger.h"
#include "core/input/input.h"
#include "core/object/callable_mp.h"
#include "scene/debugger/runtime_entity_select.h"
#include "scene/debugger/scene_debugger_object.h"
#include "scene/debugger/selection_geometry.h"
#include "scene/stage/stage.h"
#include "scene/stage/window.h"
#include "scene/theme/theme_db.h"
#include "scene/ui/popup_menu.h"
#include "systems/rendering/rendering_system.h"

#ifndef SPATIAL_DISABLED
#include "scene/spatial/entity_spatial.h"
#endif

static void _runtime_select_send_objects(const LocalVector<ObjectID> &in_ids) {
	Array message;
	for (const ObjectID id : in_ids) {
		SceneDebuggerObject object(id);
		Array serialized;
		object.serialize(serialized);
		message.append(serialized);
	}
	EngineDebugger::get_singleton()->send_message("remote_objects_selected", message);
}

static void _runtime_select_send_selection(const LocalVector<ObjectID> &in_ids) {
	if (in_ids.is_empty()) {
		EngineDebugger::get_singleton()->send_message("remote_nothing_selected", Array());
	} else {
		_runtime_select_send_objects(in_ids);
	}
}

template <typename T, typename V>
static bool _runtime_select_drop_freed(HashMap<ObjectID, V> &r_selected) {
	// Erasing while iterating the map would leave the iterator dangling.
	LocalVector<ObjectID> freed;
	for (const KeyValue<ObjectID, V> &kv : r_selected) {
		if (!ObjectRegistry::get_instance<T>(kv.key)) {
			freed.push_back(kv.key);
		}
	}
	for (const ObjectID id : freed) {
		r_selected.erase(id);
	}
	return !freed.is_empty();
}

// Says why a click could not reach the node by itself.
static String _runtime_select_list_suffix(Entity *in_node, const Window *in_root) {
	if (CanvasItemManipulator::is_node_locked(in_node)) {
		return " (" + RTR("Locked") + ")";
	}
	for (Entity *node = in_node; node && node != in_root->get_parent(); node = node->get_parent()) {
		if (node->has_meta("_edit_group_")) {
			return " (" + RTR("Grouped") + ")";
		}
	}
	return String();
}

void RuntimeEntitySelect::_send_ids(const Vector<Entity *> &in_picked_nodes, bool in_append, bool in_invert) {
	RETURN_IF(in_picked_nodes.is_empty());

	if (in_append) {
		_add_to_selection(in_picked_nodes, in_invert);
	} else {
		_replace_selection(in_picked_nodes);
	}
}

void RuntimeEntitySelect::_replace_selection(const Vector<Entity *> &in_picked_nodes) {
	Vector<Entity *> picked_nodes = in_picked_nodes;
	if (picked_nodes.size() > max_selection) {
		picked_nodes.resize(max_selection);
		_show_limit_warning();
	}

	LocalVector<ObjectID> ids;
	for (const Entity *node : picked_nodes) {
		ids.push_back(node->get_instance_id());
	}
	_runtime_select_send_objects(ids);
	_set_selected_nodes(picked_nodes);
}

// With `in_invert`, picking a selected node again takes it out.
void RuntimeEntitySelect::_add_to_selection(const Vector<Entity *> &in_picked_nodes, bool in_invert) {
	// A freed node has no pointer to keep in the selection.
	(void)_drop_freed_nodes();

	LocalVector<ObjectID> ids = _selected_ids();
	LocalVector<Entity *> nodes;
	for (const ObjectID id : ids) {
		nodes.push_back(ObjectRegistry::get_instance<Entity>(id));
	}

	for (Entity *node : in_picked_nodes) {
		const ObjectID id = node->get_instance_id();
		if (!ids.has(id)) {
			ids.push_back(id);
			nodes.push_back(node);
		} else if (in_invert) {
			ids.erase(id);
			nodes.erase(node);
		}
	}

	// Only the ids are cut to the limit. The nodes past it stay selected here.
	if ((int)ids.size() > max_selection) {
		ids.resize(max_selection);
		_show_limit_warning();
	}

	_runtime_select_send_selection(ids);
	_set_selected_nodes(Vector<Entity *>(nodes));
}

void RuntimeEntitySelect::_set_selected_nodes(const Vector<Entity *> &in_nodes) {
	if (in_nodes.is_empty()) {
		_clear_selection();
		return;
	}

	HashMap<ObjectID, Dictionary> nodes_ci;
#ifndef SPATIAL_DISABLED
	HashMap<ObjectID, Ref<SelectionBox>> nodes_3d;
#endif
	for (Entity *node : in_nodes) {
		if (Object::cast_to<CanvasItem>(node)) {
			nodes_ci.insert(node->get_instance_id(), Dictionary());
			continue;
		}
#ifndef SPATIAL_DISABLED
		_box_3d_node(node, nodes_3d);
#endif
	}

	bool nothing_to_do = nodes_ci.is_empty() && selected_ci_nodes.is_empty();
#ifndef SPATIAL_DISABLED
	nothing_to_do = nothing_to_do && nodes_3d.is_empty() && selected_3d_nodes.is_empty();
#endif
	if (nothing_to_do) {
		return;
	}

	_clear_selection(false);
	selected_ci_nodes = nodes_ci;
	has_selection = !nodes_ci.is_empty();
#ifdef TOOLS_ENABLED
	ci_manipulator->reset_temp_pivot();
#endif
#ifndef SPATIAL_DISABLED
	selected_3d_nodes = nodes_3d;
	has_selection = has_selection || !nodes_3d.is_empty();
#endif

	_queue_selection_update();
}

LocalVector<ObjectID> RuntimeEntitySelect::_selected_ids() const {
	LocalVector<ObjectID> ids;
	for (const KeyValue<ObjectID, Dictionary> &kv : selected_ci_nodes) {
		ids.push_back(kv.key);
	}
#ifndef SPATIAL_DISABLED
	for (const KeyValue<ObjectID, Ref<SelectionBox>> &kv : selected_3d_nodes) {
		ids.push_back(kv.key);
	}
#endif // SPATIAL_DISABLED
	return ids;
}

bool RuntimeEntitySelect::_drop_freed_nodes() {
	bool dropped = _runtime_select_drop_freed<CanvasItem>(selected_ci_nodes);
#ifndef SPATIAL_DISABLED
	dropped = _runtime_select_drop_freed<Entity3D>(selected_3d_nodes) || dropped;
#endif
	return dropped;
}

void RuntimeEntitySelect::_report_selection() const {
	_runtime_select_send_selection(_selected_ids());
}

void RuntimeEntitySelect::_clear_selection(bool in_send_msg) {
	selected_ci_nodes.clear();
	if (draw_canvas.is_valid()) {
		RS::get_singleton()->canvas_item_clear(srect_ci);
	}

#ifndef SPATIAL_DISABLED
	selected_3d_nodes.clear();
#endif // SPATIAL_DISABLED

	if (has_selection && in_send_msg) {
		EngineDebugger::get_singleton()->send_message("remote_nothing_selected", Array());
	}

	has_selection = false;
}

void RuntimeEntitySelect::_queue_selection_update() {
	if (!has_selection || !selection_visible) {
		return;
	}
	// A suspended game has no next frame to wait for.
	if (Stage::get_singleton()->is_suspended()) {
		_update_selection();
	} else {
		selection_update_queued = true;
	}
}

void RuntimeEntitySelect::_set_selection_visible(bool in_visible) {
	selection_visible = in_visible;
	if (!has_selection) {
		return;
	}

	if (in_visible) {
		_queue_selection_update();
	} else {
		_update_selection();
	}
}

void RuntimeEntitySelect::_update_selection_drag(const Point2 &in_end_pos) {
	RS::get_singleton()->canvas_item_clear(sel_drag_ci);
	if (selection_drag_state != SELECTION_DRAG_MOVE) {
		return;
	}

	selection_drag_area.size = in_end_pos - selection_drag_area.position;
	_set_selection_area(selection_drag_area.abs());
}

void RuntimeEntitySelect::_set_selection_area(const Rect2 &in_area) {
	RenderingSystem *rs = RS::get_singleton();
	rs->canvas_item_clear(sel_drag_ci);
	if (!in_area.has_area()) {
		return;
	}

	rs->canvas_item_add_rect(sel_drag_ci, in_area, selection_area_fill);
	const SelectionGeometry::Quad quad = SelectionGeometry::rect_quad(in_area);
	for (int i = 0; i < 4; i++) {
		rs->canvas_item_add_line(sel_drag_ci, quad.corners[i], quad.corners[(i + 1) % 4], selection_area_outline, 1);
	}
}

void RuntimeEntitySelect::_open_selection_list(const Array &in_selection, const Point2 &in_pos_arg, bool in_append) {
	selection_list_appending = in_append;

	selection_list = heap_new(PopupMenu);
	selection_list->set_theme(ThemeDB::get_singleton()->get_default_theme());
	selection_list->set_auto_translate_mode(Entity::AUTO_TRANSLATE_MODE_DISABLED);
	selection_list->set_force_native(true);
	selection_list->connect("index_pressed", member_callable(this, &RuntimeEntitySelect::_items_popup_index_pressed).bind(selection_list));
	selection_list->connect("popup_hide", member_callable(this, &RuntimeEntitySelect::_close_selection_list));

	Window *root = Stage::get_singleton()->get_root();
	root->add_child(selection_list);

	for (const Variant &entry : in_selection) {
		Entity *node = Object::cast_to<Entity>(entry);
		selection_list->add_item((String)node->get_name() + _runtime_select_list_suffix(node, root));
		selection_list->set_item_metadata(-1, node);
	}

	_popup_selection_list(root, in_pos_arg);
}

void RuntimeEntitySelect::_popup_selection_list(const Window *in_root, const Point2 &in_pos_arg) {
	selection_list->set_position(selection_list->is_embedded() ? in_pos_arg : (Input::get_singleton()->get_mouse_position() + in_root->get_position()));
	selection_list->reset_size();
	selection_list->popup();

	selection_list->set_content_scale_factor(1);
	selection_list->set_min_size(selection_list->get_contents_minimum_size());
	selection_list->reset_size();

	// Releasing the button that opened the list would hide it. Moving it one
	// pixel once it is up keeps it open.
	selection_list->call_deferred(CACHED_NAME("set_position"), selection_list->get_position() + Point2(1, 0));
}

void RuntimeEntitySelect::_close_selection_list() {
	selection_list->queue_destroy();
	selection_list = nullptr;
}

void RuntimeEntitySelect::_items_popup_index_pressed(int in_index, PopupMenu *in_popup) {
	Object *picked = in_popup->get_item_metadata(in_index).get_validated_object();
	if (picked) {
		_send_ids({ Object::cast_to<Entity>(picked) }, selection_list_appending, true);
	}
}

Variant RuntimeEntitySelect::_find_ci_start_callback() const {
	return Object::cast_to<Entity>(Stage::get_singleton()->get_root());
}

bool RuntimeEntitySelect::_point_selected_ci_callback(const Variant &in_node_arg, bool in_append) {
	Entity *node = Object::cast_to<Entity>(in_node_arg);
	if (in_append || !selected_ci_nodes.has(node->get_instance_id())) {
		_send_ids({ node }, in_append, true);
	}
	return selected_ci_nodes.has(node->get_instance_id());
}

// Fills the nodes a drag may move. Returns whether some are locked or hidden.
bool RuntimeEntitySelect::_get_selection_ci_callback(Array out_selection) {
	bool has_locked_items = false;
	for (const KeyValue<ObjectID, Dictionary> &kv : selected_ci_nodes) {
		CanvasItem *ci = ObjectRegistry::get_instance<CanvasItem>(kv.key);
		if (!ci) {
			continue;
		}

		if (!ci->is_visible_in_stage() || CanvasItemManipulator::is_node_locked(ci)) {
			has_locked_items = true;
		} else if (!selected_ci_nodes.has(ci->get_parent()->get_instance_id())) {
			// A selected parent already moves its children.
			out_selection.append(ci);
		}
	}
	return has_locked_items;
}

Point2 RuntimeEntitySelect::_local_mouse_pos_callback() const {
	return _to_game_position(Stage::get_singleton()->get_root()->get_mouse_position());
}

void RuntimeEntitySelect::_box_selected_ci(const Array &in_selection) {
	Vector<Entity *> nodes;
	for (const Variant &node : in_selection) {
		nodes.append(Object::cast_to<Entity>(node));
	}
	_send_ids(nodes, true);
}

#ifdef TOOLS_ENABLED
void RuntimeEntitySelect::_save_canvas_state_requested(const Array &in_selection, bool in_save_bones) {
	for (const Variant &entry : in_selection) {
		const CanvasItem *ci = Object::cast_to<CanvasItem>(entry);
		const ObjectID id = ci->get_instance_id();
		CONTINUE_IF(!selected_ci_nodes.has(id));
		selected_ci_nodes[id] = ci->_edit_get_state();
	}
}

void RuntimeEntitySelect::_restore_canvas_state_requested(const Array &in_selection, bool in_restore_bones) {
	for (const Variant &entry : in_selection) {
		CanvasItem *ci = Object::cast_to<CanvasItem>(entry);
		const ObjectID id = ci->get_instance_id();
		CONTINUE_IF(!selected_ci_nodes.has(id));
		ci->_edit_set_state(selected_ci_nodes[id]);
	}
}

// Sends the states a drag changed, so the editor can undo them.
void RuntimeEntitySelect::_commit_canvas_state_requested(const Array &in_selection, const String &in_message, bool in_commit_bones) {
	Dictionary changes;
	for (const Variant &entry : in_selection) {
		const CanvasItem *ci = Object::cast_to<CanvasItem>(entry);
		if (!ci) {
			continue;
		}

		const ObjectID id = ci->get_instance_id();
		const Dictionary before = selected_ci_nodes[id];
		const Dictionary after = ci->_edit_get_state();
		if (before.hash() != after.hash()) {
			Dictionary states;
			states["undo"] = before;
			states["redo"] = after;
			changes[id] = states;
		}
	}

	if (!changes.is_empty()) {
		EngineDebugger::get_singleton()->send_message("remote_undo_redo_action", { in_message, changes });
	}
}
#endif // TOOLS_ENABLED

#endif // DEBUG_ENABLED
