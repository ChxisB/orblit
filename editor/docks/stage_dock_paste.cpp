/**************************************************************************/
/*  stage_dock_paste.cpp                                                  */

#include "editor/docks/stage_dock.h"
#include "editor/docks/stage_dock_clipboard_rules.h"
#include "editor/editor_node.h"
#include "editor/editor_undo_redo_manager.h"
#include "scene/stage/missing_node.h"

// Where a paste puts its entities.
struct StageDock::PasteTarget {
	Entity *parent = nullptr;
	// Set when the paste goes next to an entity instead of into it.
	Entity *sibling = nullptr;
	// New entities that the scene root owns use this as their owner.
	Entity *owner = nullptr;
	bool refused = false;
};

void StageDock::_clear_clipboard() {
	for (Entity *entry : node_clipboard) {
		heap_delete(entry);
	}
	node_clipboard.clear();
	node_clipboard_edited_scene_owned.clear();
	clipboard_resource_remap.clear();
}

List<Entity *> StageDock::get_node_clipboard() const {
	return List<Entity *>(node_clipboard);
}

StageDock::PasteTarget StageDock::_find_paste_target(bool in_as_sibling) const {
	PasteTarget target;
	target.parent = edited_scene;

	const List<Entity *> selection = editor_selection->get_top_selected_node_list();
	if (!selection.is_empty()) {
		target.parent = selection.back()->get();
	}

	if (in_as_sibling) {
		// The scene root has no siblings.
		if (target.parent == edited_scene) {
			target.refused = true;
			return target;
		}
		target.sibling = target.parent;
		target.parent = target.parent->get_parent();
	}

	target.owner = target.parent ? target.parent->get_owner() : nullptr;
	if (!target.owner) {
		target.owner = target.parent;
	}
	return target;
}

void StageDock::_begin_paste_action(const PasteTarget &in_target, bool in_as_sibling) {
	EditorUndoRedoManager *history = EditorUndoRedoManager::get_singleton();
	if (!in_target.parent) {
		history->create_action(TTR("Paste Node(s) as Root"), UndoRedo::MERGE_DISABLE, edited_scene);
	} else {
		const String name = in_target.sibling ? in_target.sibling->get_name() : in_target.parent->get_name();
		history->create_action(vformat(in_as_sibling ? TTR("Paste Node(s) as Sibling of %s") : TTR("Paste Node(s) as Child of %s"), name), UndoRedo::MERGE_DISABLE, edited_scene);
	}
	history->add_do_method(editor_selection, "clear");
}

StageDock::LocalResourceRemap &StageDock::_prepare_clipboard_remap() {
	const String target_scene = edited_scene ? edited_scene->get_scene_file_path() : String();
	LocalResourceRemap &remaps = clipboard_resource_remap[target_scene];

	// Pasting into another scene copies the built-in resources once, keyed by no entity.
	if (target_scene != clipboard_source_scene && !remaps.has(nullptr)) {
		StageClipboardRules::ResourceRemap remap;
		for (Entity *entry : node_clipboard) {
			StageClipboardRules::remap_changed_resources(entry, remap);
		}
		remaps[nullptr] = remap;
	}
	return remaps;
}

List<Entity *> StageDock::_clipboard_owned_copies(const HashMap<const Entity *, Entity *> &in_copies, const Entity *in_top) const {
	// Copying gives these entities no owner. The list in `node_clipboard_edited_scene_owned` says which ones the scene root owned.
	List<Entity *> owned;
	for (const KeyValue<const Entity *, Entity *> &pair : in_copies) {
		if (pair.value != in_top && pair.key->get_owner() == nullptr && node_clipboard_edited_scene_owned.has(const_cast<Entity *>(pair.key))) {
			owned.push_back(pair.value);
		}
	}
	return owned;
}

Entity *StageDock::_queue_paste_of(Entity *in_source, PasteTarget &io_target, LocalResourceRemap &io_remaps) {
	HashMap<const Entity *, Entity *> copies;
	Entity *dup = in_source->duplicate_from_editor(copies, edited_scene, io_remaps);
	if (!dup) {
		return nullptr;
	}

	EditorUndoRedoManager *history = EditorUndoRedoManager::get_singleton();
	if (!io_target.parent) {
		io_target.parent = dup;
		io_target.owner = dup;
		dup->set_scene_file_path(String()); // A pasted root must not point back at its source scene.
		history->add_do_method(EditorNode::get_singleton(), "set_edited_scene", dup);
	} else {
		history->add_do_method(io_target.parent, "add_child", dup, true);
		if (io_target.sibling) {
			history->add_do_method(io_target.parent, "move_child", dup, io_target.sibling->get_index() + 1);
		}
	}

	for (Entity *copy : _clipboard_owned_copies(copies, dup)) {
		history->add_do_method(copy, "set_owner", io_target.owner);
	}
	if (dup != io_target.owner) {
		history->add_do_method(dup, "set_owner", edited_scene);
	}
	history->add_do_method(editor_selection, "add_entity", dup);

	if (dup == io_target.parent) {
		history->add_undo_method(EditorNode::get_singleton(), "set_edited_scene", (Object *)nullptr);
	} else {
		history->add_undo_method(io_target.parent, "remove_child", dup);
	}
	history->add_do_reference(dup);

	if (node_clipboard.size() == 1) {
		history->add_do_method(EditorNode::get_singleton(), "push_item", dup);
	}
	return dup;
}

List<Entity *> StageDock::paste_nodes(bool in_paste_as_sibling) {
	List<Entity *> pasted;
	if (node_clipboard.is_empty()) {
		return pasted;
	}

	if (StageClipboardRules::would_nest_scene(edited_scene, node_clipboard)) {
		current_option = -1;
		_notify(TTR("Can't paste root node into the same scene."));
		return pasted;
	}

	PasteTarget target = _find_paste_target(in_paste_as_sibling);
	if (target.refused) {
		return pasted;
	}

	_begin_paste_action(target, in_paste_as_sibling);
	LocalResourceRemap &remaps = _prepare_clipboard_remap();
	for (Entity *source : node_clipboard) {
		Entity *dup = _queue_paste_of(source, target, remaps);
		CONTINUE_IF(!dup);
		pasted.push_back(dup);
	}
	EditorUndoRedoManager::get_singleton()->commit_action();

	for (KeyValue<Entity *, StageClipboardRules::ResourceRemap> &scoped : remaps) {
		for (KeyValue<Ref<Resource>, Ref<Resource>> &pair : scoped.value) {
			if (pair.value->is_local_to_scene()) {
				pair.value->setup_local_to_scene();
			}
		}
	}
	return pasted;
}

void StageDock::_detach_children_for_replacement(Entity *in_selected, Dictionary &out_owners, LocalVector<Entity *> &out_children) {
	EditorUndoRedoManager *history = EditorUndoRedoManager::get_singleton();
	const int count = in_selected->get_child_count();
	for (int i = 0; i < count; i++) {
		Entity *child = in_selected->get_child(0);
		_make_owners_map(child, out_owners);
		out_children.push_back(child);

		history->add_do_method(in_selected, "remove_child", child);
		in_selected->remove_child(child);
	}
}

void StageDock::_queue_replacement_paste(Entity *in_clipboard_node, Entity *in_selected) {
	HashMap<const Entity *, Entity *> copies;
	Entity *fresh = in_clipboard_node->duplicate_from_editor(copies);
	if (!fresh) {
		return;
	}

	EditorUndoRedoManager *history = EditorUndoRedoManager::get_singleton();
	history->add_do_reference(fresh);
	history->add_undo_reference(in_selected);

	const String old_scene_path = in_selected->get_scene_file_path();
	const String new_scene_path = in_clipboard_node->get_scene_file_path();
	const bool touches_scene_path = !old_scene_path.is_empty() || !new_scene_path.is_empty();

	LocalVector<Entity *> old_children;
	Dictionary owners_map;
	_detach_children_for_replacement(in_selected, owners_map, old_children);

	const bool is_missing_entity = Object::cast_to<MissingNode>(in_selected) != nullptr;
	StageClipboardRules::carry_transform(in_selected, fresh);

	for (Entity *child : fresh->iterate_children()) {
		history->add_do_reference(child);
		history->add_do_method(fresh, "add_child", child);
		history->add_undo_method(fresh, "remove_child", child);
	}

	// The new entity may bring children of its own, so the steps cannot all be do methods.
	_replace_node(in_selected, fresh, is_missing_entity);
	history->add_do_method(this, "replace_node", in_selected, fresh, false);
	if (touches_scene_path) {
		fresh->set_scene_file_path(new_scene_path);
		history->add_do_method(fresh, "set_scene_file_path", new_scene_path);
	}

	for (Entity *copy : _clipboard_owned_copies(copies, fresh)) {
		copy->set_owner(edited_scene);
		history->add_do_method(copy, "set_owner", edited_scene);
	}

	history->add_undo_method(this, "replace_node", fresh, in_selected, false);
	if (touches_scene_path) {
		history->add_undo_method(in_selected, "set_scene_file_path", old_scene_path);
	}
	for (Entity *child : old_children) {
		history->add_undo_method(in_selected, "add_child", child);
		history->add_undo_method(this, "_apply_owners_map", child, owners_map);
		history->add_undo_reference(child);
	}
}

void StageDock::paste_node_as_replacement() {
	const List<Entity *> selection = editor_selection->get_top_selected_node_list();
	Entity *clipboard_node = node_clipboard.front()->get();

	EditorUndoRedoManager *history = EditorUndoRedoManager::get_singleton();
	history->create_action(TTR("Paste Node(s) as Replacement"), UndoRedo::MERGE_DISABLE, edited_scene);
	for (Entity *selected : selection) {
		_queue_replacement_paste(clipboard_node, selected);
	}
	history->commit_action(false);

	// The children of the pasted entity only show up after the tree drops its cache.
	scene_tree->clear_cache();
	scene_tree->update_tree();
}
