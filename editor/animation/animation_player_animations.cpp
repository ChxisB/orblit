/**************************************************************************/
/*  animation_player_animations.cpp                                       */

#include "editor/animation/animation_player_editor_plugin.h"
#include "editor/animation/animation_starters.h"
#include "editor/editor_node.h"
#include "editor/editor_undo_redo_manager.h"
#include "editor/settings/editor_settings.h"
#include "scene/scene_string_names.h"
#include "scene/stage/stage.h"
#include "scene/ui/option_button.h"

namespace {

Ref<AnimationLibrary> anims_get_library(const AnimationPlayer *in_player, const String &in_name) {
	// The global library may not exist yet.
	return in_player->has_animation_library(in_name) ? in_player->get_animation_library(in_name) : Ref<AnimationLibrary>();
}

// The first library that is not read-only, or null when all of them are.
const StringName *anims_find_writable(const AnimationPlayer *in_player, const LocalVector<StringName> &in_libraries) {
	for (const StringName &library_name : in_libraries) {
		if (!EditorNode::get_singleton()->is_resource_read_only(in_player->get_animation_library(library_name))) {
			return &library_name;
		}
	}
	return nullptr;
}

// A RESET that is there keeps its values and takes only the properties it lacks.
void anims_add_reset(EditorUndoRedoManager *in_history, const Ref<AnimationLibrary> &in_library, const Ref<Animation> &in_reset) {
	if (!in_library->has_animation(SCENE_NAME(RESET))) {
		in_history->add_do_method(in_library.ptr(), "add_animation", SCENE_NAME(RESET), in_reset);
		in_history->add_undo_method(in_library.ptr(), "remove_animation", SCENE_NAME(RESET));
		return;
	}
	const Ref<Animation> held = in_library->get_animation(SCENE_NAME(RESET));
	in_history->add_do_method(in_library.ptr(), "add_animation", SCENE_NAME(RESET), AnimationStarters::merge_reset(held, in_reset));
	in_history->add_undo_method(in_library.ptr(), "add_animation", SCENE_NAME(RESET), held);
}

} //namespace

void AnimationPlayerEditor::_set_tool_disabled(int in_tool, bool in_disabled) {
	PopupMenu *popup = tool_anim->get_popup();
	popup->set_item_disabled(popup->get_item_index(in_tool), in_disabled);
}

void AnimationPlayerEditor::_record_player_changed(EditorUndoRedoManager *in_history) {
	in_history->add_do_method(this, "_animation_player_changed", player);
	in_history->add_undo_method(this, "_animation_player_changed", player);
}

void AnimationPlayerEditor::_attach_animation(const Ref<Animation> &in_anim) {
	track_editor->set_animation(in_anim, EditorNode::get_singleton()->is_resource_read_only(in_anim));

	Entity *root = player->get_entity_or_null(player->get_root_node());
	// The player must not reach for a parent when it is the scene root.
	const bool root_unusable = !root || (player == get_stage()->get_edited_scene_root() && player->get_root_node() == EntityPath(".."));
	if (!root_unusable) {
		cached_root_node_id = root->get_instance_id(); // The track editor can lose track of the root of the player.
		track_editor->set_root(root);
		return;
	}

	const EntityPath cached_root_path = player->get_path_to(get_cached_root_node());
	const bool cached_root_found = player->get_entity_or_null(cached_root_path) != nullptr;
	player->set_root_node(cached_root_found ? cached_root_path : EntityPath("..")); // Nothing else is left, and it prevents a crash.
}

void AnimationPlayerEditor::_animation_selected(int in_which) {
	if (updating) {
		return;
	}

	for (const int tool : { TOOL_RENAME_ANIM, TOOL_DUPLICATE_ANIM, TOOL_REMOVE_ANIM, TOOL_EDIT_TRANSITIONS, TOOL_EDIT_RESOURCE }) {
		_set_tool_disabled(tool, true);
	}

	// Picking another animation only plays or blends into it when the player is playing already.
	const String current = _get_current();
	if (current.is_empty()) {
		track_editor->set_animation(Ref<Animation>(), true);
		track_editor->set_root(nullptr);
		autoplay->set_pressed(false);
	} else {
		player->set_assigned_animation(current);

		const Ref<Animation> anim = player->get_animation(current);
		RETURN_IF(anim.is_null());
		_attach_animation(anim);
		frame->set_max((double)anim->get_length());
		autoplay->set_pressed(current == player->get_autoplay());
		player->stop();
	}

	AnimationPlayerEditor::get_singleton()->get_track_editor()->update_keying();
	_animation_key_editor_seek(timeline_position);
	if (current.get_file() == SCENE_NAME(RESET)) {
		_set_recording(false);
	}

	emit_signal("animation_selected", current);
}

void AnimationPlayerEditor::_select_anim_by_name(const String &in_anim) {
	int idx = -1;
	for (int i = 0; i < animation->get_item_count() && idx == -1; i++) {
		if (animation->get_item_text(i) == in_anim) {
			idx = i;
		}
	}
	RETURN_IF(idx == -1);

	animation->select(idx);
	_animation_selected(idx);
}

void AnimationPlayerEditor::_animation_tool_menu(int in_option) {
	switch (in_option) {
		case TOOL_NEW_ANIM:
			_animation_new();
			break;
		case TOOL_ANIM_LIBRARY:
			library_editor->set_animation_mixer(fetch_mixer_for_library());
			library_editor->show_dialog();
			break;
		case TOOL_DUPLICATE_ANIM:
			_animation_duplicate();
			break;
		case TOOL_RENAME_ANIM:
			_animation_rename();
			break;
		case TOOL_EDIT_TRANSITIONS:
			_edit_animation_blend();
			break;
		case TOOL_REMOVE_ANIM:
			_animation_remove();
			break;
		case TOOL_EDIT_RESOURCE: {
			const String current = _get_current();
			const Ref<Animation> anim = current.is_empty() ? Ref<Animation>() : player->get_animation(current);
			if (anim.is_valid()) {
				EditorNode::get_singleton()->edit_resource(anim);
			}
		} break;
	}
}

void AnimationPlayerEditor::_animation_resource_edit() {
	const String current = _get_current();
	if (!current.is_empty()) {
		EditorNode::get_singleton()->edit_resource(player->get_animation(current));
	}
}

void AnimationPlayerEditor::_animation_edit() {
	const String current = _get_current();
	if (current.is_empty()) {
		track_editor->set_animation(Ref<Animation>(), true);
		track_editor->set_root(nullptr);
		return;
	}

	const Ref<Animation> anim = player->get_animation(current);
	track_editor->set_animation(anim, EditorNode::get_singleton()->is_resource_read_only(anim));

	Entity *root = player->get_entity_or_null(player->get_root_node());
	if (root) {
		track_editor->set_root(root);
	}
}

Ref<Animation> AnimationPlayerEditor::_animation_clone(const Ref<Animation> in_anim) {
	Ref<Animation> copy = heap_new(Animation);

	List<PropertyInfo> properties;
	in_anim->get_property_list(&properties);
	for (const PropertyInfo &info : properties) {
		if (info.usage & PROPERTY_USAGE_STORAGE) {
			copy->set(info.name, in_anim->get(info.name));
		}
	}
	copy->set_path("");
	return copy;
}

StringName AnimationPlayerEditor::_get_selected_library() const {
	if (!animation->has_selectable_items()) {
		return StringName();
	}
	const Ref<Animation> selected = player->get_animation(animation->get_item_text(animation->get_selected()));
	return selected.is_valid() ? player->find_animation_library(selected) : StringName();
}

void AnimationPlayerEditor::_open_name_dialog(int in_op, const String &in_title, const String &in_label, const String &in_text) {
	name_dialog_op = in_op;
	name_dialog->set_title(in_title);
	name_title->set_text(in_label);
	name->set_text(in_text);
	name_dialog->popup_centered(Size2(300, 90));
	name->select_all();
	name->grab_focus();
}

void AnimationPlayerEditor::_animation_new() {
	const String prefix = AnimationPlayerRules::get_path_prefix(String(_get_selected_library()));
	const String new_name = AnimationPlayerRules::get_new_name("new_animation", prefix, [this](const String &in_path) { return player->has_animation(in_path); });

	_update_name_dialog_library_dropdown();
	_open_name_dialog(TOOL_NEW_ANIM, TTR("Create New Animation"), TTR("New Animation Name:"), new_name);
}

void AnimationPlayerEditor::_animation_rename() {
	if (!animation->has_selectable_items()) {
		return;
	}

	// The library prefix is not part of the name that is edited.
	const String shown_name = AnimationPlayerRules::get_bare_name(animation->get_item_text(animation->get_selected()));
	_open_name_dialog(TOOL_RENAME_ANIM, TTR("Rename Animation"), TTR("Change Animation Name:"), shown_name);
	library->hide();
}

void AnimationPlayerEditor::_animation_duplicate() {
	if (!animation->has_selectable_items()) {
		return;
	}

	const String current = animation->get_item_text(animation->get_selected());
	if (player->get_animation(current).is_null()) {
		return;
	}
	const String copy_name = AnimationPlayerRules::get_copy_name(current, [this](const String &in_path) { return player->has_animation(in_path); });

	_update_name_dialog_library_dropdown();
	// TRANSLATORS: This is a label for the new name field in the "Duplicate Animation" dialog.
	const String label = TTR("Duplicated Animation Name:");
	_open_name_dialog(TOOL_DUPLICATE_ANIM, TTR("Duplicate Animation"), label, copy_name);
}

void AnimationPlayerEditor::_animation_remove() {
	if (!animation->has_selectable_items()) {
		return;
	}

	const String current = animation->get_item_text(animation->get_selected());
	delete_dialog->set_text(vformat(TTR("Delete Animation '%s'?"), current));
	delete_dialog->popup_centered();
}

void AnimationPlayerEditor::_animation_remove_confirmed() {
	const String path = animation->get_item_text(animation->get_selected());
	const Ref<Animation> anim = player->get_animation(path);

	Ref<AnimationLibrary> al = player->get_animation_library(player->find_animation_library(anim));
	RETURN_IF(al.is_null());

	// The library knows the animation without the library prefix.
	const String current = AnimationPlayerRules::get_bare_name(path);
	EditorUndoRedoManager *history = EditorUndoRedoManager::get_singleton();
	history->create_action(TTR("Remove Animation"));
	if (player->get_autoplay() == current) {
		history->add_do_method(player, "set_autoplay", StringName());
		history->add_undo_method(player, "set_autoplay", StringName(current));
		// Avoid having the autoplay icon linger around if there is only one animation in the player.
		history->add_do_method(this, "_animation_player_changed", player);
	}
	history->add_do_method(al.ptr(), "remove_animation", current);
	history->add_undo_method(al.ptr(), "add_animation", current, anim);
	_record_player_changed(history);

	const bool last_one = animation->has_selectable_items() && animation->get_selectable_item(false) == animation->get_selectable_item(true);
	if (last_one) {
		history->add_do_method(this, "_stop_onion_skinning");
		history->add_undo_method(this, "_start_onion_skinning");
	}
	history->commit_action();
}

String AnimationPlayerEditor::_get_dialog_prefix() const {
	if (!library->is_visible() || library->get_selected_id() == -1) {
		return String();
	}
	return AnimationPlayerRules::get_path_prefix(library->get_item_metadata(library->get_selected_id()));
}

bool AnimationPlayerEditor::_is_same_rename(const String &in_new_name) const {
	return name_dialog_op == TOOL_RENAME_ANIM && animation->has_selectable_items() && animation->get_item_text(animation->get_selected()) == in_new_name;
}

void AnimationPlayerEditor::_show_name_error(const String &in_text) {
	error_dialog->set_text(in_text);
	error_dialog->popup_centered();
}

void AnimationPlayerEditor::_select_after_edit(const String &in_path) {
	if (is_dummy) {
		plugin->_update_dummy_player(original_node);
	}
	_select_anim_by_name(in_path);
}

void AnimationPlayerEditor::_animation_name_edited() {
	if (player->is_playing()) {
		player->stop();
	}

	const String new_name = name->get_text();
	if (!AnimationLibrary::is_valid_animation_name(new_name)) {
		_show_name_error(TTR("Invalid animation name!"));
		return;
	}
	if (_is_same_rename(new_name)) {
		name_dialog->hide();
		return;
	}

	const String full_path = _get_dialog_prefix() + new_name;
	if (player->has_animation(full_path)) {
		_show_name_error(vformat(TTR("Animation '%s' already exists!"), full_path));
		return;
	}

	switch (name_dialog_op) {
		case TOOL_RENAME_ANIM:
			if (!_commit_rename(new_name)) {
				return;
			}
			break;
		case TOOL_NEW_ANIM:
			_commit_new(new_name);
			break;
		case TOOL_DUPLICATE_ANIM:
			_commit_duplicate(new_name);
			break;
	}
	name_dialog->hide();
}

bool AnimationPlayerEditor::_commit_rename(const String &in_new_name) {
	const String path = animation->get_item_text(animation->get_selected());
	const Ref<Animation> anim = player->get_animation(path);

	Ref<AnimationLibrary> al = player->get_animation_library(player->find_animation_library(anim));
	RETURN_VALUE_IF(al.is_null(), false);

	const String old_name = AnimationPlayerRules::get_bare_name(path);
	EditorUndoRedoManager *history = EditorUndoRedoManager::get_singleton();
	history->create_action(TTR("Rename Animation"));
	history->add_do_method(al.ptr(), "rename_animation", old_name, in_new_name);
	history->add_do_method(anim.ptr(), "set_name", in_new_name);
	history->add_undo_method(al.ptr(), "rename_animation", in_new_name, old_name);
	history->add_undo_method(anim.ptr(), "set_name", old_name);
	_record_player_changed(history);
	history->commit_action();

	_select_after_edit(AnimationPlayerRules::get_library_prefix(path) + in_new_name);
	return true;
}

void AnimationPlayerEditor::_commit_new(const String &in_new_name) {
	Ref<Animation> new_anim = Ref<Animation>(heap_new(Animation));
	new_anim->set_name(in_new_name);

	// A new animation steps like the one that is open, or like the editor setting when none is.
	if (animation->get_item_count() == 0) {
		new_anim->set_step(GET_EDITOR_SETTING("editors/animation/default_animation_step"));
	} else {
		const Ref<Animation> open_anim = player->get_animation(animation->get_item_text(animation->get_selected()));
		if (open_anim.is_valid()) {
			new_anim->set_step(open_anim->get_step());
		}
	}

	_commit_added(library->get_item_metadata(library->get_selected()), new_anim, Ref<Animation>());
}

void AnimationPlayerEditor::_commit_added(const String &in_library, const Ref<Animation> &in_anim, const Ref<Animation> &in_reset) {
	String library_name = in_library;
	Ref<AnimationLibrary> al = anims_get_library(player, library_name);
	const String new_name = in_anim->get_name();

	EditorUndoRedoManager *history = EditorUndoRedoManager::get_singleton();
	history->create_action(TTR("Add Animation"));

	const bool lib_added = al.is_null();
	if (lib_added) {
		al.instantiate();
		history->add_do_method(fetch_mixer_for_library(), "add_animation_library", "", al);
		library_name = "";
	}

	history->add_do_method(al.ptr(), "add_animation", new_name, in_anim);
	history->add_undo_method(al.ptr(), "remove_animation", new_name);
	if (in_reset.is_valid()) {
		anims_add_reset(history, al, in_reset);
	}
	_record_player_changed(history);
	if (!animation->has_selectable_items()) {
		history->add_do_method(this, "_start_onion_skinning");
		history->add_undo_method(this, "_stop_onion_skinning");
	}
	if (lib_added) {
		history->add_undo_method(fetch_mixer_for_library(), "remove_animation_library", "");
	}
	history->commit_action();

	_select_after_edit(AnimationPlayerRules::get_path_prefix(library_name) + new_name);
}

void AnimationPlayerEditor::_commit_duplicate(const String &in_new_name) {
	const Ref<Animation> source = player->get_animation(animation->get_item_text(animation->get_selected()));
	Ref<Animation> copy = _animation_clone(source);
	copy->set_name(in_new_name);

	String library_name;
	Ref<AnimationLibrary> al;
	if (library->is_visible()) {
		library_name = library->get_item_metadata(library->get_selected());
		al = anims_get_library(player, library_name);
	} else {
		al = anims_get_library(player, "");
	}

	EditorUndoRedoManager *history = EditorUndoRedoManager::get_singleton();
	history->create_action(TTR("Duplicate Animation"));

	const bool lib_added = al.is_null();
	if (lib_added) {
		al.instantiate();
		history->add_do_method(player, "add_animation_library", "", al);
		library_name = "";
	}

	history->add_do_method(al.ptr(), "add_animation", in_new_name, copy);
	history->add_undo_method(al.ptr(), "remove_animation", in_new_name);
	_record_player_changed(history);
	if (lib_added) {
		history->add_undo_method(player, "remove_animation_library", "");
	}
	history->commit_action();

	_select_after_edit(AnimationPlayerRules::get_path_prefix(library_name) + in_new_name);
}

void AnimationPlayerEditor::_update_name_dialog_library_dropdown() {
	const StringName current_library = _get_selected_library();

	LocalVector<StringName> libraries;
	player->get_animation_library_list(&libraries);
	library->clear();

	// When [Global] isn't present, but other libraries are, add option of creating [Global].
	int valid_library_count = 0;
	int selected_id = 0;
	if (!player->has_animation_library(StringName())) {
		library->add_item(String(TTR("[Global] (create)")));
		library->set_item_metadata(0, "");
		selected_id = libraries.is_empty() ? 0 : 1; // Don't default to [Global] if it doesn't exist yet.
		valid_library_count++;
	}

	for (const StringName &library_name : libraries) {
		if (EditorNode::get_singleton()->is_resource_read_only(player->get_animation_library(library_name))) {
			continue;
		}
		library->add_item((library_name == StringName()) ? String(TTR("[Global]")) : String(library_name));
		library->set_item_metadata(valid_library_count, String(library_name));
		if (library_name == current_library) {
			selected_id = valid_library_count; // Default to duplicating into the same library.
		}
		valid_library_count++;
	}

	// Without a current library the first one that can be written to is taken.
	bool auto_assigning_non_global = false;
	const StringName *first_writable = (current_library == StringName() && valid_library_count > 0) ? anims_find_writable(player, libraries) : nullptr;
	if (first_writable) {
		selected_id = 0;
		auto_assigning_non_global = *first_writable != StringName();
	}

	if (library->get_item_count() == 0) {
		return;
	}
	library->select(selected_id);
	if (library->get_item_count() > 1 || auto_assigning_non_global) {
		library->show();
		library->set_disabled(auto_assigning_non_global && library->get_item_count() == 1);
	} else {
		library->hide();
	}
}
