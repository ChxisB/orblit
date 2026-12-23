/**************************************************************************/
/*  stage_dock_tools.cpp                                                  */

#include "core/config/project_settings.h"
#include "core/io/resource_loader.h"
#include "core/io/resource_saver.h"
#include "core/object/callable_mp.h"
#include "core/object/class_registry.h"
#include "editor/debugger/editor_debugger_node.h"
#include "editor/docks/filesystem_dock.h"
#include "editor/docks/groups_dock.h"
#include "editor/docks/inspector_dock.h"
#include "editor/docks/signals_dock.h"
#include "editor/docks/stage_dock.h"
#include "editor/editor_node.h"
#include "editor/editor_undo_redo_manager.h"
#include "editor/inspector/editor_context_menu_plugin.h"
#include "editor/inspector/multi_entity_edit.h"
#include "editor/scene/rename_dialog.h"
#include "editor/scene/reparent_dialog.h"
#include "editor/script/script_editor_plugin.h"
#include "editor/settings/editor_settings.h"
#include "editor/themes/editor_scale.h"
#include "editor/widgets/editor_file_dialog.h"
#include "editor/widgets/editor_quick_open_dialog.h"
#include "scene/planar/entity_planar.h"
#include "scene/resources/prefab.h"
#include "scene/stage/stage.h"
#include "systems/display/display_system.h"

namespace {

// Walks up the owner chain and lists every node that the chain owns below `in_node`.
List<Entity *> stage_collect_owned(Entity *in_node) {
	List<Entity *> owned;
	for (Entity *owner = in_node; owner; owner = owner->get_owner()) {
		List<Entity *> current;
		in_node->get_owned_by(owner, &current);
		for (Entity *entry : current) {
			owned.push_back(entry);
		}
	}
	return owned;
}

// A script class name wins over the engine class, so the help page matches what the user wrote.
String stage_help_class_name(const Entity *in_entity) {
	for (Ref<Script> script = in_entity->get_script(); script.is_valid(); script = script->get_base_script()) {
		const String global_name = script->get_global_name();
		if (!global_name.is_empty()) {
			return global_name;
		}
	}
	return in_entity->get_class();
}

} //namespace

void StageDock::_notify(const String &in_text) {
	accept->set_text(in_text);
	accept->popup_centered();
}

Entity *StageDock::_first_selected() const {
	const List<Entity *> picked = editor_selection->get_top_selected_node_list();
	const List<Entity *>::Element *first = picked.front();
	return first ? first->get() : nullptr;
}

void StageDock::_tool_selected(int in_tool, bool in_confirm_override) {
	current_option = in_tool;

	switch (in_tool) {
		case TOOL_BATCH_RENAME:
			_tool_batch_rename();
			break;
		case TOOL_RENAME:
			_tool_rename();
			break;
		case TOOL_REPARENT_TO_NEW_NODE:
			if (_validate_no_foreign_selected(editor_selection->get_top_selected_node_list())) {
				_tool_new_node();
			}
			break;
		case TOOL_NEW:
			_tool_new_node();
			break;
		case TOOL_INSTANTIATE:
			_tool_instantiate();
			break;
		case TOOL_EXPAND_COLLAPSE:
			_tool_expand_collapse();
			break;
		case TOOL_CUT:
		case TOOL_COPY:
			_tool_copy(in_tool == TOOL_CUT);
			break;
		case TOOL_PASTE:
			paste_nodes(false);
			break;
		case TOOL_PASTE_AS_SIBLING:
			paste_nodes(true);
			break;
		case TOOL_PASTE_AS_REPLACEMENT:
			_tool_paste_as_replacement();
			break;
		case TOOL_CHANGE_TYPE:
			_tool_change_type();
			break;
		case TOOL_EXTEND_SCRIPT:
			attach_script_to_selected(true);
			break;
		case TOOL_ATTACH_SCRIPT:
			attach_script_to_selected(false);
			break;
		case TOOL_DETACH_SCRIPT:
			_tool_detach_script();
			break;
		case TOOL_MOVE_UP:
		case TOOL_MOVE_DOWN:
			_tool_move(in_tool == TOOL_MOVE_DOWN);
			break;
		case TOOL_DUPLICATE:
			_tool_duplicate();
			break;
		case TOOL_REPARENT:
			_tool_reparent();
			break;
		case TOOL_MAKE_ROOT:
			_tool_make_root();
			break;
		case TOOL_MULTI_EDIT:
			_tool_multi_edit();
			break;
		case TOOL_ERASE:
			_tool_erase(in_confirm_override);
			break;
		case TOOL_NEW_SCENE_FROM:
			_tool_new_scene_from();
			break;
		case TOOL_COPY_ENTITY_PATH:
		case TOOL_SHOW_IN_FILE_SYSTEM:
		case TOOL_OPEN_DOCUMENTATION:
			_tool_inspect_selection(in_tool);
			break;
		case TOOL_AUTO_EXPAND:
		case TOOL_CENTER_PARENT:
		case TOOL_HIDE_FILTERED_OUT_PARENTS:
		case TOOL_ACCESSIBILITY_WARNINGS:
			_tool_toggle_option(in_tool);
			break;
		case TOOL_SCENE_EDITABLE_CHILDREN:
			_tool_editable_children();
			break;
		case TOOL_SCENE_USE_PLACEHOLDER:
			_tool_use_placeholder();
			break;
		case TOOL_SCENE_MAKE_LOCAL:
			_tool_make_local();
			break;
		case TOOL_SCENE_OPEN:
		case TOOL_SCENE_OPEN_INHERITED:
		case TOOL_SCENE_CLEAR_INHERITANCE:
		case TOOL_SCENE_CLEAR_INHERITANCE_CONFIRM:
			_tool_scene_inheritance(in_tool);
			break;
		case TOOL_TOGGLE_SCENE_UNIQUE_NAME:
			_tool_toggle_unique_name();
			break;
		case TOOL_CREATE_2D_SCENE:
		case TOOL_CREATE_3D_SCENE:
		case TOOL_CREATE_USER_INTERFACE:
		case TOOL_CREATE_FAVORITE:
			_tool_create_root(in_tool);
			break;
		default:
			_tool_extra(in_tool);
	}
}

void StageDock::_tool_batch_rename() {
	if (!profile_allow_editing || editor_selection->get_selection().size() <= 1) {
		return;
	}
	if (_validate_no_foreign_selected(editor_selection->get_full_selected_node_list())) {
		rename_dialog->popup_centered();
	}
}

void StageDock::_tool_rename() {
	if (!profile_allow_editing) {
		return;
	}
	Tree *tree = scene_tree->get_scene_tree();
	if (!tree->is_anything_selected() || !_validate_no_foreign_selected(editor_selection->get_full_selected_node_list())) {
		return;
	}
	tree->grab_focus(!tree->has_focus(true));
	tree->edit_selected();
}

void StageDock::_tool_new_node() {
	if (!profile_allow_editing) {
		return;
	}

	// Prefer a type that the current scene root inherits from.
	const Entity *current_root = EditorNode::get_singleton()->get_edited_scene();
	if (current_root) {
		for (const char *type : { "Control", "Entity2D", "Entity3D" }) {
			if (current_root->is_class(type)) {
				create_dialog->set_preferred_search_result_type(type);
				break;
			}
		}
	}

	create_dialog->popup_create(true);
}

void StageDock::_tool_instantiate() {
	if (!profile_allow_editing) {
		return;
	}
	if (!edited_scene) {
		EditorNode::get_singleton()->new_inherited_scene();
		return;
	}
	EditorNode::get_singleton()->get_quick_open_dialog()->popup_dialog({ "Prefab" }, member_callable(this, &StageDock::_quick_open));
}

void StageDock::_tool_expand_collapse() {
	Tree *tree = scene_tree->get_scene_tree();
	TreeItem *start = tree->get_selected();
	if (!start) {
		start = tree->get_root();
	}
	if (!start) {
		return;
	}

	start->set_collapsed_recursive(!start->is_any_collapsed());
	tree->ensure_cursor_is_visible();
}

void StageDock::_tool_copy(bool in_cut) {
	List<Entity *> picked = editor_selection->get_top_selected_node_list();
	if (!edited_scene || (in_cut && !_validate_no_foreign_selected(picked)) || picked.is_empty()) {
		return;
	}

	const bool clipboard_was_empty = node_clipboard.is_empty();
	if (!clipboard_was_empty) {
		_clear_clipboard();
	}
	clipboard_source_scene = EditorNode::get_singleton()->get_edited_scene()->get_scene_file_path();

	picked.sort_custom<Entity::Comparator>();
	for (Entity *source : picked) {
		HashMap<const Entity *, Entity *> duplimap;
		Entity *dup = source->duplicate_from_editor(duplimap);
		CONTINUE_IF(!dup);

		// A null owner marks a copy that may need an owner when it is pasted.
		// The set node_clipboard_edited_scene_owned remembers which copies those are.
		for (Entity *owned : stage_collect_owned(source)) {
			if (owned == source || !duplimap.has(owned)) {
				continue;
			}
			Entity *owned_copy = duplimap[owned];
			owned_copy->set_owner(nullptr);
			node_clipboard_edited_scene_owned.insert(owned_copy);
		}
		node_clipboard.push_back(dup);
	}

	if (in_cut) {
		_delete_confirm(true);
	}
	if (clipboard_was_empty) {
		_update_create_root_dialog();
	}
}

void StageDock::_tool_paste_as_replacement() {
	if (!profile_allow_editing || node_clipboard.is_empty()) {
		return;
	}

	const List<Entity *> targets = editor_selection->get_top_selected_node_list();
	if (!_validate_no_foreign_selected(targets)) {
		return;
	}
	if (targets.find(edited_scene)) {
		EditorNode::get_singleton()->show_warning(TTR("This operation can't be done on the tree root."));
		return;
	}
	paste_node_as_replacement();
}

void StageDock::_tool_change_type() {
	if (!profile_allow_editing) {
		return;
	}

	const List<Entity *> everything = editor_selection->get_full_selected_node_list();
	if (!_validate_no_foreign_selected(everything) || !_validate_no_instance_selected(everything)) {
		return;
	}

	Entity *subject = scene_tree->get_selected();
	const List<Entity *> tops = editor_selection->get_top_selected_node_list();
	if (!subject && !tops.is_empty()) {
		subject = tops.front()->get();
	}
	if (subject) {
		create_dialog->popup_create(false, true, subject->get_class(), subject->get_name());
	}
}

void StageDock::_tool_detach_script() {
	if (!profile_allow_script_editing) {
		return;
	}

	const Array chosen = editor_selection->get_selected_entities();
	if (chosen.is_empty()) {
		return;
	}

	EditorUndoRedoManager *history = EditorUndoRedoManager::get_singleton();
	history->create_action(TTR("Detach Script"), UndoRedo::MERGE_DISABLE, EditorNode::get_singleton()->get_edited_scene());
	for (int i = 0; i < chosen.size(); i++) {
		Entity *target = Object::cast_to<Entity>(chosen[i]);
		const Ref<Script> attached = target->get_script();
		const Ref<Script> replacement = EditorNode::get_singleton()->get_object_custom_type_base(target);
		if (attached == replacement) {
			continue;
		}
		history->add_do_method(target, "set_script", replacement);
		history->add_undo_method(target, "set_script", attached);

		// Detaching drops the script properties, so undo has to restore their values.
		List<PropertyInfo> properties;
		target->get_property_list(&properties);
		for (const PropertyInfo &info : properties) {
			if (info.usage & (PROPERTY_USAGE_STORAGE | PROPERTY_USAGE_EDITOR)) {
				history->add_undo_property(target, info.name, target->get(info.name));
			}
		}
	}

	history->add_do_method(this, "_queue_update_script_button");
	history->add_undo_method(this, "_queue_update_script_button");
	history->commit_action();
}

bool StageDock::_is_at_move_limit(const Entity *in_entity, bool in_down) const {
	return in_down ? in_entity->get_index() == in_entity->get_parent()->get_child_count(false) - 1 : in_entity->get_index() == 0;
}

void StageDock::_tool_move(bool in_down) {
	if (!profile_allow_editing || !scene_tree->get_selected()) {
		return;
	}
	if (scene_tree->get_selected() == edited_scene) {
		current_option = -1;
		_notify(TTR("This operation can't be done on the tree root."));
		return;
	}

	List<Entity *> moving = editor_selection->get_full_selected_node_list();
	if (!_validate_no_foreign_selected(moving)) {
		return;
	}

	moving.sort_custom<Entity::Comparator>(); // Sort by index.
	if (in_down) {
		moving.reverse();
	}

	for (const Entity *E : moving) {
		// `move_child` + `get_index` doesn't really work for internal nodes.
		RETURN_IF_MSG(E->is_internal(), "Trying to move internal node, this is not supported.");
		if (_is_at_move_limit(E, in_down)) {
			return;
		}
	}

	EditorUndoRedoManager *history = EditorUndoRedoManager::get_singleton();
	if (moving.size() == 1) {
		history->create_action(TTR("Move Node in Parent"));
	}
	if (moving.size() > 1) {
		history->create_action(TTR("Move Nodes in Parent"));
	}

	const int step = in_down ? 1 : -1;
	for (auto *head = moving.front(), *tail = moving.back(); head && tail; head = head->next(), tail = tail->prev()) {
		Entity *top_node = head->get();
		Entity *bottom_node = tail->get();
		RETURN_IF_NULL(top_node->get_parent());
		RETURN_IF_NULL(bottom_node->get_parent());

		history->add_do_method(top_node->get_parent(), "move_child", top_node, top_node->get_index(false) + step);
		history->add_undo_method(bottom_node->get_parent(), "move_child", bottom_node, bottom_node->get_index(false));
	}
	history->commit_action();

	TreeItem *moved_item = scene_tree->get_node_item(moving.front()->get());
	member_callable(scene_tree->get_scene_tree(), &Tree::scroll_to_item).call_deferred(moved_item, false);
}

void StageDock::_tool_reparent() {
	if (!profile_allow_editing || !scene_tree->get_selected()) {
		return;
	}
	if (editor_selection->is_selected(edited_scene)) {
		current_option = -1;
		_notify(TTR("This operation can't be done on the tree root."));
		return;
	}

	const List<Entity *> tops = editor_selection->get_top_selected_node_list();
	if (!_validate_no_foreign_selected(tops)) {
		return;
	}

	HashSet<Entity *> moving;
	for (Entity *entity : tops) {
		moving.insert(entity);
	}
	reparent_dialog->set_current(moving);
	reparent_dialog->popup_centered_clamped(Size2(350, 700) * EDSCALE);
}

String StageDock::_make_root_problem(Entity *in_node, Entity *in_root) const {
	if (in_root->get_scene_inherited_state().is_valid()) {
		return TTR("Can't reparent nodes in inherited scenes, order of nodes can't change.");
	}
	if (in_node->get_owner() != in_root) {
		return TTR("Node must belong to the edited scene to become root.");
	}
	if (in_node->is_instance()) {
		return TTR("Instantiated scenes can't become root");
	}
	return String();
}

void StageDock::_tool_make_root() {
	if (!profile_allow_editing) {
		return;
	}

	const List<Entity *> selection = editor_selection->get_top_selected_node_list();
	RETURN_IF(selection.size() != 1);

	Entity *node = selection.front()->get();
	Entity *root = get_stage()->get_edited_scene_root();
	if (node == root) {
		return;
	}

	// `move_child` + `get_index` doesn't really work for internal nodes.
	RETURN_IF_MSG(node->is_internal(), "Trying to set internal node as scene root, this is not supported.");

	const String problem = _make_root_problem(node, root);
	if (!problem.is_empty()) {
		_notify(problem);
		return;
	}

	EditorUndoRedoManager *history = EditorUndoRedoManager::get_singleton();
	history->create_action(TTR("Make node as Root"));
	history->add_do_method(node->get_parent(), "remove_child", node);
	history->add_do_method(EditorNode::get_singleton(), "set_edited_scene", node);
	history->add_do_method(node, "add_child", root, true);
	history->add_do_method(node, "set_scene_file_path", root->get_scene_file_path());
	history->add_do_method(root, "set_scene_file_path", String());
	history->add_do_method(node, "set_owner", (Object *)nullptr);
	history->add_do_method(root, "set_owner", node);
	history->add_do_method(node, "set_unique_name_in_owner", false);
	_node_replace_owner(root, root, node, MODE_DO);

	history->add_undo_method(root, "set_scene_file_path", root->get_scene_file_path());
	history->add_undo_method(node, "set_scene_file_path", String());
	history->add_undo_method(node, "remove_child", root);
	history->add_undo_method(EditorNode::get_singleton(), "set_edited_scene", root);
	history->add_undo_method(node->get_parent(), "add_child", node, true);
	history->add_undo_method(node->get_parent(), "move_child", node, node->get_index(false));
	history->add_undo_method(root, "set_owner", (Object *)nullptr);
	history->add_undo_method(node, "set_owner", root);
	history->add_undo_method(node, "set_unique_name_in_owner", node->is_unique_name_in_owner());
	_node_replace_owner(root, root, root, MODE_UNDO);

	history->add_do_method(scene_tree, "update_tree");
	history->add_undo_method(scene_tree, "update_tree");
	history->commit_action();
}

void StageDock::_tool_multi_edit() {
	Entity *root = EditorNode::get_singleton()->get_edited_scene();
	if (!profile_allow_editing || !root) {
		return;
	}

	Ref<MultiEntityEdit> combined = heap_new(MultiEntityEdit);
	for (const KeyValue<ObjectID, Object *> &entry : editor_selection->get_selection()) {
		const Entity *member = ObjectRegistry::get_instance<Entity>(entry.key);
		if (member) {
			combined->add_node(root->get_path_to(member));
		}
	}
	_push_item(combined.ptr());
}

String StageDock::_describe_deletion(const List<Entity *> &in_picked, bool in_confirm_override, bool in_has_tracks) {
	String message;
	if (in_picked.size() > 1) {
		bool any_children = false;
		for (const Entity *entry : in_picked) {
			if (entry->get_child_count() > 0) {
				any_children = true;
				break;
			}
		}
		return vformat(any_children ? TTR("Delete %d nodes and any children?") : TTR("Delete %d nodes?"), in_picked.size());
	}

	if (!in_confirm_override) {
		const Entity *entity = in_picked.front()->get();
		if (entity == editor_data->get_edited_scene_root()) {
			message = vformat(TTR("Delete the root node \"%s\"?"), entity->get_name());
		} else if (!entity->is_instance() && entity->get_child_count() > 0) {
			// Display this message only for non-instantiated scenes.
			message = vformat(TTR("Delete node \"%s\" and its children?"), entity->get_name());
		} else {
			message = vformat(TTR("Delete node \"%s\"?"), entity->get_name());
		}
	}

	if (!in_has_tracks) {
		delete_tracks_checkbox->hide();
		return message;
	}
	if (!message.is_empty()) {
		message += "\n";
	}
	message += TTR("Some nodes are referenced by animation tracks.");
	delete_tracks_checkbox->show();
	return message;
}

void StageDock::_tool_erase(bool in_confirm_override) {
	if (!profile_allow_editing) {
		return;
	}

	List<Entity *> picked = editor_selection->get_top_selected_node_list();
	if (picked.is_empty() || !_validate_no_foreign_selected(picked)) {
		return;
	}

	const bool ask_about_tracks = GET_EDITOR_SETTING("docks/scene_tree/ask_before_deleting_related_animation_tracks").operator bool();
	const bool has_tracks = ask_about_tracks && _has_tracks_to_delete(edited_scene, picked);
	if (in_confirm_override && !has_tracks) {
		_delete_confirm();
		return;
	}

	delete_dialog_label->set_text(_describe_deletion(picked, in_confirm_override, has_tracks));

	// A long node name could leave the dialog too wide, so shrink it before showing it.
	delete_dialog->reset_size();
	delete_dialog->popup_centered();
}

String StageDock::_save_branch_problem(const List<Entity *> &in_picked) const {
	Entity *scene = editor_data->get_edited_scene_root();
	if (!scene) {
		return TTR("Saving the branch as a scene requires having a scene open in the editor.");
	}
	if (in_picked.size() != 1) {
		return vformat(TTR("Saving the branch as a scene requires selecting only one node, but you have selected %d nodes."), in_picked.size());
	}

	const Entity *branch = in_picked.front()->get();
	if (branch == scene) {
		return TTR("Can't save the root node branch as an instantiated scene.\nTo create an editable copy of the current scene, duplicate it using the FileSystem dock context menu\nor create an inherited scene using Scene > New Inherited Scene... instead.");
	}
	if (branch != editor_data->get_edited_scene_root() && branch->is_instance()) {
		return TTR("Can't save the branch of an already instantiated scene.\nTo create a variation of a scene, you can make an inherited scene based on the instantiated scene using Scene > New Inherited Scene... instead.");
	}
	if (branch->get_owner() != scene) {
		return TTR("Can't save a branch which is a child of an already instantiated scene.\nTo save this branch into its own scene, open the original scene, right click on this branch, and select \"Save Branch as Scene\".");
	}
	if (scene->get_scene_inherited_state().is_valid() && scene->get_scene_inherited_state()->find_node_by_path(scene->get_path_to(branch)) >= 0) {
		return TTR("Can't save a branch which is part of an inherited scene.\nTo save this branch into its own scene, open the original scene, right click on this branch, and select \"Save Branch as Scene\".");
	}
	return String();
}

void StageDock::_tool_new_scene_from() {
	if (!profile_allow_editing) {
		return;
	}

	const List<Entity *> picked = editor_selection->get_top_selected_node_list();
	const String problem = _save_branch_problem(picked);
	if (!problem.is_empty()) {
		_notify(problem);
		return;
	}

	new_scene_from_dialog->set_file_mode(EditorFileDialog::FILE_MODE_SAVE_FILE);
	if (determine_path_automatically) {
		new_scene_from_dialog->set_current_dir(editor_data->get_edited_scene_root()->get_scene_file_path().get_base_dir());
	} else {
		determine_path_automatically = true;
	}

	List<String> extensions;
	Ref<Prefab> probe = heap_new(Prefab);
	ResourceSaver::get_recognized_extensions(probe, &extensions);
	new_scene_from_dialog->clear_filters();
	for (const String &extension : extensions) {
		new_scene_from_dialog->add_filter("*." + extension, extension.to_upper());
	}

	String suggested;
	if (extensions.size()) {
		suggested = EditorNode::adjust_scene_name_casing(String(picked.front()->get()->get_name())) + "." + extensions.front()->get().to_lower();
	}
	new_scene_from_dialog->set_current_path(suggested);
	new_scene_from_dialog->popup_file_dialog();
}

void StageDock::_tool_inspect_selection(int in_tool) {
	if (in_tool == TOOL_OPEN_DOCUMENTATION) {
		for (const Entity *entity : editor_selection->get_full_selected_node_list()) {
			ScriptEditor::get_singleton()->goto_help("class_name:" + stage_help_class_name(entity));
		}
		ScriptEditor::get_singleton()->focus_editor();
		return;
	}

	const Entity *first = _first_selected();
	if (!first) {
		return;
	}
	if (in_tool == TOOL_COPY_ENTITY_PATH) {
		const Entity *root = EditorNode::get_singleton()->get_edited_scene();
		DisplaySystem::get_singleton()->clipboard_set(String(root->get_path().rel_path_to(first->get_path())));
	} else {
		FileSystemDock::get_singleton()->navigate_to_path(first->get_scene_file_path());
	}
}

void StageDock::_tool_toggle_option(int in_tool) {
	switch (in_tool) {
		case TOOL_AUTO_EXPAND:
			scene_tree->set_auto_expand_selected(!GET_EDITOR_SETTING("docks/scene_tree/auto_expand_to_selected"), true);
			break;
		case TOOL_CENTER_PARENT:
			EditorSettings::get_singleton()->set("docks/scene_tree/center_node_on_reparent", !GET_EDITOR_SETTING("docks/scene_tree/center_node_on_reparent"));
			break;
		case TOOL_HIDE_FILTERED_OUT_PARENTS:
			scene_tree->set_hide_filtered_out_parents(!GET_EDITOR_SETTING("docks/scene_tree/hide_filtered_out_parents"), true);
			break;
		default:
			scene_tree->set_accessibility_warnings(!GET_EDITOR_SETTING("docks/scene_tree/accessibility_warnings"), true);
	}
}

void StageDock::_tool_editable_children() {
	if (!profile_allow_editing) {
		return;
	}

	List<Entity *> everything = editor_selection->get_full_selected_node_list();
	if (_is_editable_children(everything) != STATE_CHECKED) {
		_toggle_editable_children(everything);
		return;
	}
	editable_instance_remove_dialog->set_text(TTR("Disabling \"Editable Children\" will cause all properties of this subscene's descendant nodes to be reverted to their default."));
	editable_instance_remove_dialog->popup_centered();
}

void StageDock::_tool_use_placeholder() {
	if (!profile_allow_editing) {
		return;
	}

	List<Entity *> everything = editor_selection->get_full_selected_node_list();
	if (!_validate_no_foreign_selected(everything)) {
		return;
	}

	const bool children_editable = _is_editable_children(everything) != STATE_UNCHECKED;
	bool as_placeholder = _is_placeholder(everything) == STATE_CHECKED;
	// Editable children would lose their changes, so ask before turning the placeholder on.
	if (children_editable && !as_placeholder) {
		placeholder_editable_instance_remove_dialog->set_text(TTR("Enabling \"Load as Placeholder\" will disable \"Editable Children\" and cause all properties of the node to be reverted to their default."));
		placeholder_editable_instance_remove_dialog->popup_centered();
		return;
	}

	as_placeholder = !as_placeholder;
	for (Entity *entity : everything) {
		if (!entity) {
			continue;
		}
		if (as_placeholder) {
			EditorNode::get_singleton()->get_edited_scene()->set_editable_instance(entity, false);
		}
		entity->set_scene_instance_load_placeholder(as_placeholder);
	}
	scene_tree->update_tree();
}

void StageDock::_tool_make_local() {
	if (!profile_allow_editing) {
		return;
	}

	const List<Entity *> everything = editor_selection->get_full_selected_node_list();
	if (!_validate_no_foreign_selected(everything)) {
		return;
	}

	Entity *root = EditorNode::get_singleton()->get_edited_scene();
	EditorUndoRedoManager *history = EditorUndoRedoManager::get_singleton();
	history->create_action(TTR("Make Local"));
	for (Entity *node : everything) {
		if (!node || !root) {
			continue;
		}
		CONTINUE_IF(!node->is_instance());

		history->add_do_method(node, "set_scene_file_path", "");
		history->add_undo_method(node, "set_scene_file_path", node->get_scene_file_path());
		_node_replace_owner(node, node, root);
		_node_strip_signal_inheritance(node);
		SignalsDock::get_singleton()->set_object(node); // Refresh.
		GroupsDock::get_singleton()->set_selection(Vector<Entity *>{ node }); // Refresh.
	}
	history->add_do_method(scene_tree, "update_tree");
	history->add_undo_method(scene_tree, "update_tree");
	history->commit_action();
}

void StageDock::_tool_scene_inheritance(int in_tool) {
	if (in_tool == TOOL_SCENE_CLEAR_INHERITANCE) {
		if (profile_allow_editing) {
			clear_inherit_confirm->popup_centered();
		}
		return;
	}
	if (in_tool == TOOL_SCENE_CLEAR_INHERITANCE_CONFIRM && !profile_allow_editing) {
		return;
	}

	Entity *entity = _first_selected();
	if (!entity) {
		return;
	}

	if (in_tool == TOOL_SCENE_OPEN) {
		if (entity->is_instance()) {
			scene_tree->emit_signal(CACHED_NAME("open"), entity->get_scene_file_path());
		}
	} else if (in_tool == TOOL_SCENE_OPEN_INHERITED) {
		if (entity->get_scene_inherited_state().is_valid()) {
			scene_tree->emit_signal(CACHED_NAME("open"), entity->get_scene_inherited_state()->get_path());
		}
	} else {
		entity->set_scene_inherited_state(Ref<SceneState>());
		editor_data->reload_scene_from_memory(editor_data->get_edited_scene(), true);
		scene_tree->clear_cache();
		InspectorDock::get_inspector_singleton()->update_tree();
	}
}

void StageDock::_tool_toggle_unique_name() {
	// The check box in the menu follows the first selected node, so this follows it too.
	Entity *anchor = _first_selected();
	if (!anchor) {
		return;
	}
	if (anchor == EditorNode::get_singleton()->get_edited_scene()) {
		// The root must never get a unique name inside its own scene.
		editor_selection->remove_entity(anchor);
		if (!_first_selected()) {
			return;
		}
	}

	List<Entity *> everything = editor_selection->get_full_selected_node_list();
	Entity *scene_root_now = get_stage()->get_edited_scene_root();
	bool any_in_scene = false;
	for (const Entity *entity : everything) {
		if (entity->get_owner() == scene_root_now) {
			any_in_scene = true;
			break;
		}
	}
	if (!any_in_scene) {
		_notify(TTR("Can't toggle unique name for nodes in subscene!"));
		return;
	}

	if (_is_unique_name(everything) == STATE_CHECKED) {
		_disable_unique_names(everything);
	} else {
		_enable_unique_names(everything);
	}
}

void StageDock::_enable_unique_names(const List<Entity *> &in_nodes) {
	Entity *scene_root_now = get_stage()->get_edited_scene_root();
	Vector<Entity *> accepted;
	Vector<StringName> accepted_names;
	Vector<StringName> rejected_names;

	for (Entity *entity : in_nodes) {
		if (entity->is_unique_name_in_owner() || entity->get_owner() != scene_root_now) {
			continue;
		}
		const StringName name = entity->get_name();
		const bool taken = accepted_names.has(name) || scene_root_now->get_entity_or_null(UNIQUE_NODE_PREFIX + String(name)) != nullptr;
		if (taken) {
			rejected_names.push_back(name);
			continue;
		}
		accepted.push_back(entity);
		accepted_names.push_back(name);
	}

	if (!accepted.is_empty()) {
		EditorUndoRedoManager *history = EditorUndoRedoManager::get_singleton();
		history->create_action(TTR("Enable Scene Unique Name(s)"));
		for (Entity *entity : accepted) {
			history->add_do_method(entity, "set_unique_name_in_owner", true);
			history->add_undo_method(entity, "set_unique_name_in_owner", false);
		}
		history->commit_action();
	}

	if (!rejected_names.is_empty()) {
		String text = TTR("Unique names already used by another node in the scene:") + "\n";
		for (const StringName &name : rejected_names) {
			text += "\n" + String(name);
		}
		_notify(text);
	}
}

void StageDock::_disable_unique_names(const List<Entity *> &in_nodes) {
	Entity *scene_root_now = get_stage()->get_edited_scene_root();
	EditorUndoRedoManager *history = EditorUndoRedoManager::get_singleton();
	history->create_action(TTR("Disable Scene Unique Name(s)"));
	for (Entity *entity : in_nodes) {
		if (!entity->is_unique_name_in_owner() || entity->get_owner() != scene_root_now) {
			continue;
		}
		history->add_do_method(entity, "set_unique_name_in_owner", false);
		history->add_undo_method(entity, "set_unique_name_in_owner", true);
	}
	history->commit_action();
}

Entity *StageDock::_create_favorite_root() {
	Entity *created = nullptr;
	const String class_name = selected_favorite_root.get_slicec(' ', 0);
	if (!ScriptSystem::is_global_class(class_name)) {
		created = Object::cast_to<Entity>(ClassRegistry::instantiate(selected_favorite_root));
	} else {
		Ref<Script> script = ResourceLoader::load(ScriptSystem::get_global_class_path(class_name), "Script");
		if (script.is_valid()) {
			created = Object::cast_to<Entity>(ClassRegistry::instantiate(script->get_instance_base_type()));
		}
		if (created) {
			created->set_script(script);
			created->set_name(class_name);
		}
	}

	if (!created) {
		created = heap_new(Entity);
		PRINT_ERROR("Creating root from favorite '" + selected_favorite_root + "' failed. Creating 'Entity' instead.");
	}
	return created;
}

Entity *StageDock::_create_default_root(int in_tool) {
	switch (in_tool) {
		case TOOL_CREATE_2D_SCENE:
			return heap_new(Entity2D);
		case TOOL_CREATE_3D_SCENE:
			return heap_new(Entity3D);
		case TOOL_CREATE_USER_INTERFACE: {
			Control *surface = heap_new(Control);
			// Making the root control full rect by default is more useful for resizable UIs.
			surface->set_anchors_and_offsets_preset(PRESET_FULL_RECT);
			surface->set_grow_direction_preset(PRESET_FULL_RECT);
			return surface;
		}
	}
	return nullptr;
}

void StageDock::_tool_create_root(int in_tool) {
	Entity *new_node = in_tool == TOOL_CREATE_FAVORITE ? _create_favorite_root() : _create_default_root(in_tool);
	add_root_entity(new_node);

	if (GET_PROJECT_SETTING("editor/naming/node_name_casing").operator int() != NAME_CASING_PASCAL_CASE) {
		new_node->set_name(Entity::adjust_name_casing(new_node->get_name()));
	}

	EditorNode::get_singleton()->edit_entity(new_node);
	editor_selection->clear();
	editor_selection->add_entity(new_node);
	scene_tree->get_scene_tree()->grab_focus(true);
}

void StageDock::_tool_extra(int in_tool) {
	if (in_tool >= EditorContextMenuPlugin::BASE_ID) {
		EditorContextMenuPluginManager::get_singleton()->activate_custom_option(EditorContextMenuPlugin::CONTEXT_SLOT_SCENE_TREE, in_tool);
		return;
	}

	_filter_option_selected(in_tool);
	if (in_tool < EDIT_SUBRESOURCE_BASE) {
		return;
	}

	const int idx = in_tool - EDIT_SUBRESOURCE_BASE;
	RETURN_IF_BAD_INDEX(idx, subresources.size());

	Object *obj = ObjectRegistry::get_instance(subresources[idx]);
	RETURN_IF_NULL(obj);
	_push_item(obj);
}

void StageDock::_queue_duplicate(Entity *in_source, Entity *in_copy, const HashMap<const Entity *, Entity *> &in_copies, HashMap<const Entity *, Entity *> &in_insert_after) {
	EditorUndoRedoManager *history = EditorUndoRedoManager::get_singleton();
	Entity *parent = in_source->get_parent();
	// Owners are read before the copy is added, so the copies can get the same ones.
	const List<Entity *> owned = stage_collect_owned(in_source);

	in_copy->set_name(parent->validate_child_name(in_copy));
	history->add_do_method(in_insert_after[parent], "add_sibling", in_copy, true);
	for (Entity *original : owned) {
		if (in_copies.has(original)) {
			history->add_do_method(in_copies[original], "set_owner", edited_scene);
		}
	}
	history->add_do_method(editor_selection, "add_entity", in_copy);
	history->add_do_method(in_copy, "set_owner", edited_scene);
	history->add_undo_method(parent, "remove_child", in_copy);
	history->add_do_reference(in_copy);

	EditorDebuggerNode *debugger = EditorDebuggerNode::get_singleton();
	history->add_do_method(debugger, "live_debug_duplicate_node", edited_scene->get_path_to(in_source), in_copy->get_name());
	history->add_undo_method(debugger, "live_debug_remove_node", EntityPath(String(edited_scene->get_path_to(parent)).path_join(in_copy->get_name())));

	// The next copy under the same parent goes below this one.
	in_insert_after[parent] = in_copy;
}

void StageDock::_tool_duplicate() {
	if (!profile_allow_editing || !edited_scene) {
		return;
	}
	if (editor_selection->is_selected(edited_scene)) {
		current_option = -1;
		_notify(TTR("This operation can't be done on the tree root."));
		return;
	}

	List<Entity *> picked = editor_selection->get_top_selected_node_list();
	if (picked.is_empty()) {
		return;
	}

	EditorUndoRedoManager *history = EditorUndoRedoManager::get_singleton();
	history->create_action(TTR("Duplicate Node(s)"), UndoRedo::MERGE_DISABLE, picked.front()->get());
	history->add_do_method(editor_selection, "clear");
	picked.sort_custom<Entity::Comparator>();

	// Per parent, the last selected child in order is where the first copy goes.
	HashMap<const Entity *, Entity *> insert_after;
	for (auto *entry = picked.back(); entry; entry = entry->prev()) {
		if (!insert_after.has(entry->get()->get_parent())) {
			insert_after.insert(entry->get()->get_parent(), entry->get());
		}
	}

	auto &local_resources = clipboard_resource_remap[edited_scene->get_scene_file_path()];
	Entity *single_copy = nullptr;
	for (Entity *source : picked) {
		HashMap<const Entity *, Entity *> duplimap;
		Entity *dup = source->duplicate_from_editor(duplimap, edited_scene, local_resources);
		CONTINUE_IF(!dup);

		if (picked.size() == 1) {
			single_copy = dup;
		}
		_queue_duplicate(source, dup, duplimap, insert_after);
	}
	history->commit_action();

	for (KeyValue<Entity *, HashMap<Ref<Resource>, Ref<Resource>>> &scene_entry : local_resources) {
		for (KeyValue<Ref<Resource>, Ref<Resource>> &pair : scene_entry.value) {
			if (pair.value->is_local_to_scene()) {
				pair.value->setup_local_to_scene();
			}
		}
	}

	if (single_copy) {
		_push_item(single_copy);
	}
}
