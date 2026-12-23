/**************************************************************************/
/*  animation_track_editor_key_edit.cpp                                   */

#include "core/error/error_macros.h"
#include "core/object/class_registry.h"
#include "core/string/translation_system.h"
#include "editor/animation/animation_key_edit_support.h"
#include "editor/animation/animation_player_editor_plugin.h"
#include "editor/animation/animation_track_editor.h"
#include "editor/editor_node.h"
#include "editor/editor_undo_redo_manager.h"
#include "scene/animation/animation_player.h"
#include "scene/resources/audio/audio_stream.h"
#include "scene/stage/stage.h"

using namespace AnimationKeyEditSupport;

namespace {

// A path picked in the inspector is relative to the stage root. Keys store it relative to the edited node.
void rebase_entity_path(Variant &io_value, const EntityPath &in_base) {
	const EntityPath picked = io_value;
	if (picked == EntityPath()) {
		return;
	}

	Entity *root = EditorNode::get_singleton()->get_stage()->get_root();
	Entity *picked_node = root->get_entity_or_null(picked);
	RETURN_IF_NULL(picked_node);

	Entity *edited_node = root->get_entity_or_null(in_base);
	RETURN_IF_NULL(edited_node);

	io_value = edited_node->get_path_to(picked_node);
}

void queue_player_refresh(EditorUndoRedoManager *in_undo_redo) {
	AnimationPlayerEditor *player_editor = AnimationPlayerEditor::get_singleton();
	if (player_editor) {
		in_undo_redo->add_do_method(player_editor, "_animation_update_key_frame");
		in_undo_redo->add_undo_method(player_editor, "_animation_update_key_frame");
	}
}

void append_bezier_properties(List<PropertyInfo> *out_list, Animation::HandleMode in_mode, bool in_lock_handles) {
	// A linear key has no handles of its own, so the inspector shows them but does not let them change.
	uint32_t handle_usage = PROPERTY_USAGE_DEFAULT;
	if (in_lock_handles && in_mode == Animation::HANDLE_MODE_LINEAR) {
		handle_usage |= PROPERTY_USAGE_READ_ONLY;
	}
	out_list->push_back(PropertyInfo(Variant::FLOAT, "value"));
	out_list->push_back(PropertyInfo(Variant::VECTOR2, "in_handle", PROPERTY_HINT_NONE, "", handle_usage));
	out_list->push_back(PropertyInfo(Variant::VECTOR2, "out_handle", PROPERTY_HINT_NONE, "", handle_usage));
	out_list->push_back(PropertyInfo(Variant::INT, "handle_mode", PROPERTY_HINT_ENUM, "Free,Linear,Balanced,Mirrored"));
}

void append_transform_property(List<PropertyInfo> *out_list, Animation::TrackType in_type) {
	switch (in_type) {
		case Animation::TYPE_POSITION_3D:
			out_list->push_back(PropertyInfo(Variant::VECTOR3, "position"));
			break;
		case Animation::TYPE_ROTATION_3D:
			out_list->push_back(PropertyInfo(Variant::QUATERNION, "rotation"));
			break;
		case Animation::TYPE_SCALE_3D:
			out_list->push_back(PropertyInfo(Variant::VECTOR3, "scale"));
			break;
		default:
			break;
	}
}

bool is_transform_track(Animation::TrackType in_type) {
	return in_type == Animation::TYPE_POSITION_3D || in_type == Animation::TYPE_ROTATION_3D || in_type == Animation::TYPE_SCALE_3D;
}

// What `AnimationTrackKeyEdit` hands to the undo stack for one inspector edit.
struct KeyChangeSpec {
	String title;
	UndoRedo::MergeMode merge = UndoRedo::MERGE_ENDS;
	SetterChange setter;
	bool refreshes_player = false;
};

void commit_key_change(AnimationTrackKeyEdit &io_owner, const KeyChangeSpec &in_change) {
	EditorUndoRedoManager *undo_redo = EditorUndoRedoManager::get_singleton();
	io_owner.setting = true;
	undo_redo->create_action(in_change.title, in_change.merge);
	queue_setter_change(undo_redo, in_change.setter);
	undo_redo->add_do_method(&io_owner, "_update_obj", io_owner.animation);
	undo_redo->add_undo_method(&io_owner, "_update_obj", io_owner.animation);
	if (in_change.refreshes_player) {
		queue_player_refresh(undo_redo);
	}
	undo_redo->commit_action();
	io_owner.setting = false;
}

// What the multi-key inspector learns from the selected keys before it lists rows.
struct SelectionShape {
	int first_track = -1;
	int first_key = -1;
	bool same_track_type = true;
	bool same_key_type = true;
	bool valid = true;
};

} //namespace

void AnimationTrackKeyEdit::register_members() {
	ClassRegistry::bind_method(D_METHOD("_update_obj"), &AnimationTrackKeyEdit::_update_obj);
	ClassRegistry::bind_method(D_METHOD("_key_ofs_changed"), &AnimationTrackKeyEdit::_key_ofs_changed);
	ClassRegistry::bind_method(D_METHOD("_hide_script_from_inspector"), &AnimationTrackKeyEdit::_hide_script_from_inspector);
	ClassRegistry::bind_method(D_METHOD("_hide_metadata_from_inspector"), &AnimationTrackKeyEdit::_hide_metadata_from_inspector);
	ClassRegistry::bind_method(D_METHOD("get_root_path"), &AnimationTrackKeyEdit::get_root_path);
	ClassRegistry::bind_method(D_METHOD("_dont_undo_redo"), &AnimationTrackKeyEdit::_dont_undo_redo);
	ClassRegistry::bind_method(D_METHOD("_is_read_only"), &AnimationTrackKeyEdit::_is_read_only);
}

void AnimationTrackKeyEdit::_fix_node_path(Variant &value) {
	rebase_entity_path(value, base);
}

void AnimationTrackKeyEdit::_update_obj(const Ref<Animation> &in_anim) {
	if (setting || animation != in_anim) {
		return;
	}
	notify_change();
}

void AnimationTrackKeyEdit::_key_ofs_changed(const Ref<Animation> &in_anim, float from, float to) {
	if (animation != in_anim || from != key_ofs) {
		return;
	}

	key_ofs = to;
	if (!setting) {
		notify_change();
	}
}

bool AnimationTrackKeyEdit::_set_method_key(int in_key, const String &in_name, const Variant &in_value) {
	const Dictionary old_key = animation->track_get_key_value(track, in_key);
	MethodKeyEdit edit;
	if (!edit_method_key(old_key, in_name, in_value, [this](Variant &io_path) { _fix_node_path(io_path); }, edit)) {
		return false;
	}

	KeyChangeSpec change;
	change.title = get_action_title(ActionTitle::CALL, false);
	change.merge = edit.mergeable ? UndoRedo::MERGE_ENDS : UndoRedo::MERGE_DISABLE;
	change.setter = { { animation.ptr(), track, in_key }, "track_set_key_value", edit.next, old_key };
	commit_key_change(*this, change);

	if (edit.rebuild_inspector) {
		notify_change();
	}
	return true;
}

bool AnimationTrackKeyEdit::_set_handle_mode(int in_key, const Variant &in_mode) {
	EditorUndoRedoManager *undo_redo = EditorUndoRedoManager::get_singleton();
	setting = true;
	undo_redo->create_action(TTR("Animation Change Keyframe Value"), UndoRedo::MERGE_ENDS, animation.ptr());
	queue_handle_mode_change(undo_redo, editor, { animation.ptr(), track, in_key }, in_mode);
	undo_redo->add_do_method(this, "_update_obj", animation);
	undo_redo->add_undo_method(this, "_update_obj", animation);
	queue_player_refresh(undo_redo);
	undo_redo->commit_action();
	setting = false;
	return true;
}

bool AnimationTrackKeyEdit::_set(const StringName &in_name_arg, const Variant &in_value) {
	const int key = animation->track_find_key(track, key_ofs, Animation::FIND_MODE_APPROX);
	RETURN_VALUE_IF(key == -1, false);

	const String name = in_name_arg;
	const KeyRef target = { animation.ptr(), track, key };

	if (name == "easing") {
		KeyChangeSpec change;
		change.title = get_action_title(ActionTitle::TRANSITION, false);
		change.setter = { target, "track_set_key_transition", float(in_value), animation->track_get_key_transition(track, key) };
		change.refreshes_player = true;
		commit_key_change(*this, change);
		return true;
	}

	const Animation::TrackType type = animation->track_get_type(track);
	if (is_transform_track(type)) {
		if (!is_transform_property(name)) {
			return false;
		}
		KeyChangeSpec change;
		change.title = get_transform_action_title(type, false);
		change.merge = UndoRedo::MERGE_DISABLE;
		change.setter = { target, "track_set_key_value", in_value, animation->track_get_key_value(track, key) };
		commit_key_change(*this, change);
		return true;
	}
	if (type == Animation::TYPE_METHOD) {
		return _set_method_key(key, name, in_value);
	}
	if (type == Animation::TYPE_BEZIER && name == "handle_mode") {
		return _set_handle_mode(key, in_value);
	}

	const SimpleSetter *simple = find_simple_setter(type, name);
	if (!simple) {
		return false;
	}

	Variant next = in_value;
	if (simple->rebases_entity_path && next.get_type() == Variant::ENTITY_PATH) {
		_fix_node_path(next);
	}
	Variant previous;
	read_property(*animation.ptr(), track, key, name, previous);

	KeyChangeSpec change;
	change.title = get_action_title(ActionTitle::KEYFRAME_VALUE, false);
	change.setter = { target, simple->setter, next, previous };
	change.refreshes_player = simple->refreshes_player;
	commit_key_change(*this, change);

	if (type == Animation::TYPE_AUDIO && name == "stream") {
		// The offset sliders are limited by the stream length, so they need a refresh.
		notify_change();
	}
	return true;
}

bool AnimationTrackKeyEdit::_get(const StringName &in_name_arg, Variant &out_ret) const {
	const int key = animation->track_find_key(track, key_ofs, Animation::FIND_MODE_APPROX);
	RETURN_VALUE_IF(key == -1, false);

	return read_property(*animation.ptr(), track, key, in_name_arg, out_ret) == ReadResult::FOUND;
}

void AnimationTrackKeyEdit::_get_property_list(List<PropertyInfo> *in_list_arg) const {
	if (animation.is_null()) {
		return;
	}

	RETURN_IF_BAD_INDEX(track, animation->get_track_count());
	const int key = animation->track_find_key(track, key_ofs, Animation::FIND_MODE_APPROX);
	RETURN_IF(key == -1);

	const Animation::TrackType type = animation->track_get_type(track);
	switch (type) {
		case Animation::TYPE_POSITION_3D:
		case Animation::TYPE_ROTATION_3D:
		case Animation::TYPE_SCALE_3D:
			append_transform_property(in_list_arg, type);
			break;
		case Animation::TYPE_BLEND_SHAPE:
			in_list_arg->push_back(PropertyInfo(Variant::FLOAT, "value"));
			break;
		case Animation::TYPE_VALUE:
			append_value_property(in_list_arg, hint, animation->track_get_key_value(track, key));
			break;
		case Animation::TYPE_METHOD:
			append_method_properties(in_list_arg, animation->track_get_key_value(track, key));
			break;
		case Animation::TYPE_BEZIER:
			append_bezier_properties(in_list_arg, animation->bezier_track_get_key_handle_mode(track, key), true);
			break;
		case Animation::TYPE_AUDIO: {
			in_list_arg->push_back(PropertyInfo(Variant::OBJECT, "stream", PROPERTY_HINT_RESOURCE_TYPE, AudioStream::get_static_class_name()));
			const Ref<AudioStream> stream = animation->audio_track_get_key_stream(track, key);
			const String range = vformat("0,%.4f,0.0001,or_greater", stream.is_valid() ? stream->get_length() : 3600.0);
			in_list_arg->push_back(PropertyInfo(Variant::FLOAT, "start_offset", PROPERTY_HINT_RANGE, range));
			in_list_arg->push_back(PropertyInfo(Variant::FLOAT, "end_offset", PROPERTY_HINT_RANGE, range));
		} break;
		case Animation::TYPE_ANIMATION:
			in_list_arg->push_back(PropertyInfo(Variant::STRING_NAME, "animation", PROPERTY_HINT_ENUM, get_player_animation_hint(root_path, *animation.ptr(), track)));
			break;
	}

	if (type == Animation::TYPE_VALUE) {
		in_list_arg->push_back(PropertyInfo(Variant::FLOAT, "easing", PROPERTY_HINT_EXP_EASING));
	}
}

void AnimationTrackKeyEdit::notify_change() {
	notify_property_list_changed();
}

Entity *AnimationTrackKeyEdit::get_root_path() {
	return root_path;
}

void AnimationTrackKeyEdit::set_use_fps(bool in_enable) {
	use_fps = in_enable;
	notify_property_list_changed();
}

void AnimationMultiTrackKeyEdit::register_members() {
	ClassRegistry::bind_method(D_METHOD("_update_obj"), &AnimationMultiTrackKeyEdit::_update_obj);
	ClassRegistry::bind_method(D_METHOD("_key_ofs_changed"), &AnimationMultiTrackKeyEdit::_key_ofs_changed);
	ClassRegistry::bind_method(D_METHOD("_hide_script_from_inspector"), &AnimationMultiTrackKeyEdit::_hide_script_from_inspector);
	ClassRegistry::bind_method(D_METHOD("_hide_metadata_from_inspector"), &AnimationMultiTrackKeyEdit::_hide_metadata_from_inspector);
	ClassRegistry::bind_method(D_METHOD("get_root_path"), &AnimationMultiTrackKeyEdit::get_root_path);
	ClassRegistry::bind_method(D_METHOD("_dont_undo_redo"), &AnimationMultiTrackKeyEdit::_dont_undo_redo);
	ClassRegistry::bind_method(D_METHOD("_is_read_only"), &AnimationMultiTrackKeyEdit::_is_read_only);
}

void AnimationMultiTrackKeyEdit::_fix_node_path(Variant &value, EntityPath &base) {
	rebase_entity_path(value, base);
}

void AnimationMultiTrackKeyEdit::_update_obj(const Ref<Animation> &in_anim) {
	if (setting || animation != in_anim) {
		return;
	}
	notify_change();
}

void AnimationMultiTrackKeyEdit::_key_ofs_changed(const Ref<Animation> &in_anim, float from, float to) {
	if (animation != in_anim) {
		return;
	}

	for (KeyValue<int, List<float>> &entry : key_ofs_map) {
		for (float &key_ofs : entry.value) {
			if (key_ofs != from) {
				continue;
			}
			key_ofs = to;
			if (!setting) {
				notify_change();
			}
			return;
		}
	}
}

void AnimationMultiTrackKeyEdit::_open_action(const String &in_title, UndoRedo::MergeMode in_merge, Object *in_context) {
	if (setting) {
		return;
	}
	setting = true;
	EditorUndoRedoManager::get_singleton()->create_action(in_title, in_merge, in_context);
}

void AnimationMultiTrackKeyEdit::_queue_simple_change(const SimpleSetter &in_setter, const KeyRef &in_target, const PendingEdit &in_edit) {
	Variant next = in_edit.value;
	if (in_setter.rebases_entity_path && next.get_type() == Variant::ENTITY_PATH) {
		_fix_node_path(next, base_map[in_target.track]);
	}
	Variant previous;
	read_property(*animation.ptr(), in_target.track, in_target.key, in_edit.name, previous);

	_open_action(get_action_title(ActionTitle::KEYFRAME_VALUE, true), UndoRedo::MERGE_ENDS);
	queue_setter_change(EditorUndoRedoManager::get_singleton(), { in_target, in_setter.setter, next, previous });
}

bool AnimationMultiTrackKeyEdit::_queue_method_change(const KeyRef &in_target, PendingEdit &io_edit) {
	const Dictionary old_key = animation->track_get_key_value(in_target.track, in_target.key);
	MethodKeyEdit edit;
	const int track = in_target.track;
	if (!edit_method_key(old_key, io_edit.name, io_edit.value, [this, track](Variant &io_path) { _fix_node_path(io_path, base_map[track]); }, edit)) {
		return false;
	}
	io_edit.rebuild_inspector = io_edit.rebuild_inspector || edit.rebuild_inspector;

	_open_action(get_action_title(ActionTitle::CALL, true), edit.mergeable ? UndoRedo::MERGE_ENDS : UndoRedo::MERGE_DISABLE);
	queue_setter_change(EditorUndoRedoManager::get_singleton(), { in_target, "track_set_key_value", edit.next, old_key });
	return true;
}

bool AnimationMultiTrackKeyEdit::_queue_key_change(const KeyRef &in_target, PendingEdit &io_edit) {
	EditorUndoRedoManager *undo_redo = EditorUndoRedoManager::get_singleton();
	const String &name = io_edit.name;

	if (name == "easing") {
		_open_action(get_action_title(ActionTitle::TRANSITION, true), UndoRedo::MERGE_ENDS);
		const float next = io_edit.value;
		const float previous = animation->track_get_key_transition(in_target.track, in_target.key);
		queue_setter_change(undo_redo, { in_target, "track_set_key_transition", next, previous });
		io_edit.update_inspector = true;
	}

	const Animation::TrackType type = animation->track_get_type(in_target.track);
	if (is_transform_track(type)) {
		const Variant previous = animation->track_get_key_value(in_target.track, in_target.key);
		_open_action(get_transform_action_title(type, true), UndoRedo::MERGE_DISABLE);
		queue_setter_change(undo_redo, { in_target, "track_set_key_value", io_edit.value, previous });
		io_edit.update_inspector = true;
		return true;
	}
	if (type == Animation::TYPE_METHOD) {
		io_edit.update_inspector = true;
		return _queue_method_change(in_target, io_edit);
	}
	if (type == Animation::TYPE_BEZIER && name == "handle_mode") {
		_open_action(get_action_title(ActionTitle::KEYFRAME_VALUE, true), UndoRedo::MERGE_ENDS, animation.ptr());
		queue_handle_mode_change(undo_redo, editor, in_target, io_edit.value);
		io_edit.update_inspector = true;
		return true;
	}

	const SimpleSetter *simple = find_simple_setter(type, name);
	if (simple) {
		io_edit.update_inspector = true;
		_queue_simple_change(*simple, in_target, io_edit);
	}
	return true;
}

bool AnimationMultiTrackKeyEdit::_set(const StringName &in_name_arg, const Variant &in_value) {
	PendingEdit edit;
	edit.name = in_name_arg;
	edit.value = in_value;

	for (const KeyValue<int, List<float>> &entry : key_ofs_map) {
		for (const float &key_ofs : entry.value) {
			const int key = animation->track_find_key(entry.key, key_ofs, Animation::FIND_MODE_APPROX);
			RETURN_VALUE_IF(key == -1, false);

			if (!_queue_key_change({ animation.ptr(), entry.key, key }, edit)) {
				return false;
			}
		}
	}

	if (!setting) {
		return false;
	}

	EditorUndoRedoManager *undo_redo = EditorUndoRedoManager::get_singleton();
	if (edit.update_inspector) {
		undo_redo->add_do_method(this, "_update_obj", animation);
		undo_redo->add_undo_method(this, "_update_obj", animation);
	}
	undo_redo->commit_action();
	setting = false;

	if (edit.rebuild_inspector) {
		notify_change();
	}
	return true;
}

bool AnimationMultiTrackKeyEdit::_get(const StringName &in_name_arg, Variant &out_ret) const {
	for (const KeyValue<int, List<float>> &entry : key_ofs_map) {
		for (const float &key_ofs : entry.value) {
			const int key = animation->track_find_key(entry.key, key_ofs, Animation::FIND_MODE_APPROX);
			CONTINUE_IF(key == -1);

			const ReadResult result = read_property(*animation.ptr(), entry.key, key, in_name_arg, out_ret);
			if (result != ReadResult::NOT_FOUND) {
				return result == ReadResult::FOUND;
			}
		}
	}
	return false;
}

void AnimationMultiTrackKeyEdit::_get_property_list(List<PropertyInfo> *in_list_arg) const {
	if (animation.is_null()) {
		return;
	}

	SelectionShape shape;
	for (const KeyValue<int, List<float>> &entry : key_ofs_map) {
		const int track = entry.key;
		RETURN_IF_BAD_INDEX(track, animation->get_track_count());

		if (shape.first_track < 0) {
			shape.first_track = track;
		}
		if (!shape.same_track_type) {
			continue;
		}

		if (animation->track_get_type(shape.first_track) != animation->track_get_type(track)) {
			shape.same_track_type = false;
			shape.same_key_type = false;
		}
		for (const float &ofs : entry.value) {
			const int key = animation->track_find_key(track, ofs, Animation::FIND_MODE_APPROX);
			RETURN_IF(key == -1);
			if (shape.first_key < 0) {
				shape.first_key = key;
			}
			if (animation->track_get_key_value(shape.first_track, shape.first_key).get_type() != animation->track_get_key_value(track, key).get_type()) {
				shape.same_key_type = false;
			}
		}
	}

	if (!shape.same_track_type) {
		return;
	}

	const Animation::TrackType type = animation->track_get_type(shape.first_track);
	switch (type) {
		case Animation::TYPE_POSITION_3D:
		case Animation::TYPE_ROTATION_3D:
		case Animation::TYPE_SCALE_3D:
			append_transform_property(in_list_arg, type);
			break;
		case Animation::TYPE_BLEND_SHAPE:
			in_list_arg->push_back(PropertyInfo(Variant::FLOAT, "value"));
			break;
		case Animation::TYPE_VALUE:
			if (shape.same_key_type) {
				append_value_property(in_list_arg, hint, animation->track_get_key_value(shape.first_track, shape.first_key));
			}
			in_list_arg->push_back(PropertyInfo(Variant::FLOAT, "easing", PROPERTY_HINT_EXP_EASING));
			break;
		case Animation::TYPE_METHOD:
			append_method_properties(in_list_arg, animation->track_get_key_value(shape.first_track, shape.first_key));
			break;
		case Animation::TYPE_BEZIER:
			append_bezier_properties(in_list_arg, Animation::HANDLE_MODE_FREE, false);
			break;
		case Animation::TYPE_AUDIO:
			in_list_arg->push_back(PropertyInfo(Variant::OBJECT, "stream", PROPERTY_HINT_RESOURCE_TYPE, AudioStream::get_static_class_name()));
			in_list_arg->push_back(PropertyInfo(Variant::FLOAT, "start_offset", PROPERTY_HINT_RANGE, "0,3600,0.0001,or_greater"));
			in_list_arg->push_back(PropertyInfo(Variant::FLOAT, "end_offset", PROPERTY_HINT_RANGE, "0,3600,0.0001,or_greater"));
			break;
		case Animation::TYPE_ANIMATION:
			// Different players hold different animation names, so only one track gets a list.
			if (key_ofs_map.size() <= 1) {
				in_list_arg->push_back(PropertyInfo(Variant::STRING_NAME, "animation", PROPERTY_HINT_ENUM, get_player_animation_hint(root_path, *animation.ptr(), shape.first_track)));
			}
			break;
	}
}

void AnimationMultiTrackKeyEdit::notify_change() {
	notify_property_list_changed();
}

Entity *AnimationMultiTrackKeyEdit::get_root_path() {
	return root_path;
}

void AnimationMultiTrackKeyEdit::set_use_fps(bool in_enable) {
	use_fps = in_enable;
	notify_property_list_changed();
}
