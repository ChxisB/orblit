/**************************************************************************/
/*  stage_dock_create.cpp                                                 */

#include "stage_dock.h"

#include "core/config/project_settings.h"
#include "core/object/callable_mp.h"
#include "editor/animation/animation_player_editor_plugin.h"
#include "editor/debugger/editor_debugger_node.h"
#include "editor/docks/groups_dock.h"
#include "editor/docks/inspector_dock.h"
#include "editor/docks/signals_dock.h"
#include "editor/docks/stage_dock_selection_rules.h"
#include "editor/editor_node.h"
#include "editor/editor_undo_redo_manager.h"
#include "editor/inspector/multi_entity_edit.h"
#include "editor/scene/canvas_item_editor_plugin.h"
#include "editor/settings/editor_settings.h"
#include "scene/planar/entity_planar.h"
#include "scene/property_utils.h"

namespace {

// Gives a freshly made control a usable size, so that it does not show up as a sliver.
void create_make_comfortable(Control *in_control) {
	Size2 size = in_control->get_minimum_size();
	if (size.width < 4) {
		size.width = 40;
	}
	if (size.height < 4) {
		size.height = 40;
	}
	if (in_control->is_layout_rtl()) {
		in_control->set_position(in_control->get_position() - Vector2(size.x, 0));
	}
	in_control->set_size(size);
}

// Sums the global positions of the entities of one kind. Returns false when there are none.
template <typename Kind, typename Point>
bool create_average_position(const Vector<Entity *> &in_entities, Point &r_average) {
	Point sum;
	uint32_t count = 0;
	for (const Entity *entity : in_entities) {
		if (const Kind *typed = Object::cast_to<Kind>(entity)) {
			sum += typed->get_global_position();
			count++;
		}
	}
	if (count == 0) {
		return false;
	}
	r_average = sum / real_t(count);
	return true;
}

// Records adding a child to a parent of the edited scene, with the owner and the undo.
void create_record_add(EditorUndoRedoManager *in_history, Entity *in_parent, Entity *in_child, Entity *in_scene) {
	in_history->add_do_method(in_parent, "add_child", in_child, true);
	in_history->add_do_method(in_child, "set_owner", in_scene);
	in_history->add_do_reference(in_child);
	in_history->add_undo_method(in_parent, "remove_child", in_child);
}

} //namespace

Entity *StageDock::_do_create(Entity *in_parent) {
	Entity *child = create_dialog->instantiate_selected<Entity>();
	RETURN_VALUE_IF_NULL(child, nullptr);

	String chosen_name = child->get_name();
	if (chosen_name.is_empty()) {
		chosen_name = child->get_class();
	}
	if (GET_PROJECT_SETTING("editor/naming/node_name_casing").operator int() != NAME_CASING_PASCAL_CASE) {
		chosen_name = adjust_name_casing(chosen_name);
	}
	chosen_name = in_parent->prevalidate_child_name(child, chosen_name);
	child->set_name(chosen_name);

	EditorUndoRedoManager *history = EditorUndoRedoManager::get_singleton();
	history->create_action_for_history(TTR("Create Node"), editor_data->get_current_edited_scene_history_id());

	if (edited_scene) {
		create_record_add(history, in_parent, child, edited_scene);

		EditorDebuggerNode *debugger = EditorDebuggerNode::get_singleton();
		history->add_do_method(debugger, "live_debug_create_node", edited_scene->get_path_to(in_parent), child->get_class(), chosen_name);
		history->add_undo_method(debugger, "live_debug_remove_node", EntityPath(String(edited_scene->get_path_to(in_parent)).path_join(chosen_name)));
	} else {
		history->add_do_method(EditorNode::get_singleton(), "set_edited_scene", child);
		history->add_do_method(scene_tree, "update_tree");
		history->add_do_reference(child);
		history->add_undo_method(EditorNode::get_singleton(), "set_edited_scene", (Object *)nullptr);
	}

	history->add_do_method(this, "_post_do_create", child);
	history->commit_action();
	return child;
}

Entity *StageDock::_do_create_multi(Ref<MultiEntityEdit> in_parent) {
	Entity *last_created = nullptr;
	Ref<MultiEntityEdit> created = heap_new(MultiEntityEdit);
	EditorUndoRedoManager *history = EditorUndoRedoManager::get_singleton();
	history->create_action_for_history(TTR("Create Node(s)"), editor_data->get_current_edited_scene_history_id());

	for (int i = 0; i < in_parent->get_entity_count(); i++) {
		Entity *parent = edited_scene->get_entity(in_parent->get_entity(i));
		Variant instance = create_dialog->instantiate_selected();
		Entity *child = Object::cast_to<Entity>(instance);
		RETURN_VALUE_IF_NULL(child, nullptr);

		String chosen_name = parent->validate_child_name(child);
		if (GET_PROJECT_SETTING("editor/naming/node_name_casing").operator int() != NAME_CASING_PASCAL_CASE) {
			chosen_name = adjust_name_casing(chosen_name);
		}
		child->set_name(chosen_name);

		// The entities are made right away, so that the next step can find them by path.
		if (!edited_scene) {
			EditorNode::get_singleton()->set_edited_scene(child);
			scene_tree->update_tree();

			history->add_do_method(EditorNode::get_singleton(), "set_edited_scene", child);
			history->add_do_method(scene_tree, "update_tree");
			history->add_do_reference(child);
			history->add_undo_method(EditorNode::get_singleton(), "set_edited_scene", (Object *)nullptr);
		} else {
			parent->add_child(child, true);
			child->set_owner(edited_scene);
			create_record_add(history, parent, child, edited_scene);

			EditorDebuggerNode *debugger = EditorDebuggerNode::get_singleton();
			debugger->live_debug_create_node(edited_scene->get_path_to(parent), child->get_class(), chosen_name);

			history->add_do_method(debugger, "live_debug_create_node", edited_scene->get_path_to(parent), child->get_class(), chosen_name);
			history->add_undo_method(debugger, "live_debug_remove_node", EntityPath(String(edited_scene->get_path_to(parent)).path_join(chosen_name)));
		}
		created->add_node(edited_scene->get_path_to(child));
		last_created = child;
	}
	_post_do_create_multi(created);

	history->add_do_method(this, "_post_do_create_multi", created);
	history->commit_action(false);
	return last_created;
}

void StageDock::_post_do_create(Entity *in_child) {
	editor_selection->clear();
	editor_selection->add_entity(in_child);
	_push_item(in_child);

	if (Control *control = Object::cast_to<Control>(in_child)) {
		create_make_comfortable(control);
	}
}

void StageDock::_post_do_create_multi(Ref<MultiEntityEdit> in_child) {
	editor_selection->clear();
	for (int i = 0; i < in_child->get_entity_count(); i++) {
		Entity *child = edited_scene->get_entity(in_child->get_entity(i));
		editor_selection->add_entity(child);

		if (Control *control = Object::cast_to<Control>(child)) {
			create_make_comfortable(control);
		}
	}
	_push_item(in_child.ptr());

	emit_signal(CACHED_NAME("node_created"), in_child);
}

void StageDock::_create_new_nodes() {
	if (!edited_scene) {
		// Without a root in the edited scene the new entity becomes the root.
		Entity *parent = scene_root;
		RETURN_IF_NULL(parent);
		_do_create(parent);
		return;
	}

	const HashMap<ObjectID, Object *> &chosen = editor_selection->get_selection();
	if (chosen.size() <= 1) {
		Entity *parent = chosen.is_empty() ? edited_scene : ObjectRegistry::get_instance<Entity>(chosen.begin()->key);
		_do_create(parent);
		return;
	}

	Ref<MultiEntityEdit> parents = heap_new(MultiEntityEdit);
	for (const KeyValue<ObjectID, Object *> &entry : chosen) {
		if (Entity *member = ObjectRegistry::get_instance<Entity>(entry.key)) {
			parents->add_node(edited_scene->get_path_to(member));
		}
	}
	_do_create_multi(parents);
}

void StageDock::_create_change_type() {
	const List<Entity *> everything = editor_selection->get_full_selected_node_list();
	if (everything.is_empty()) {
		return;
	}

	EditorUndoRedoManager *history = EditorUndoRedoManager::get_singleton();
	history->create_action(TTR("Change type of node(s)"), UndoRedo::MERGE_DISABLE, everything.front()->get());

	for (Entity *old_entity : everything) {
		RETURN_IF_NULL(old_entity);

		Entity *replacement = create_dialog->instantiate_selected<Entity>();
		RETURN_IF_NULL(replacement);
		replace_node(old_entity, replacement);
	}
	history->commit_action(false);
}

void StageDock::_center_new_parent(Entity *in_parent, const Vector<Entity *> &in_children) {
	// Only the children of the same kind as the new parent count towards its position.
	if (Entity3D *spatial = Object::cast_to<Entity3D>(in_parent)) {
		Vector3 average;
		if (create_average_position<Entity3D>(in_children, average)) {
			spatial->set_global_position(average);
		}
	}
	if (Entity2D *planar = Object::cast_to<Entity2D>(in_parent)) {
		Vector2 average;
		if (create_average_position<Entity2D>(in_children, average)) {
			planar->set_global_position(average);
		}
	}
}

void StageDock::_create_reparent_to_new() {
	const List<Entity *> selection = editor_selection->get_top_selected_node_list();
	RETURN_IF(selection.is_empty());
	for (Entity *member : selection) {
		RETURN_IF_NULL(member);
	}

	const StageSelectionRules::TopLevel top_level = StageSelectionRules::find_top_level(selection, scene_root);
	Entity *top_node = top_level.top;
	const bool only_one_top_node = top_level.single_parent;

	Entity *parent = only_one_top_node ? top_node->get_parent() : top_node->get_parent()->get_parent();
	const int original_position = only_one_top_node ? top_node->get_index(false) : -1;

	EditorUndoRedoManager *history = EditorUndoRedoManager::get_singleton();
	history->create_action_for_history(TTR("Reparent to New Node"), editor_data->get_current_edited_scene_history_id());

	Entity *last_created = _do_create(parent);

	Vector<Entity *> children;
	for (Entity *member : selection) {
		children.push_back(member);
	}
	if (GET_EDITOR_SETTING("docks/scene_tree/center_node_on_reparent").operator bool()) {
		_center_new_parent(last_created, children);
	}

	_do_reparent(last_created, -1, children, true);

	if (only_one_top_node) {
		history->add_do_method(parent, "move_child", last_created, original_position);
	}
	history->commit_action();
}

void StageDock::_create() {
	if (current_option == TOOL_NEW) {
		_create_new_nodes();
	} else if (current_option == TOOL_CHANGE_TYPE) {
		_create_change_type();
	} else if (current_option == TOOL_REPARENT_TO_NEW_NODE) {
		_create_reparent_to_new();
	}

	scene_tree->get_scene_tree()->grab_focus(true);
}

void StageDock::_queue_scene_removal(EditorUndoRedoManager *in_history) {
	in_history->add_do_method(EditorNode::get_singleton(), "set_edited_scene", (Object *)nullptr);
	in_history->add_undo_method(EditorNode::get_singleton(), "set_edited_scene", edited_scene);
	in_history->add_undo_method(edited_scene, "set_owner", edited_scene->get_owner());
	in_history->add_undo_method(scene_tree, "update_tree");
	in_history->add_undo_reference(edited_scene);
}

void StageDock::_queue_node_removal(EditorUndoRedoManager *in_history, List<Entity *> &io_selection, bool in_cut) {
	const auto is_removable = [](const Entity *in_entity) {
		return in_entity->is_inside_stage() && in_entity->get_parent();
	};

	for (Entity *entity : io_selection) {
		if (!is_removable(entity)) {
			continue;
		}

		Entity *parent = entity->get_parent();
		List<Entity *> owned;
		entity->get_owned_by(entity->get_owner(), &owned);
		Array owners;
		for (Entity *entry : owned) {
			owners.push_back(entry);
		}

		in_history->add_do_method(parent, "remove_child", entity);
		in_history->add_undo_method(parent, "add_child", entity, true);
		in_history->add_undo_method(parent, "move_child", entity, entity->get_index(false));
		AnimationTrackEditor *track_editor = AnimationPlayerEditor::get_singleton()->get_track_editor();
		if (track_editor->get_root() == entity) {
			in_history->add_undo_method(track_editor, "set_root", entity);
		}
		in_history->add_undo_method(this, "_set_owners", edited_scene, owners);
		in_history->add_undo_reference(entity);

		EditorDebuggerNode *debugger = EditorDebuggerNode::get_singleton();
		in_history->add_do_method(debugger, "live_debug_remove_and_keep_node", edited_scene->get_path_to(entity), entity->get_instance_id());
		in_history->add_undo_method(debugger, "live_debug_restore_node", entity->get_instance_id(), edited_scene->get_path_to(parent), entity->get_index(false));
	}

	if (!delete_tracks_checkbox->is_pressed() && !in_cut) {
		return;
	}

	io_selection.sort_custom<Entity::Comparator>(); // Sort nodes to keep positions.
	HashMap<Entity *, EntityPath> renames;
	for (Entity *entity : io_selection) {
		if (is_removable(entity)) {
			fill_path_renames(entity, nullptr, &renames);
		}
	}

	// This must be done after node deletion, otherwise properties that rely
	// on paths will be set before the nodes are added when undoing the action.
	perform_node_renames(nullptr, &renames);
}

void StageDock::_delete_confirm(bool in_cut) {
	List<Entity *> selection = editor_selection->get_top_selected_node_list();
	if (selection.is_empty()) {
		return;
	}

	const bool entire_scene = selection.find(edited_scene) != nullptr;
	if (!entire_scene) {
		for (const Entity *E : selection) {
			// `move_child` + `get_index` doesn't really work for internal nodes.
			RETURN_IF_MSG(E->is_internal(), "Trying to remove internal node, this is not supported.");
		}
	}

	EditorNode::get_singleton()->hide_unused_editors(this);

	EditorUndoRedoManager *history = EditorUndoRedoManager::get_singleton();
	history->create_action(in_cut ? TTR("Cut Node(s)") : TTR("Remove Node(s)"), UndoRedo::MERGE_DISABLE, selection.front()->get());
	if (entire_scene) {
		_queue_scene_removal(history);
	} else {
		_queue_node_removal(history, selection, in_cut);
	}
	history->commit_action();

	_push_item(nullptr);

	// The 2D viewport still draws the deleted entities until it redraws.
	if (CanvasItemEditor *canvas_editor = CanvasItemEditor::get_singleton()) {
		canvas_editor->get_viewport_control()->queue_redraw();
	}

	// Keeps the selection history from offering deleted nodes.
	EditorNode::get_singleton()->get_editor_selection_history()->cleanup_history();
	InspectorDock *inspector_dock = InspectorDock::get_singleton();
	inspector_dock->call("_prepare_history");
	inspector_dock->update(nullptr);
	SignalsDock::get_singleton()->set_object(nullptr);
	GroupsDock::get_singleton()->set_selection(Vector<Entity *>());
}

void StageDock::_update_script_button() {
	bool can_extend_script = false;
	bool can_create_script = false;
	bool can_detach_script = false;

	if (profile_allow_script_editing) {
		const Array chosen = editor_selection->get_selected_entities();
		for (int i = 0; i < chosen.size(); i++) {
			Entity *entity = Object::cast_to<Entity>(chosen[i]);
			const Ref<Script> own_script = entity->get_script();
			Ref<Script> type_script;
			if (entity->has_meta(SCENE_NAME(_custom_type_script))) {
				type_script = PropertyUtils::get_custom_type_script(entity);
			}

			if (chosen.size() == 1) {
				can_extend_script = own_script.is_valid() && type_script.is_valid() && own_script == type_script;
				can_create_script = own_script.is_null();
			}

			// A script that is not the one of the custom type can be detached.
			if (own_script.is_valid() && (type_script.is_null() || own_script != type_script)) {
				can_detach_script = true;
				break;
			}
		}
	}

	update_script_button_queued = false;
	button_extend_script->set_visible(can_extend_script);
	button_detach_script->set_visible(can_detach_script);
	button_create_script->set_visible(can_create_script);
}

void StageDock::_queue_update_script_button() {
	if (!update_script_button_queued) {
		update_script_button_queued = true;
		member_callable(this, &StageDock::_update_script_button).call_deferred();
	}
}

void StageDock::_cancel_highlight() {
	if (highlighted_item.is_null()) {
		return;
	}
	highlighted_item = ObjectID();
	set_internal_frame_enabled(false);
	scene_tree->get_scene_tree()->queue_redraw();
}

void StageDock::_selection_changed() {
	const HashMap<ObjectID, Object *> &chosen = editor_selection->get_selection();
	if (chosen.size() > 1) {
		// More than one entity turns multi edit on by itself.
		_tool_selected(TOOL_MULTI_EDIT);
	} else if (chosen.size() == 1) {
		if (Entity *only = ObjectRegistry::get_instance<Entity>(chosen.begin()->key)) {
			_handle_select(only);
		}
	} else {
		_push_item(nullptr);
	}

	// Stop watching the scripts of the entities that were selected before.
	clear_previous_node_selection();

	// Watch the scripts of the entities that are selected now.
	node_previous_selection.reserve(chosen.size());
	for (const KeyValue<ObjectID, Object *> &entry : chosen) {
		if (Entity *tracked = ObjectRegistry::get_instance<Entity>(entry.key)) {
			node_previous_selection.push_back(entry.key);
			tracked->connect(CoreStringName(script_changed), member_callable(this, &StageDock::_queue_update_script_button));
		}
	}
	_queue_update_script_button();
}
