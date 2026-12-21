/**************************************************************************/
/*  animation_key_edit_support.cpp                                        */

#include "animation_key_edit_support.h"

#include "core/error/error_macros.h"
#include "core/string/translation_system.h"
#include "editor/editor_undo_redo_manager.h"
#include "scene/animation/animation_player.h"
#include "scene/resources/audio/audio_stream.h"
#include "scene/spatial/entity_spatial.h"

namespace AnimationKeyEditSupport {

namespace {

ReadResult read_bezier(const Animation &in_anim, int in_track, int in_key, const String &property, Variant &out) {
	if (property == "value") {
		out = in_anim.bezier_track_get_key_value(in_track, in_key);
	} else if (property == "in_handle") {
		out = in_anim.bezier_track_get_key_in_handle(in_track, in_key);
	} else if (property == "out_handle") {
		out = in_anim.bezier_track_get_key_out_handle(in_track, in_key);
	} else if (property == "handle_mode") {
		out = in_anim.bezier_track_get_key_handle_mode(in_track, in_key);
	} else {
		return ReadResult::NOT_FOUND;
	}
	return ReadResult::FOUND;
}

ReadResult read_audio(const Animation &in_anim, int in_track, int in_key, const String &property, Variant &out) {
	if (property == "stream") {
		out = in_anim.audio_track_get_key_stream(in_track, in_key);
	} else if (property == "start_offset") {
		out = in_anim.audio_track_get_key_start_offset(in_track, in_key);
	} else if (property == "end_offset") {
		out = in_anim.audio_track_get_key_end_offset(in_track, in_key);
	} else {
		return ReadResult::NOT_FOUND;
	}
	return ReadResult::FOUND;
}

ReadResult read_method(const Dictionary &in_key, const String &property, Variant &out) {
	if (property == "name") {
		if (!in_key.has("method")) {
			return ReadResult::ABORT;
		}
		out = in_key["method"];
		return ReadResult::FOUND;
	}

	if (!in_key.has("args")) {
		return ReadResult::ABORT;
	}
	const Vector<Variant> args = in_key["args"];

	if (property == "arg_count") {
		out = args.size();
		return ReadResult::FOUND;
	}
	if (!property.begins_with("args/")) {
		return ReadResult::NOT_FOUND;
	}

	const int idx = property.get_slicec('/', 1).to_int();
	RETURN_VALUE_IF_BAD_INDEX(idx, args.size(), ReadResult::ABORT);

	const String what = property.get_slicec('/', 2);
	if (what == "type") {
		out = args[idx].get_type();
		return ReadResult::FOUND;
	}
	if (what == "value") {
		out = args[idx];
		return ReadResult::FOUND;
	}
	return ReadResult::NOT_FOUND;
}

const SimpleSetter SIMPLE_SETTERS[] = {
	{ Animation::TYPE_VALUE, "value", "track_set_key_value", true, true },
	{ Animation::TYPE_BEZIER, "value", "bezier_track_set_key_value", true, false },
	{ Animation::TYPE_BEZIER, "in_handle", "bezier_track_set_key_in_handle", true, false },
	{ Animation::TYPE_BEZIER, "out_handle", "bezier_track_set_key_out_handle", true, false },
	{ Animation::TYPE_AUDIO, "stream", "audio_track_set_key_stream", false, false },
	{ Animation::TYPE_AUDIO, "start_offset", "audio_track_set_key_start_offset", false, false },
	{ Animation::TYPE_AUDIO, "end_offset", "audio_track_set_key_end_offset", false, false },
	{ Animation::TYPE_ANIMATION, "animation", "animation_track_set_key_animation", false, false },
};

void retype_argument(Vector<Variant> &io_args, int in_index, Variant::Type in_type, MethodKeyEdit &out) {
	const Variant::Type current = io_args[in_index].get_type();
	if (in_type == current) {
		return;
	}

	Callable::CallError err;
	if (Variant::can_convert_strict(current, in_type)) {
		const Variant converted_from = io_args[in_index];
		const Variant *ptrs[1] = { &converted_from };
		Variant::construct(in_type, io_args.write[in_index], ptrs, 1, err);
	} else {
		Variant::construct(in_type, io_args.write[in_index], nullptr, 0, err);
	}
	out.rebuild_inspector = true;
	out.next["args"] = io_args;
}

String get_variant_type_names() {
	String names;
	for (int i = 0; i < Variant::VARIANT_MAX; i++) {
		if (i > 0) {
			names += ",";
		}
		names += Variant::get_type_name(Variant::Type(i));
	}
	return names;
}

} //namespace

ReadResult read_property(const Animation &in_anim, int in_track, int in_key, const String &property, Variant &out) {
	if (property == "easing") {
		out = in_anim.track_get_key_transition(in_track, in_key);
		return ReadResult::FOUND;
	}

	switch (in_anim.track_get_type(in_track)) {
		case Animation::TYPE_POSITION_3D:
		case Animation::TYPE_ROTATION_3D:
		case Animation::TYPE_SCALE_3D:
			if (!is_transform_property(property)) {
				return ReadResult::NOT_FOUND;
			}
			out = in_anim.track_get_key_value(in_track, in_key);
			return ReadResult::FOUND;
		case Animation::TYPE_BLEND_SHAPE:
		case Animation::TYPE_VALUE:
			if (property != "value") {
				return ReadResult::NOT_FOUND;
			}
			out = in_anim.track_get_key_value(in_track, in_key);
			return ReadResult::FOUND;
		case Animation::TYPE_METHOD:
			return read_method(in_anim.track_get_key_value(in_track, in_key), property, out);
		case Animation::TYPE_BEZIER:
			return read_bezier(in_anim, in_track, in_key, property, out);
		case Animation::TYPE_AUDIO:
			return read_audio(in_anim, in_track, in_key, property, out);
		case Animation::TYPE_ANIMATION:
			if (property != "animation") {
				return ReadResult::NOT_FOUND;
			}
			out = in_anim.animation_track_get_key_animation(in_track, in_key);
			return ReadResult::FOUND;
	}
	return ReadResult::NOT_FOUND;
}

const SimpleSetter *find_simple_setter(Animation::TrackType in_type, const String &property) {
	const Animation::TrackType lookup_type = in_type == Animation::TYPE_BLEND_SHAPE ? Animation::TYPE_VALUE : in_type;
	for (const SimpleSetter &entry : SIMPLE_SETTERS) {
		if (entry.track_type == lookup_type && property == entry.property) {
			return &entry;
		}
	}
	return nullptr;
}

bool is_transform_property(const String &property) {
	return property == "position" || property == "rotation" || property == "scale";
}

String get_action_title(ActionTitle in_title, bool in_multi) {
	switch (in_title) {
		case ActionTitle::TRANSITION:
			return in_multi ? TTR("Animation Multi Change Transition") : TTR("Animation Change Transition");
		case ActionTitle::KEYFRAME_VALUE:
			return in_multi ? TTR("Animation Multi Change Keyframe Value") : TTR("Animation Change Keyframe Value");
		case ActionTitle::CALL:
			return in_multi ? TTR("Animation Multi Change Call") : TTR("Animation Change Call");
	}
	return String();
}

String get_transform_action_title(Animation::TrackType in_type, bool in_multi) {
	switch (in_type) {
		case Animation::TYPE_POSITION_3D:
			return in_multi ? TTR("Animation Multi Change Position3D") : TTR("Animation Change Position3D");
		case Animation::TYPE_ROTATION_3D:
			return in_multi ? TTR("Animation Multi Change Rotation3D") : TTR("Animation Change Rotation3D");
		case Animation::TYPE_SCALE_3D:
			return in_multi ? TTR("Animation Multi Change Scale3D") : TTR("Animation Change Scale3D");
		default:
			return String();
	}
}

bool edit_method_key(const Dictionary &in_old, const String &property, const Variant &in_value, const std::function<void(Variant &)> &in_rebase_path, MethodKeyEdit &out) {
	out.next = in_old.duplicate();

	if (property == "name") {
		out.next["method"] = in_value;
		return true;
	}

	const bool sets_count = property == "arg_count";
	if (!sets_count && !property.begins_with("args/")) {
		return true;
	}

	Vector<Variant> args = in_old["args"];
	if (sets_count) {
		args.resize(in_value);
		out.next["args"] = args;
		out.rebuild_inspector = true;
		return true;
	}

	const int idx = property.get_slicec('/', 1).to_int();
	RETURN_VALUE_IF_BAD_INDEX(idx, args.size(), false);

	const String what = property.get_slicec('/', 2);
	if (what == "type") {
		retype_argument(args, idx, Variant::Type(int(in_value)), out);
	} else if (what == "value") {
		Variant value = in_value;
		if (value.get_type() == Variant::ENTITY_PATH) {
			in_rebase_path(value);
		}
		args.write[idx] = value;
		out.next["args"] = args;
		out.mergeable = true;
	}
	return true;
}

void append_method_properties(List<PropertyInfo> *out_list, const Dictionary &in_key) {
	out_list->push_back(PropertyInfo(Variant::STRING_NAME, "name"));
	out_list->push_back(PropertyInfo(Variant::INT, "arg_count", PROPERTY_HINT_RANGE, "0,32,1,or_greater"));

	if (!in_key.has("args")) {
		return;
	}
	const Vector<Variant> args = in_key["args"];
	const String type_names = get_variant_type_names();
	for (int i = 0; i < args.size(); i++) {
		const String prefix = "args/" + itos(i);
		out_list->push_back(PropertyInfo(Variant::INT, prefix + "/type", PROPERTY_HINT_ENUM, type_names));
		if (args[i].get_type() != Variant::NIL) {
			out_list->push_back(PropertyInfo(args[i].get_type(), prefix + "/value"));
		}
	}
}

void append_value_property(List<PropertyInfo> *out_list, const PropertyInfo &in_hint, const Variant &in_sample) {
	if (in_hint.type != Variant::NIL) {
		PropertyInfo info = in_hint;
		info.name = "value";
		out_list->push_back(info);
		return;
	}
	if (in_sample.get_type() == Variant::NIL) {
		return;
	}

	PropertyHint hint = PROPERTY_HINT_NONE;
	String hint_string;
	if (in_sample.get_type() == Variant::OBJECT) {
		const Ref<Resource> resource = in_sample;
		if (resource.is_valid()) {
			hint = PROPERTY_HINT_RESOURCE_TYPE;
			hint_string = resource->get_class();
		}
	}
	out_list->push_back(PropertyInfo(in_sample.get_type(), "value", hint, hint_string));
}

void queue_setter_change(EditorUndoRedoManager *in_undo_redo, const SetterChange &in_change) {
	const KeyRef &t = in_change.target;
	in_undo_redo->add_do_method(t.animation, in_change.setter, t.track, t.key, in_change.next);
	in_undo_redo->add_undo_method(t.animation, in_change.setter, t.track, t.key, in_change.previous);
}

void queue_handle_mode_change(EditorUndoRedoManager *in_undo_redo, Object *in_track_editor, const KeyRef &in_target, const Variant &in_mode) {
	const Animation &anim = *in_target.animation;
	const int track = in_target.track;
	const int key = in_target.key;
	const int previous_mode = anim.bezier_track_get_key_handle_mode(track, key);
	const Vector2 previous_in = anim.bezier_track_get_key_in_handle(track, key);
	const Vector2 previous_out = anim.bezier_track_get_key_out_handle(track, key);

	in_undo_redo->add_do_method(in_track_editor, "_bezier_track_set_key_handle_mode", in_target.animation, track, key, in_mode);
	in_undo_redo->add_undo_method(in_track_editor, "_bezier_track_set_key_handle_mode", in_target.animation, track, key, previous_mode);
	in_undo_redo->add_undo_method(in_target.animation, "bezier_track_set_key_in_handle", track, key, previous_in);
	in_undo_redo->add_undo_method(in_target.animation, "bezier_track_set_key_out_handle", track, key, previous_out);
}

String get_player_animation_hint(const Entity *in_root, const Animation &in_anim, int in_track) {
	String hint;
	if (in_root) {
		const AnimationPlayer *player = Object::cast_to<AnimationPlayer>(in_root->get_entity_or_null(in_anim.track_get_path(in_track)));
		if (player) {
			for (const StringName &name : player->get_sorted_animation_list()) {
				hint += String(name) + ",";
			}
		}
	}
	return hint + "[stop]";
}

} //namespace AnimationKeyEditSupport
