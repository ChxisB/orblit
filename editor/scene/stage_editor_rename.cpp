/**************************************************************************/
/*  stage_editor_rename.cpp                                               */

#include "core/config/project_settings.h"
#include "core/io/resource_loader.h"
#include "editor/editor_undo_redo_manager.h"
#include "editor/scene/stage_editor.h"
#include "scene/resources/prefab.h"
#include "scene/stage/stage.h"

namespace {

// The dialog may still be open with an earlier complaint, and that one stays readable.
void _stage_add_complaint(AcceptDialog *in_dialog, const String &in_text) {
	if (in_dialog->is_visible()) {
		in_dialog->set_text(in_dialog->get_text() + "\n\n" + in_text);
		return;
	}
	in_dialog->set_text(in_text);
	in_dialog->popup_centered();
}

// A batch rename can hit the same trouble many times, so an open dialog lists each kind once.
void _stage_complain_once(AcceptDialog *in_dialog, const String &in_text, const char *in_kind, const char *in_other_kind) {
	if (!in_dialog->is_visible()) {
		in_dialog->set_meta(in_other_kind, false);
	} else if (in_dialog->get_meta(in_kind, false)) {
		return;
	}
	in_dialog->set_meta(in_kind, true);
	_stage_add_complaint(in_dialog, in_text);
}

} // namespace

void StageEditor::rename_node(Entity *in_node_arg, const String &in_name_arg, TreeItem *in_item) {
	// A batch rename passes the item, because paths change under it and _find() would miss.
	TreeItem *item = in_item ? in_item : _find(tree->get_root(), _get_node_path(in_node_arg));
	RETURN_IF_NULL(item);

	// A leading "%" asks for a unique name. It is not part of the name.
	const bool has_token = !in_name_arg.is_empty() && in_name_arg[0] == '%';
	const String typed = has_token ? in_name_arg.substr(1) : in_name_arg;
	bool make_unique = has_token && !in_node_arg->is_unique_name_in_owner();
	if (make_unique && get_stage()->get_edited_scene_root() == in_node_arg) {
		_stage_add_complaint(error, TTR("Root nodes cannot be accessed as unique names in their own scene. Instantiate in another scene and set as unique name there."));
		make_unique = false;
	}

	const String valid = typed.validate_node_name();
	if (valid != typed) {
		const String text = TTR("Invalid node name, the following characters are not allowed:") + "\n" + String::get_invalid_node_name_characters();
		_stage_complain_once(error, text, "invalid_character", "same_unique_name");
	}

	const String new_name = in_node_arg->get_parent()->prevalidate_child_name(in_node_arg, _resolve_new_name(in_node_arg, valid));
	_apply_new_name(in_node_arg, item, new_name, make_unique);
}

// Never answers with an empty name.
String StageEditor::_resolve_new_name(Entity *in_node_arg, const String &in_name_arg) const {
	// Stray spaces would make the entity hard to reach with get_entity().
	String name = in_name_arg.strip_edges();
	if (name.is_empty() && in_node_arg->get_owner() != nullptr && in_node_arg->is_instance()) {
		// The root of an instance goes back to the name that its scene gives it.
		const Ref<Prefab> source = ResourceLoader::load(in_node_arg->get_scene_file_path());
		if (source.is_valid() && source->get_state()->get_entity_count() > 0) {
			name = source->get_state()->get_entity_name(0);
		}
	}
	if (!name.is_empty()) {
		return name;
	}

	const String type = in_node_arg->get_class();
	if (GET_PROJECT_SETTING("editor/naming/node_name_casing").operator int() != NAME_CASING_PASCAL_CASE) {
		return Entity::adjust_name_casing(type);
	}
	return type;
}

void StageEditor::_apply_new_name(Entity *in_node_arg, TreeItem *in_item, const String &in_name_arg, bool in_make_unique) {
	if (in_name_arg == in_node_arg->get_name()) {
		in_item->set_text(0, in_name_arg);
		if (!in_make_unique) {
			return;
		}
	}

	bool make_unique = in_make_unique;
	// An unchanged unique name is gone by now, so it cannot clash with itself.
	if ((make_unique || in_node_arg->is_unique_name_in_owner()) && get_stage()->get_edited_scene_root()->get_entity_or_null("%" + in_name_arg)) {
		make_unique = false;
		_reject_taken_unique_name(in_node_arg, in_item, in_name_arg);
		if (in_node_arg->is_unique_name_in_owner()) {
			return;
		}
	}

	if (in_name_arg != in_node_arg->get_name()) {
		_commit_rename(in_node_arg, in_item, in_name_arg, make_unique);
	} else if (make_unique) {
		// Its own action, so the history does not list a rename that changed no name.
		_make_name_unique(in_node_arg);
	}
}

void StageEditor::_reject_taken_unique_name(Entity *in_node_arg, TreeItem *in_item, const String &in_name_arg) {
	_stage_complain_once(error, vformat(TTR("A node with the unique name %s already exists in this scene."), in_name_arg), "same_unique_name", "invalid_character");
	in_item->set_text(0, in_node_arg->get_name());
}

void StageEditor::_make_name_unique(Entity *in_node_arg) {
	if (!is_scene_tree_dock) {
		in_node_arg->set_unique_name_in_owner(true);
		return;
	}

	EditorUndoRedoManager *undo_redo = EditorUndoRedoManager::get_singleton();
	undo_redo->create_action(TTR("Enable Scene Unique Name(s)"));
	undo_redo->add_undo_method(in_node_arg, "set_unique_name_in_owner", false);
	undo_redo->add_do_method(in_node_arg, "set_unique_name_in_owner", true);
	undo_redo->commit_action();
}

// Only the dock records a rename for undo.
void StageEditor::_commit_rename(Entity *in_node_arg, TreeItem *in_item, const String &in_name_arg, bool in_make_unique) {
	if (!is_scene_tree_dock) {
		in_node_arg->set_name(in_name_arg);
		if (in_make_unique) {
			in_node_arg->set_unique_name_in_owner(true);
		}
		in_item->set_metadata(0, _get_node_path(in_node_arg));
		emit_signal(CACHED_NAME("entity_renamed"));
		return;
	}

	EditorUndoRedoManager *undo_redo = EditorUndoRedoManager::get_singleton();
	undo_redo->create_action(TTR("Rename Node"), UndoRedo::MERGE_DISABLE, in_node_arg);
	if (in_make_unique) {
		undo_redo->add_undo_method(in_node_arg, "set_unique_name_in_owner", false);
	}

	// Listeners add their own steps to the open action, ahead of the new name.
	emit_signal(CACHED_NAME("node_prerename"), in_node_arg, in_name_arg);

	undo_redo->add_undo_method(in_node_arg, "set_name", in_node_arg->get_name());
	undo_redo->add_undo_method(in_item, "set_metadata", 0, _get_node_path(in_node_arg));
	undo_redo->add_undo_method(in_item, "set_text", 0, in_node_arg->get_name());

	undo_redo->add_do_method(in_node_arg, "set_name", in_name_arg);
	undo_redo->add_do_method(in_item, "set_metadata", 0, _get_node_path(in_node_arg));
	undo_redo->add_do_method(in_item, "set_text", 0, in_name_arg);

	if (in_make_unique) {
		undo_redo->add_do_method(in_node_arg, "set_unique_name_in_owner", true);
	}
	undo_redo->commit_action();
}

void StageEditor::_edited() {
	TreeItem *which = tree->get_next_selected(nullptr);
	RETURN_IF_NULL(which);
	TreeItem *edited = tree->get_edited();
	RETURN_IF_NULL(edited);

	if (is_scene_tree_dock && tree->get_next_selected(which)) {
		_rename_selected(which, edited);
		return;
	}

	Entity *n = _get_node(which->get_metadata(0));
	RETURN_IF_NULL(n);
	rename_node(n, which->get_text(0));
}

// Every selected entity takes the typed name, and the whole batch undoes in one step.
void StageEditor::_rename_selected(TreeItem *in_first, TreeItem *in_edited) {
	List<Entity *> nodes_to_rename;
	for (TreeItem *item = in_first; item; item = tree->get_next_selected(item)) {
		Entity *n = _get_node(item->get_metadata(0));
		RETURN_IF_NULL(n);
		nodes_to_rename.push_back(n);
	}
	RETURN_IF(nodes_to_rename.is_empty());

	EditorUndoRedoManager *undo_redo = EditorUndoRedoManager::get_singleton();
	undo_redo->create_action(TTR("Rename Nodes"), UndoRedo::MERGE_DISABLE, nodes_to_rename.front()->get(), true);

	TreeItem *item = in_first;
	const String new_name = in_edited->get_text(0);
	for (Entity *n : nodes_to_rename) {
		rename_node(n, new_name, item);
		item = tree->get_next_selected(item);
	}

	undo_redo->commit_action();
}
