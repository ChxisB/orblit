/**************************************************************************/
/*  animation_player_record.cpp                                           */
/**************************************************************************/

// The panel's two states, Record, and the ready made moves.

#include "core/config/project_settings.h"
#include "core/input/input.h"
#include "editor/animation/animation_player_editor_plugin.h"
#include "editor/animation/animation_starters.h"
#include "editor/docks/inspector_dock.h"
#include "editor/editor_data.h"
#include "editor/editor_node.h"
#include "editor/editor_undo_redo_manager.h"
#include "editor/inspector/editor_inspector.h"
#include "editor/inspector/multi_entity_edit.h"
#include "editor/settings/editor_settings.h"
#include "editor/widgets/editor_board.h"
#include "scene/scene_string_names.h"
#include "scene/ui/label.h"
#include "scene/ui/option_button.h"

namespace {

// The one node that Record and the starters work on, or null.
Entity *record_target() {
	const List<Entity *> selected = EditorNode::get_singleton()->get_editor_selection()->get_top_selected_node_list();
	if (selected.size() != 1 || Object::cast_to<AnimationMixer>(selected.front()->get())) {
		return nullptr;
	}
	return selected.front()->get();
}

// There is no record icon, so the label carries a filled circle.
String record_label(const String &in_text) {
	return String::chr(0x25CF) + " " + in_text;
}

} //namespace

void AnimationPlayerEditor::_update_board() {
	if (!is_inside_stage()) {
		return;
	}
	const bool empty = !player || !animation->has_selectable_items();
	empty_header->set_visible(empty);
	filled_header->set_visible(!empty);
	empty_state->set_visible(empty);
	track_editor->set_visible(!empty);
	new_button->set_disabled(!_can_add_animation());
	if (empty) {
		_describe_empty_state(record_target());
	}
}

void AnimationPlayerEditor::_describe_empty_state(const Entity *in_target) {
	if (in_target) {
		const String target_name = in_target->get_name();
		selection_note->set_text(vformat(TTR("%s is selected"), target_name));
		empty_state->set_title(vformat(TTR("Make %s move"), target_name));
		empty_state->set_note(vformat(TTR("Press Record, change %s, and each change is saved."), target_name));
		empty_record->set_text(record_label(vformat(TTR("Record %s"), target_name)));
	} else {
		selection_note->set_text(TTR("Nothing is selected"));
		empty_state->set_title(TTR("Make something move"));
		empty_state->set_note(TTR("Select one thing, press Record and change it. Each change is saved."));
		empty_record->set_text(record_label(TTR("Record")));
	}

	const bool can_add = _can_add_animation();
	empty_record->set_disabled(!can_add);
	bool any_starter = false;
	for (int i = 0; i < AnimationStarters::COUNT; i++) {
		const bool fits = AnimationStarters::can_take(in_target, AnimationStarter(i));
		starter_buttons[i]->set_visible(fits);
		any_starter = any_starter || fits;
	}
	starter_row->set_visible(any_starter && can_add);
}

bool AnimationPlayerEditor::_can_add_animation() const {
	if (!player) {
		return EditorNode::get_singleton()->get_edited_scene() != nullptr;
	}
	const PopupMenu *tools = tool_anim->get_popup();
	return !tools->is_item_disabled(tools->get_item_index(TOOL_NEW_ANIM));
}

void AnimationPlayerEditor::_sync_header() {
	const Ref<Animation> anim = track_editor->get_current_animation();
	if (anim.is_null()) {
		return;
	}
	const bool read_only = track_editor->is_read_only();
	record->set_disabled(read_only);
	loop->set_disabled(read_only);
	loop->set_pressed_no_signal(anim->get_loop_mode() != Animation::LOOP_NONE);
	frame->set_format(vformat(TTR("%s of %.1f s"), "%s", anim->get_length()));
}

void AnimationPlayerEditor::_loop_toggled(bool in_loop) {
	const Ref<Animation> anim = track_editor->get_current_animation();
	RETURN_IF(anim.is_null());

	EditorUndoRedoManager *history = EditorUndoRedoManager::get_singleton();
	history->create_action(TTR("Change Animation Loop"));
	history->add_do_method(anim.ptr(), "set_loop_mode", in_loop ? Animation::LOOP_LINEAR : Animation::LOOP_NONE);
	history->add_undo_method(anim.ptr(), "set_loop_mode", anim->get_loop_mode());
	history->commit_action();
}

void AnimationPlayerEditor::_show_more() {
	more_popup->reset_size();
	const Size2i wanted = more_popup->get_contents_minimum_size();
	// It opens upward, with its right edge under the button's.
	const Point2i corner = more->get_screen_position() + Point2(more->get_size().x, 0);
	more_popup->popup(Rect2i(corner - wanted, wanted));
}

void AnimationPlayerEditor::_set_recording(bool in_recording) {
	recording = in_recording;
	pending_changes.clear();
	record->set_pressed_no_signal(in_recording);
	record->set_text(record_label(in_recording ? TTR("Recording") : TTR("Record")));
}

void AnimationPlayerEditor::_record_toggled(bool in_pressed) {
	if (in_pressed) {
		_start_recording();
	} else {
		_set_recording(false);
	}
}

void AnimationPlayerEditor::_start_recording() {
	_take_a_player();
	const String found = player ? _find_recordable_animation() : String();
	if (found.is_empty()) {
		Ref<Animation> empty;
		empty.instantiate();
		empty->set_name("move");
		_add_animation(empty, Ref<Animation>());
	} else {
		_select_anim_by_name(found);
	}
	_set_recording(player && !_find_recordable_animation().is_empty());
}

// Takes the scene's first player when none is open, so a second one is not added beside it.
void AnimationPlayerEditor::_take_a_player() {
	Entity *scene = EditorNode::get_singleton()->get_edited_scene();
	if (player || !scene) {
		return;
	}
	const TypedArray<Entity> found = scene->find_children("", "AnimationPlayer");
	if (!found.is_empty()) {
		plugin->edit(found.front());
		plugin->make_visible(true);
	}
}

// RESET holds the values a scene is saved with, so Record never writes into it.
// A library's own RESET is listed with the library's name in front.
String AnimationPlayerEditor::_find_recordable_animation() const {
	const String current = _get_current();
	if (!current.is_empty() && current.get_file() != SCENE_NAME(RESET)) {
		return current;
	}
	for (int i = 0; i < animation->get_item_count(); i++) {
		const String listed = animation->get_item_text(i);
		if (!animation->is_item_separator(i) && listed.get_file() != SCENE_NAME(RESET)) {
			return listed;
		}
	}
	return String();
}

void AnimationPlayerEditor::_add_starter(int in_starter) {
	Entity *target = record_target();
	RETURN_IF_NULL(target);
	_take_a_player();
	Entity *root = _get_track_root();
	RETURN_IF_NULL(root);

	const Ref<Animation> anim = AnimationStarters::make(target, String(root->get_path_to(target, true)), AnimationStarter(in_starter));
	RETURN_IF(anim.is_null());
	_add_animation(anim, AnimationStarters::make_reset(target, anim));
}

Entity *AnimationPlayerEditor::_get_track_root() const {
	Entity *root = player ? player->get_entity_or_null(player->get_root_node()) : nullptr;
	return root ? root : EditorNode::get_singleton()->get_edited_scene();
}

// Adds under a free name, making the AnimationPlayer first when the scene has none.
void AnimationPlayerEditor::_add_animation(const Ref<Animation> &in_anim, const Ref<Animation> &in_reset) {
	const String wanted = in_anim->get_name();
	String unique = wanted;
	for (int i = 2; player && player->has_animation(unique); i++) {
		unique = vformat("%s_%d", wanted, i);
	}
	in_anim->set_name(unique);
	in_anim->set_step(GET_EDITOR_SETTING("editors/animation/default_animation_step"));

	if (!player) {
		_add_new_player(in_anim, in_reset);
		return;
	}
	if (player->is_playing()) {
		player->stop();
	}
	_commit_added(String(), in_anim, in_reset);
}

void AnimationPlayerEditor::_add_new_player(const Ref<Animation> &in_anim, const Ref<Animation> &in_reset) {
	EditorData &editor_data = EditorNode::get_editor_data();
	Entity *scene = editor_data.get_edited_scene_root();
	RETURN_IF_NULL_EDITOR_MSG(scene, "Cannot add an AnimationPlayer to a scene with no root node.");

	Ref<AnimationLibrary> anims;
	anims.instantiate();
	anims->add_animation(in_anim->get_name(), in_anim);
	if (in_reset.is_valid()) {
		anims->add_animation(SCENE_NAME(RESET), in_reset);
	}

	AnimationPlayer *added = heap_new(AnimationPlayer);
	editor_data.instantiate_object_properties(added);
	added->add_animation_library("", anims);
	String player_name = scene->validate_child_name(added);
	if (GET_PROJECT_SETTING("editor/naming/node_name_casing").operator int() != NAME_CASING_PASCAL_CASE) {
		player_name = adjust_name_casing(player_name);
	}
	added->set_name(player_name);

	EditorUndoRedoManager *history = EditorUndoRedoManager::get_singleton();
	history->create_action_for_history(TTR("Add Animation"), editor_data.get_current_edited_scene_history_id());
	history->add_do_method(scene, "add_child", added, true);
	history->add_do_method(added, "set_owner", scene);
	history->add_do_reference(added);
	history->add_undo_method(scene, "remove_child", added);
	history->commit_action();

	// The selection stays, so the next change to it is recorded.
	plugin->edit(added);
	plugin->make_visible(true);
	_select_anim_by_name(in_anim->get_name());
}

void AnimationPlayerEditor::note_change(Entity *in_node, const String &in_property) {
	if (!recording || !is_visible_in_stage() || in_property == "script") {
		return;
	}
	Entity *scene = EditorNode::get_singleton()->get_edited_scene();
	const bool in_scene = scene && (in_node == scene || scene->is_ancestor_of(in_node));
	if (!in_scene || Object::cast_to<AnimationMixer>(in_node)) {
		return;
	}
	const Pair<ObjectID, String> change(in_node->get_instance_id(), in_property);
	if (!pending_changes.has(change)) {
		pending_changes.push_back(change);
	}
}

// shortcut: an edit inside a resource of the node is not recorded. Record those when the
// inspector can give the path from the node to the property.
void AnimationPlayerEditor::note_inspector_edit(const String &in_property) {
	Object *edited = InspectorDock::get_inspector_singleton()->get_edited_object();
	Entity *node = Object::cast_to<Entity>(edited);
	if (node) {
		note_change(node, in_property);
		return;
	}

	const Ref<MultiEntityEdit> many = Object::cast_to<MultiEntityEdit>(edited);
	Entity *scene = EditorNode::get_singleton()->get_edited_scene();
	if (many.is_null() || !scene) {
		return;
	}
	for (int i = 0; i < many->get_entity_count(); i++) {
		Entity *one = scene->get_entity_or_null(many->get_entity(i));
		if (one) {
			note_change(one, in_property);
		}
	}
}

void AnimationPlayerEditor::_key_pending_changes() {
	// A drag is keyed once, when the mouse lets go.
	if (pending_changes.is_empty() || Input::get_singleton()->is_mouse_button_pressed(MouseButton::LEFT)) {
		return;
	}
	if (track_editor->get_current_animation().is_valid() && !track_editor->is_read_only()) {
		track_editor->make_insert_queue();
		for (const Pair<ObjectID, String> &change : pending_changes) {
			Entity *node = ObjectRegistry::get_instance<Entity>(change.first);
			if (node) {
				track_editor->record_value(node, change.second);
			}
		}
		track_editor->record_insert_queue();
	}
	pending_changes.clear();
}
