/**************************************************************************/
/*  animation_track_editor_edit_menu.cpp                                  */

#include "core/input/input.h"
#include "editor/animation/animation_bezier_editor.h"
#include "editor/animation/animation_cleanup.h"
#include "editor/animation/animation_key_history.h"
#include "editor/animation/animation_key_ops.h"
#include "editor/animation/animation_player_editor_plugin.h"
#include "editor/animation/animation_timeline_math.h"
#include "editor/animation/animation_track_editor.h"
#include "editor/animation/animation_track_rules.h"
#include "editor/editor_node.h"
#include "editor/editor_string_names.h"
#include "editor/editor_undo_redo_manager.h"
#include "editor/themes/editor_scale.h"
#include "scene/animation/animation_player.h"
#include "scene/resources/audio/audio_stream.h"
#include "scene/ui/check_box.h"
#include "scene/ui/option_button.h"
#include "scene/ui/popup_menu.h"
#include "scene/ui/spin_box.h"
#include "scene/ui/tree.h"

using namespace AnimationKeyHistory;
using namespace AnimationKeyOps;
using namespace AnimationTrackRules;

namespace {

// Samples a track for a bake. A value track holds its last sample at the end, so it stops one step short.
Variant sample_track_for_bake(Animation &in_anim, int in_track, Animation::TrackType in_type, double in_time) {
	switch (in_type) {
		case Animation::TYPE_POSITION_3D: {
			Vector3 position;
			in_anim.try_position_track_interpolate(in_track, in_time, &position);
			return position;
		}
		case Animation::TYPE_ROTATION_3D: {
			Quaternion rotation;
			in_anim.try_rotation_track_interpolate(in_track, in_time, &rotation);
			return rotation;
		}
		case Animation::TYPE_SCALE_3D: {
			Vector3 scale;
			in_anim.try_scale_track_interpolate(in_track, in_time, &scale);
			return scale;
		}
		case Animation::TYPE_BLEND_SHAPE: {
			float weight = 0;
			in_anim.try_blend_shape_track_interpolate(in_track, in_time, &weight);
			return weight;
		}
		default:
			return in_anim.value_track_interpolate(in_track, in_time);
	}
}

bool is_easeable_track(Animation::TrackType in_type) {
	return in_type == Animation::TYPE_VALUE || in_type == Animation::TYPE_POSITION_3D || in_type == Animation::TYPE_ROTATION_3D || in_type == Animation::TYPE_SCALE_3D || in_type == Animation::TYPE_BLEND_SHAPE;
}

} //namespace

void AnimationTrackEditor::_edit_menu_about_to_popup() {
	AnimationPlayer *player = AnimationPlayerEditor::get_singleton()->get_player();
	PopupMenu *popup = edit->get_popup();
	popup->set_item_disabled(popup->get_item_index(EDIT_ADD_RESET_KEY), !can_add_reset_key() || animation == player->get_animation(SCENE_NAME(RESET)));
	popup->set_item_disabled(popup->get_item_index(EDIT_APPLY_RESET), !player->can_apply_reset());

	bool has_audio_stream = false;
	for (const KeyValue<SelectedKey, KeyInfo> &E : selection) {
		if (_get_selected_audio_stream(E.key).is_valid()) {
			has_audio_stream = true;
			break;
		}
	}
	popup->set_item_disabled(popup->get_item_index(EDIT_SET_START_OFFSET), !has_audio_stream);
	popup->set_item_disabled(popup->get_item_index(EDIT_SET_END_OFFSET), !has_audio_stream);
}

void AnimationTrackEditor::goto_prev_step(bool in_from_mouse_event) {
	if (animation.is_null()) {
		return;
	}
	// The default Shift shortcut must not trigger the precise step, so only mouse events do.
	const float goto_step = AnimationTimelineMath::get_goto_step(animation->get_step(), in_from_mouse_event && Input::get_singleton()->is_key_pressed(Key::SHIFT));
	const float position = AnimationTimelineMath::get_previous_step_position(timeline->get_play_position(), goto_step);
	set_anim_pos(position);
	_timeline_changed(position, false);
}

void AnimationTrackEditor::goto_next_step(bool in_from_mouse_event, bool in_timeline_only) {
	if (animation.is_null()) {
		return;
	}
	const float goto_step = AnimationTimelineMath::get_goto_step(animation->get_step(), in_from_mouse_event && Input::get_singleton()->is_key_pressed(Key::SHIFT));
	const float position = AnimationTimelineMath::get_next_step_position(timeline->get_play_position(), goto_step, animation->get_length());
	set_anim_pos(position);
	_timeline_changed(position, in_timeline_only);
}

void AnimationTrackEditor::_add_track_copy_row(TreeItem *in_parent, int in_track) {
	EntityPath path = animation->track_get_path(in_track);
	Entity *node = root ? root->get_entity_or_null(path) : nullptr;

	String text;
	Ref<Texture2D> icon = get_editor_theme_icon(CACHED_NAME("Entity"));
	if (node) {
		if (has_theme_icon(node->get_class(), EditorStringName(EditorIcons))) {
			icon = get_editor_theme_icon(node->get_class());
		}

		text = node->get_name();
		const Vector<StringName> subnames = path.get_subnames();
		for (const StringName &subname : subnames) {
			text += ".";
			text += subname;
		}
		// The clipboard keeps the full scene path, so the track can be pasted into another scene.
		path = EntityPath(node->get_path().get_names(), path.get_subnames(), true);
	} else {
		text = String(path);
		const int separator = text.find_char(':');
		if (separator != -1) {
			text = text.substr(separator + 1);
		}
	}

	const String type_label = get_copy_dialog_type_label(animation->track_get_type(in_track));
	if (!type_label.is_empty()) {
		text += vformat(" (%s)", type_label);
	}

	TreeItem *item = track_copy_select->create_item(in_parent);
	item->set_editable(0, true);
	item->set_selectable(0, true);
	item->set_cell_mode(0, TreeItem::CELL_MODE_CHECK);
	item->set_icon(0, icon);
	item->set_text(0, text);
	Dictionary item_meta;
	item_meta["track_idx"] = in_track;
	item_meta["path"] = path;
	item->set_metadata(0, item_meta);
}

void AnimationTrackEditor::_fill_track_copy_dialog() {
	track_copy_select->clear();
	TreeItem *tree_root = track_copy_select->create_item();
	for (int i = 0; i < animation->get_track_count(); i++) {
		_add_track_copy_row(tree_root, i);
	}
	track_copy_dialog->popup_centered(Size2(350, 500) * EDSCALE);
}

AnimationTrackEditor::TrackClipboard AnimationTrackEditor::_read_track_for_clipboard(int in_track, const EntityPath &in_full_path) const {
	TrackClipboard clip;
	clip.base_path = animation->track_get_path(in_track);
	clip.full_path = in_full_path;
	clip.track_type = animation->track_get_type(in_track);
	clip.interp_type = animation->track_get_interpolation_type(in_track);
	if (clip.track_type == Animation::TYPE_VALUE) {
		clip.update_mode = animation->value_track_get_update_mode(in_track);
	}
	if (clip.track_type == Animation::TYPE_AUDIO) {
		clip.use_blend = animation->audio_track_is_use_blend(in_track);
	}
	clip.loop_wrap = animation->track_get_interpolation_loop_wrap(in_track);
	clip.enabled = animation->track_is_enabled(in_track);

	for (int i = 0; i < animation->track_get_key_count(in_track); i++) {
		TrackClipboard::Key key;
		key.time = animation->track_get_key_time(in_track, i);
		key.value = animation->track_get_key_value(in_track, i);
		key.transition = animation->track_get_key_transition(in_track, i);
		clip.keys.push_back(key);
	}
	return clip;
}

void AnimationTrackEditor::_store_track_clipboard() {
	track_clipboard.clear();
	TreeItem *tree_root = track_copy_select->get_root();
	if (!tree_root) {
		return;
	}

	for (TreeItem *item = tree_root->get_first_child(); item; item = item->get_next()) {
		const Dictionary item_meta = item->get_metadata(0);
		const int track = item_meta["track_idx"];
		if (item->is_checked(0) && track >= 0 && track < animation->get_track_count()) {
			track_clipboard.push_back(_read_track_for_clipboard(track, item_meta["path"]));
		}
	}
}

void AnimationTrackEditor::_queue_track_paste(const TrackClipboard &in_clip, int in_new_track) {
	EditorUndoRedoManager *history = EditorUndoRedoManager::get_singleton();
	Animation *anim = animation.ptr();
	history->add_do_method(anim, "add_track", in_clip.track_type);

	// A track whose node exists in this scene is rewritten relative to the scene root.
	EntityPath path = in_clip.base_path;
	Entity *existing = root ? root->get_entity_or_null(in_clip.full_path) : nullptr;
	if (existing) {
		path = EntityPath(root->get_path_to(existing).get_names(), in_clip.full_path.get_subnames(), false);
	}

	history->add_do_method(anim, "track_set_path", in_new_track, path);
	history->add_do_method(anim, "track_set_interpolation_type", in_new_track, in_clip.interp_type);
	history->add_do_method(anim, "track_set_interpolation_loop_wrap", in_new_track, in_clip.loop_wrap);
	history->add_do_method(anim, "track_set_enabled", in_new_track, in_clip.enabled);
	if (in_clip.track_type == Animation::TYPE_VALUE) {
		history->add_do_method(anim, "value_track_set_update_mode", in_new_track, in_clip.update_mode);
	}
	if (in_clip.track_type == Animation::TYPE_AUDIO) {
		history->add_do_method(anim, "audio_track_set_use_blend", in_new_track, in_clip.use_blend);
	}
	for (const TrackClipboard::Key &key : in_clip.keys) {
		history->add_do_method(anim, "track_insert_key", in_new_track, key.time, key.value, key.transition);
	}
}

void AnimationTrackEditor::_paste_track_clipboard() {
	if (track_clipboard.is_empty()) {
		EditorNode::get_singleton()->show_warning(TTR("Clipboard is empty!"));
		return;
	}

	EditorUndoRedoManager *history = EditorUndoRedoManager::get_singleton();
	history->create_action(TTR("Paste Tracks"));
	int new_track = animation->get_track_count();
	for (const TrackClipboard &clip : track_clipboard) {
		_queue_track_paste(clip, new_track);
		// Every undo removes the track that the first paste added at the old end.
		history->add_undo_method(animation.ptr(), "remove_track", animation->get_track_count());
		new_track++;
	}
	history->commit_action();
}

void AnimationTrackEditor::_open_scale_dialog(bool in_from_cursor) {
	scale_dialog->popup_centered(Size2(200, 100) * EDSCALE);
	scale->get_line_edit()->grab_focus();
	scale_from_cursor = in_from_cursor;
}

bool AnimationTrackEditor::_get_selection_time_bounds(float &out_first, float &out_last) const {
	if (selection.is_empty()) {
		return false;
	}
	float first = 1e20;
	float last = -1e20;
	for (const KeyValue<SelectedKey, KeyInfo> &E : selection) {
		const float time = animation->track_get_key_time(E.key.track, E.key.key);
		first = time < first ? time : first;
		last = time > last ? time : last;
	}
	out_first = first;
	out_last = last;
	return true;
}

void AnimationTrackEditor::_scale_selected_keys() {
	float first = 0;
	float last = 0;
	if (!_get_selection_time_bounds(first, last)) {
		return;
	}

	KeyScale key_scale;
	key_scale.from = first;
	key_scale.length = last - first;
	key_scale.pivot = scale_from_cursor ? timeline->get_play_position() : first;
	key_scale.factor = scale->get_value();
	RETURN_IF_MSG(key_scale.factor == 0, "Can't scale to 0.");

	EditorUndoRedoManager *history = EditorUndoRedoManager::get_singleton();
	history->create_action(TTR("Animation Scale Keys"));

	KeyRelocation plan;
	plan.land = [key_scale](float in_pos) { return get_scaled_time(in_pos, key_scale); };
	plan.probe = [key_scale](float in_pos) { return get_overlap_probe_time(in_pos, key_scale); };
	// A key that is scaled to before time zero is dropped from the selection.
	plan.min_reselect_time = 0;
	_queue_key_relocation(plan);

	add_redraw_tracks(history, this);
	history->commit_action();
}

Ref<AudioStream> AnimationTrackEditor::_get_selected_audio_stream(const SelectedKey &in_key) const {
	if (animation->track_get_type(in_key.track) != Animation::TYPE_AUDIO) {
		return Ref<AudioStream>();
	}
	return animation->audio_track_get_key_stream(in_key.track, in_key.key);
}

void AnimationTrackEditor::_set_start_offsets() {
	EditorUndoRedoManager *history = EditorUndoRedoManager::get_singleton();
	history->create_action(TTR("Animation Set Start Offset"), UndoRedo::MERGE_ENDS);
	Animation *anim = animation.ptr();

	for (const KeyValue<SelectedKey, KeyInfo> &E : selection) {
		const Ref<AudioStream> stream = _get_selected_audio_stream(E.key);
		if (stream.is_null()) {
			continue;
		}
		const int track = E.key.track;
		const real_t previous_offset = anim->audio_track_get_key_start_offset(track, E.key.key);
		const double previous_time = anim->track_get_key_time(track, E.key.key);
		const OffsetChange change = get_start_offset_change(stream->get_length(), anim->audio_track_get_key_end_offset(track, E.key.key), previous_offset, previous_time, timeline->get_play_position());
		if (!change.fits || anim->track_find_key(track, change.time, Animation::FIND_MODE_EXACT) >= 0) {
			continue;
		}

		history->add_do_method(anim, "audio_track_set_key_start_offset", track, E.key.key, change.offset);
		history->add_do_method(anim, "track_set_key_time", track, E.key.key, change.time);
		history->add_undo_method(anim, "track_set_key_time", track, E.key.key, previous_time);
		history->add_undo_method(anim, "audio_track_set_key_start_offset", track, E.key.key, previous_offset);
	}
	add_clear_selection(history, this, animation);
	history->commit_action();
}

void AnimationTrackEditor::_set_end_offsets() {
	EditorUndoRedoManager *history = EditorUndoRedoManager::get_singleton();
	history->create_action(TTR("Animation Set End Offset"), UndoRedo::MERGE_ENDS);
	Animation *anim = animation.ptr();

	for (const KeyValue<SelectedKey, KeyInfo> &E : selection) {
		const Ref<AudioStream> stream = _get_selected_audio_stream(E.key);
		if (stream.is_null()) {
			continue;
		}
		const int track = E.key.track;
		const real_t previous_offset = anim->audio_track_get_key_end_offset(track, E.key.key);
		const OffsetChange change = get_end_offset_change(stream->get_length(), anim->audio_track_get_key_start_offset(track, E.key.key), anim->track_get_key_time(track, E.key.key), timeline->get_play_position());
		if (!change.fits) {
			continue;
		}

		history->add_do_method(anim, "audio_track_set_key_end_offset", track, E.key.key, change.offset);
		history->add_undo_method(anim, "audio_track_set_key_end_offset", track, E.key.key, previous_offset);
	}
	add_clear_selection(history, this, animation);
	history->commit_action();
}

void AnimationTrackEditor::_queue_track_easing(EditorUndoRedoManager *in_history, int in_track, const Vector<int> &in_keys, const EaseSettings &in_settings) {
	EaseSettings settings = in_settings;
	settings.angles = is_angle_interpolation(animation->track_get_interpolation_type(in_track));

	Vector<TimedValue> generated;
	for (int i = 0; i + 1 < in_keys.size(); i++) {
		// Only keys that are neighbors on the track are eased between.
		if (in_keys[i] + 1 != in_keys[i + 1]) {
			continue;
		}
		append_easing_keys(animation->track_get_key_time(in_track, in_keys[i]), animation->track_get_key_time(in_track, in_keys[i + 1]), animation->track_get_key_value(in_track, in_keys[i]), animation->track_get_key_value(in_track, in_keys[i + 1]), settings, generated);
	}

	for (const TimedValue &key : generated) {
		in_history->add_do_method(animation.ptr(), "track_insert_key", in_track, key.time, key.value);
		in_history->add_undo_method(animation.ptr(), "track_remove_key_at_time", in_track, key.time);
	}
}

void AnimationTrackEditor::_make_easing_keys() {
	EditorUndoRedoManager *history = EditorUndoRedoManager::get_singleton();
	history->create_action(TTR("Make Easing Keys"));

	EaseSettings settings;
	settings.transition = static_cast<Tween::TransitionType>(transition_selection->get_selected_id());
	settings.ease = static_cast<Tween::EaseType>(ease_selection->get_selected_id());
	const float fps = ease_fps->get_value();
	settings.step = 1.0 / fps;

	// The selection is ordered by track and then by key, so each list is sorted.
	RBMap<int, Vector<int>> keys_by_track;
	for (const KeyValue<SelectedKey, KeyInfo> &E : selection) {
		if (is_easeable_track(animation->track_get_type(E.key.track))) {
			keys_by_track[E.key.track].push_back(E.key.key);
		}
	}
	for (const KeyValue<int, Vector<int>> &entry : keys_by_track) {
		_queue_track_easing(history, entry.key, entry.value, settings);
	}

	add_clear_selection(history, this, animation);
	add_redraw_tracks(history, this);
	history->commit_action();
	_update_key_edit();
}

void AnimationTrackEditor::_run_key_action(int in_option) {
	const bool in_bezier_editor = bezier_mc->is_visible();
	switch (in_option) {
		case EDIT_DUPLICATE_SELECTED_KEYS:
			if (in_bezier_editor) {
				bezier_edit->duplicate_selected_keys(-1.0, false);
			} else {
				_anim_duplicate_keys(-1.0, false, -1.0);
			}
			break;
		case EDIT_CUT_KEYS:
		case EDIT_COPY_KEYS:
			if (in_bezier_editor) {
				bezier_edit->copy_selected_keys(in_option == EDIT_CUT_KEYS);
			} else {
				_anim_copy_keys(in_option == EDIT_CUT_KEYS);
			}
			break;
		case EDIT_DELETE_SELECTION:
			if (in_bezier_editor) {
				bezier_edit->delete_selection();
			} else {
				_delete_selected_keys();
			}
			break;
	}
}

void AnimationTrackEditor::_delete_selected_keys() {
	if (selection.is_empty()) {
		return;
	}

	EditorUndoRedoManager *history = EditorUndoRedoManager::get_singleton();
	history->create_action(TTR("Animation Delete Keys"));
	Animation *anim = animation.ptr();
	for (RBMap<SelectedKey, KeyInfo>::Element *E = selection.back(); E; E = E->prev()) {
		history->add_do_method(anim, "track_remove_key", E->key().track, E->key().key);
		add_undo_insert(history, this, anim, snapshot_key(*anim, E->key().track, E->key().key, E->get().pos));
	}
	add_clear_selection(history, this, animation);
	add_redraw_tracks(history, this);
	history->commit_action();
	_update_key_edit();
}

void AnimationTrackEditor::_move_selection_to_cursor(float in_anchor_time) {
	_move_selection_begin();
	_move_selection(timeline->get_play_position() - in_anchor_time);
	_move_selection_commit();
}

void AnimationTrackEditor::_move_first_key_to_cursor() {
	float first = 0;
	float last = 0;
	if (!moving_selection && _get_selection_time_bounds(first, last)) {
		_move_selection_to_cursor(first);
	}
}

void AnimationTrackEditor::_move_last_key_to_cursor() {
	float first = 0;
	float last = 0;
	if (!moving_selection && _get_selection_time_bounds(first, last)) {
		_move_selection_to_cursor(last);
	}
}

void AnimationTrackEditor::_queue_reset_key(const Ref<Animation> &in_reset, const SelectedKey &in_key, int &io_reset_tracks) {
	EditorUndoRedoManager *history = EditorUndoRedoManager::get_singleton();
	Animation *reset = in_reset.ptr();
	const EntityPath &path = animation->track_get_path(in_key.track);

	int dst_track = -1;
	for (int i = 0; i < reset->get_track_count(); i++) {
		if (reset->track_get_path(i) == path) {
			dst_track = i;
			break;
		}
	}

	int existing_key = -1;
	if (dst_track == -1) {
		// Tracks added in this action come after the ones the RESET animation already has.
		dst_track = io_reset_tracks++;
		history->add_do_method(reset, "add_track", animation->track_get_type(in_key.track));
		history->add_do_method(reset, "track_set_path", dst_track, path);
		history->add_undo_method(reset, "remove_track", dst_track);
	} else {
		existing_key = reset->track_find_key(dst_track, 0, Animation::FIND_MODE_APPROX);
	}

	if (animation->track_get_type(in_key.track) == Animation::TYPE_VALUE) {
		history->add_do_method(reset, "value_track_set_update_mode", dst_track, animation->value_track_get_update_mode(in_key.track));
	}
	history->add_do_method(reset, "track_set_interpolation_type", dst_track, animation->track_get_interpolation_type(in_key.track));
	history->add_do_method(reset, "track_set_interpolation_loop_wrap", dst_track, animation->track_get_interpolation_loop_wrap(in_key.track));

	KeySnapshot reset_key = snapshot_key(*animation.ptr(), in_key.track, in_key.key, 0);
	reset_key.track = dst_track;
	add_do_insert(history, this, reset, reset_key);
	history->add_undo_method(reset, "track_remove_key_at_time", dst_track, 0);

	if (existing_key != -1) {
		add_undo_insert(history, this, reset, snapshot_key(*reset, dst_track, existing_key, 0));
	}
}

void AnimationTrackEditor::_add_reset_keys() {
	EditorUndoRedoManager *history = EditorUndoRedoManager::get_singleton();
	history->create_action(TTR("Animation Add RESET Keys"));

	const Ref<Animation> reset = _create_and_get_reset_animation();
	int reset_tracks = reset->get_track_count();
	HashSet<int> tracks_done;
	for (const KeyValue<SelectedKey, KeyInfo> &E : selection) {
		// One key per track is enough, and only tracks that hold a property have a rest pose.
		if (!is_resettable(animation->track_get_type(E.key.track)) || tracks_done.has(E.key.track)) {
			continue;
		}
		tracks_done.insert(E.key.track);
		_queue_reset_key(reset, E.key, reset_tracks);
	}

	add_clear_selection(history, this, animation);
	add_redraw_tracks(history, this);
	history->commit_action();
}

bool AnimationTrackEditor::_is_bakeable_track(int in_track) const {
	const Animation::TrackType type = animation->track_get_type(in_track);
	const bool wanted = (bake_trs->is_pressed() && (type == Animation::TYPE_POSITION_3D || type == Animation::TYPE_ROTATION_3D || type == Animation::TYPE_SCALE_3D)) ||
			(bake_blendshape->is_pressed() && type == Animation::TYPE_BLEND_SHAPE) ||
			(bake_value->is_pressed() && type == Animation::TYPE_VALUE);
	// Nearest interpolation has nothing in between to bake.
	return wanted && !animation->track_is_compressed(in_track) && animation->track_get_interpolation_type(in_track) != Animation::INTERPOLATION_NEAREST;
}

void AnimationTrackEditor::_queue_bake_track(EditorUndoRedoManager *in_history, int in_track, double in_length, double in_step) {
	Animation *anim = animation.ptr();
	const Animation::TrackType type = anim->track_get_type(in_track);
	const Animation::InterpolationType original_interpolation = anim->track_get_interpolation_type(in_track);

	Vector<TimedValue> samples;
	for (const double time : get_bake_times(in_length, in_step, type != Animation::TYPE_VALUE)) {
		TimedValue sample;
		sample.time = time;
		sample.value = sample_track_for_bake(*anim, in_track, type, time);
		samples.append(sample);
	}

	const int old_key_count = anim->track_get_key_count(in_track);
	for (int key = old_key_count - 1; key >= 0; key--) {
		in_history->add_do_method(anim, "track_remove_key", in_track, key);
	}

	in_history->add_do_method(anim, "track_set_interpolation_type", in_track, is_angle_interpolation(original_interpolation) ? Animation::INTERPOLATION_LINEAR_ANGLE : Animation::INTERPOLATION_LINEAR);
	for (int i = samples.size() - 1; i >= 0; i--) {
		in_history->add_do_method(anim, "track_insert_key", in_track, samples[i].time, samples[i].value);
		in_history->add_undo_method(anim, "track_remove_key_at_time", in_track, samples[i].time);
	}

	in_history->add_undo_method(anim, "track_set_interpolation_type", in_track, original_interpolation);
	for (int key = old_key_count - 1; key >= 0; key--) {
		in_history->add_undo_method(anim, "track_insert_key", in_track, anim->track_get_key_time(in_track, key), anim->track_get_key_value(in_track, key), anim->track_get_key_transition(in_track, key));
	}
}

void AnimationTrackEditor::_bake_animation() {
	EditorUndoRedoManager *history = EditorUndoRedoManager::get_singleton();
	history->create_action(TTR("Bake Animation as Linear Keys"));

	// The extra epsilon keeps the sample at the very end.
	const double length = animation->get_length() + CMP_EPSILON;
	const float fps = bake_fps->get_value();
	for (int i = 0; i < animation->get_track_count(); i++) {
		if (_is_bakeable_track(i)) {
			_queue_bake_track(history, i, length, 1.0 / fps);
		}
	}

	add_clear_selection(history, this, animation);
	add_redraw_tracks(history, this);
	history->commit_action();
	_update_key_edit();
}

void AnimationTrackEditor::_optimize_animation() {
	animation->optimize(optimize_velocity_error->get_value(), optimize_angular_error->get_value(), optimize_precision_error->get_value());
	_redraw_tracks();
	_update_key_edit();
	_forget_undo_history();
}

void AnimationTrackEditor::_forget_undo_history() {
	EditorUndoRedoManager *history = EditorUndoRedoManager::get_singleton();
	history->clear_history(history->get_history_id_for_object(animation.ptr()));
	history->clear_history(history->get_history_id_for_object(this));
}

bool AnimationTrackEditor::_cleanup_track(Animation &in_anim, int in_track) {
	const EntityPath path = in_anim.track_get_path(in_track);
	if (!root->has_entity_and_resource(path)) {
		return false;
	}

	Ref<Resource> resource;
	Vector<StringName> leftover_path;
	Entity *node = root->get_entity_and_resource(path, resource, leftover_path);
	Object *target = resource.is_valid() ? static_cast<Object *>(resource.ptr()) : static_cast<Object *>(node);

	if (!target && cleanup_tracks->is_pressed()) {
		in_anim.remove_track(in_track);
		return true;
	}
	if (cleanup_keys_with_trimming_head->is_pressed()) {
		AnimationCleanup::trim_before_start(in_anim, in_track);
	}
	if (cleanup_keys_with_trimming_end->is_pressed()) {
		AnimationCleanup::trim_past_end(in_anim, in_track);
	}

	if (!target || in_anim.track_get_type(in_track) != Animation::TYPE_VALUE || !cleanup_keys->is_pressed()) {
		return false;
	}
	bool property_exists = false;
	const Variant::Type property_type = target->get_static_property_type_indexed(leftover_path, &property_exists);
	if (!property_exists) {
		return false;
	}

	AnimationCleanup::remove_unconvertible_keys(in_anim, in_track, property_type);
	if (in_anim.track_get_key_count(in_track) == 0 && cleanup_tracks->is_pressed()) {
		in_anim.remove_track(in_track);
		return true;
	}
	return false;
}

void AnimationTrackEditor::_cleanup_animation(Ref<Animation> in_animation) {
	_clear_selection();
	for (int i = 0; i < in_animation->get_track_count(); i++) {
		if (_cleanup_track(*in_animation.ptr(), i)) {
			i--;
		}
	}

	_forget_undo_history();
	_update_tracks();
}

void AnimationTrackEditor::_cleanup_animations() {
	if (!cleanup_all->is_pressed()) {
		_cleanup_animation(animation);
		return;
	}
	AnimationPlayer *player = AnimationPlayerEditor::get_singleton()->get_player();
	for (const StringName &name : player->get_sorted_animation_list()) {
		_cleanup_animation(player->get_animation(name));
	}
}

void AnimationTrackEditor::_edit_menu_pressed(int in_option) {
	AnimationPlayerEditor *player_editor = AnimationPlayerEditor::get_singleton();
	switch (in_option) {
		case EDIT_COPY_TRACKS:
			_fill_track_copy_dialog();
			break;
		case EDIT_COPY_TRACKS_CONFIRM:
			_store_track_clipboard();
			break;
		case EDIT_PASTE_TRACKS:
			_paste_track_clipboard();
			break;
		case EDIT_SCALE_SELECTION:
			_open_scale_dialog(false);
			break;
		case EDIT_SCALE_FROM_CURSOR:
			_open_scale_dialog(true);
			break;
		case EDIT_SCALE_CONFIRM:
			_scale_selected_keys();
			break;
		case EDIT_SET_START_OFFSET:
			_set_start_offsets();
			break;
		case EDIT_SET_END_OFFSET:
			_set_end_offsets();
			break;
		case EDIT_EASE_SELECTION:
			ease_dialog->popup_centered(Size2(200, 100) * EDSCALE);
			break;
		case EDIT_EASE_CONFIRM:
			_make_easing_keys();
			break;
		case EDIT_DUPLICATE_SELECTED_KEYS:
		case EDIT_CUT_KEYS:
		case EDIT_COPY_KEYS:
		case EDIT_DELETE_SELECTION:
			_run_key_action(in_option);
			break;
		case EDIT_PASTE_KEYS:
			_anim_paste_keys(-1.0, false, -1.0);
			break;
		case EDIT_MOVE_FIRST_SELECTED_KEY_TO_CURSOR:
			_move_first_key_to_cursor();
			break;
		case EDIT_MOVE_LAST_SELECTED_KEY_TO_CURSOR:
			_move_last_key_to_cursor();
			break;
		case EDIT_ADD_RESET_KEY:
			_add_reset_keys();
			break;
		case EDIT_GOTO_NEXT_STEP_TIMELINE_ONLY:
		case EDIT_GOTO_NEXT_STEP:
			goto_next_step(false, in_option == EDIT_GOTO_NEXT_STEP_TIMELINE_ONLY);
			break;
		case EDIT_GOTO_PREV_STEP:
			goto_prev_step(false);
			break;
		case EDIT_GOTO_NEXT_KEYFRAME:
			player_editor->go_to_nearest_keyframe(false);
			break;
		case EDIT_GOTO_PREV_KEYFRAME:
			player_editor->go_to_nearest_keyframe(true);
			break;
		case EDIT_APPLY_RESET:
			player_editor->get_player()->apply_reset(true);
			break;
		case EDIT_BAKE_ANIMATION:
			bake_dialog->popup_centered(Size2(200, 100) * EDSCALE);
			break;
		case EDIT_BAKE_ANIMATION_CONFIRM:
			_bake_animation();
			break;
		case EDIT_OPTIMIZE_ANIMATION:
			optimize_dialog->popup_centered(Size2(250, 180) * EDSCALE);
			break;
		case EDIT_OPTIMIZE_ANIMATION_CONFIRM:
			_optimize_animation();
			break;
		case EDIT_CLEAN_UP_ANIMATION:
			cleanup_dialog->popup_centered(Size2(300, 0) * EDSCALE);
			break;
		case EDIT_CLEAN_UP_ANIMATION_CONFIRM:
			_cleanup_animations();
			break;
	}
}
