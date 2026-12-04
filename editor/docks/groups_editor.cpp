/**************************************************************************/
/*  groups_editor.cpp                                                     */

#include "groups_editor.h"

#include "core/object/callable_mp.h"
#include "core/object/class_registry.h"
#include "editor/docks/stage_dock.h"
#include "editor/editor_node.h"
#include "editor/editor_string_names.h"
#include "editor/editor_undo_redo_manager.h"
#include "editor/settings/editor_settings.h"
#include "editor/settings/project_settings_editor.h"
#include "editor/themes/editor_scale.h"
#include "editor/widgets/editor_validation_panel.h"
#include "scene/resources/prefab.h"
#include "scene/stage/stage.h"
#include "scene/ui/box_container.h"
#include "scene/ui/check_button.h"
#include "scene/ui/grid_container.h"
#include "scene/ui/label.h"
#include "systems/display/display_system.h"

static bool can_edit(Entity *in_node_arg, const String &in_group_arg) {
	Entity *n = in_node_arg;
	bool can_edit = true;
	while (n) {
		Ref<SceneState> ss = (n == EditorNode::get_singleton()->get_edited_scene()) ? n->get_scene_inherited_state() : n->get_scene_instance_state();
		if (ss.is_valid()) {
			int path = ss->find_node_by_path(n->get_path_to(in_node_arg));
			if (path != -1) {
				if (ss->is_node_in_group(path, in_group_arg)) {
					can_edit = false;
					break;
				}
			}
		}
		n = n->get_owner();
	}
	return can_edit;
}

struct _GroupInfoComparator {
	bool operator()(const Entity::GroupInfo &in_a_arg, const Entity::GroupInfo &in_b_arg) const {
		return in_a_arg.name.string() < in_b_arg.name.string();
	}
};

void GroupsEditor::_add_scene_group(const String &in_name_arg) {
	scene_groups[in_name_arg] = true;
}

void GroupsEditor::_remove_scene_group(const String &in_name_arg) {
	scene_groups.erase(in_name_arg);
	ProjectSettingsEditor::get_singleton()->get_group_settings()->remove_node_references(scene_root_node, in_name_arg);
}

void GroupsEditor::_rename_scene_group(const String &in_old_name, const String &in_new_name) {
	scene_groups[in_new_name] = scene_groups[in_old_name];
	scene_groups.erase(in_old_name);
	ProjectSettingsEditor::get_singleton()->get_group_settings()->rename_node_references(scene_root_node, in_old_name, in_new_name);
}

void GroupsEditor::_set_group_checked(const String &in_name_arg, bool in_checked) {
	TreeItem *ti = tree->get_item_with_text(in_name_arg);
	if (!ti) {
		return;
	}

	ti->set_checked(0, in_checked);
}

void GroupsEditor::_add_to_group(const StringName &in_name_arg, bool in_persist, const Array &in_nodes) {
	for (const Variant &v : in_nodes) {
		Entity *node = Object::cast_to<Entity>(v.get_validated_object());
		if (node) {
			node->add_to_group(in_name_arg, in_persist);
		}
	}
}

void GroupsEditor::_remove_from_group(const StringName &in_name_arg, const Array &in_nodes) {
	for (const Variant &v : in_nodes) {
		Entity *node = Object::cast_to<Entity>(v.get_validated_object());
		if (node) {
			node->remove_from_group(in_name_arg);
		}
	}
}

void GroupsEditor::_get_group_mask(const StringName &in_name_arg, Array &out_nodes, bool in_invert) {
	for (Entity *in_node_arg : selection) {
		if (in_invert != in_node_arg->is_in_group(in_name_arg)) {
			out_nodes.push_back(in_node_arg);
		}
	}
}

bool GroupsEditor::_can_edit(const StringName &in_group_arg) {
	for (Entity *in_node_arg : selection) {
		if (!can_edit(in_node_arg, in_group_arg)) {
			return false;
		}
	}
	return true;
}

bool GroupsEditor::_has_group(const String &in_name_arg) {
	return global_groups.has(in_name_arg) || scene_groups.has(in_name_arg);
}

void GroupsEditor::_modify_group(Object *in_item, int in_column, int in_id_arg, MouseButton in_mouse_button) {
	if (in_mouse_button != MouseButton::LEFT) {
		return;
	}

	if (selection.is_empty()) {
		return;
	}

	TreeItem *ti = Object::cast_to<TreeItem>(in_item);
	if (!ti) {
		return;
	}

	if (in_id_arg == COPY_GROUP) {
		DisplaySystem::get_singleton()->clipboard_set(ti->get_text(in_column));
	}
}

void GroupsEditor::_load_scene_groups(Entity *in_node_arg) {
	List<Entity::GroupInfo> groups;
	in_node_arg->get_groups(&groups);

	for (const GroupInfo &gi : groups) {
		if (!gi.persistent) {
			continue;
		}

		if (global_groups.has(gi.name)) {
			continue;
		}

		bool is_editable = can_edit(in_node_arg, gi.name);
		if (scene_groups.has(gi.name)) {
			scene_groups[gi.name] = scene_groups[gi.name] && is_editable;
		} else {
			scene_groups[gi.name] = is_editable;
		}
	}

	for (int i = 0; i < in_node_arg->get_child_count(); i++) {
		_load_scene_groups(in_node_arg->get_child(i));
	}
}

void GroupsEditor::_update_groups() {
	if (!is_visible_in_stage()) {
		groups_dirty = true;
		return;
	}

	if (updating_groups) {
		return;
	}

	updating_groups = true;

	global_groups = ProjectSettings::get_singleton()->get_global_groups_list();

	_load_scene_groups(scene_root_node);

	for (HashMap<StringName, bool>::Iterator E = scene_groups.begin(); E;) {
		HashMap<StringName, bool>::Iterator next = E;
		++next;

		if (global_groups.has(E->key)) {
			scene_groups.erase(E->key);
		}
		E = next;
	}

	updating_groups = false;
}

void GroupsEditor::_update_tree() {
	if (!is_visible_in_stage()) {
		groups_dirty = true;
		return;
	}

	if (selection.is_empty()) {
		return;
	}

	if (updating_tree) {
		return;
	}

	updating_tree = true;

	tree->clear();

	List<Entity::GroupInfo> groups;
	for (Entity *in_node_arg : selection) {
		in_node_arg->get_groups(&groups);
	}
	groups.sort_custom<_GroupInfoComparator>();

	List<StringName> current_groups;
	for (const Entity::GroupInfo &gi : groups) {
		current_groups.push_back(gi.name);
	}

	TreeItem *root = tree->create_item();

	TreeItem *local_root = tree->create_item(root);
	local_root->set_text(0, TTR("Scene Groups"));
	local_root->set_icon(0, get_editor_theme_icon(CACHED_NAME("Prefab")));
	local_root->set_custom_bg_color(0, get_theme_color(CACHED_NAME("prop_subsection"), EditorStringName(Editor)));
	local_root->set_custom_stylebox(0, get_theme_stylebox(CACHED_NAME("prop_subsection_stylebox"), EditorStringName(Editor)));
	local_root->set_selectable(0, false);

	List<StringName> scene_keys;
	for (const KeyValue<StringName, bool> &E : scene_groups) {
		scene_keys.push_back(E.key);
	}
	scene_keys.sort_custom<NoCaseComparator>();

	for (const StringName &E : scene_keys) {
		if (!filter->get_text().is_subsequence_ofn(E)) {
			continue;
		}

		TreeItem *item = tree->create_item(local_root);
		item->set_cell_mode(0, TreeItem::CELL_MODE_CHECK);
		item->set_editable(0, _can_edit(E));
		item->set_checked(0, current_groups.find(E) != nullptr);
		item->set_text(0, E);
		item->set_meta("__local", true);
		item->set_meta("__name", E);
		item->set_meta("__description", "");
		if (!scene_groups[E]) {
			item->add_button(0, get_editor_theme_icon(CACHED_NAME("Lock")), -1, true, TTR("This group belongs to another scene and can't be edited."));
		}
		item->add_button(0, get_editor_theme_icon(CACHED_NAME("ActionCopy")), COPY_GROUP, false, TTR("Copy group name to clipboard."));
	}

	List<StringName> keys;
	for (const KeyValue<StringName, String> &E : global_groups) {
		keys.push_back(E.key);
	}
	keys.sort_custom<NoCaseComparator>();

	TreeItem *global_root = tree->create_item(root);
	global_root->set_text(0, TTR("Global Groups"));
	global_root->set_icon(0, get_editor_theme_icon(CACHED_NAME("Environment")));
	global_root->set_custom_bg_color(0, get_theme_color(CACHED_NAME("prop_subsection"), EditorStringName(Editor)));
	global_root->set_custom_stylebox(0, get_theme_stylebox(CACHED_NAME("prop_subsection_stylebox"), EditorStringName(Editor)));
	global_root->set_selectable(0, false);

	for (const StringName &E : keys) {
		if (!filter->get_text().is_subsequence_ofn(E)) {
			continue;
		}

		TreeItem *item = tree->create_item(global_root);
		item->set_cell_mode(0, TreeItem::CELL_MODE_CHECK);
		item->set_editable(0, _can_edit(E));
		item->set_checked(0, current_groups.find(E) != nullptr);
		item->set_text(0, E);
		item->set_meta("__local", false);
		item->set_meta("__name", E);
		item->set_meta("__description", global_groups[E]);
		if (!global_groups[E].is_empty()) {
			item->set_tooltip_text(0, vformat("%s\n\n%s", E, global_groups[E]));
		}
		item->add_button(0, get_editor_theme_icon(CACHED_NAME("ActionCopy")), COPY_GROUP, false, TTR("Copy group name to clipboard."));
	}

	updating_tree = false;
}

void GroupsEditor::_queue_update_groups_and_tree() {
	if (update_groups_and_tree_queued) {
		return;
	}
	update_groups_and_tree_queued = true;
	member_callable(this, &GroupsEditor::_update_groups_and_tree).call_deferred();
}

void GroupsEditor::_update_groups_and_tree() {
	update_groups_and_tree_queued = false;
	// The scene_root_node could be unset before we actually run this code because this is queued with call_deferred().
	// In that case NOTIFICATION_VISIBILITY_CHANGED will call this function again soon.
	if (!scene_root_node) {
		return;
	}
	_update_groups();
	_update_tree();
}

void GroupsEditor::_update_scene_groups(const ObjectID &in_id_arg) {
	HashMap<ObjectID, HashMap<StringName, bool>>::Iterator I = scene_groups_cache.find(in_id_arg);
	if (I) {
		scene_groups = I->value;
		scene_groups_cache.remove(I);
	} else {
		scene_groups = HashMap<StringName, bool>();
	}
}

void GroupsEditor::_cache_scene_groups(const ObjectID &in_id_arg) {
	const int edited_scene_count = EditorNode::get_editor_data().get_edited_scene_count();
	for (int i = 0; i < edited_scene_count; i++) {
		Entity *edited_scene_root = EditorNode::get_editor_data().get_edited_scene_root(i);
		if (edited_scene_root && in_id_arg == edited_scene_root->get_instance_id()) {
			scene_groups_cache[in_id_arg] = scene_groups_for_caching;
			break;
		}
	}
}

void GroupsEditor::set_selection(const Vector<Entity *> &in_nodes) {
	if (in_nodes.is_empty()) {
		holder->hide();
		select_a_node->show();
		selection.clear();
		return;
	}

	selection = in_nodes;

	holder->show();
	select_a_node->hide();

	if (scene_tree->get_edited_scene_root() != scene_root_node) {
		scene_root_node = scene_tree->get_edited_scene_root();
		_update_scene_groups(scene_root_node->get_instance_id());
		_update_groups();
	}

	_update_tree();
}

void GroupsEditor::_item_edited() {
	TreeItem *ti = tree->get_edited();
	if (!ti) {
		return;
	}

	String name = ti->get_text(0);

	EditorUndoRedoManager *undo_redo = EditorUndoRedoManager::get_singleton();
	if (ti->is_checked(0)) {
		undo_redo->create_action(TTR("Add to Group"));

		Array nodes;
		_get_group_mask(name, nodes, true);
		undo_redo->add_do_method(this, "_add_to_group", name, true, nodes);
		undo_redo->add_undo_method(this, "_remove_from_group", name, nodes);

		undo_redo->add_do_method(this, "_set_group_checked", name, true);
		undo_redo->add_undo_method(this, "_set_group_checked", name, false);

		// To force redraw of scene tree.
		undo_redo->add_do_method(StageDock::get_singleton()->get_tree_editor(), "update_tree");
		undo_redo->add_undo_method(StageDock::get_singleton()->get_tree_editor(), "update_tree");

		undo_redo->commit_action();

	} else {
		undo_redo->create_action(TTR("Remove from Group"));

		Array nodes;
		_get_group_mask(name, nodes, false);
		undo_redo->add_do_method(this, "_remove_from_group", name, nodes);
		undo_redo->add_undo_method(this, "_add_to_group", name, true, nodes);

		undo_redo->add_do_method(this, "_set_group_checked", name, false);
		undo_redo->add_undo_method(this, "_set_group_checked", name, true);

		// To force redraw of scene tree.
		undo_redo->add_do_method(StageDock::get_singleton()->get_tree_editor(), "update_tree");
		undo_redo->add_undo_method(StageDock::get_singleton()->get_tree_editor(), "update_tree");

		undo_redo->commit_action();
	}
}

void GroupsEditor::_notification(int in_what) {
	switch (in_what) {
		case NOTIFICATION_START: {
			get_stage()->connect("entity_added", member_callable(this, &GroupsEditor::_load_scene_groups));
			get_stage()->connect("entity_removed", member_callable(this, &GroupsEditor::_node_removed));
		} break;
		case NOTIFICATION_TRANSLATION_CHANGED: {
			if (is_ready()) {
				_update_tree();
			}
		} break;
		case NOTIFICATION_THEME_CHANGED: {
			filter->set_right_icon(get_editor_theme_icon("Search"));
			add->set_button_icon(get_editor_theme_icon("Add"));
			_update_tree();
		} break;
		case NOTIFICATION_VISIBILITY_CHANGED: {
			if (groups_dirty && is_visible_in_stage()) {
				groups_dirty = false;
				_update_groups_and_tree();
			}
		} break;
	}
}

void GroupsEditor::_menu_id_pressed(int in_id_arg) {
	TreeItem *ti = tree->get_selected();
	if (!ti) {
		return;
	}

	bool is_local = ti->get_meta("__local");
	String group_name = ti->get_meta("__name");

	switch (in_id_arg) {
		case DELETE_GROUP: {
			if (!is_local || scene_groups[group_name]) {
				_show_remove_group_dialog();
			}
		} break;
		case RENAME_GROUP: {
			if (!is_local || scene_groups[group_name]) {
				_show_rename_group_dialog();
			}
		} break;
		case CONVERT_GROUP: {
			String description = ti->get_meta("__description");
			String property_name = GLOBAL_GROUP_PREFIX + group_name;

			EditorUndoRedoManager *undo_redo = EditorUndoRedoManager::get_singleton();
			if (is_local) {
				undo_redo->create_action(TTR("Convert to Global Group"));

				undo_redo->add_do_property(ProjectSettings::get_singleton(), property_name, "");
				undo_redo->add_undo_property(ProjectSettings::get_singleton(), property_name, Variant());

				undo_redo->add_do_method(ProjectSettings::get_singleton(), "save");
				undo_redo->add_undo_method(ProjectSettings::get_singleton(), "save");

				undo_redo->add_undo_method(this, "_add_scene_group", group_name);

				undo_redo->add_do_method(this, "_update_groups_and_tree");
				undo_redo->add_undo_method(this, "_update_groups_and_tree");

				undo_redo->commit_action();
			} else {
				undo_redo->create_action(TTR("Convert to Scene Group"));

				undo_redo->add_do_property(ProjectSettings::get_singleton(), property_name, Variant());
				undo_redo->add_undo_property(ProjectSettings::get_singleton(), property_name, description);

				undo_redo->add_do_method(ProjectSettings::get_singleton(), "save");
				undo_redo->add_undo_method(ProjectSettings::get_singleton(), "save");

				undo_redo->add_do_method(this, "_add_scene_group", group_name);

				undo_redo->add_do_method(this, "_update_groups_and_tree");
				undo_redo->add_undo_method(this, "_update_groups_and_tree");

				undo_redo->commit_action();
			}
		} break;
	}
}

void GroupsEditor::_item_mouse_selected(const Vector2 &in_pos_arg, MouseButton in_mouse_button) {
	TreeItem *ti = tree->get_selected();
	if (!ti) {
		return;
	}

	if (in_mouse_button == MouseButton::LEFT) {
		member_callable(this, &GroupsEditor::_item_edited).call_deferred();
	} else if (in_mouse_button == MouseButton::RIGHT) {
		// Restore the previous state after clicking RMB.
		if (ti->is_editable(0)) {
			ti->set_checked(0, !ti->is_checked(0));
		}

		menu->clear();
		if (ti->get_meta("__local")) {
			menu->add_icon_item(get_editor_theme_icon(CACHED_NAME("Environment")), TTRC("Convert to Global Group"), CONVERT_GROUP);
		} else {
			menu->add_icon_item(get_editor_theme_icon(CACHED_NAME("Prefab")), TTRC("Convert to Scene Group"), CONVERT_GROUP);
		}

		String group_name = ti->get_meta("__name");
		if (global_groups.has(group_name) || scene_groups[group_name]) {
			menu->add_separator();
			menu->add_icon_shortcut(get_editor_theme_icon(CACHED_NAME("Rename")), ED_GET_SHORTCUT("groups_editor/rename"), RENAME_GROUP);
			menu->add_icon_shortcut(get_editor_theme_icon(CACHED_NAME("Remove")), ED_GET_SHORTCUT("groups_editor/delete"), DELETE_GROUP);
		}

		menu->set_position(tree->get_screen_position() + in_pos_arg);
		menu->reset_size();
		menu->popup();
	}
}

void GroupsEditor::_confirm_add() {
	String name = add_group_name->get_text().strip_edges();

	String description = add_group_description->get_text();

	EditorUndoRedoManager *undo_redo = EditorUndoRedoManager::get_singleton();
	undo_redo->create_action(TTR("Add to Group"));

	Array nodes;
	_get_group_mask(name, nodes, true);
	undo_redo->add_do_method(this, "_add_to_group", name, true, nodes);
	undo_redo->add_undo_method(this, "_remove_from_group", name, nodes);

	bool is_local = !global_group_button->is_pressed();
	if (is_local) {
		undo_redo->add_do_method(this, "_add_scene_group", name);
		undo_redo->add_undo_method(this, "_remove_scene_group", name);
	} else {
		String property_name = GLOBAL_GROUP_PREFIX + name;

		undo_redo->add_do_property(ProjectSettings::get_singleton(), property_name, description);
		undo_redo->add_undo_property(ProjectSettings::get_singleton(), property_name, Variant());

		undo_redo->add_do_method(ProjectSettings::get_singleton(), "save");
		undo_redo->add_undo_method(ProjectSettings::get_singleton(), "save");

		undo_redo->add_do_method(this, "_update_groups");
		undo_redo->add_undo_method(this, "_update_groups");
	}

	undo_redo->add_do_method(this, "_update_tree");
	undo_redo->add_undo_method(this, "_update_tree");

	// To force redraw of scene tree.
	undo_redo->add_do_method(StageDock::get_singleton()->get_tree_editor(), "update_tree");
	undo_redo->add_undo_method(StageDock::get_singleton()->get_tree_editor(), "update_tree");

	undo_redo->commit_action();
	tree->grab_focus(true);
}

void GroupsEditor::_confirm_rename() {
	TreeItem *ti = tree->get_selected();
	if (!ti) {
		return;
	}

	String old_name = ti->get_meta("__name");
	String new_name = rename_group->get_text().strip_edges();

	if (old_name == new_name) {
		return;
	}

	EditorUndoRedoManager *undo_redo = EditorUndoRedoManager::get_singleton();
	undo_redo->create_action(TTR("Rename Group"));

	if (!global_groups.has(old_name)) {
		undo_redo->add_do_method(this, "_rename_scene_group", old_name, new_name);
		undo_redo->add_undo_method(this, "_rename_scene_group", new_name, old_name);
	} else {
		String property_new_name = GLOBAL_GROUP_PREFIX + new_name;
		String property_old_name = GLOBAL_GROUP_PREFIX + old_name;

		String description = ti->get_meta("__description");

		undo_redo->add_do_property(ProjectSettings::get_singleton(), property_new_name, description);
		undo_redo->add_undo_property(ProjectSettings::get_singleton(), property_new_name, Variant());

		undo_redo->add_do_property(ProjectSettings::get_singleton(), property_old_name, Variant());
		undo_redo->add_undo_property(ProjectSettings::get_singleton(), property_old_name, description);

		if (rename_check_box->is_pressed()) {
			undo_redo->add_do_method(ProjectSettingsEditor::get_singleton()->get_group_settings(), "rename_references", old_name, new_name);
			undo_redo->add_undo_method(ProjectSettingsEditor::get_singleton()->get_group_settings(), "rename_references", new_name, old_name);
		}

		undo_redo->add_do_method(ProjectSettings::get_singleton(), "save");
		undo_redo->add_undo_method(ProjectSettings::get_singleton(), "save");

		undo_redo->add_do_method(this, "_update_groups");
		undo_redo->add_undo_method(this, "_update_groups");
	}

	undo_redo->add_do_method(this, "_update_tree");
	undo_redo->add_undo_method(this, "_update_tree");

	undo_redo->commit_action();

	tree->grab_focus(true);
}

void GroupsEditor::_confirm_delete() {
	TreeItem *ti = tree->get_selected();
	if (!ti) {
		return;
	}

	String name = ti->get_meta("__name");
	bool is_local = ti->get_meta("__local");

	EditorUndoRedoManager *undo_redo = EditorUndoRedoManager::get_singleton();
	undo_redo->create_action(TTR("Remove Group"));

	if (is_local) {
		undo_redo->add_do_method(this, "_remove_scene_group", name);
		undo_redo->add_undo_method(this, "_add_scene_group", name);
	} else {
		String property_name = GLOBAL_GROUP_PREFIX + name;
		String description = ti->get_meta("__description");

		undo_redo->add_do_property(ProjectSettings::get_singleton(), property_name, Variant());
		undo_redo->add_undo_property(ProjectSettings::get_singleton(), property_name, description);

		if (remove_check_box->is_pressed()) {
			undo_redo->add_do_method(ProjectSettingsEditor::get_singleton()->get_group_settings(), "remove_references", name);
		}

		undo_redo->add_do_method(ProjectSettings::get_singleton(), "save");
		undo_redo->add_undo_method(ProjectSettings::get_singleton(), "save");

		undo_redo->add_do_method(this, "_update_groups");
		undo_redo->add_undo_method(this, "_update_groups");
	}

	undo_redo->add_do_method(this, "_update_tree");
	undo_redo->add_undo_method(this, "_update_tree");

	undo_redo->commit_action();
	tree->grab_focus(true);
}

void GroupsEditor::_show_add_group_dialog() {
	if (!add_group_dialog) {
		add_group_dialog = heap_new(ConfirmationDialog);
		add_group_dialog->set_title(TTRC("Create New Group"));
		add_group_dialog->set_ok_button_text(TTRC("Create"));
		add_group_dialog->connect(SCENE_NAME(confirmed), member_callable(this, &GroupsEditor::_confirm_add));

		VBoxContainer *vbc = heap_new(VBoxContainer);
		add_group_dialog->add_child(vbc);

		GridContainer *gc = heap_new(GridContainer);
		gc->set_columns(2);
		vbc->add_child(gc);

		Label *label_name = heap_new(Label(TTRC("Name:")));
		label_name->set_h_size_flags(SIZE_SHRINK_BEGIN);
		gc->add_child(label_name);

		HBoxContainer *hbc = heap_new(HBoxContainer);
		hbc->set_h_size_flags(SIZE_EXPAND_FILL);
		gc->add_child(hbc);

		add_group_name = heap_new(LineEdit);
		add_group_name->set_custom_minimum_size(Size2(200 * EDSCALE, 0));
		add_group_name->set_h_size_flags(SIZE_EXPAND_FILL);
		add_group_name->set_accessibility_name(TTRC("Name:"));
		hbc->add_child(add_group_name);

		global_group_button = heap_new(CheckButton);
		global_group_button->set_text(TTRC("Global"));
		hbc->add_child(global_group_button);

		Label *label_description = heap_new(Label(TTRC("Description:")));
		label_name->set_h_size_flags(SIZE_SHRINK_BEGIN);
		gc->add_child(label_description);

		add_group_description = heap_new(LineEdit);
		add_group_description->set_h_size_flags(SIZE_EXPAND_FILL);
		add_group_description->set_editable(false);
		add_group_description->set_accessibility_name(TTRC("Description:"));
		gc->add_child(add_group_description);

		global_group_button->connect(SCENE_NAME(toggled), member_callable(add_group_description, &LineEdit::set_editable));

		add_group_dialog->register_text_enter(add_group_name);
		add_group_dialog->register_text_enter(add_group_description);

		add_validation_panel = heap_new(EditorValidationPanel);
		add_validation_panel->add_line(EditorValidationPanel::MSG_ID_DEFAULT, TTRC("Group name is valid."));
		add_validation_panel->set_update_callback(member_callable(this, &GroupsEditor::_check_add));
		add_validation_panel->set_accept_button(add_group_dialog->get_ok_button());

		add_group_name->connect(SCENE_NAME(text_changed), member_callable(add_validation_panel, &EditorValidationPanel::update).unbind(1));

		vbc->add_child(add_validation_panel);

		add_child(add_group_dialog);
	}
	add_group_name->clear();
	add_group_description->clear();

	global_group_button->set_pressed(false);

	add_validation_panel->update();

	add_group_dialog->popup_centered();
	add_group_name->grab_focus();
}

void GroupsEditor::_show_rename_group_dialog() {
	if (!rename_group_dialog) {
		rename_group_dialog = heap_new(ConfirmationDialog);
		rename_group_dialog->set_title(TTRC("Rename Group"));
		rename_group_dialog->connect(SCENE_NAME(confirmed), member_callable(this, &GroupsEditor::_confirm_rename));

		VBoxContainer *vbc = heap_new(VBoxContainer);
		rename_group_dialog->add_child(vbc);

		HBoxContainer *hbc = heap_new(HBoxContainer);
		hbc->add_child(heap_new(Label(TTRC("Name:"))));

		rename_group = heap_new(LineEdit);
		rename_group->set_custom_minimum_size(Size2(300 * EDSCALE, 1));
		hbc->add_child(rename_group);
		vbc->add_child(hbc);

		rename_group_dialog->register_text_enter(rename_group);

		rename_validation_panel = heap_new(EditorValidationPanel);
		rename_validation_panel->add_line(EditorValidationPanel::MSG_ID_DEFAULT, TTRC("Group name is valid."));
		rename_validation_panel->set_update_callback(member_callable(this, &GroupsEditor::_check_rename));
		rename_validation_panel->set_accept_button(rename_group_dialog->get_ok_button());

		rename_group->connect(SCENE_NAME(text_changed), member_callable(rename_validation_panel, &EditorValidationPanel::update).unbind(1));

		vbc->add_child(rename_validation_panel);

		rename_check_box = heap_new(CheckBox);
		rename_check_box->set_text(TTRC("Rename references in all scenes"));
		vbc->add_child(rename_check_box);

		add_child(rename_group_dialog);
	}

	TreeItem *ti = tree->get_selected();
	if (!ti) {
		return;
	}

	bool is_global = !ti->get_meta("__local");
	rename_check_box->set_visible(is_global);
	rename_check_box->set_pressed(false);

	String name = ti->get_meta("__name");

	rename_group->set_text(name);
	rename_group_dialog->set_meta("__name", name);

	rename_validation_panel->update();

	rename_group_dialog->reset_size();
	rename_group_dialog->popup_centered();
	rename_group->select_all();
	rename_group->grab_focus();
}

void GroupsEditor::_show_remove_group_dialog() {
	if (!remove_group_dialog) {
		remove_group_dialog = heap_new(ConfirmationDialog);
		remove_group_dialog->set_ok_button_text(TTRC("Delete"));
		remove_group_dialog->connect(SCENE_NAME(confirmed), member_callable(this, &GroupsEditor::_confirm_delete));

		VBoxContainer *vbox = heap_new(VBoxContainer);
		remove_label = heap_new(Label);
		remove_label->set_focus_mode(FOCUS_ACCESSIBILITY);
		vbox->add_child(remove_label);

		remove_check_box = heap_new(CheckBox);
		remove_check_box->set_text(TTRC("Delete references from all scenes"));
		vbox->add_child(remove_check_box);

		remove_group_dialog->add_child(vbox);

		add_child(remove_group_dialog);
	}

	TreeItem *ti = tree->get_selected();
	if (!ti) {
		return;
	}

	bool is_global = !ti->get_meta("__local");
	remove_check_box->set_visible(is_global);
	remove_check_box->set_pressed(false);
	remove_label->set_text(vformat(TTRC("Delete group \"%s\" and all its references?"), ti->get_text(0)));

	remove_group_dialog->reset_size();
	remove_group_dialog->popup_centered();
}

void GroupsEditor::_check_add() {
	String group_name = add_group_name->get_text().strip_edges();
	_validate_name(group_name, add_validation_panel);
}

void GroupsEditor::_check_rename() {
	String group_name = rename_group->get_text().strip_edges();
	String old_name = rename_group_dialog->get_meta("__name");

	if (group_name == old_name) {
		return;
	}
	_validate_name(group_name, rename_validation_panel);
}

void GroupsEditor::_validate_name(const String &in_name_arg, EditorValidationPanel *in_validation_panel) {
	if (in_name_arg.is_empty()) {
		in_validation_panel->set_message(EditorValidationPanel::MSG_ID_DEFAULT, TTRC("Group can't be empty."), EditorValidationPanel::MSG_ERROR);
	} else if (_has_group(in_name_arg)) {
		in_validation_panel->set_message(EditorValidationPanel::MSG_ID_DEFAULT, TTRC("Group already exists."), EditorValidationPanel::MSG_ERROR);
	}
}

void GroupsEditor::_groups_gui_input(Ref<InputEvent> in_event) {
	Ref<InputEventKey> key = in_event;
	if (key.is_valid() && key->is_pressed() && !key->is_echo()) {
		if (ED_IS_SHORTCUT("groups_editor/delete", in_event)) {
			_menu_id_pressed(DELETE_GROUP);
		} else if (ED_IS_SHORTCUT("groups_editor/rename", in_event)) {
			_menu_id_pressed(RENAME_GROUP);
		} else if (ED_IS_SHORTCUT("editor/open_search", in_event)) {
			filter->grab_focus();
			filter->select_all();
		} else {
			return;
		}

		accept_event();
	}
}

void GroupsEditor::register_members() {
	ClassRegistry::bind_method("_update_tree", &GroupsEditor::_update_tree);
	ClassRegistry::bind_method("_update_groups", &GroupsEditor::_update_groups);
	ClassRegistry::bind_method("_update_groups_and_tree", &GroupsEditor::_update_groups_and_tree);

	ClassRegistry::bind_method("_add_scene_group", &GroupsEditor::_add_scene_group);
	ClassRegistry::bind_method("_rename_scene_group", &GroupsEditor::_rename_scene_group);
	ClassRegistry::bind_method("_remove_scene_group", &GroupsEditor::_remove_scene_group);
	ClassRegistry::bind_method("_set_group_checked", &GroupsEditor::_set_group_checked);

	ClassRegistry::bind_method("_add_to_group", &GroupsEditor::_add_to_group);
	ClassRegistry::bind_method("_remove_from_group", &GroupsEditor::_remove_from_group);
}

void GroupsEditor::_node_removed(Entity *in_node_arg) {
	if (scene_root_node == in_node_arg) {
		scene_groups_for_caching = scene_groups;
		member_callable(this, &GroupsEditor::_cache_scene_groups).call_deferred(in_node_arg->get_instance_id());
		scene_root_node = nullptr;
	}

	if (scene_root_node && scene_root_node == in_node_arg->get_owner()) {
		_queue_update_groups_and_tree();
	}
}

GroupsEditor::GroupsEditor() {
	scene_tree = Stage::get_singleton();

	ED_SHORTCUT("groups_editor/delete", TTRC("Delete"), Key::KEY_DELETE);
	ED_SHORTCUT("groups_editor/rename", TTRC("Rename"), Key::F2);
	ED_SHORTCUT_OVERRIDE("groups_editor/rename", "macos", Key::ENTER);

	holder = heap_new(VBoxContainer);
	holder->set_v_size_flags(SIZE_EXPAND_FILL);
	holder->hide();
	add_child(holder);

	HBoxContainer *hbc = heap_new(HBoxContainer);
	holder->add_child(hbc);

	add = heap_new(Button);
	add->set_theme_type_variation("FlatMenuButton");
	add->set_tooltip_text(TTRC("Add a new group."));
	add->connect(SCENE_NAME(pressed), member_callable(this, &GroupsEditor::_show_add_group_dialog));
	hbc->add_child(add);

	filter = heap_new(LineEdit);
	filter->set_clear_button_enabled(true);
	filter->set_placeholder(TTRC("Filter Groups"));
	filter->set_accessibility_name(TTRC("Filter Groups"));
	filter->set_h_size_flags(SIZE_EXPAND_FILL);
	filter->connect(SCENE_NAME(text_changed), member_callable(this, &GroupsEditor::_update_tree).unbind(1));
	hbc->add_child(filter);

	MarginContainer *mc = heap_new(MarginContainer);
	mc->set_theme_type_variation("NoBorderBottomPanel");
	mc->set_v_size_flags(SIZE_EXPAND_FILL);
	holder->add_child(mc);

	tree = heap_new(Tree);
	tree->set_auto_translate_mode(AUTO_TRANSLATE_MODE_DISABLED);
	tree->set_hide_root(true);
	tree->set_allow_rmb_select(true);
	tree->set_select_mode(Tree::SelectMode::SELECT_SINGLE);
	tree->set_scroll_hint_mode(Tree::SCROLL_HINT_MODE_TOP);
	mc->add_child(tree);
	tree->connect("button_clicked", member_callable(this, &GroupsEditor::_modify_group));
	tree->connect("item_mouse_selected", member_callable(this, &GroupsEditor::_item_mouse_selected));
	tree->connect(SCENE_NAME(gui_input), member_callable(this, &GroupsEditor::_groups_gui_input));

	menu = heap_new(PopupMenu);
	menu->connect(SCENE_NAME(id_pressed), member_callable(this, &GroupsEditor::_menu_id_pressed));
	add_child(menu);

	select_a_node = heap_new(Label);
	select_a_node->set_focus_mode(FOCUS_ACCESSIBILITY);
	select_a_node->set_text(TTRC("Select one or more nodes to edit their groups."));
	select_a_node->set_custom_minimum_size(Size2(100 * EDSCALE, 0));
	select_a_node->set_v_size_flags(SIZE_EXPAND_FILL);
	select_a_node->set_vertical_alignment(VERTICAL_ALIGNMENT_CENTER);
	select_a_node->set_horizontal_alignment(HORIZONTAL_ALIGNMENT_CENTER);
	select_a_node->set_autowrap_mode(TextSystem::AUTOWRAP_WORD_SMART);
	add_child(select_a_node);

	ProjectSettingsEditor::get_singleton()->get_group_settings()->connect("group_changed", member_callable(this, &GroupsEditor::_update_groups_and_tree));
}
