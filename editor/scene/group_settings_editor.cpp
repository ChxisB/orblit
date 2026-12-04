/**************************************************************************/
/*  group_settings_editor.cpp                                             */

#include "group_settings_editor.h"

#include "core/config/project_settings.h"
#include "core/io/resource_loader.h"
#include "core/io/resource_saver.h"
#include "core/object/callable_mp.h"
#include "core/object/class_registry.h"
#include "editor/docks/filesystem_dock.h"
#include "editor/docks/stage_dock.h"
#include "editor/editor_node.h"
#include "editor/editor_undo_redo_manager.h"
#include "editor/themes/editor_scale.h"
#include "editor/widgets/editor_validation_panel.h"
#include "scene/resources/prefab.h"
#include "scene/ui/line_edit.h"

void GroupSettingsEditor::_notification(int in_what) {
	switch (in_what) {
		case NOTIFICATION_ENTER_STAGE: {
			update_groups();
		} break;
		case NOTIFICATION_THEME_CHANGED: {
			add_button->set_button_icon(get_editor_theme_icon(CACHED_NAME("Add")));
		} break;
	}
}

void GroupSettingsEditor::_item_edited() {
	if (updating_groups) {
		return;
	}

	TreeItem *ti = tree->get_edited();
	int column = tree->get_edited_column();

	if (!ti) {
		return;
	}

	EditorUndoRedoManager *undo_redo = EditorUndoRedoManager::get_singleton();
	if (column == 1) {
		// Description Edited.
		String name = ti->get_text(0);
		String new_description = ti->get_text(1);
		String old_description = ti->get_meta("__description");

		if (new_description == old_description) {
			return;
		}

		name = GLOBAL_GROUP_PREFIX + name;

		undo_redo->create_action(TTR("Set Group Description"));

		undo_redo->add_do_property(ProjectSettings::get_singleton(), name, new_description);
		undo_redo->add_undo_property(ProjectSettings::get_singleton(), name, old_description);

		undo_redo->add_do_method(this, CoreStringName(call_deferred), "update_groups");
		undo_redo->add_undo_method(this, CoreStringName(call_deferred), "update_groups");

		undo_redo->add_do_method(this, "emit_signal", group_changed);
		undo_redo->add_undo_method(this, "emit_signal", group_changed);

		undo_redo->commit_action();
	}
}

void GroupSettingsEditor::_item_button_pressed(Object *in_item, int in_column, int in_id_arg, MouseButton in_button) {
	if (in_button != MouseButton::LEFT) {
		return;
	}

	TreeItem *ti = Object::cast_to<TreeItem>(in_item);

	if (!ti) {
		return;
	}
	ti->select(0);
	_show_remove_dialog();
}

String GroupSettingsEditor::_check_new_group_name(const String &in_name_arg) {
	if (in_name_arg.is_empty()) {
		return TTR("Invalid group name. It cannot be empty.");
	}

	if (ProjectSettings::get_singleton()->has_global_group(in_name_arg)) {
		return vformat(TTR("A group with the name '%s' already exists."), in_name_arg);
	}

	return "";
}

void GroupSettingsEditor::_check_rename() {
	String new_name = rename_group->get_text().strip_edges();
	String old_name = rename_group_dialog->get_meta("__name");

	if (new_name == old_name) {
		return;
	}

	if (new_name.is_empty()) {
		rename_validation_panel->set_message(EditorValidationPanel::MSG_ID_DEFAULT, TTRC("Group can't be empty."), EditorValidationPanel::MSG_ERROR);
	} else if (ProjectSettings::get_singleton()->has_global_group(new_name)) {
		rename_validation_panel->set_message(EditorValidationPanel::MSG_ID_DEFAULT, TTRC("Group already exists."), EditorValidationPanel::MSG_ERROR);
	}
}

void GroupSettingsEditor::register_members() {
	ClassRegistry::bind_method(D_METHOD("remove_references"), &GroupSettingsEditor::remove_references);
	ClassRegistry::bind_method(D_METHOD("rename_references"), &GroupSettingsEditor::rename_references);

	ClassRegistry::bind_method(D_METHOD("update_groups"), &GroupSettingsEditor::update_groups);

	ADD_SIGNAL(MethodInfo("group_changed"));
}

void GroupSettingsEditor::_add_group(const String &in_name_arg, const String &in_description) {
	String name = in_name_arg.strip_edges();

	String error = _check_new_group_name(name);
	if (!error.is_empty()) {
		show_message(error);
		return;
	}

	EditorUndoRedoManager *undo_redo = EditorUndoRedoManager::get_singleton();
	undo_redo->create_action(TTR("Add Group"));

	name = GLOBAL_GROUP_PREFIX + name;

	undo_redo->add_do_property(ProjectSettings::get_singleton(), name, in_description);
	undo_redo->add_undo_property(ProjectSettings::get_singleton(), name, Variant());

	undo_redo->add_do_method(this, CoreStringName(call_deferred), "update_groups");
	undo_redo->add_undo_method(this, CoreStringName(call_deferred), "update_groups");

	undo_redo->add_do_method(this, "emit_signal", group_changed);
	undo_redo->add_undo_method(this, "emit_signal", group_changed);

	undo_redo->commit_action();

	group_name->clear();
	group_description->clear();
}

void GroupSettingsEditor::_add_group() {
	_add_group(group_name->get_text(), group_description->get_text());
}

void GroupSettingsEditor::_text_submitted(const String &in_text) {
	if (!add_button->is_disabled()) {
		_add_group();
	}
}

void GroupSettingsEditor::_group_name_text_changed(const String &in_name_arg) {
	String error = _check_new_group_name(in_name_arg.strip_edges());
	add_button->set_tooltip_text(error);
	add_button->set_disabled(!error.is_empty());
}

void GroupSettingsEditor::_modify_references(const StringName &in_name_arg, const StringName &in_new_name, bool in_is_rename) {
	HashSet<String> scenes;

	HashMap<StringName, HashSet<StringName>> scene_groups_cache(ProjectSettings::get_singleton()->get_scene_groups_cache());
	for (const KeyValue<StringName, HashSet<StringName>> &E : scene_groups_cache) {
		if (E.value.has(in_name_arg)) {
			scenes.insert(E.key);
		}
	}

	int steps = scenes.size();
	Vector<EditorData::EditedScene> edited_scenes = EditorNode::get_editor_data().get_edited_scenes();
	for (const EditorData::EditedScene &es : edited_scenes) {
		if (!es.root) {
			continue;
		}
		if (es.path.is_empty()) {
			++steps;
		} else if (!scenes.has(es.path)) {
			++steps;
		}
	}

	String progress_task = in_is_rename ? "rename_reference" : "remove_references";
	String progress_label = in_is_rename ? TTR("Renaming Group References") : TTR("Removing Group References");
	EditorProgress progress(progress_task, progress_label, steps);

	int step = 0;
	// Update opened scenes.
	HashSet<String> edited_scenes_path;
	for (const EditorData::EditedScene &es : edited_scenes) {
		if (!es.root) {
			continue;
		}
		progress.step(es.path, step++);
		bool edited = in_is_rename ? rename_node_references(es.root, in_name_arg, in_new_name) : remove_node_references(es.root, in_name_arg);
		if (!es.path.is_empty()) {
			scenes.erase(es.path);
			if (edited) {
				edited_scenes_path.insert(es.path);
			}
		}
	}
	if (!edited_scenes_path.is_empty()) {
		EditorNode::get_singleton()->save_scene_list(edited_scenes_path);
		StageDock::get_singleton()->get_tree_editor()->update_tree();
	}

	for (const String &E : scenes) {
		Ref<Prefab> prefab = ResourceLoader::load(E);
		progress.step(E, step++);
		CONTINUE_IF(prefab.is_null());
		if (in_is_rename) {
			if (prefab->get_state()->rename_group_references(in_name_arg, in_new_name)) {
				ResourceSaver::save(prefab, E);
			}
		} else {
			if (prefab->get_state()->remove_group_references(in_name_arg)) {
				ResourceSaver::save(prefab, E);
			}
		}
	}
}

void GroupSettingsEditor::remove_references(const StringName &in_name_arg) {
	_modify_references(in_name_arg, StringName(), false);
}

void GroupSettingsEditor::rename_references(const StringName &in_old_name, const StringName &in_new_name) {
	_modify_references(in_old_name, in_new_name, true);
}

bool GroupSettingsEditor::remove_node_references(Entity *in_node_arg, const StringName &in_name_arg) {
	bool edited = false;
	if (in_node_arg->is_in_group(in_name_arg)) {
		in_node_arg->remove_from_group(in_name_arg);
		edited = true;
	}

	for (int i = 0; i < in_node_arg->get_child_count(); i++) {
		edited |= remove_node_references(in_node_arg->get_child(i), in_name_arg);
	}
	return edited;
}

bool GroupSettingsEditor::rename_node_references(Entity *in_node_arg, const StringName &in_old_name, const StringName &in_new_name) {
	bool edited = false;
	if (in_node_arg->is_in_group(in_old_name)) {
		in_node_arg->remove_from_group(in_old_name);
		in_node_arg->add_to_group(in_new_name, true);
		edited = true;
	}

	for (int i = 0; i < in_node_arg->get_child_count(); i++) {
		edited |= rename_node_references(in_node_arg->get_child(i), in_old_name, in_new_name);
	}
	return edited;
}

void GroupSettingsEditor::update_groups() {
	if (updating_groups) {
		return;
	}
	updating_groups = true;
	groups_cache = ProjectSettings::get_singleton()->get_global_groups_list();

	tree->clear();
	TreeItem *root = tree->create_item();

	List<StringName> keys;
	for (const KeyValue<StringName, String> &E : groups_cache) {
		keys.push_back(E.key);
	}
	keys.sort_custom<NoCaseComparator>();

	for (const StringName &E : keys) {
		TreeItem *item = tree->create_item(root);
		item->set_meta("__name", E);
		item->set_meta("__description", groups_cache[E]);

		item->set_text(0, E);
		item->set_editable(0, false);

		item->set_text(1, groups_cache[E]);
		item->set_editable(1, true);
		item->add_button(2, get_editor_theme_icon(CACHED_NAME("Remove")));
		item->set_selectable(2, false);
	}

	updating_groups = false;
}

void GroupSettingsEditor::connect_filesystem_dock_signals(FileSystemDock *in_fs_dock) {
	in_fs_dock->connect("files_moved", member_callable(ProjectSettings::get_singleton(), &ProjectSettings::remove_scene_groups_cache).unbind(1));
	in_fs_dock->connect("file_removed", member_callable(ProjectSettings::get_singleton(), &ProjectSettings::remove_scene_groups_cache));
}

void GroupSettingsEditor::_confirm_rename() {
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

	String property_new_name = GLOBAL_GROUP_PREFIX + new_name;
	String property_old_name = GLOBAL_GROUP_PREFIX + old_name;

	String description = ti->get_meta("__description");

	undo_redo->add_do_property(ProjectSettings::get_singleton(), property_new_name, description);
	undo_redo->add_undo_property(ProjectSettings::get_singleton(), property_new_name, Variant());

	undo_redo->add_do_property(ProjectSettings::get_singleton(), property_old_name, Variant());
	undo_redo->add_undo_property(ProjectSettings::get_singleton(), property_old_name, description);

	if (rename_check_box->is_pressed()) {
		undo_redo->add_do_method(this, "rename_references", old_name, new_name);
		undo_redo->add_undo_method(this, "rename_references", new_name, old_name);
	}

	undo_redo->add_do_method(this, CoreStringName(call_deferred), "update_groups");
	undo_redo->add_undo_method(this, CoreStringName(call_deferred), "update_groups");

	undo_redo->add_do_method(this, "emit_signal", group_changed);
	undo_redo->add_undo_method(this, "emit_signal", group_changed);

	undo_redo->commit_action();
}

void GroupSettingsEditor::_confirm_delete() {
	TreeItem *ti = tree->get_selected();
	if (!ti) {
		return;
	}

	String name = ti->get_text(0);
	String description = groups_cache[name];
	String property_name = GLOBAL_GROUP_PREFIX + name;

	EditorUndoRedoManager *undo_redo = EditorUndoRedoManager::get_singleton();
	undo_redo->create_action(TTR("Remove Group"));

	undo_redo->add_do_property(ProjectSettings::get_singleton(), property_name, Variant());
	undo_redo->add_undo_property(ProjectSettings::get_singleton(), property_name, description);

	if (remove_check_box->is_pressed()) {
		undo_redo->add_do_method(this, "remove_references", name);
	}

	undo_redo->add_do_method(this, CoreStringName(call_deferred), "update_groups");
	undo_redo->add_undo_method(this, CoreStringName(call_deferred), "update_groups");

	undo_redo->add_do_method(this, "emit_signal", group_changed);
	undo_redo->add_undo_method(this, "emit_signal", group_changed);

	undo_redo->commit_action();
}

void GroupSettingsEditor::show_message(const String &in_message) {
	message->set_text(in_message);
	message->popup_centered();
}

void GroupSettingsEditor::_show_remove_dialog() {
	if (!remove_dialog) {
		remove_dialog = heap_new(ConfirmationDialog);
		remove_dialog->connect(SCENE_NAME(confirmed), member_callable(this, &GroupSettingsEditor::_confirm_delete));

		VBoxContainer *vbox = heap_new(VBoxContainer);
		remove_label = heap_new(Label);
		remove_label->set_focus_mode(FOCUS_ACCESSIBILITY);
		vbox->add_child(remove_label);

		remove_check_box = heap_new(CheckBox);
		remove_check_box->set_text(TTRC("Delete references from all scenes"));
		vbox->add_child(remove_check_box);

		remove_dialog->add_child(vbox);

		add_child(remove_dialog);
	}

	TreeItem *ti = tree->get_selected();
	if (!ti) {
		return;
	}

	remove_check_box->set_pressed(false);
	remove_label->set_text(vformat(TTR("Delete group \"%s\"?"), ti->get_text(0)));

	remove_dialog->reset_size();
	remove_dialog->popup_centered();
}

void GroupSettingsEditor::_show_rename_dialog() {
	if (!rename_group_dialog) {
		rename_group_dialog = heap_new(ConfirmationDialog);
		rename_group_dialog->set_title(TTRC("Rename Group"));
		rename_group_dialog->connect(SCENE_NAME(confirmed), member_callable(this, &GroupSettingsEditor::_confirm_rename));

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
		rename_validation_panel->set_update_callback(member_callable(this, &GroupSettingsEditor::_check_rename));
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

LineEdit *GroupSettingsEditor::get_name_box() const {
	return group_name;
}

GroupSettingsEditor::GroupSettingsEditor() {
	ProjectSettings::get_singleton()->add_hidden_prefix("global_group/");

	HBoxContainer *hbc = heap_new(HBoxContainer);
	add_child(hbc);

	Label *l = heap_new(Label);
	l->set_text(TTRC("Name:"));
	hbc->add_child(l);

	group_name = heap_new(LineEdit);
	group_name->set_h_size_flags(SIZE_EXPAND_FILL);
	group_name->set_clear_button_enabled(true);
	group_name->set_accessibility_name(TTRC("Name:"));
	group_name->connect(SCENE_NAME(text_changed), member_callable(this, &GroupSettingsEditor::_group_name_text_changed));
	group_name->connect(SCENE_NAME(text_submitted), member_callable(this, &GroupSettingsEditor::_text_submitted));
	hbc->add_child(group_name);

	l = heap_new(Label);
	l->set_text(TTRC("Description:"));
	hbc->add_child(l);

	group_description = heap_new(LineEdit);
	group_description->set_clear_button_enabled(true);
	group_description->set_accessibility_name(TTRC("Description:"));
	group_description->set_h_size_flags(SIZE_EXPAND_FILL);
	group_description->connect(SCENE_NAME(text_submitted), member_callable(this, &GroupSettingsEditor::_text_submitted));
	hbc->add_child(group_description);

	add_button = heap_new(Button);
	add_button->set_text(TTRC("Add"));
	add_button->set_disabled(true);
	add_button->connect(SCENE_NAME(pressed), member_callable(this, &GroupSettingsEditor::_add_group));
	hbc->add_child(add_button);

	MarginContainer *mc = heap_new(MarginContainer);
	mc->set_theme_type_variation("NoBorderBottomWideWindow");
	mc->set_v_size_flags(SIZE_EXPAND_FILL);
	add_child(mc);

	tree = heap_new(Tree);
	tree->set_auto_translate_mode(AUTO_TRANSLATE_MODE_DISABLED);
	tree->set_hide_root(true);
	tree->set_select_mode(Tree::SELECT_SINGLE);
	tree->set_allow_reselect(true);

	tree->set_theme_type_variation("TreeTable");
	tree->set_hide_folding(true);
	tree->set_columns(3);
	tree->set_column_titles_visible(true);

	tree->set_column_title(0, TTRC("Name"));
	tree->set_column_title(1, TTRC("Description"));
	tree->set_column_expand(2, false);

	tree->connect("item_edited", member_callable(this, &GroupSettingsEditor::_item_edited));
	tree->connect("item_activated", member_callable(this, &GroupSettingsEditor::_show_rename_dialog));
	tree->connect("button_clicked", member_callable(this, &GroupSettingsEditor::_item_button_pressed));

	mc->add_child(tree, true);

	message = heap_new(AcceptDialog);
	add_child(message);
}
