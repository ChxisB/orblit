/**************************************************************************/
/*  animation_marker_edit_actions.cpp                                     */

#include "core/error/error_macros.h"
#include "editor/animation/animation_key_history.h"
#include "editor/animation/animation_player_editor_plugin.h"
#include "editor/animation/animation_track_editor.h"
#include "editor/docks/inspector_dock.h"
#include "editor/editor_node.h"
#include "editor/editor_undo_redo_manager.h"
#include "editor/themes/editor_scale.h"
#include "scene/animation/animation_player.h"
#include "scene/ui/color_picker.h"
#include "scene/ui/dialogs.h"
#include "scene/ui/line_edit.h"

namespace {

AnimationPlayer *get_edited_player() {
	return AnimationPlayerEditor::get_singleton()->get_player();
}

// An edit that the inspector shows is detached first, so that the inspector never holds a freed object.
template <class T>
void release_key_edit(T *&io_edit) {
	if (!io_edit) {
		return;
	}
	if (InspectorDock::get_inspector_singleton()->get_edited_object() == io_edit) {
		EditorNode::get_singleton()->push_item(nullptr);
	}
	heap_delete(io_edit);
	io_edit = nullptr;
}

void show_error(AcceptDialog &in_dialog, const String &in_text) {
	in_dialog.set_text(in_text);
	in_dialog.popup_centered();
}

} //namespace

PackedStringArray AnimationMarkerEdit::get_selected_section() const {
	if (selection.size() < 2) {
		return PackedStringArray();
	}

	PackedStringArray names;
	Vector<double> times;
	for (const StringName &name : selection) {
		names.push_back(name);
		times.push_back(animation->get_marker_time(name));
	}

	// With no usable times the section keeps two empty names.
	PackedStringArray section;
	section.push_back("");
	section.push_back("");
	const AnimationMarkerRules::SectionEnds ends = AnimationMarkerRules::get_section_ends(times);
	if (ends.first >= 0) {
		section.set(0, names[ends.first]);
	}
	if (ends.last >= 0) {
		section.set(1, names[ends.last]);
	}
	return section;
}

bool AnimationMarkerEdit::is_marker_selected(const StringName &in_marker) const {
	return selection.has(in_marker);
}

void AnimationMarkerEdit::_update_key_edit() {
	_clear_key_edit();
	if (animation.is_null() || selection.is_empty()) {
		return;
	}

	if (selection.size() > 1) {
		AnimationMultiMarkerKeyEdit *group = heap_new(AnimationMultiMarkerKeyEdit);
		group->animation = animation;
		group->animation_read_only = read_only;
		group->marker_edit = this;
		for (const StringName &name : selection) {
			group->marker_names.push_back(name);
		}
		multi_key_edit = group;
		EditorNode::get_singleton()->push_item(group);
		return;
	}

	AnimationMarkerKeyEdit *single = heap_new(AnimationMarkerKeyEdit);
	single->animation = animation;
	single->animation_read_only = read_only;
	single->marker_name = *selection.begin();
	single->use_fps = timeline->is_using_fps();
	single->marker_edit = this;
	key_edit = single;
	EditorNode::get_singleton()->push_item(single);

	InspectorDock::get_singleton()->set_info(TTR("Marker name is read-only in the inspector."), TTR("A marker's name can only be changed by right-clicking it in the animation editor and selecting \"Rename Marker\", in order to make sure that marker names are all unique."), true);
}

void AnimationMarkerEdit::_clear_key_edit() {
	release_key_edit(key_edit);
	release_key_edit(multi_key_edit);
}

void AnimationMarkerEdit::_sync_player_section() {
	AnimationPlayer *player = get_edited_player();
	if (!player) {
		return;
	}
	if (selection.size() < 2) {
		player->reset_section();
		return;
	}

	const PackedStringArray section = get_selected_section();
	player->set_section(animation->get_marker_time(section[0]), animation->get_marker_time(section[1]));
}

void AnimationMarkerEdit::_clear_selection(bool in_update) {
	AnimationPlayer *player = get_edited_player();
	if (player) {
		player->reset_section();
	}

	selection.clear();
	if (in_update) {
		queue_redraw();
	}
	_clear_key_edit();
}

void AnimationMarkerEdit::_clear_selection_for_anim(const Ref<Animation> &in_anim) {
	if (animation == in_anim) {
		_clear_selection(true);
	}
}

void AnimationMarkerEdit::_select_key(const StringName &in_name_arg, bool is_single) {
	if (is_single) {
		_clear_selection(false);
	}

	selection.insert(in_name_arg);
	_sync_player_section();

	queue_redraw();
	_update_key_edit();

	// Markers and keys are never selected together.
	editor->_clear_selection(editor->is_selection_active());
}

void AnimationMarkerEdit::_deselect_key(const StringName &in_name_arg) {
	selection.erase(in_name_arg);
	_sync_player_section();

	queue_redraw();
	_update_key_edit();
}

void AnimationMarkerEdit::_move_selection_begin() {
	moving_selection = true;
	moving_selection_offset = 0;
}

void AnimationMarkerEdit::_move_selection(float in_offset_arg) {
	moving_selection_offset = in_offset_arg;
	queue_redraw();
}

void AnimationMarkerEdit::_move_selection_cancel() {
	moving_selection = false;
	queue_redraw();
}

void AnimationMarkerEdit::_queue_marker_move(EditorUndoRedoManager *in_history, const StringName &in_name) {
	Animation *anim = animation.ptr();
	const double time = animation->get_marker_time(in_name);
	const float new_time = time + moving_selection_offset;

	in_history->add_do_method(anim, "remove_marker", in_name);
	AnimationKeyHistory::add_do_marker(in_history, anim, in_name, new_time, animation->get_marker_color(in_name));
	in_history->add_undo_method(anim, "remove_marker", in_name);
	AnimationKeyHistory::add_undo_marker(in_history, anim, in_name, time);

	// Adding a marker over another one replaces it, so undo has to bring the other one back.
	const StringName overlap = animation->get_marker_at_time(new_time);
	if (overlap) {
		if (select_single_attempt == overlap) {
			select_single_attempt = "";
		}
		AnimationKeyHistory::add_undo_marker(in_history, anim, overlap, new_time);
	}
}

void AnimationMarkerEdit::_queue_section_update(EditorUndoRedoManager *in_history) {
	AnimationPlayer *player = get_edited_player();
	if (!player) {
		return;
	}

	const PackedStringArray section = get_selected_section();
	if (section.size() >= 2) {
		in_history->add_do_method(player, "set_section_with_markers", section[0], section[1]);
		in_history->add_undo_method(player, "set_section_with_markers", section[0], section[1]);
	}
}

void AnimationMarkerEdit::_move_selection_commit() {
	EditorUndoRedoManager *history = EditorUndoRedoManager::get_singleton();
	history->create_action(TTR("Animation Move Markers"));

	for (HashSet<StringName>::Iterator it = selection.last(); it; --it) {
		_queue_marker_move(history, *it);
	}

	moving_selection = false;
	_queue_section_update(history);
	AnimationKeyHistory::add_queue_redraw(history, timeline);
	AnimationKeyHistory::add_queue_redraw(history, this);
	history->commit_action();
	_update_key_edit();
}

void AnimationMarkerEdit::_delete_selected_markers() {
	if (selection.is_empty()) {
		return;
	}

	EditorUndoRedoManager *history = EditorUndoRedoManager::get_singleton();
	history->create_action(TTR("Animation Delete Markers"));
	for (const StringName &name : selection) {
		history->add_do_method(animation.ptr(), "remove_marker", name);
		AnimationKeyHistory::add_undo_marker(history, animation.ptr(), name, animation->get_marker_time(name));
	}
	_clear_selection_for_anim(animation);

	AnimationKeyHistory::add_queue_redraw(history, this);
	history->commit_action();
	_update_key_edit();
}

void AnimationMarkerEdit::_insert_marker(float in_ofs) {
	if (editor->is_snap_timeline_enabled()) {
		in_ofs = editor->snap_time(in_ofs);
	}
	editor->resolve_insertion_offset(in_ofs);

	marker_insert_confirm->popup_centered(Size2(200, 100) * EDSCALE);
	marker_insert_color->set_pick_color(Color(1, 1, 1));

	const String name = AnimationMarkerRules::get_unused_marker_name(*animation.ptr());
	marker_insert_new_name->set_text(name);
	_marker_insert_new_name_changed(name);
	marker_insert_ofs = in_ofs;
}

void AnimationMarkerEdit::_rename_marker(const StringName &in_name_arg) {
	marker_rename_confirm->popup_centered(Size2i(200, 0) * EDSCALE);
	marker_rename_prev_name = in_name_arg;
	marker_rename_new_name->set_text(in_name_arg);
}

void AnimationMarkerEdit::_marker_insert_confirmed() {
	const StringName name = marker_insert_new_name->get_text();
	if (animation->has_marker(name)) {
		show_error(*marker_insert_error_dialog, vformat(TTR("Marker '%s' already exists!"), name));
		return;
	}

	EditorUndoRedoManager *history = EditorUndoRedoManager::get_singleton();
	history->create_action(TTR("Add Marker Key"));
	history->add_do_method(animation.ptr(), "add_marker", name, marker_insert_ofs);
	history->add_undo_method(animation.ptr(), "remove_marker", name);

	// A marker that sits at the same time is replaced, so undo puts it back.
	const StringName replaced = animation->get_marker_at_time(marker_insert_ofs);
	if (replaced) {
		AnimationKeyHistory::add_undo_marker(history, animation.ptr(), replaced, marker_insert_ofs);
	}
	history->add_do_method(animation.ptr(), "set_marker_color", name, marker_insert_color->get_pick_color());

	AnimationKeyHistory::add_queue_redraw(history, this);
	history->commit_action();

	marker_insert_confirm->hide();
}

void AnimationMarkerEdit::_marker_insert_new_name_changed(const String &in_text) {
	marker_insert_confirm->get_ok_button()->set_disabled(in_text.is_empty());
}

void AnimationMarkerEdit::_apply_marker_rename(const StringName &in_prev_name, const StringName &in_new_name) {
	Animation *anim = animation.ptr();
	const double time = animation->get_marker_time(in_prev_name);
	const Color color = animation->get_marker_color(in_prev_name);

	EditorUndoRedoManager *history = EditorUndoRedoManager::get_singleton();
	history->create_action(TTR("Rename Marker"));
	history->add_do_method(anim, "remove_marker", in_prev_name);
	history->add_do_method(anim, "add_marker", in_new_name, time);
	history->add_do_method(anim, "set_marker_color", in_new_name, color);
	history->add_undo_method(anim, "remove_marker", in_new_name);
	history->add_undo_method(anim, "add_marker", in_prev_name, time);
	history->add_undo_method(anim, "set_marker_color", in_prev_name, color);
	history->add_do_method(this, "_select_key", in_new_name, true);
	history->add_undo_method(this, "_select_key", in_prev_name, true);
	history->commit_action();
	select_single_attempt = StringName();
}

void AnimationMarkerEdit::_marker_rename_confirmed() {
	const StringName new_name = marker_rename_new_name->get_text();
	const StringName prev_name = marker_rename_prev_name;

	if (new_name == StringName()) {
		show_error(*marker_rename_error_dialog, TTR("Empty marker names are not allowed."));
		return;
	}
	if (new_name != prev_name && animation->has_marker(new_name)) {
		show_error(*marker_rename_error_dialog, vformat(TTR("Marker '%s' already exists!"), new_name));
		return;
	}

	if (prev_name != new_name) {
		_apply_marker_rename(prev_name, new_name);
	}
	marker_rename_confirm->hide();
}

void AnimationMarkerEdit::_marker_rename_new_name_changed(const String &in_text) {
	marker_rename_confirm->get_ok_button()->set_disabled(in_text.is_empty());
}
