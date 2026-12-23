/**************************************************************************/
/*  animation_track_editor_keys.cpp                                       */

#include "core/object/callable_mp.h"
#include "core/object/class_registry.h"
#include "editor/animation/animation_bezier_editor.h"
#include "editor/animation/animation_key_history.h"
#include "editor/animation/animation_key_ops.h"
#include "editor/animation/animation_player_editor_plugin.h"
#include "editor/animation/animation_track_editor.h"
#include "editor/docks/inspector_dock.h"
#include "editor/editor_node.h"
#include "editor/editor_undo_redo_manager.h"
#include "editor/widgets/editor_spin_slider.h"
#include "scene/animation/animation_player.h"
#include "scene/ui/button.h"

#include <functional>

using AnimationKeyHistory::add_clear_selection;
using AnimationKeyHistory::add_do_insert;
using AnimationKeyHistory::add_redraw_tracks;
using AnimationKeyHistory::add_undo_insert;
using AnimationKeyOps::KeySnapshot;
using AnimationKeyOps::snapshot_key;

namespace {

constexpr int NO_TRACK = 0x7FFFFFFF;
constexpr float NO_TIME = 1e10;

Variant convert_key_for_track(Animation &in_anim, Animation::TrackType in_source_type, int in_dst_track, const Variant &in_value) {
	const bool source_bezier = in_source_type == Animation::TYPE_BEZIER;
	const bool target_bezier = in_anim.track_get_type(in_dst_track) == Animation::TYPE_BEZIER;
	if (source_bezier && !target_bezier) {
		return AnimationBezierTrackEdit::get_bezier_key_value(in_value);
	}
	if (!source_bezier && target_bezier) {
		return in_anim.make_default_bezier_key(in_value);
	}
	return in_value;
}

// Resolves the property that a value track animates. Fails when the player or the node is gone.
bool find_value_track_property_type(const Animation &in_anim, int in_track, Variant::Type &out_type) {
	AnimationPlayerEditor *player_editor = AnimationPlayerEditor::get_singleton();
	AnimationPlayer *player = player_editor ? player_editor->get_player() : nullptr;
	if (!player) {
		return false;
	}

	const EntityPath track_path = in_anim.track_get_path(in_track);
	Entity *player_root = player->get_entity(player->get_root_node());
	// The animation root may be gone, so it has to be checked before it is asked for the node.
	Entity *target = player_root ? player_root->get_entity(EntityPath(track_path.get_concatenated_names())) : nullptr;
	if (!target) {
		return false;
	}

	PropertyInfo info;
	const bool found = ClassRegistry::get_property_info(target->get_class(), track_path.get_concatenated_subnames(), &info);
	out_type = info.type;
	return found;
}

} //namespace

// One key to insert when keys are duplicated or pasted.
struct AnimationTrackEditor::KeyPlacement {
	int track = 0;
	float time = 0;
	Variant value;
	float transition = 0;
	// Set only when a bezier key lands on a bezier track.
	bool has_handle_mode = false;
	Animation::HandleMode handle_mode = Animation::HANDLE_MODE_FREE;
};

bool AnimationTrackEditor::is_key_selected(int in_track, int in_key) const {
	SelectedKey sk;
	sk.key = in_key;
	sk.track = in_track;

	return selection.has(sk);
}

bool AnimationTrackEditor::_is_key_valid(int in_track, int in_key) const {
	RETURN_VALUE_IF_BAD_INDEX(in_track, animation->get_track_count(), false);
	RETURN_VALUE_IF_BAD_INDEX(in_key, animation->track_get_key_count(in_track), false);
	return true;
}

void AnimationTrackEditor::_key_selected(int in_key, bool in_single, int in_track) {
	if (!_is_key_valid(in_track, in_key)) {
		return;
	}
	if (in_single) {
		_clear_selection();
	}

	SelectedKey sk;
	sk.key = in_key;
	sk.track = in_track;
	KeyInfo info;
	info.pos = animation->track_get_key_time(in_track, in_key);
	selection[sk] = info;

	_redraw_tracks();
	_update_key_edit();

	marker_edit->_clear_selection(marker_edit->is_selection_active());
}

void AnimationTrackEditor::_key_deselected(int in_key, int in_track) {
	if (!_is_key_valid(in_track, in_key)) {
		return;
	}

	SelectedKey sk;
	sk.key = in_key;
	sk.track = in_track;
	selection.erase(sk);

	_redraw_tracks();
	_update_key_edit();
}

void AnimationTrackEditor::_clear_selection(bool in_update) {
	selection.clear();
	if (in_update) {
		_redraw_tracks();
	}
	_clear_key_edit();
}

bool AnimationTrackEditor::is_selection_active() const {
	return selection.size();
}

void AnimationTrackEditor::_clear_selection_for_anim(const Ref<Animation> &in_anim) {
	if (animation == in_anim) {
		_clear_selection();
	}
}

void AnimationTrackEditor::_select_at_anim(const Ref<Animation> &in_anim, int in_track, float in_pos_arg) {
	if (animation != in_anim) {
		return;
	}

	const int idx = animation->track_find_key(in_track, in_pos_arg, Animation::FIND_MODE_APPROX);
	RETURN_IF(idx < 0);

	SelectedKey sk;
	sk.track = in_track;
	sk.key = idx;
	KeyInfo info;
	info.pos = in_pos_arg;
	selection.insert(sk, info);
	_update_key_edit();

	marker_edit->_clear_selection(marker_edit->is_selection_active());
}

void AnimationTrackEditor::_discard_key_edit(Object *in_edit) {
	// An edit that is being inspected has to leave the inspector before it is freed.
	if (InspectorDock::get_inspector_singleton()->get_edited_object() == in_edit) {
		EditorNode::get_singleton()->push_item(nullptr);
	}
}

void AnimationTrackEditor::_clear_key_edit() {
	if (key_edit) {
		_discard_key_edit(key_edit);
		heap_delete(key_edit);
		key_edit = nullptr;
	}
	if (multi_key_edit) {
		_discard_key_edit(multi_key_edit);
		heap_delete(multi_key_edit);
		multi_key_edit = nullptr;
	}
}

void AnimationTrackEditor::_update_key_edit() {
	if (update_key_edit_pending) {
		return;
	}
	update_key_edit_pending = true;
	member_callable(this, &AnimationTrackEditor::_update_key_edit_callback).call_deferred();
}

void AnimationTrackEditor::_show_single_key_edit() {
	key_edit = heap_new(AnimationTrackKeyEdit);
	key_edit->animation = animation;
	key_edit->animation_read_only = read_only;
	key_edit->track = selection.front()->key().track;
	key_edit->use_fps = timeline->is_using_fps();
	key_edit->editor = this;

	const int key_id = selection.front()->key().key;
	if (key_id >= animation->track_get_key_count(key_edit->track)) {
		// The keys are probably being rearranged.
		_clear_key_edit();
		return;
	}
	key_edit->key_ofs = animation->track_get_key_time(key_edit->track, key_id);
	key_edit->root_path = root;

	EntityPath base_path;
	key_edit->hint = _find_hint_for_track(key_edit->track, base_path);
	key_edit->base = base_path;

	EditorNode::get_singleton()->push_item(key_edit);
}

void AnimationTrackEditor::_show_multi_key_edit() {
	multi_key_edit = heap_new(AnimationMultiTrackKeyEdit);
	multi_key_edit->animation = animation;
	multi_key_edit->animation_read_only = read_only;
	multi_key_edit->editor = this;

	RBMap<int, List<float>> times_by_track;
	RBMap<int, EntityPath> base_by_track;
	const int first_track = selection.front()->key().track;
	for (const KeyValue<SelectedKey, KeyInfo> &E : selection) {
		const int track = E.key.track;
		if (E.key.key >= animation->track_get_key_count(track)) {
			// The keys are probably being rearranged.
			_clear_key_edit();
			return;
		}
		if (!times_by_track.has(track)) {
			times_by_track[track] = List<float>();
			base_by_track[track] = EntityPath();
		}
		times_by_track[track].push_back(animation->track_get_key_time(track, E.key.key));
	}

	multi_key_edit->key_ofs_map = times_by_track;
	multi_key_edit->base_map = base_by_track;
	multi_key_edit->hint = _find_hint_for_track(first_track, base_by_track[first_track]);
	multi_key_edit->use_fps = timeline->is_using_fps();
	multi_key_edit->root_path = root;

	EditorNode::get_singleton()->push_item(multi_key_edit);
}

void AnimationTrackEditor::_update_key_edit_callback() {
	if (!update_key_edit_pending) {
		return;
	}
	update_key_edit_pending = false;

	_clear_key_edit();
	if (animation.is_null()) {
		return;
	}
	if (selection.size() == 1) {
		_show_single_key_edit();
	} else if (selection.size() > 1) {
		_show_multi_key_edit();
	}
}

void AnimationTrackEditor::_move_selection_begin() {
	moving_selection = true;
	moving_selection_offset = 0;
}

void AnimationTrackEditor::_move_selection(float in_offset_arg) {
	moving_selection_offset = in_offset_arg;
	_redraw_tracks();
}

bool AnimationTrackEditor::is_moving_selection() const {
	return moving_selection;
}

float AnimationTrackEditor::get_moving_selection_offset() const {
	return moving_selection_offset;
}

void AnimationTrackEditor::_move_selection_cancel() {
	moving_selection = false;
	_redraw_tracks();
}

void AnimationTrackEditor::_queue_selection_reselect(const KeyRelocation &in_plan) {
	EditorUndoRedoManager *history = EditorUndoRedoManager::get_singleton();
	for (RBMap<SelectedKey, KeyInfo>::Element *E = selection.back(); E; E = E->prev()) {
		const float old_pos = E->get().pos;
		const float new_pos = in_plan.land(old_pos);
		if (new_pos >= in_plan.min_reselect_time) {
			history->add_do_method(this, "_select_at_anim", animation, E->key().track, new_pos);
		}
		history->add_undo_method(this, "_select_at_anim", animation, E->key().track, old_pos);
	}
}

// The keys that stand where a relocated key lands are removed and put back on undo.
void AnimationTrackEditor::_queue_overlap_removal(const KeyRelocation &in_plan, Vector<AnimationKeyOps::KeySnapshot> &out_overlapped) {
	EditorUndoRedoManager *history = EditorUndoRedoManager::get_singleton();
	for (RBMap<SelectedKey, KeyInfo>::Element *E = selection.back(); E; E = E->prev()) {
		const int track = E->key().track;
		const float probe_time = in_plan.probe(E->get().pos);
		const int idx = animation->track_find_key(track, probe_time, Animation::FIND_MODE_APPROX);
		if (idx == -1) {
			continue;
		}

		SelectedKey found;
		found.key = idx;
		found.track = track;
		// A key that is selected moves with the rest, so it is not saved.
		if (selection.has(found)) {
			continue;
		}

		history->add_do_method(animation.ptr(), "track_remove_key_at_time", track, probe_time);
		out_overlapped.push_back(snapshot_key(*animation.ptr(), track, idx, probe_time));
	}
}

void AnimationTrackEditor::_queue_key_relocation(const KeyRelocation &in_plan) {
	EditorUndoRedoManager *history = EditorUndoRedoManager::get_singleton();
	Animation *anim = animation.ptr();

	for (RBMap<SelectedKey, KeyInfo>::Element *E = selection.back(); E; E = E->prev()) {
		history->add_do_method(anim, "track_remove_key", E->key().track, E->key().key);
	}

	Vector<KeySnapshot> overlapped;
	_queue_overlap_removal(in_plan, overlapped);

	for (RBMap<SelectedKey, KeyInfo>::Element *E = selection.back(); E; E = E->prev()) {
		const KeySnapshot moved = snapshot_key(*anim, E->key().track, E->key().key, in_plan.land(E->get().pos));
		add_do_insert(history, this, anim, moved);
	}
	for (RBMap<SelectedKey, KeyInfo>::Element *E = selection.back(); E; E = E->prev()) {
		history->add_undo_method(anim, "track_remove_key_at_time", E->key().track, in_plan.land(E->get().pos));
	}
	for (RBMap<SelectedKey, KeyInfo>::Element *E = selection.back(); E; E = E->prev()) {
		add_undo_insert(history, this, anim, snapshot_key(*anim, E->key().track, E->key().key, E->get().pos));
	}
	for (const KeySnapshot &key : overlapped) {
		add_undo_insert(history, this, anim, key);
	}

	add_clear_selection(history, this, animation);
	_queue_selection_reselect(in_plan);
}

void AnimationTrackEditor::_move_selection_commit() {
	EditorUndoRedoManager *history = EditorUndoRedoManager::get_singleton();
	history->create_action(TTR("Animation Move Keys"));

	const float motion = moving_selection_offset;
	KeyRelocation plan;
	plan.land = [motion](float in_pos) { return in_pos + motion; };
	plan.probe = plan.land;
	_queue_key_relocation(plan);

	moving_selection = false;
	add_redraw_tracks(history, this);

	AnimationPlayerEditor *player_editor = AnimationPlayerEditor::get_singleton();
	if (player_editor) {
		history->add_do_method(player_editor, "_animation_update_key_frame");
		history->add_undo_method(player_editor, "_animation_update_key_frame");
	}
	history->commit_action();
}

bool AnimationTrackEditor::_find_selection_origin(int &out_top_track, float &out_top_time) const {
	int top_track = NO_TRACK;
	float top_time = NO_TIME;
	for (const KeyValue<SelectedKey, KeyInfo> &E : selection) {
		const float time = animation->track_get_key_time(E.key.track, E.key.key);
		top_time = time < top_time ? time : top_time;
		top_track = E.key.track < top_track ? E.key.track : top_track;
	}
	RETURN_VALUE_IF(top_track == NO_TRACK || top_time == NO_TIME, false);

	out_top_track = top_track;
	out_top_time = top_time;
	return true;
}

int AnimationTrackEditor::_resolve_start_track(int in_track, int in_fallback) {
	if (in_track != -1) {
		return in_track;
	}
	// From a shortcut or the Edit menu, the focused track is the target when there is one.
	const int focused = _get_track_selected();
	const bool valid = focused >= 0 && focused < animation->get_track_count();
	return valid ? focused : in_fallback;
}

float AnimationTrackEditor::_resolve_key_insert_time(float in_ofs, bool in_ofs_valid) {
	if (!in_ofs_valid) {
		return timeline->get_play_position();
	}
	const bool snaps = snap_keys->is_pressed() && step->get_value() != 0;
	return snaps ? snap_time(in_ofs) : in_ofs;
}

void AnimationTrackEditor::_commit_key_placements(const String &in_title, const Vector<KeyPlacement> &in_placements) {
	EditorUndoRedoManager *history = EditorUndoRedoManager::get_singleton();
	Animation *anim = animation.ptr();
	history->create_action(in_title);

	for (const KeyPlacement &placement : in_placements) {
		const int existing = anim->track_find_key(placement.track, placement.time, Animation::FIND_MODE_APPROX);

		history->add_do_method(anim, "track_insert_key", placement.track, placement.time, placement.value, placement.transition);
		history->add_undo_method(anim, "track_remove_key_at_time", placement.track, placement.time);
		if (placement.has_handle_mode) {
			history->add_do_method(this, "_bezier_track_set_key_handle_mode_at_time", anim, placement.track, placement.time, placement.handle_mode);
		}
		if (existing != -1) {
			history->add_undo_method(anim, "track_insert_key", placement.track, placement.time, anim->track_get_key_value(placement.track, existing), anim->track_get_key_transition(placement.track, existing));
		}
	}

	add_clear_selection(history, this, animation);
	for (const KeyPlacement &placement : in_placements) {
		history->add_do_method(this, "_select_at_anim", animation, placement.track, placement.time);
	}
	for (RBMap<SelectedKey, KeyInfo>::Element *E = selection.back(); E; E = E->prev()) {
		history->add_undo_method(this, "_select_at_anim", animation, E->key().track, E->get().pos);
	}

	add_redraw_tracks(history, this);
	history->commit_action();
}

void AnimationTrackEditor::_anim_duplicate_keys(float in_ofs, bool in_ofs_valid, int in_track) {
	if (selection.is_empty() || animation.is_null()) {
		return;
	}
	int top_track = 0;
	float top_time = 0;
	if (!_find_selection_origin(top_track, top_time)) {
		return;
	}

	const int shift = _resolve_start_track(in_track, top_track) - top_track;
	bool all_compatible = true;
	for (const KeyValue<SelectedKey, KeyInfo> &E : selection) {
		const int dst_track = E.key.track + shift;
		const Variant::Type value_type = animation->track_get_key_value(E.key.track, E.key.key).get_type();
		all_compatible = all_compatible && dst_track >= 0 && dst_track < animation->get_track_count() && _is_track_compatible(dst_track, value_type, animation->track_get_type(E.key.track));
	}
	RETURN_IF_MSG(!all_compatible, "Duplicate failed: Not all animation keys were compatible with their target tracks");

	const float insert_pos = _resolve_key_insert_time(in_ofs, in_ofs_valid);
	Vector<KeyPlacement> placements;
	for (RBMap<SelectedKey, KeyInfo>::Element *E = selection.back(); E; E = E->prev()) {
		const SelectedKey &sk = E->key();
		const KeySnapshot source = snapshot_key(*animation.ptr(), sk.track, sk.key, 0);

		KeyPlacement placement;
		placement.track = sk.track + shift;
		const float source_time = animation->track_get_key_time(sk.track, sk.key);
		placement.time = source_time + (insert_pos - top_time);
		placement.value = convert_key_for_track(*animation.ptr(), animation->track_get_type(sk.track), placement.track, source.value);
		placement.transition = source.transition;
		placement.has_handle_mode = source.bezier && animation->track_get_type(placement.track) == Animation::TYPE_BEZIER;
		placement.handle_mode = source.handle_mode;
		placements.push_back(placement);
	}
	_commit_key_placements(TTR("Animation Duplicate Keys"), placements);
}

bool AnimationTrackEditor::is_key_clipboard_active() const {
	return key_clipboard.keys.size();
}

void AnimationTrackEditor::_set_key_clipboard(int in_top_track, float in_top_time, RBMap<SelectedKey, KeyInfo> &in_keys) {
	key_clipboard.keys.clear();
	key_clipboard.top_track = in_top_track;
	for (RBMap<SelectedKey, KeyInfo>::Element *E = in_keys.back(); E; E = E->prev()) {
		const KeySnapshot source = snapshot_key(*animation.ptr(), E->key().track, E->key().key, E->value().pos);

		KeyClipboard::Key key;
		key.value = source.value;
		key.transition = source.transition;
		key.time = source.time - in_top_time;
		key.track = source.track - in_top_track;
		key.track_type = animation->track_get_type(source.track);
		key.handle_mode = source.handle_mode;
		key_clipboard.keys.push_back(key);
	}
}

void AnimationTrackEditor::_queue_cut_selection() {
	EditorUndoRedoManager *history = EditorUndoRedoManager::get_singleton();
	Animation *anim = animation.ptr();
	history->create_action(TTR("Animation Cut Keys"), UndoRedo::MERGE_DISABLE, anim);
	add_clear_selection(history, this, animation);

	for (RBMap<SelectedKey, KeyInfo>::Element *E = selection.back(); E; E = E->prev()) {
		const KeySnapshot removed = snapshot_key(*anim, E->key().track, E->key().key, E->value().pos);
		history->add_do_method(anim, "track_remove_key_at_time", removed.track, removed.time);
		add_undo_insert(history, this, anim, removed);
	}
	for (RBMap<SelectedKey, KeyInfo>::Element *E = selection.back(); E; E = E->prev()) {
		history->add_undo_method(this, "_select_at_anim", animation, E->key().track, E->value().pos);
	}
	history->commit_action();
}

void AnimationTrackEditor::_anim_copy_keys(bool in_cut) {
	if (!is_selection_active() || animation.is_null()) {
		return;
	}
	int top_track = 0;
	float top_time = 0;
	if (!_find_selection_origin(top_track, top_time)) {
		return;
	}

	_set_key_clipboard(top_track, top_time, selection);
	if (in_cut) {
		_queue_cut_selection();
	}
}

void AnimationTrackEditor::_anim_paste_keys(float in_ofs, bool in_ofs_valid, int in_track) {
	if (!is_key_clipboard_active() || animation.is_null()) {
		return;
	}

	const int start_track = _resolve_start_track(in_track, key_clipboard.top_track);
	bool all_compatible = true;
	for (const KeyClipboard::Key &key : key_clipboard.keys) {
		const int dst_track = key.track + start_track;
		all_compatible = all_compatible && dst_track >= 0 && dst_track < animation->get_track_count() && _is_track_compatible(dst_track, key.value.get_type(), key.track_type);
	}
	RETURN_IF_MSG(!all_compatible, "Paste failed: Not all animation keys were compatible with their target tracks");

	const float insert_pos = _resolve_key_insert_time(in_ofs, in_ofs_valid);
	Vector<KeyPlacement> placements;
	for (const KeyClipboard::Key &key : key_clipboard.keys) {
		KeyPlacement placement;
		placement.track = key.track + start_track;
		placement.time = key.time + insert_pos;
		placement.value = convert_key_for_track(*animation.ptr(), key.track_type, placement.track, key.value);
		placement.transition = key.transition;
		placement.has_handle_mode = key.track_type == Animation::TYPE_BEZIER && animation->track_get_type(placement.track) == Animation::TYPE_BEZIER;
		placement.handle_mode = key.handle_mode;
		placements.push_back(placement);
	}
	_commit_key_placements(TTR("Animation Paste Keys"), placements);
}

bool AnimationTrackEditor::_is_value_track_compatible(int in_target_track_idx, Variant::Type in_source_value_type, Animation::TrackType in_source_track_type) {
	const bool same_type = animation->track_get_type(in_target_track_idx) == in_source_track_type;
	const bool from_vector = in_source_track_type == Animation::TYPE_POSITION_3D || in_source_track_type == Animation::TYPE_SCALE_3D || in_source_track_type == Animation::TYPE_ROTATION_3D;
	const bool from_bezier = in_source_track_type == Animation::TYPE_BEZIER;
	if (!same_type && !from_vector && !from_bezier) {
		return false;
	}

	Variant::Type property_type = Variant::NIL;
	if (find_value_track_property_type(*animation.ptr(), in_target_track_idx, property_type)) {
		return property_type == (from_bezier ? Variant::FLOAT : in_source_value_type);
	}
	if (animation->track_get_key_count(in_target_track_idx) > 0) {
		return animation->track_get_key_value(in_target_track_idx, 0).get_type() == in_source_value_type;
	}
	// The track has no keys and no known property, so its type is still open.
	return true;
}

bool AnimationTrackEditor::_is_track_compatible(int in_target_track_idx, Variant::Type in_source_value_type, Animation::TrackType in_source_track_type) {
	if (animation.is_null()) {
		return false;
	}

	const Animation::TrackType target_type = animation->track_get_type(in_target_track_idx);
	switch (target_type) {
		case Animation::TYPE_POSITION_3D:
		case Animation::TYPE_SCALE_3D:
			return in_source_value_type == Variant::VECTOR3;
		case Animation::TYPE_ROTATION_3D:
			return in_source_value_type == Variant::QUATERNION;
		case Animation::TYPE_BEZIER:
			return target_type == in_source_track_type || in_source_value_type == Variant::FLOAT;
		case Animation::TYPE_VALUE:
			return _is_value_track_compatible(in_target_track_idx, in_source_value_type, in_source_track_type);
		default:
			// Animation, audio, method and blend shape tracks only take their own kind.
			return target_type == in_source_track_type;
	}
}
