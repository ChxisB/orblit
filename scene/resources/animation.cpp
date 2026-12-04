/**************************************************************************/
/*  animation.cpp                                                         */

#include "animation.h"

#include "core/io/marshalls.h"
#include "core/object/class_registry.h"

#include <initializer_list>

bool Animation::audio_key_is_complete(const Dictionary &in_dict) {
	return in_dict.has("start_offset") && in_dict.has("end_offset") && in_dict.has("stream");
}

Animation::AudioKey Animation::audio_key_from_dictionary(const Dictionary &in_dict) {
	AudioKey key;
	key.start_offset = in_dict["start_offset"];
	key.end_offset = in_dict["end_offset"];
	key.stream = in_dict["stream"];
	return key;
}

Dictionary Animation::audio_key_to_dictionary(const AudioKey &in_key) {
	Dictionary dict;
	dict["start_offset"] = in_key.start_offset;
	dict["end_offset"] = in_key.end_offset;
	dict["stream"] = in_key.stream;
	return dict;
}

void Animation::reset_state() {
	clear();
}

int Animation::add_track(TrackType in_type_arg, int in_at_pos) {
	if ((uint32_t)in_at_pos >= tracks.size()) {
		in_at_pos = tracks.size();
	}

	Track *track = create_track(in_type_arg);
	if (track) {
		tracks.insert(in_at_pos, track);
	} else {
		PRINT_ERROR("Unknown track type");
	}
	emit_changed();
	return in_at_pos;
}

void Animation::remove_track(int in_track) {
	RETURN_IF_BAD_UNSIGNED_INDEX((uint32_t)in_track, tracks.size());
	Track *t = tracks[in_track];
	RETURN_IF_MSG(t->compressed_track >= 0, "Compressed tracks can't be manually removed. Call clear() to get rid of compression first.");

	heap_delete(t);
	tracks.remove_at(in_track);
	emit_changed();
	refresh_capture_flag();
}

bool Animation::is_capture_included() const {
	return capture_included;
}

// Capture tracks start from the value the property has when the animation begins, so the
// mixer needs to know whether the animation holds any.
void Animation::refresh_capture_flag() {
	capture_included = false;
	for (const Track *track : tracks) {
		if (track->type == TYPE_VALUE && static_cast<const ValueTrack *>(track)->update_mode == UPDATE_CAPTURE) {
			capture_included = true;
			return;
		}
	}
}

int Animation::get_track_count() const {
	return tracks.size();
}

Animation::TrackType Animation::track_get_type(int in_track) const {
	RETURN_VALUE_IF_BAD_UNSIGNED_INDEX((uint32_t)in_track, tracks.size(), TYPE_VALUE);
	return tracks[in_track]->type;
}

void Animation::track_set_path(int in_track, const EntityPath &in_path) {
	RETURN_IF_BAD_UNSIGNED_INDEX((uint32_t)in_track, tracks.size());
	tracks[in_track]->path = in_path;
	tracks[in_track]->concatenated_path = StringName(String(tracks[in_track]->path));
	emit_changed();
}

EntityPath Animation::track_get_path(int in_track) const {
	RETURN_VALUE_IF_BAD_UNSIGNED_INDEX((uint32_t)in_track, tracks.size(), EntityPath());
	return tracks[in_track]->path;
}

int Animation::find_track(const EntityPath &in_path, const TrackType in_type_arg) const {
	for (uint32_t i = 0; i < tracks.size(); i++) {
		if (tracks[i]->path == in_path && tracks[i]->type == in_type_arg) {
			return i;
		}
	};
	return -1;
}

Animation::TrackType Animation::get_cache_type(TrackType in_type_arg) {
	if (in_type_arg == Animation::TYPE_BEZIER) {
		return Animation::TYPE_VALUE;
	}
	if (in_type_arg == Animation::TYPE_ROTATION_3D || in_type_arg == Animation::TYPE_SCALE_3D) {
		return Animation::TYPE_POSITION_3D; // Reference them as position3D tracks, even if they modify rotation or scale.
	}
	return in_type_arg;
}

Animation::TrackCacheID Animation::track_get_unique_id(int in_track) const {
	RETURN_VALUE_IF_BAD_UNSIGNED_INDEX((uint32_t)in_track, tracks.size(), 0);
	return tracks[in_track]->get_unique_id();
}

void Animation::track_set_interpolation_type(int in_track, InterpolationType in_interp) {
	RETURN_IF_BAD_UNSIGNED_INDEX((uint32_t)in_track, tracks.size());
	tracks[in_track]->interpolation = in_interp;
	emit_changed();
}

Animation::InterpolationType Animation::track_get_interpolation_type(int in_track) const {
	RETURN_VALUE_IF_BAD_UNSIGNED_INDEX((uint32_t)in_track, tracks.size(), INTERPOLATION_NEAREST);
	return tracks[in_track]->interpolation;
}

void Animation::track_set_interpolation_loop_wrap(int in_track, bool in_enable) {
	RETURN_IF_BAD_UNSIGNED_INDEX((uint32_t)in_track, tracks.size());
	tracks[in_track]->loop_wrap = in_enable;
	emit_changed();
}

bool Animation::track_get_interpolation_loop_wrap(int in_track) const {
	RETURN_VALUE_IF_BAD_UNSIGNED_INDEX((uint32_t)in_track, tracks.size(), false);
	return tracks[in_track]->loop_wrap;
}

Animation::Track *Animation::create_track(TrackType in_type) {
	switch (in_type) {
		case TYPE_POSITION_3D:
			return heap_new(PositionTrack);
		case TYPE_ROTATION_3D:
			return heap_new(RotationTrack);
		case TYPE_SCALE_3D:
			return heap_new(ScaleTrack);
		case TYPE_BLEND_SHAPE:
			return heap_new(BlendShapeTrack);
		case TYPE_VALUE:
			return heap_new(ValueTrack);
		case TYPE_METHOD:
			return heap_new(MethodTrack);
		case TYPE_BEZIER:
			return heap_new(BezierTrack);
		case TYPE_AUDIO:
			return heap_new(AudioTrack);
		case TYPE_ANIMATION:
			return heap_new(AnimationTrack);
	}
	return nullptr;
}

// Every call of the visitor must return the same type.
template <typename Visitor>
auto Animation::visit_keys(const Track *in_track, Visitor &&in_visitor) {
	switch (in_track->type) {
		case TYPE_POSITION_3D:
			return in_visitor(static_cast<const PositionTrack *>(in_track)->keys);
		case TYPE_ROTATION_3D:
			return in_visitor(static_cast<const RotationTrack *>(in_track)->keys);
		case TYPE_SCALE_3D:
			return in_visitor(static_cast<const ScaleTrack *>(in_track)->keys);
		case TYPE_BLEND_SHAPE:
			return in_visitor(static_cast<const BlendShapeTrack *>(in_track)->keys);
		case TYPE_VALUE:
			return in_visitor(static_cast<const ValueTrack *>(in_track)->keys);
		case TYPE_METHOD:
			return in_visitor(static_cast<const MethodTrack *>(in_track)->keys);
		case TYPE_BEZIER:
			return in_visitor(static_cast<const BezierTrack *>(in_track)->keys);
		case TYPE_AUDIO:
			return in_visitor(static_cast<const AudioTrack *>(in_track)->keys);
		case TYPE_ANIMATION:
			break;
	}
	return in_visitor(static_cast<const AnimationTrack *>(in_track)->keys);
}

Variant Animation::key_to_variant(const TKey<Vector3> &in_key) {
	return in_key.value;
}

Variant Animation::key_to_variant(const TKey<Quaternion> &in_key) {
	return in_key.value;
}

Variant Animation::key_to_variant(const TKey<float> &in_key) {
	return in_key.value;
}

Variant Animation::key_to_variant(const TKey<Variant> &in_key) {
	return in_key.value;
}

Variant Animation::key_to_variant(const TKey<StringName> &in_key) {
	return in_key.value;
}

Variant Animation::key_to_variant(const TKey<BezierKey> &in_key) {
	Array arr;
	arr.resize(5);
	arr[0] = in_key.value.value;
	arr[1] = in_key.value.in_handle.x;
	arr[2] = in_key.value.in_handle.y;
	arr[3] = in_key.value.out_handle.x;
	arr[4] = in_key.value.out_handle.y;
	return arr;
}

Variant Animation::key_to_variant(const TKey<AudioKey> &in_key) {
	return audio_key_to_dictionary(in_key.value);
}

Variant Animation::key_to_variant(const MethodKey &in_key) {
	Dictionary dict;
	dict["method"] = in_key.method;
	dict["args"] = in_key.params;
	return dict;
}

bool Animation::key_from_variant(const Variant &in_value, TKey<Vector3> &out_key) {
	const Variant::Type type = in_value.get_type();
	if (type != Variant::VECTOR3 && type != Variant::VECTOR3I) {
		return false;
	}
	out_key.value = in_value;
	return true;
}

bool Animation::key_from_variant(const Variant &in_value, TKey<Quaternion> &out_key) {
	const Variant::Type type = in_value.get_type();
	if (type != Variant::QUATERNION && type != Variant::BASIS) {
		return false;
	}
	out_key.value = in_value;
	return true;
}

bool Animation::key_from_variant(const Variant &in_value, TKey<float> &out_key) {
	const Variant::Type type = in_value.get_type();
	if (type != Variant::FLOAT && type != Variant::INT) {
		return false;
	}
	out_key.value = in_value;
	return true;
}

bool Animation::key_from_variant(const Variant &in_value, TKey<Variant> &out_key) {
	out_key.value = in_value;
	return true;
}

bool Animation::key_from_variant(const Variant &in_value, TKey<StringName> &out_key) {
	out_key.value = in_value;
	return true;
}

bool Animation::key_from_variant(const Variant &in_value, TKey<BezierKey> &out_key) {
	Array arr = in_value;
	if (arr.size() != 5) {
		return false;
	}
	out_key.value.value = arr[0];
	out_key.value.in_handle.x = arr[1];
	out_key.value.in_handle.y = arr[2];
	out_key.value.out_handle.x = arr[3];
	out_key.value.out_handle.y = arr[4];
	return true;
}

bool Animation::key_from_variant(const Variant &in_value, TKey<AudioKey> &out_key) {
	Dictionary dict = in_value;
	if (!audio_key_is_complete(dict)) {
		return false;
	}
	out_key.value = audio_key_from_dictionary(dict);
	return true;
}

bool Animation::key_from_variant(const Variant &in_value, MethodKey &out_key) {
	if (in_value.get_type() != Variant::DICTIONARY) {
		return false;
	}
	Dictionary dict = in_value;
	if (!dict.has("method") || !dict["method"].is_string()) {
		return false;
	}
	if (!dict.has("args") || !dict["args"].is_array()) {
		return false;
	}
	out_key.method = dict["method"];
	out_key.params = dict["args"];
	return true;
}

bool Animation::MethodTrack::set_key_value(uint32_t in_index, const Variant &in_value) {
	Dictionary dict = in_value;
	MethodKey &key = keys[in_index];
	if (dict.has("method")) {
		key.method = dict["method"];
	}
	if (dict.has("args")) {
		key.params = dict["args"];
	}
	return true;
}

int Animation::_marker_insert(double in_time, LocalVector<MarkerKey> &in_keys, const MarkerKey &in_value) {
	int idx = in_keys.size();

	while (true) {
		// Condition for replacement.
		if (idx > 0 && Math::is_equal_approx((double)in_keys[idx - 1].time, in_time)) {
			in_keys[idx - 1] = in_value;
			return idx - 1;

			// Condition for insert.
		} else if (idx == 0 || in_keys[idx - 1].time < in_time) {
			in_keys.insert(idx, in_value);
			return idx;
		}

		idx--;
	}

	return -1;
}

template <typename Value>
Value Animation::decode_compressed_value(uint32_t in_compressed_track, const Vector3i &in_value) const {
	if constexpr (std::is_same_v<Value, Quaternion>) {
		return decode_rotation(in_value);
	} else if constexpr (std::is_same_v<Value, float>) {
		return decode_blend_shape(in_value);
	} else {
		return decode_vector(in_compressed_track, in_value);
	}
}

template <typename Value>
bool Animation::interpolate_compressed_value(uint32_t in_compressed_track, double in_time, Value &out_value) const {
	if constexpr (std::is_same_v<Value, Quaternion>) {
		return interpolate_compressed_rotation(in_compressed_track, in_time, out_value);
	} else if constexpr (std::is_same_v<Value, float>) {
		return interpolate_compressed_blend_shape(in_compressed_track, in_time, out_value);
	} else {
		return interpolate_compressed_vector(in_compressed_track, in_time, out_value);
	}
}

template <typename TrackT>
int Animation::insert_transform_key(int in_track, double in_time, const typename TrackT::Value &in_value) {
	RETURN_VALUE_IF_BAD_UNSIGNED_INDEX((uint32_t)in_track, tracks.size(), -1);
	Track *t = tracks[in_track];
	RETURN_VALUE_IF(t->type != TrackT::TRACK_TYPE, -1);
	RETURN_VALUE_IF(t->compressed_track >= 0, -1);

	TKey<typename TrackT::Value> key;
	key.time = in_time;
	key.value = in_value;

	const int index = static_cast<TrackT *>(t)->insert_key(key);
	emit_changed();
	return index;
}

template <typename TrackT>
Error Animation::get_transform_key(int in_track, int in_key, typename TrackT::Value *out_value) const {
	RETURN_VALUE_IF_BAD_UNSIGNED_INDEX((uint32_t)in_track, tracks.size(), ERR_INVALID_PARAMETER);
	const Track *t = tracks[in_track];
	RETURN_VALUE_IF(t->type != TrackT::TRACK_TYPE, ERR_INVALID_PARAMETER);

	if (t->compressed_track >= 0) {
		Vector3i packed;
		double time;
		if (!compressed_key_at<TrackT::PACKED_COMPONENTS>(t->compressed_track, in_key, packed, time)) {
			return ERR_INVALID_PARAMETER;
		}
		*out_value = decode_compressed_value<typename TrackT::Value>(t->compressed_track, packed);
		return OK;
	}

	const TrackT *track = static_cast<const TrackT *>(t);
	RETURN_VALUE_IF_BAD_UNSIGNED_INDEX((uint32_t)in_key, track->keys.size(), ERR_INVALID_PARAMETER);
	*out_value = track->keys[in_key].value;
	return OK;
}

template <typename TrackT>
Variant Animation::transform_key_value(int in_track, int in_key) const {
	typename TrackT::Value value{};
	get_transform_key<TrackT>(in_track, in_key, &value);
	return value;
}

template <typename TrackT>
Error Animation::interpolate_transform_track(int in_track, double in_time, typename TrackT::Value *out_value, bool in_backward) const {
	RETURN_VALUE_IF_BAD_UNSIGNED_INDEX((uint32_t)in_track, tracks.size(), ERR_INVALID_PARAMETER);
	const Track *t = tracks[in_track];
	RETURN_VALUE_IF(t->type != TrackT::TRACK_TYPE, ERR_INVALID_PARAMETER);

	if (t->compressed_track >= 0) {
		return interpolate_compressed_value(t->compressed_track, in_time, *out_value) ? OK : ERR_UNAVAILABLE;
	}

	const TrackT *track = static_cast<const TrackT *>(t);
	bool ok = false;
	const typename TrackT::Value value = _interpolate(track->keys, in_time, track->interpolation, track->loop_wrap, &ok, in_backward);
	if (!ok) {
		return ERR_UNAVAILABLE;
	}
	*out_value = value;
	return OK;
}

template <typename TrackT>
typename TrackT::Value Animation::interpolate_or_rest(int in_track, double in_time, bool in_backward) const {
	typename TrackT::Value value = TrackT::rest_value();
	RETURN_VALUE_IF_BAD_UNSIGNED_INDEX((uint32_t)in_track, tracks.size(), value);
	const Error err = interpolate_transform_track<TrackT>(in_track, in_time, &value, in_backward);
	RETURN_VALUE_IF_MSG(err != OK, value, String(TrackT::LABEL) + ": '" + String(tracks[in_track]->path) + "' is unavailable.");
	return value;
}

int Animation::position_track_insert_key(int in_track, double in_time, const Vector3 &in_position) {
	return insert_transform_key<PositionTrack>(in_track, in_time, in_position);
}

Error Animation::position_track_get_key(int in_track, int in_key, Vector3 *out_position) const {
	return get_transform_key<PositionTrack>(in_track, in_key, out_position);
}

Error Animation::try_position_track_interpolate(int in_track, double in_time, Vector3 *out_interpolation, bool in_backward) const {
	return interpolate_transform_track<PositionTrack>(in_track, in_time, out_interpolation, in_backward);
}

Vector3 Animation::position_track_interpolate(int in_track, double in_time, bool in_backward) const {
	return interpolate_or_rest<PositionTrack>(in_track, in_time, in_backward);
}

int Animation::rotation_track_insert_key(int in_track, double in_time, const Quaternion &in_rotation) {
	return insert_transform_key<RotationTrack>(in_track, in_time, in_rotation);
}

Error Animation::rotation_track_get_key(int in_track, int in_key, Quaternion *out_rotation) const {
	return get_transform_key<RotationTrack>(in_track, in_key, out_rotation);
}

Error Animation::try_rotation_track_interpolate(int in_track, double in_time, Quaternion *out_interpolation, bool in_backward) const {
	return interpolate_transform_track<RotationTrack>(in_track, in_time, out_interpolation, in_backward);
}

Quaternion Animation::rotation_track_interpolate(int in_track, double in_time, bool in_backward) const {
	return interpolate_or_rest<RotationTrack>(in_track, in_time, in_backward);
}

int Animation::scale_track_insert_key(int in_track, double in_time, const Vector3 &in_scale) {
	return insert_transform_key<ScaleTrack>(in_track, in_time, in_scale);
}

Error Animation::scale_track_get_key(int in_track, int in_key, Vector3 *out_scale) const {
	return get_transform_key<ScaleTrack>(in_track, in_key, out_scale);
}

Error Animation::try_scale_track_interpolate(int in_track, double in_time, Vector3 *out_interpolation, bool in_backward) const {
	return interpolate_transform_track<ScaleTrack>(in_track, in_time, out_interpolation, in_backward);
}

Vector3 Animation::scale_track_interpolate(int in_track, double in_time, bool in_backward) const {
	return interpolate_or_rest<ScaleTrack>(in_track, in_time, in_backward);
}

int Animation::blend_shape_track_insert_key(int in_track, double in_time, float in_blend_shape) {
	return insert_transform_key<BlendShapeTrack>(in_track, in_time, in_blend_shape);
}

Error Animation::blend_shape_track_get_key(int in_track, int in_key, float *out_blend_shape) const {
	return get_transform_key<BlendShapeTrack>(in_track, in_key, out_blend_shape);
}

Error Animation::try_blend_shape_track_interpolate(int in_track, double in_time, float *out_interpolation, bool in_backward) const {
	return interpolate_transform_track<BlendShapeTrack>(in_track, in_time, out_interpolation, in_backward);
}

float Animation::blend_shape_track_interpolate(int in_track, double in_time, bool in_backward) const {
	return interpolate_or_rest<BlendShapeTrack>(in_track, in_time, in_backward);
}

void Animation::track_remove_key_at_time(int in_track, double in_time) {
	int idx = track_find_key(in_track, in_time, FIND_MODE_APPROX);
	RETURN_IF(idx < 0);
	track_remove_key(in_track, idx);
}

void Animation::track_remove_key(int in_track, int in_idx_arg) {
	RETURN_IF_BAD_UNSIGNED_INDEX((uint32_t)in_track, tracks.size());
	Track *t = tracks[in_track];
	RETURN_IF(t->compressed_track >= 0);
	RETURN_IF_BAD_UNSIGNED_INDEX((uint32_t)in_idx_arg, t->key_count());

	t->remove_key_at(in_idx_arg);
	emit_changed();
}

int Animation::track_find_key(int in_track, double in_time, FindMode in_find_mode, bool in_limit, bool in_backward) const {
	RETURN_VALUE_IF_BAD_UNSIGNED_INDEX((uint32_t)in_track, tracks.size(), -1);
	const Track *t = tracks[in_track];

	if (t->compressed_track >= 0) {
		if (t->type == TYPE_BLEND_SHAPE) {
			return compressed_find_key<1>(t->compressed_track, in_time, in_find_mode);
		}
		return compressed_find_key<3>(t->compressed_track, in_time, in_find_mode);
	}

	return visit_keys(t, [&](const auto &in_keys) {
		const int key = _find(in_keys, in_time, in_backward, in_limit);
		if ((uint32_t)key >= in_keys.size()) {
			return -1;
		}
		const double key_time = in_keys[key].time;
		const bool misses_approx = in_find_mode == FIND_MODE_APPROX && !Math::is_equal_approx(key_time, in_time);
		const bool misses_exact = in_find_mode == FIND_MODE_EXACT && key_time != in_time;
		return (misses_approx || misses_exact) ? -1 : key;
	});
}

int Animation::track_insert_key(int in_track, double in_time, const Variant &in_key, real_t in_transition) {
	RETURN_VALUE_IF_BAD_UNSIGNED_INDEX((uint32_t)in_track, tracks.size(), -1);
	Track *t = tracks[in_track];
	RETURN_VALUE_IF(t->compressed_track >= 0, -1);

	const int index = t->insert_key_from(in_time, in_key, in_transition);
	RETURN_VALUE_IF_MSG(index < 0, -1, "The key value does not fit this track type.");
	if (t->is_compressible()) {
		// A transform key that replaces an older key takes the new transition. Other tracks keep the old one.
		t->key_at(index)->transition = in_transition;
	}
	emit_changed();
	return index;
}

int Animation::track_get_key_count(int in_track) const {
	RETURN_VALUE_IF_BAD_UNSIGNED_INDEX((uint32_t)in_track, tracks.size(), -1);
	const Track *t = tracks[in_track];
	if (t->compressed_track >= 0) {
		return compressed_key_count(t->compressed_track);
	}
	return t->key_count();
}

Variant Animation::track_get_key_value(int in_track, int in_key_idx) const {
	RETURN_VALUE_IF_BAD_UNSIGNED_INDEX((uint32_t)in_track, tracks.size(), Variant());
	const Track *t = tracks[in_track];

	switch (t->type) {
		case TYPE_POSITION_3D:
			return transform_key_value<PositionTrack>(in_track, in_key_idx);
		case TYPE_ROTATION_3D:
			return transform_key_value<RotationTrack>(in_track, in_key_idx);
		case TYPE_SCALE_3D:
			return transform_key_value<ScaleTrack>(in_track, in_key_idx);
		case TYPE_BLEND_SHAPE:
			return transform_key_value<BlendShapeTrack>(in_track, in_key_idx);
		default:
			break;
	}

	RETURN_VALUE_IF_BAD_UNSIGNED_INDEX((uint32_t)in_key_idx, t->key_count(), Variant());
	return t->key_value(in_key_idx);
}

double Animation::track_get_key_time(int in_track, int in_key_idx) const {
	RETURN_VALUE_IF_BAD_UNSIGNED_INDEX((uint32_t)in_track, tracks.size(), -1);
	const Track *t = tracks[in_track];

	if (t->compressed_track >= 0) {
		if (t->type == TYPE_BLEND_SHAPE) {
			return compressed_key_time<1>(t->compressed_track, in_key_idx);
		}
		return compressed_key_time<3>(t->compressed_track, in_key_idx);
	}

	RETURN_VALUE_IF_BAD_UNSIGNED_INDEX((uint32_t)in_key_idx, t->key_count(), -1);
	return t->key_at(in_key_idx)->time;
}

void Animation::track_set_key_time(int in_track, int in_key_idx, double in_time) {
	RETURN_IF_BAD_UNSIGNED_INDEX((uint32_t)in_track, tracks.size());
	Track *t = tracks[in_track];
	RETURN_IF(t->compressed_track >= 0);
	RETURN_IF_BAD_UNSIGNED_INDEX((uint32_t)in_key_idx, t->key_count());

	t->move_key(in_key_idx, in_time);
}

real_t Animation::track_get_key_transition(int in_track, int in_key_idx) const {
	RETURN_VALUE_IF_BAD_UNSIGNED_INDEX((uint32_t)in_track, tracks.size(), -1);
	const Track *t = tracks[in_track];
	if (t->compressed_track >= 0 || !t->uses_transition()) {
		return 1.0;
	}

	RETURN_VALUE_IF_BAD_UNSIGNED_INDEX((uint32_t)in_key_idx, t->key_count(), -1);
	return t->key_at(in_key_idx)->transition;
}

bool Animation::track_is_compressed(int in_track) const {
	RETURN_VALUE_IF_BAD_UNSIGNED_INDEX((uint32_t)in_track, tracks.size(), false);
	return tracks[in_track]->compressed_track >= 0;
}

void Animation::track_set_key_value(int in_track, int in_key_idx, const Variant &in_value) {
	RETURN_IF_BAD_UNSIGNED_INDEX((uint32_t)in_track, tracks.size());
	Track *t = tracks[in_track];
	RETURN_IF(t->compressed_track >= 0);
	RETURN_IF_BAD_UNSIGNED_INDEX((uint32_t)in_key_idx, t->key_count());

	const bool fits = t->set_key_value(in_key_idx, in_value);
	RETURN_IF_MSG(!fits, "The key value does not fit this track type.");
	emit_changed();
}

void Animation::track_set_key_transition(int in_track, int in_key_idx, real_t in_transition) {
	RETURN_IF_BAD_UNSIGNED_INDEX((uint32_t)in_track, tracks.size());
	Track *t = tracks[in_track];

	if (t->uses_transition()) {
		RETURN_IF(t->compressed_track >= 0);
		RETURN_IF_BAD_UNSIGNED_INDEX((uint32_t)in_key_idx, t->key_count());
		t->key_at(in_key_idx)->transition = in_transition;
	}

	emit_changed();
}

namespace animation_key_search {

// A key time below zero or past the animation length lies outside the animation.
bool is_outside_animation(double in_key_time, double in_length) {
	const double overshoot = in_length - in_key_time;
	const bool before_start = std::signbit(in_key_time) && !Math::is_zero_approx(in_key_time);
	const bool after_end = std::signbit(overshoot) && !Math::is_zero_approx(overshoot);
	return before_start || after_end;
}

} // namespace animation_key_search

// Returns the index of the key at the time. Without an exact hit it returns the key just before
// the time, or the key just after it when searching backward. -1 means there is no such key and
// -2 means the track holds no keys at all.
template <typename K>
int Animation::_find(const LocalVector<K> &in_keys, double in_time, bool in_backward, bool in_limit) const {
	const int count = in_keys.size();
	if (count == 0) {
		return -2;
	}

	const K *keys = in_keys.ptr();
	int low = 0;
	int high = count - 1;
	int probe = 0;
	while (low <= high) {
		probe = (low + high) / 2;
		const double probe_time = keys[probe].time;
		if (Math::is_equal_approx(in_time, probe_time)) {
			return probe;
		}
		if (in_time < probe_time) {
			high = probe - 1;
		} else {
			low = probe + 1;
		}
	}

	// The search ended beside the time. Step to the key on the side the caller asked for.
	const double probe_time = keys[probe].time;
	if (in_backward ? probe_time < in_time : probe_time > in_time) {
		probe += in_backward ? 1 : -1;
	}

	if (in_limit && probe > -1 && probe < count && animation_key_search::is_outside_animation(keys[probe].time, length)) {
		PRINT_EDITOR_ERROR_ONCE("A key lies outside the animation length. Use the clean up option of the animation track editor to remove it.");
		return -1;
	}
	return probe;
}

// Linear blends, one per value type.

Vector3 Animation::_interpolate(const Vector3 &in_a_arg, const Vector3 &in_b_arg, real_t in_c) const {
	return in_a_arg.lerp(in_b_arg, in_c);
}

Quaternion Animation::_interpolate(const Quaternion &in_a_arg, const Quaternion &in_b_arg, real_t in_c) const {
	return in_a_arg.slerp(in_b_arg, in_c);
}

Variant Animation::_interpolate(const Variant &in_a_arg, const Variant &in_b_arg, real_t in_c) const {
	return interpolate_variant(in_a_arg, in_b_arg, in_c);
}

real_t Animation::_interpolate(const real_t &in_a_arg, const real_t &in_b_arg, real_t in_c) const {
	return Math::lerp(in_a_arg, in_b_arg, in_c);
}

namespace animation_angle_blend {

// Angles blend the short way round only when every value is a number and at least one is a
// float. A track of whole numbers keeps the plain blend.
bool are_float_angles(std::initializer_list<const Variant *> in_values) {
	bool has_float = false;
	for (const Variant *value : in_values) {
		const Variant::Type type = value->get_type();
		if (type == Variant::FLOAT) {
			has_float = true;
		} else if (type != Variant::INT) {
			return false;
		}
	}
	return has_float;
}

// A blended angle always comes back inside one turn, from 0 up to TAU.
float wrap_to_turn(double in_angle) {
	return Math::fposmod((float)in_angle, (float)Math::TAU);
}

} // namespace animation_angle_blend

Variant Animation::_interpolate_angle(const Variant &in_a_arg, const Variant &in_b_arg, real_t in_c) const {
	if (animation_angle_blend::are_float_angles({ &in_a_arg, &in_b_arg })) {
		const real_t from = in_a_arg;
		const real_t to = in_b_arg;
		return animation_angle_blend::wrap_to_turn(Math::lerp_angle(from, to, in_c));
	}
	return _interpolate(in_a_arg, in_b_arg, in_c);
}

// Cubic blends, one per value type.

Vector3 Animation::_cubic_interpolate_in_time(const Vector3 &in_pre_a, const Vector3 &in_a_arg, const Vector3 &in_b_arg, const Vector3 &in_post_b, real_t in_c, real_t in_pre_a_t, real_t in_b_t, real_t in_post_b_t) const {
	return in_a_arg.cubic_interpolate_in_time(in_b_arg, in_pre_a, in_post_b, in_c, in_b_t, in_pre_a_t, in_post_b_t);
}

Quaternion Animation::_cubic_interpolate_in_time(const Quaternion &in_pre_a, const Quaternion &in_a_arg, const Quaternion &in_b_arg, const Quaternion &in_post_b, real_t in_c, real_t in_pre_a_t, real_t in_b_t, real_t in_post_b_t) const {
	return in_a_arg.spherical_cubic_interpolate_in_time(in_b_arg, in_pre_a, in_post_b, in_c, in_b_t, in_pre_a_t, in_post_b_t);
}

Variant Animation::_cubic_interpolate_in_time(const Variant &in_pre_a, const Variant &in_a_arg, const Variant &in_b_arg, const Variant &in_post_b, real_t in_c, real_t in_pre_a_t, real_t in_b_t, real_t in_post_b_t) const {
	return cubic_interpolate_in_time_variant(in_pre_a, in_a_arg, in_b_arg, in_post_b, in_c, in_pre_a_t, in_b_t, in_post_b_t);
}

real_t Animation::_cubic_interpolate_in_time(const real_t &in_pre_a, const real_t &in_a_arg, const real_t &in_b_arg, const real_t &in_post_b, real_t in_c, real_t in_pre_a_t, real_t in_b_t, real_t in_post_b_t) const {
	return Math::cubic_interpolate_in_time(in_a_arg, in_b_arg, in_pre_a, in_post_b, in_c, in_b_t, in_pre_a_t, in_post_b_t);
}

Variant Animation::_cubic_interpolate_angle_in_time(const Variant &in_pre_a, const Variant &in_a_arg, const Variant &in_b_arg, const Variant &in_post_b, real_t in_c, real_t in_pre_a_t, real_t in_b_t, real_t in_post_b_t) const {
	if (animation_angle_blend::are_float_angles({ &in_a_arg, &in_b_arg, &in_pre_a, &in_post_b })) {
		const real_t from = in_a_arg;
		const real_t to = in_b_arg;
		const real_t before = in_pre_a;
		const real_t after = in_post_b;
		return animation_angle_blend::wrap_to_turn(Math::cubic_interpolate_angle_in_time(from, to, before, after, in_c, in_b_t, in_pre_a_t, in_post_b_t));
	}
	return _cubic_interpolate_in_time(in_pre_a, in_a_arg, in_b_arg, in_post_b, in_c, in_pre_a_t, in_b_t, in_post_b_t);
}

namespace animation_makima {

// The six values around the segment being blended. The segment runs from `from` to `to`.
template <typename V>
struct Knots {
	V from;
	V to;
	V pre;
	V post;
	V pre_pre;
	V post_post;
};

// The blend weight in 0 to 1 and the time of each key counted from `from`.
struct Timing {
	double weight;
	double to_t;
	double pre_t;
	double post_t;
	double pre_pre_t;
	double post_post_t;
};

// The slope of every segment between neighboring keys, named by the two keys it joins.
struct Slopes {
	double pre_pre_to_pre;
	double pre_to_from;
	double from_to_to;
	double to_to_post;
	double post_to_post_post;
};

// Two values with a tangent at each and the time between them.
struct HermiteSegment {
	double from;
	double to;
	double tangent_from;
	double tangent_to;
	double span;
};

// Two keys at the same time give no slope. The slope is borrowed from the opposite side, or
// extended from the segment's own slope, so that a repeated key does not divide by zero.
Slopes segment_slopes(const Knots<double> &in_knots, const Timing &in_timing) {
	const bool to_coincides = in_timing.to_t == 0;
	const bool pre_coincides = in_timing.pre_t == 0;
	const bool post_coincides = in_timing.post_t - in_timing.to_t == 0;
	const bool pre_pre_coincides = in_timing.pre_t - in_timing.pre_pre_t == 0;
	const bool post_post_coincides = in_timing.post_post_t - in_timing.post_t == 0;

	Slopes slopes;
	slopes.from_to_to = to_coincides ? 0.0 : (in_knots.to - in_knots.from) / in_timing.to_t;
	slopes.pre_to_from = pre_coincides ? 0.0 : (in_knots.from - in_knots.pre) / -in_timing.pre_t;
	slopes.to_to_post = post_coincides ? 0.0 : (in_knots.post - in_knots.to) / (in_timing.post_t - in_timing.to_t);
	if (pre_coincides) {
		slopes.pre_to_from = post_coincides ? slopes.from_to_to : Animation::akima_extrapolate(slopes.from_to_to, slopes.to_to_post);
	}
	if (post_coincides) {
		slopes.to_to_post = pre_coincides ? slopes.from_to_to : Animation::akima_extrapolate(slopes.from_to_to, slopes.pre_to_from);
	}
	slopes.pre_pre_to_pre = pre_pre_coincides ? Animation::akima_extrapolate(slopes.pre_to_from, slopes.from_to_to) : (in_knots.pre - in_knots.pre_pre) / (in_timing.pre_t - in_timing.pre_pre_t);
	slopes.post_to_post_post = post_post_coincides ? Animation::akima_extrapolate(slopes.to_to_post, slopes.from_to_to) : (in_knots.post_post - in_knots.post) / (in_timing.post_post_t - in_timing.post_t);
	return slopes;
}

// Cubic Hermite blend of the segment at a weight from 0 to 1.
double hermite(const HermiteSegment &in_segment, double in_weight) {
	const double weight_squared = in_weight * in_weight;
	const double weight_cubed = weight_squared * in_weight;
	const double basis_from = 2.0 * weight_cubed - 3.0 * weight_squared + 1.0;
	const double basis_tangent_from = weight_cubed - 2.0 * weight_squared + in_weight;
	const double basis_to = -2.0 * weight_cubed + 3.0 * weight_squared;
	const double basis_tangent_to = weight_cubed - weight_squared;
	return basis_from * in_segment.from + basis_tangent_from * in_segment.span * in_segment.tangent_from + basis_to * in_segment.to + basis_tangent_to * in_segment.span * in_segment.tangent_to;
}

// Blends each of the first `in_axes` components on its own and keeps the other components of `in_start`.
template <typename V>
V blend_axes(const V &in_start, int in_axes, const Knots<V> &in_knots, const Timing &in_timing) {
	V result = in_start;
	for (int axis = 0; axis < in_axes; axis++) {
		result[axis] = Animation::makima_interpolate_in_time(in_knots.from[axis], in_knots.to[axis], in_knots.pre[axis], in_knots.post[axis], in_knots.pre_pre[axis], in_knots.post_post[axis],
				in_timing.weight, in_timing.to_t, in_timing.pre_t, in_timing.post_t, in_timing.pre_pre_t, in_timing.post_post_t);
	}
	return result;
}

// A rotation and its negative are the same rotation. Each neighbor is flipped to the short side of the key inside it.
struct SignedRotation {
	Quaternion value;
	bool flipped;
};

SignedRotation align_sign(const Quaternion &in_inner, bool in_inner_flipped, const Quaternion &in_outer) {
	const real_t alignment = in_inner.dot(in_outer);
	const bool flip = in_inner_flipped ? alignment <= 0 : std::signbit(alignment);
	return { flip ? -in_outer : in_outer, flip };
}

// Passing through a basis lines up rotations that are equal but stored as different quaternions.
Quaternion canonical_rotation(const Quaternion &in_rotation) {
	return Basis(in_rotation).get_rotation_quaternion();
}

// Turns an angle into the equivalent angle nearest to the reference, so that blending does not spin the long way round.
double unwrap_toward(double in_reference, double in_angle) {
	const double diff = Math::fmod(in_angle - in_reference, Math::TAU);
	return in_reference + Math::fmod(2.0 * diff, Math::TAU) - diff;
}

} // namespace animation_makima

// Estimates a slope past the last key by continuing the trend of the two slopes next to it.
double Animation::akima_extrapolate(double in_edge, double in_edge_next) {
	return 2.0 * in_edge - in_edge_next;
}

// The tangent at the joint between the middle two of four slopes. The slope on the calmer side
// counts for more, which stops the curve from overshooting between keys.
double Animation::makima_tangent(double in_p0, double in_p1, double in_p2, double in_p3) {
	const double change_after = Math::abs(in_p3 - in_p2) + Math::abs(in_p3 + in_p2) * 0.5;
	const double change_before = Math::abs(in_p1 - in_p0) + Math::abs(in_p1 + in_p0) * 0.5;
	if (change_after + change_before == 0) {
		return (in_p1 + in_p2) * 0.5;
	}
	return (change_after * in_p1 + change_before * in_p2) / (change_after + change_before);
}

// Modified Akima (makima) blend between two values, as described for MATLAB's makima. It joins
// the keys with a cubic curve whose tangents come from the slopes of the segments around it.
double Animation::makima_interpolate_in_time(double in_from, double in_to, double in_pre, double in_post, double in_pre_pre, double in_post_post, double in_weight,
		double in_to_t, double in_pre_t, double in_post_t, double in_pre_pre_t, double in_post_post_t) {
	const animation_makima::Knots<double> knots = { in_from, in_to, in_pre, in_post, in_pre_pre, in_post_post };
	const animation_makima::Timing timing = { in_weight, in_to_t, in_pre_t, in_post_t, in_pre_pre_t, in_post_post_t };
	const animation_makima::Slopes slopes = animation_makima::segment_slopes(knots, timing);
	const double tangent_from = makima_tangent(slopes.pre_pre_to_pre, slopes.pre_to_from, slopes.from_to_to, slopes.to_to_post);
	const double tangent_to = makima_tangent(slopes.pre_to_from, slopes.from_to_to, slopes.to_to_post, slopes.post_to_post_post);
	return animation_makima::hermite({ in_from, in_to, tangent_from, tangent_to, in_to_t }, in_weight);
}

double Animation::makima_interpolate_angle_in_time(double in_from, double in_to, double in_pre, double in_post, double in_pre_pre, double in_post_post, double in_weight,
		double in_to_t, double in_pre_t, double in_post_t, double in_pre_pre_t, double in_post_post_t) {
	// Each angle is moved to the turn nearest its inner neighbor, working outward from `from`.
	const double from_rot = Math::fmod(in_from, Math::TAU);
	const double pre_rot = animation_makima::unwrap_toward(from_rot, in_pre);
	const double pre_pre_rot = animation_makima::unwrap_toward(pre_rot, in_pre_pre);
	const double to_rot = animation_makima::unwrap_toward(from_rot, in_to);
	const double post_rot = animation_makima::unwrap_toward(to_rot, in_post);
	const double post_post_rot = animation_makima::unwrap_toward(post_rot, in_post_post);
	return makima_interpolate_in_time(from_rot, to_rot, pre_rot, post_rot, pre_pre_rot, post_post_rot, in_weight, in_to_t, in_pre_t, in_post_t, in_pre_pre_t, in_post_post_t);
}

Vector2 Animation::makima_interpolate_in_time(const Vector2 &in_from, const Vector2 &in_to, const Vector2 &in_pre, const Vector2 &in_post, const Vector2 &in_pre_pre, const Vector2 &in_post_post, real_t in_weight,
		real_t in_to_t, real_t in_pre_t, real_t in_post_t, real_t in_pre_pre_t, real_t in_post_post_t) {
	const animation_makima::Knots<Vector2> knots = { in_from, in_to, in_pre, in_post, in_pre_pre, in_post_post };
	const animation_makima::Timing timing = { in_weight, in_to_t, in_pre_t, in_post_t, in_pre_pre_t, in_post_post_t };
	return animation_makima::blend_axes(in_from, 2, knots, timing);
}

Vector3 Animation::makima_interpolate_in_time(const Vector3 &in_from, const Vector3 &in_to, const Vector3 &in_pre, const Vector3 &in_post, const Vector3 &in_pre_pre, const Vector3 &in_post_post, real_t in_weight,
		real_t in_to_t, real_t in_pre_t, real_t in_post_t, real_t in_pre_pre_t, real_t in_post_post_t) {
	const animation_makima::Knots<Vector3> knots = { in_from, in_to, in_pre, in_post, in_pre_pre, in_post_post };
	const animation_makima::Timing timing = { in_weight, in_to_t, in_pre_t, in_post_t, in_pre_pre_t, in_post_post_t };
	return animation_makima::blend_axes(in_from, 3, knots, timing);
}

Vector4 Animation::makima_interpolate_in_time(const Vector4 &in_from, const Vector4 &in_to, const Vector4 &in_pre, const Vector4 &in_post, const Vector4 &in_pre_pre, const Vector4 &in_post_post, real_t in_weight,
		real_t in_to_t, real_t in_pre_t, real_t in_post_t, real_t in_pre_pre_t, real_t in_post_post_t) {
	const animation_makima::Knots<Vector4> knots = { in_from, in_to, in_pre, in_post, in_pre_pre, in_post_post };
	const animation_makima::Timing timing = { in_weight, in_to_t, in_pre_t, in_post_t, in_pre_pre_t, in_post_post_t };
	return animation_makima::blend_axes(in_from, 4, knots, timing);
}

Quaternion Animation::spherical_makima_interpolate_in_time(const Quaternion &in_from, const Quaternion &in_to, const Quaternion &in_pre, const Quaternion &in_post, const Quaternion &in_pre_pre, const Quaternion &in_post_post, real_t in_weight,
		real_t in_to_t, real_t in_pre_t, real_t in_post_t, real_t in_pre_pre_t, real_t in_post_post_t) {
#ifdef MATH_CHECKS
	RETURN_VALUE_IF_MSG(!in_from.is_normalized(), Quaternion(), "The start quaternion " + in_from.operator String() + " must be normalized.");
	RETURN_VALUE_IF_MSG(!in_to.is_normalized(), Quaternion(), "The end quaternion " + in_to.operator String() + " must be normalized.");
#endif
	using animation_makima::align_sign;
	using animation_makima::canonical_rotation;

	// Flip each neighbor to the short path from the key inside it, working outward from the two keys being blended.
	const Quaternion from_q = canonical_rotation(in_from);
	const animation_makima::SignedRotation pre = align_sign(from_q, false, canonical_rotation(in_pre));
	const animation_makima::SignedRotation pre_pre = align_sign(pre.value, pre.flipped, canonical_rotation(in_pre_pre));
	const animation_makima::SignedRotation to = align_sign(from_q, false, canonical_rotation(in_to));
	const animation_makima::SignedRotation post = align_sign(to.value, to.flipped, canonical_rotation(in_post));
	const animation_makima::SignedRotation post_post = align_sign(post.value, post.flipped, canonical_rotation(in_post_post));

	// The logarithm of a rotation is a plain vector, so each axis can be blended like a number.
	// Taking it relative to the plain slerp keeps the logarithms small.
	const Quaternion blend_q = from_q.slerp(to.value, in_weight).normalized();
	const Quaternion into_blend_space = blend_q.inverse();
	const Quaternion ln_pre = (into_blend_space * pre.value).log();
	const Quaternion ln_post = (into_blend_space * post.value).log();
	const animation_makima::Knots<Quaternion> logs = {
		(into_blend_space * from_q).log(),
		(into_blend_space * to.value).log(),
		ln_pre,
		ln_post,
		(into_blend_space * pre_pre.value).get_nearest_log(ln_pre),
		(into_blend_space * post_post.value).get_nearest_log(ln_post),
	};
	const animation_makima::Timing timing = { in_weight, in_to_t, in_pre_t, in_post_t, in_pre_pre_t, in_post_post_t };
	const Quaternion ln = animation_makima::blend_axes(Quaternion(0, 0, 0, 0), 3, logs, timing);
	return blend_q * ln.exp();
}

// Makima blends, one per value type.

Vector3 Animation::_makima_interpolate_in_time(const Vector3 &in_pre_pre_a, const Vector3 &in_pre_a, const Vector3 &in_a_arg, const Vector3 &in_b_arg, const Vector3 &in_post_b, const Vector3 &in_post_post_b, real_t in_c, real_t in_pre_pre_a_t, real_t in_pre_a_t, real_t in_b_t, real_t in_post_b_t, real_t in_post_post_b_t) const {
	return makima_interpolate_in_time(in_a_arg, in_b_arg, in_pre_a, in_post_b, in_pre_pre_a, in_post_post_b, in_c, in_b_t, in_pre_a_t, in_post_b_t, in_pre_pre_a_t, in_post_post_b_t);
}

Quaternion Animation::_makima_interpolate_in_time(const Quaternion &in_pre_pre_a, const Quaternion &in_pre_a, const Quaternion &in_a_arg, const Quaternion &in_b_arg, const Quaternion &in_post_b, const Quaternion &in_post_post_b, real_t in_c, real_t in_pre_pre_a_t, real_t in_pre_a_t, real_t in_b_t, real_t in_post_b_t, real_t in_post_post_b_t) const {
	return spherical_makima_interpolate_in_time(in_a_arg, in_b_arg, in_pre_a, in_post_b, in_pre_pre_a, in_post_post_b, in_c, in_b_t, in_pre_a_t, in_post_b_t, in_pre_pre_a_t, in_post_post_b_t);
}

Variant Animation::_makima_interpolate_in_time(const Variant &in_pre_pre_a, const Variant &in_pre_a, const Variant &in_a_arg, const Variant &in_b_arg, const Variant &in_post_b, const Variant &in_post_post_b, real_t in_c, real_t in_pre_pre_a_t, real_t in_pre_a_t, real_t in_b_t, real_t in_post_b_t, real_t in_post_post_b_t) const {
	return makima_interpolate_in_time_variant(in_pre_pre_a, in_pre_a, in_a_arg, in_b_arg, in_post_b, in_post_post_b, in_c, in_pre_pre_a_t, in_pre_a_t, in_b_t, in_post_b_t, in_post_post_b_t);
}

real_t Animation::_makima_interpolate_in_time(const real_t &in_pre_pre_a, const real_t &in_pre_a, const real_t &in_a_arg, const real_t &in_b_arg, const real_t &in_post_b, const real_t &in_post_post_b, real_t in_c, real_t in_pre_pre_a_t, real_t in_pre_a_t, real_t in_b_t, real_t in_post_b_t, real_t in_post_post_b_t) const {
	return makima_interpolate_in_time(in_a_arg, in_b_arg, in_pre_a, in_post_b, in_pre_pre_a, in_post_post_b, in_c, in_b_t, in_pre_a_t, in_post_b_t, in_pre_pre_a_t, in_post_post_b_t);
}

Variant Animation::_makima_interpolate_angle_in_time(const Variant &in_pre_pre_a, const Variant &in_pre_a, const Variant &in_a_arg, const Variant &in_b_arg, const Variant &in_post_b, const Variant &in_post_post_b, real_t in_c, real_t in_pre_pre_a_t, real_t in_pre_a_t, real_t in_b_t, real_t in_post_b_t, real_t in_post_post_b_t) const {
	if (animation_angle_blend::are_float_angles({ &in_a_arg, &in_b_arg, &in_pre_a, &in_post_b, &in_pre_pre_a, &in_post_post_b })) {
		const real_t from = in_a_arg;
		const real_t to = in_b_arg;
		const real_t pre = in_pre_a;
		const real_t post = in_post_b;
		const real_t pre_pre = in_pre_pre_a;
		const real_t post_post = in_post_post_b;
		return animation_angle_blend::wrap_to_turn(makima_interpolate_angle_in_time(from, to, pre, post, pre_pre, post_post, in_c, in_b_t, in_pre_a_t, in_post_b_t, in_pre_pre_a_t, in_post_post_b_t));
	}
	return _makima_interpolate_in_time(in_pre_pre_a, in_pre_a, in_a_arg, in_b_arg, in_post_b, in_post_post_b, in_c, in_pre_pre_a_t, in_pre_a_t, in_b_t, in_post_b_t, in_post_post_b_t);
}

template <typename T>
Animation::FetchedKey Animation::_fetch_key(const LocalVector<TKey<T>> &in_keys, int in_len_arg, int in_index, bool in_loop_wrap) const {
	if (!in_loop_wrap || loop_mode == LOOP_NONE) {
		// If clamped and trying to retrieve out of range, return the end key.
		int index = CLAMP(in_index, 0, in_len_arg - 1);
		return FetchedKey(index, in_keys[index].time);
	}
	int index = Math::posmod(in_index, in_len_arg);
	int cycle = (in_index - index) / in_len_arg; // Get cycle to calculate elapsed time and identify pingpong direction.
	if (loop_mode == LOOP_LINEAR || cycle % 2 == 0) {
		return FetchedKey(index, cycle * length + in_keys[index].time);
	}
	// If an array contains indices only, ping-pong can be interpreted as mirrored posmod.
	index = in_len_arg - 1 - index;
	return FetchedKey(index, (cycle + 1) * length - in_keys[index].time);
}

template <typename T>
Animation::FetchedKeys Animation::_fetch_keys(const LocalVector<TKey<T>> &in_keys, int in_len_arg, double in_time, bool in_loop_wrap, int in_margin, bool in_backward) const {
	// The anchor is the last key at or before the time. Looking backward for a NEAREST or discrete
	// track it is the first key at or after the time instead. The anchor index is -1 when the time
	// falls before the first key. The other keys are fetched relative to the anchor.
	const int anchor = in_backward ? MIN(_find(in_keys, in_time, true), in_len_arg) : MIN(_find(in_keys, in_time), in_len_arg - 1);
	FetchedKeys fetched;
	for (int offset = -in_margin; offset <= 1 + in_margin; offset++) {
		fetched.push_back(_fetch_key(in_keys, in_len_arg, in_backward ? anchor - offset : anchor + offset, in_loop_wrap));
	}
	return fetched;
}

template <typename T>
double Animation::_get_interpolation_weighted_time(const LocalVector<TKey<T>> &in_keys, const FetchedKey &in_key_0, const FetchedKey &in_key_1, double in_time) const {
	// Two keys at the same time have no span, so the fraction stays at 0 rather than dividing by zero.
	const double span = in_key_1.second - in_key_0.second;
	double fraction = Math::is_zero_approx(span) ? 0.0 : (in_time - in_key_0.second) / span;
	const real_t transition = in_keys[in_key_0.first].transition;
	if (transition != 1.0) {
		fraction = Math::ease(fraction, transition);
	}
	return fraction;
}

template <typename T>
T Animation::_interpolate_linear(const LocalVector<TKey<T>> &in_keys, const FetchedKey &in_key_0, const FetchedKey &in_key_1, double in_time) const {
	return _interpolate(in_keys[in_key_0.first].value, in_keys[in_key_1.first].value, in_time);
}

template <typename T>
T Animation::_interpolate_linear_angle(const LocalVector<TKey<T>> &in_keys, const FetchedKey &in_key_0, const FetchedKey &in_key_1, double in_time) const {
	return _interpolate_angle(in_keys[in_key_0.first].value, in_keys[in_key_1.first].value, in_time);
}

template <typename T>
T Animation::_interpolate_cubic(const LocalVector<TKey<T>> &in_keys, const FetchedKey &in_key_m1, const FetchedKey &in_key_0, const FetchedKey &in_key_1, const FetchedKey &in_key_2, double in_time) const {
	// The argument "m1" means minus 1. Based on that, 0 means "from" and 1 means "to".
	return _cubic_interpolate_in_time(in_keys[in_key_m1.first].value, in_keys[in_key_0.first].value, in_keys[in_key_1.first].value, in_keys[in_key_2.first].value, in_time,
			in_key_m1.second - in_key_0.second, in_key_1.second - in_key_0.second, in_key_2.second - in_key_0.second);
}

template <typename T>
T Animation::_interpolate_cubic_angle(const LocalVector<TKey<T>> &in_keys, const FetchedKey &in_key_m1, const FetchedKey &in_key_0, const FetchedKey &in_key_1, const FetchedKey &in_key_2, double in_time) const {
	return _cubic_interpolate_angle_in_time(in_keys[in_key_m1.first].value, in_keys[in_key_0.first].value, in_keys[in_key_1.first].value, in_keys[in_key_2.first].value, in_time,
			in_key_m1.second - in_key_0.second, in_key_1.second - in_key_0.second, in_key_2.second - in_key_0.second);
}

template <typename T>
T Animation::_interpolate_makima(const LocalVector<TKey<T>> &in_keys, const FetchedKey &in_key_m2, const FetchedKey &in_key_m1, const FetchedKey &in_key_0, const FetchedKey &in_key_1, const FetchedKey &in_key_2, const FetchedKey &in_key_3, double in_time) const {
	return _makima_interpolate_in_time(in_keys[in_key_m2.first].value, in_keys[in_key_m1.first].value, in_keys[in_key_0.first].value, in_keys[in_key_1.first].value, in_keys[in_key_2.first].value, in_keys[in_key_3.first].value, in_time,
			in_key_m2.second - in_key_0.second, in_key_m1.second - in_key_0.second, in_key_1.second - in_key_0.second, in_key_2.second - in_key_0.second, in_key_3.second - in_key_0.second);
}

template <typename T>
T Animation::_interpolate_makima_angle(const LocalVector<TKey<T>> &in_keys, const FetchedKey &in_key_m2, const FetchedKey &in_key_m1, const FetchedKey &in_key_0, const FetchedKey &in_key_1, const FetchedKey &in_key_2, const FetchedKey &in_key_3, double in_time) const {
	return _makima_interpolate_angle_in_time(in_keys[in_key_m2.first].value, in_keys[in_key_m1.first].value, in_keys[in_key_0.first].value, in_keys[in_key_1.first].value, in_keys[in_key_2.first].value, in_keys[in_key_3.first].value, in_time,
			in_key_m2.second - in_key_0.second, in_key_m1.second - in_key_0.second, in_key_1.second - in_key_0.second, in_key_2.second - in_key_0.second, in_key_3.second - in_key_0.second);
}

namespace animation_interpolation {

// How many extra keys a kind of interpolation reads on each side of the two keys it blends.
int neighbor_count(Animation::InterpolationType in_type) {
	switch (in_type) {
		case Animation::INTERPOLATION_MAKIMA:
		case Animation::INTERPOLATION_MAKIMA_ANGLE:
			return 2;
		case Animation::INTERPOLATION_CUBIC:
		case Animation::INTERPOLATION_CUBIC_ANGLE:
			return 1;
		default:
			return 0;
	}
}

} // namespace animation_interpolation

template <typename T>
T Animation::_interpolate(const LocalVector<TKey<T>> &in_keys, double in_time, InterpolationType in_interp, bool in_loop_wrap, bool *in_ok_arg, bool in_backward) const {
	// Keys past the animation length do not count. The search returns -1 when the only keys are
	// past it and -2 when there are none.
	const int key_count = _find(in_keys, length) + 1;
	if (key_count <= 0) {
		if (in_ok_arg) {
			*in_ok_arg = false;
		}
		return T();
	}
	if (in_ok_arg) {
		*in_ok_arg = true;
	}
	if (key_count == 1) {
		return in_keys[0].value;
	}

	const int margin = animation_interpolation::neighbor_count(in_interp);
	// Backward only changes which key NEAREST and discrete tracks pick. The other kinds give the same result in both directions.
	const bool backward = in_backward && in_interp == INTERPOLATION_NEAREST;
	const FetchedKeys keys = _fetch_keys(in_keys, key_count, in_time, in_loop_wrap, margin, backward);
	const int from_index = keys[margin].first;
	if (in_keys[from_index].transition == 0) {
		// A transition of 0 holds the key's value until the next key.
		return in_keys[from_index].value;
	}

	const double weighted_time = _get_interpolation_weighted_time(in_keys, keys[margin], keys[margin + 1], in_time);
	switch (in_interp) {
		case INTERPOLATION_LINEAR:
			return _interpolate_linear(in_keys, keys[0], keys[1], weighted_time);
		case INTERPOLATION_LINEAR_ANGLE:
			return _interpolate_linear_angle(in_keys, keys[0], keys[1], weighted_time);
		case INTERPOLATION_CUBIC:
			return _interpolate_cubic(in_keys, keys[0], keys[1], keys[2], keys[3], weighted_time);
		case INTERPOLATION_CUBIC_ANGLE:
			return _interpolate_cubic_angle(in_keys, keys[0], keys[1], keys[2], keys[3], weighted_time);
		case INTERPOLATION_MAKIMA:
			return _interpolate_makima(in_keys, keys[0], keys[1], keys[2], keys[3], keys[4], keys[5], weighted_time);
		case INTERPOLATION_MAKIMA_ANGLE:
			return _interpolate_makima_angle(in_keys, keys[0], keys[1], keys[2], keys[3], keys[4], keys[5], weighted_time);
		default:
			return in_keys[from_index].value;
	}
}

Variant Animation::value_track_interpolate(int in_track, double in_time, bool in_backward) const {
	RETURN_VALUE_IF_BAD_UNSIGNED_INDEX((uint32_t)in_track, tracks.size(), 0);
	Track *t = tracks[in_track];
	RETURN_VALUE_IF(t->type != TYPE_VALUE, Variant());
	ValueTrack *vt = static_cast<ValueTrack *>(t);

	bool ok = false;

	Variant res = _interpolate(vt->keys, in_time, vt->update_mode == UPDATE_DISCRETE ? INTERPOLATION_NEAREST : vt->interpolation, vt->loop_wrap, &ok, in_backward);

	if (ok) {
		return res;
	}

	return Variant();
}

void Animation::value_track_set_update_mode(int in_track, UpdateMode in_mode) {
	RETURN_IF_BAD_UNSIGNED_INDEX((uint32_t)in_track, tracks.size());
	Track *t = tracks[in_track];
	RETURN_IF(t->type != TYPE_VALUE);
	RETURN_IF_BAD_INDEX((int)in_mode, 3);

	ValueTrack *vt = static_cast<ValueTrack *>(t);
	vt->update_mode = in_mode;

	refresh_capture_flag();
	emit_changed();
}

Animation::UpdateMode Animation::value_track_get_update_mode(int in_track) const {
	RETURN_VALUE_IF_BAD_UNSIGNED_INDEX((uint32_t)in_track, tracks.size(), UPDATE_CONTINUOUS);
	Track *t = tracks[in_track];
	RETURN_VALUE_IF(t->type != TYPE_VALUE, UPDATE_CONTINUOUS);

	ValueTrack *vt = static_cast<ValueTrack *>(t);
	return vt->update_mode;
}

template <typename T>
void Animation::append_window_indices(const LocalVector<T> &in_keys, const KeyWindow &in_window, LocalVector<int> *out_indices) {
	// Keys are sorted by time, so each edge of the window is a binary search. A key within the
	// comparison tolerance of an edge counts as sitting on it.
	const bool backward = in_window.backward;
	const auto precedes = [backward](double in_key_time, double in_edge) {
		const bool on_edge = Math::is_equal_approx(in_key_time, in_edge);
		return backward ? (in_key_time < in_edge && !on_edge) : (in_key_time < in_edge || on_edge);
	};
	const auto count_preceding = [&](double in_edge) {
		uint32_t low = 0;
		uint32_t high = in_keys.size();
		while (low < high) {
			const uint32_t middle = low + (high - low) / 2;
			if (precedes(in_keys[middle].time, in_edge)) {
				low = middle + 1;
			} else {
				high = middle;
			}
		}
		return int(low);
	};

	const int first = count_preceding(in_window.from);
	const int end = count_preceding(in_window.to);
	if (backward) {
		for (int i = end - 1; i >= first; i--) {
			out_indices->push_back(i);
		}
	} else {
		for (int i = first; i < end; i++) {
			out_indices->push_back(i);
		}
	}
}

void Animation::append_track_window_indices(const Track *in_track, const KeyWindow &in_window, LocalVector<int> *out_indices) const {
	if (in_track->compressed_track >= 0) {
		// A compressed track reads from a start time over a length and always lists keys in time order.
		const double span = in_window.to - in_window.from;
		if (in_track->type == TYPE_BLEND_SHAPE) {
			compressed_key_indices_in_range<1>(in_track->compressed_track, in_window.from, span, out_indices);
		} else {
			compressed_key_indices_in_range<3>(in_track->compressed_track, in_window.from, span, out_indices);
		}
		return;
	}
	visit_keys(in_track, [&](const auto &in_keys) {
		append_window_indices(in_keys, in_window, out_indices);
	});
}

void Animation::append_exact_key_index(int in_track, double in_time, LocalVector<int> *out_indices) const {
	const int key = track_find_key(in_track, in_time, FIND_MODE_EXACT);
	if (key >= 0) {
		out_indices->push_back(key);
	}
}

bool Animation::collect_linear_loop_keys(int in_track, RangeQuery &io_query, LocalVector<int> *out_indices) const {
	KeyWindow &window = io_query.window;
	const double start = io_query.loop_start;
	const double end = io_query.loop_end;
	if (window.from > end || window.from < start) {
		window.from = Math::fposmod(window.from, end);
	}
	if (window.to > end || window.to < start) {
		window.to = Math::fposmod(window.to, end);
	}

	if (window.from > window.to) {
		// The playhead went past the loop point, so the window is the tail of the loop and then its
		// head. The epsilon keeps a key that sits on a loop edge inside its half.
		const Track *track = tracks[in_track];
		const KeyWindow tail = { window.from, end + CMP_EPSILON, window.backward };
		const KeyWindow head = { start - CMP_EPSILON, window.to, window.backward };
		append_track_window_indices(track, window.backward ? head : tail, out_indices);
		append_track_window_indices(track, window.backward ? tail : head, out_indices);
		return true;
	}

	if (io_query.looped_flag == LOOPED_FLAG_NONE) {
		return false;
	}
	// A forward window leaves out the key at its start and a backward window leaves out the key at
	// its end. Right after a loop restart that is the key on the loop edge, so add it by hand.
	if (!window.backward && Math::is_equal_approx(window.from, start)) {
		append_exact_key_index(in_track, start, out_indices);
	} else if (window.backward && Math::is_equal_approx(window.to, end)) {
		append_exact_key_index(in_track, end, out_indices);
	}
	return false;
}

bool Animation::collect_pingpong_loop_keys(const Track *in_track, RangeQuery &io_query, LocalVector<int> *out_indices) const {
	KeyWindow &window = io_query.window;
	const double start = io_query.loop_start;
	const double end = io_query.loop_end;
	if (window.from > end || window.from < start) {
		window.from = Math::pingpong(window.from, length);
	}
	if (window.to > end || window.to < start) {
		window.to = Math::pingpong(window.to, length);
	}

	if (io_query.looped_flag == LOOPED_FLAG_START) {
		// The playhead turned at the start: it read down to the start and then up again.
		append_track_window_indices(in_track, KeyWindow{ start, window.from, true }, out_indices);
		append_track_window_indices(in_track, KeyWindow{ start, window.to, false }, out_indices);
		return true;
	}
	if (io_query.looped_flag == LOOPED_FLAG_END) {
		// The playhead turned at the end: it read up to the end and then down again.
		append_track_window_indices(in_track, KeyWindow{ window.from, end, false }, out_indices);
		append_track_window_indices(in_track, KeyWindow{ window.to, end, true }, out_indices);
		return true;
	}

	// A key on an edge is read in the next step, after the turn, so leave it out of this one.
	if (!window.backward && Math::is_equal_approx(window.to, end)) {
		window.to -= CMP_EPSILON;
	} else if (window.backward && Math::is_equal_approx(window.from, start)) {
		window.from += CMP_EPSILON;
	}
	return false;
}

void Animation::track_get_key_indices_in_range(int in_track, double in_time, double in_delta_arg, double in_start, double in_end_arg, LocalVector<int> *out_indices, Animation::LoopedFlag in_looped_flag) const {
	RETURN_IF_BAD_UNSIGNED_INDEX((uint32_t)in_track, tracks.size());

	// A zero step covers no time. Returning here stops the same key from firing every frame.
	if (in_delta_arg == 0) {
		return;
	}

	RangeQuery query = { { in_time - in_delta_arg, in_time, false }, in_start, in_end_arg, in_looped_flag };
	if (query.loop_start < 0) {
		query.loop_start = 0;
	}
	if (query.loop_end > length) {
		query.loop_end = length;
	}
	if (query.window.from > query.window.to) {
		SWAP(query.window.from, query.window.to);
		query.window.backward = true;
	}

	bool answered = false;
	switch (loop_mode) {
		case LOOP_NONE: {
			// Playback stops at the end, so no time outside 0 to the end is read.
			const double end = query.loop_end;
			const auto clamp_time = [end](double in_clamped) {
				if (in_clamped < 0) {
					in_clamped = 0;
				}
				return in_clamped > end ? end : in_clamped;
			};
			query.window.from = clamp_time(query.window.from);
			query.window.to = clamp_time(query.window.to);
		} break;
		case LOOP_LINEAR:
			answered = collect_linear_loop_keys(in_track, query, out_indices);
			break;
		case LOOP_PINGPONG:
			answered = collect_pingpong_loop_keys(tracks[in_track], query, out_indices);
			break;
	}
	if (!answered) {
		append_track_window_indices(tracks[in_track], query.window, out_indices);
	}
}

// Returns the index of the marker at the time, or -1 when no marker sits there.
int Animation::find_marker_at(double in_time) const {
	const int index = _find(marker_names, in_time);
	const bool is_hit = (uint32_t)index < marker_names.size() && Math::is_equal_approx(marker_names[index].time, in_time);
	return is_hit ? index : -1;
}

void Animation::add_marker(const StringName &in_name_arg, double in_time) {
	const int existing = find_marker_at(in_time);
	if (existing >= 0) {
		// A time holds one marker, so the new name takes the place of the old one.
		marker_times.erase(marker_names[existing].name);
		marker_colors.erase(marker_names[existing].name);
		marker_names[existing].name = in_name_arg;
	} else {
		_marker_insert(in_time, marker_names, MarkerKey(in_time, in_name_arg));
	}
	marker_times.insert(in_name_arg, in_time);
	marker_colors.insert(in_name_arg, Color(1, 1, 1));
}

void Animation::remove_marker(const StringName &in_name_arg) {
	HashMap<StringName, double>::Iterator time_entry = marker_times.find(in_name_arg);
	RETURN_IF(!time_entry);
	const int index = find_marker_at(time_entry->value);
	RETURN_IF(index < 0);
	marker_names.remove_at(index);
	marker_times.remove(time_entry);
	marker_colors.erase(in_name_arg);
}

bool Animation::has_marker(const StringName &in_name_arg) const {
	return marker_times.has(in_name_arg);
}

StringName Animation::get_marker_at_time(double in_time) const {
	const int index = find_marker_at(in_time);
	return index >= 0 ? marker_names[index].name : StringName();
}

StringName Animation::get_next_marker(double in_time) const {
	// The search finds the last marker at or before the time, or -1 when the time is before the first marker.
	// The marker after that one is the next marker.
	const int before = _find(marker_names, in_time);
	const int next = before + 1;
	if (before >= -1 && next < (int)marker_names.size()) {
		return marker_names[next].name;
	}
	return StringName();
}

StringName Animation::get_prev_marker(double in_time) const {
	// The cast turns -1 (before the first marker) and -2 (no markers) into an out of range index.
	const int before = _find(marker_names, in_time);
	return (uint32_t)before < marker_names.size() ? marker_names[before].name : StringName();
}

double Animation::get_marker_time(const StringName &in_name_arg) const {
	RETURN_VALUE_IF(!marker_times.has(in_name_arg), -1);
	return marker_times.get(in_name_arg);
}

// The names come back as a packed array, not a typed array of StringName.
PackedStringArray Animation::get_marker_names() const {
	// Scripts get a packed array of names in time order, not a typed array of StringName.
	PackedStringArray names;
	names.resize(marker_names.size());
	String *write = names.ptrw();
	for (uint32_t i = 0; i < marker_names.size(); i++) {
		write[i] = marker_names[i].name;
	}
	return names;
}

Color Animation::get_marker_color(const StringName &in_name_arg) const {
	RETURN_VALUE_IF(!marker_colors.has(in_name_arg), Color());
	return marker_colors[in_name_arg];
}

void Animation::set_marker_color(const StringName &in_name_arg, const Color &in_color) {
	marker_colors[in_name_arg] = in_color;
}

Vector<Variant> Animation::method_track_get_params(int in_track, int in_key_idx) const {
	RETURN_VALUE_IF_BAD_UNSIGNED_INDEX((uint32_t)in_track, tracks.size(), Vector<Variant>());
	Track *t = tracks[in_track];
	RETURN_VALUE_IF(t->type != TYPE_METHOD, Vector<Variant>());

	MethodTrack *pm = static_cast<MethodTrack *>(t);

	RETURN_VALUE_IF_BAD_UNSIGNED_INDEX((uint32_t)in_key_idx, pm->keys.size(), Vector<Variant>());

	const MethodKey &mk = pm->keys[in_key_idx];

	return mk.params;
}

StringName Animation::method_track_get_name(int in_track, int in_key_idx) const {
	RETURN_VALUE_IF_BAD_UNSIGNED_INDEX((uint32_t)in_track, tracks.size(), StringName());
	Track *t = tracks[in_track];
	RETURN_VALUE_IF(t->type != TYPE_METHOD, StringName());

	MethodTrack *pm = static_cast<MethodTrack *>(t);

	RETURN_VALUE_IF_BAD_UNSIGNED_INDEX((uint32_t)in_key_idx, pm->keys.size(), StringName());

	return pm->keys[in_key_idx].method;
}

Array Animation::make_default_bezier_key(float in_value) {
	// The layout is [value, in handle x, in handle y, out handle x, out handle y]. Both handles
	// lie flat and reach a quarter second, or less when the animation is shorter than half a second.
	const double longest_reach = length / 2.0;
	Array key;
	key.push_back(in_value);
	key.push_back(MAX(-0.25, -longest_reach));
	key.push_back(0);
	key.push_back(MIN(0.25, longest_reach));
	key.push_back(0);
	return key;
}

int Animation::bezier_track_insert_key(int in_track, double in_time, real_t in_value, const Vector2 &in_in_handle, const Vector2 &in_out_handle) {
	RETURN_VALUE_IF_BAD_UNSIGNED_INDEX((uint32_t)in_track, tracks.size(), -1);
	Track *t = tracks[in_track];
	RETURN_VALUE_IF(t->type != TYPE_BEZIER, -1);

	BezierTrack *bt = static_cast<BezierTrack *>(t);

	TKey<BezierKey> k;
	k.time = in_time;
	k.value.value = in_value;
	k.value.in_handle = in_in_handle;
	if (k.value.in_handle.x > 0) {
		k.value.in_handle.x = 0;
	}
	k.value.out_handle = in_out_handle;
	if (k.value.out_handle.x < 0) {
		k.value.out_handle.x = 0;
	}

	int key = bt->insert_key(k);

	emit_changed();

	return key;
}

void Animation::bezier_track_set_key_value(int in_track, int in_index, real_t in_value) {
	RETURN_IF_BAD_UNSIGNED_INDEX((uint32_t)in_track, tracks.size());
	Track *t = tracks[in_track];
	RETURN_IF(t->type != TYPE_BEZIER);

	BezierTrack *bt = static_cast<BezierTrack *>(t);

	RETURN_IF_BAD_UNSIGNED_INDEX((uint32_t)in_index, bt->keys.size());

	bt->keys[in_index].value.value = in_value;

	emit_changed();
}

void Animation::bezier_track_set_key_in_handle(int in_track, int in_index, const Vector2 &in_handle_arg, real_t in_balanced_value_time_ratio) {
	RETURN_IF_BAD_UNSIGNED_INDEX((uint32_t)in_track, tracks.size());
	Track *t = tracks[in_track];
	RETURN_IF(t->type != TYPE_BEZIER);

	BezierTrack *bt = static_cast<BezierTrack *>(t);

	RETURN_IF_BAD_UNSIGNED_INDEX((uint32_t)in_index, bt->keys.size());

	Vector2 in_handle = in_handle_arg;
	if (in_handle.x > 0) {
		in_handle.x = 0;
	}
	bt->keys[in_index].value.in_handle = in_handle;

#ifdef TOOLS_ENABLED
	if (bt->keys[in_index].value.handle_mode == HANDLE_MODE_LINEAR) {
		bt->keys[in_index].value.in_handle = Vector2();
		bt->keys[in_index].value.out_handle = Vector2();
	} else if (bt->keys[in_index].value.handle_mode == HANDLE_MODE_BALANCED) {
		Transform2D xform;
		xform.set_scale(Vector2(1.0, 1.0 / in_balanced_value_time_ratio));

		Vector2 vec_out = xform.xform(bt->keys[in_index].value.out_handle);
		Vector2 vec_in = xform.xform(in_handle);

		bt->keys[in_index].value.out_handle = xform.affine_inverse().xform(-vec_in.normalized() * vec_out.length());
	} else if (bt->keys[in_index].value.handle_mode == HANDLE_MODE_MIRRORED) {
		bt->keys[in_index].value.out_handle = -in_handle;
	}
#endif // TOOLS_ENABLED

	emit_changed();
}

void Animation::bezier_track_set_key_out_handle(int in_track, int in_index, const Vector2 &in_handle_arg, real_t in_balanced_value_time_ratio) {
	RETURN_IF_BAD_UNSIGNED_INDEX((uint32_t)in_track, tracks.size());
	Track *t = tracks[in_track];
	RETURN_IF(t->type != TYPE_BEZIER);

	BezierTrack *bt = static_cast<BezierTrack *>(t);

	RETURN_IF_BAD_UNSIGNED_INDEX((uint32_t)in_index, bt->keys.size());

	Vector2 out_handle = in_handle_arg;
	if (out_handle.x < 0) {
		out_handle.x = 0;
	}
	bt->keys[in_index].value.out_handle = out_handle;

#ifdef TOOLS_ENABLED
	if (bt->keys[in_index].value.handle_mode == HANDLE_MODE_LINEAR) {
		bt->keys[in_index].value.in_handle = Vector2();
		bt->keys[in_index].value.out_handle = Vector2();
	} else if (bt->keys[in_index].value.handle_mode == HANDLE_MODE_BALANCED) {
		Transform2D xform;
		xform.set_scale(Vector2(1.0, 1.0 / in_balanced_value_time_ratio));

		Vector2 vec_in = xform.xform(bt->keys[in_index].value.in_handle);
		Vector2 vec_out = xform.xform(out_handle);

		bt->keys[in_index].value.in_handle = xform.affine_inverse().xform(-vec_out.normalized() * vec_in.length());
	} else if (bt->keys[in_index].value.handle_mode == HANDLE_MODE_MIRRORED) {
		bt->keys[in_index].value.in_handle = -out_handle;
	}
#endif // TOOLS_ENABLED

	emit_changed();
}

real_t Animation::bezier_track_get_key_value(int in_track, int in_index) const {
	RETURN_VALUE_IF_BAD_UNSIGNED_INDEX((uint32_t)in_track, tracks.size(), 0);
	Track *t = tracks[in_track];
	RETURN_VALUE_IF(t->type != TYPE_BEZIER, 0);

	BezierTrack *bt = static_cast<BezierTrack *>(t);

	RETURN_VALUE_IF_BAD_UNSIGNED_INDEX((uint32_t)in_index, bt->keys.size(), 0);

	return bt->keys[in_index].value.value;
}

Vector2 Animation::bezier_track_get_key_in_handle(int in_track, int in_index) const {
	RETURN_VALUE_IF_BAD_UNSIGNED_INDEX((uint32_t)in_track, tracks.size(), Vector2());
	Track *t = tracks[in_track];
	RETURN_VALUE_IF(t->type != TYPE_BEZIER, Vector2());

	BezierTrack *bt = static_cast<BezierTrack *>(t);

	RETURN_VALUE_IF_BAD_UNSIGNED_INDEX((uint32_t)in_index, bt->keys.size(), Vector2());

	return bt->keys[in_index].value.in_handle;
}

Vector2 Animation::bezier_track_get_key_out_handle(int in_track, int in_index) const {
	RETURN_VALUE_IF_BAD_UNSIGNED_INDEX((uint32_t)in_track, tracks.size(), Vector2());
	Track *t = tracks[in_track];
	RETURN_VALUE_IF(t->type != TYPE_BEZIER, Vector2());

	BezierTrack *bt = static_cast<BezierTrack *>(t);

	RETURN_VALUE_IF_BAD_UNSIGNED_INDEX((uint32_t)in_index, bt->keys.size(), Vector2());

	return bt->keys[in_index].value.out_handle;
}

#ifdef TOOLS_ENABLED
void Animation::bezier_track_set_key_handle_mode(int in_track, int in_index, HandleMode in_mode, HandleSetMode in_set_mode) {
	RETURN_IF_BAD_UNSIGNED_INDEX((uint32_t)in_track, tracks.size());
	Track *t = tracks[in_track];
	RETURN_IF(t->type != TYPE_BEZIER);

	BezierTrack *bt = static_cast<BezierTrack *>(t);

	RETURN_IF_BAD_UNSIGNED_INDEX((uint32_t)in_index, bt->keys.size());

	bt->keys[in_index].value.handle_mode = in_mode;

	if (in_mode != HANDLE_MODE_FREE && in_set_mode != HANDLE_SET_MODE_NONE) {
		Vector2 &in_handle = bt->keys[in_index].value.in_handle;
		Vector2 &out_handle = bt->keys[in_index].value.out_handle;
		bezier_track_calculate_handles(in_track, in_index, in_mode, in_set_mode, &in_handle, &out_handle);
	}

	emit_changed();
}

Animation::HandleMode Animation::bezier_track_get_key_handle_mode(int in_track, int in_index) const {
	RETURN_VALUE_IF_BAD_UNSIGNED_INDEX((uint32_t)in_track, tracks.size(), HANDLE_MODE_FREE);
	Track *t = tracks[in_track];
	RETURN_VALUE_IF(t->type != TYPE_BEZIER, HANDLE_MODE_FREE);

	BezierTrack *bt = static_cast<BezierTrack *>(t);

	RETURN_VALUE_IF_BAD_UNSIGNED_INDEX((uint32_t)in_index, bt->keys.size(), HANDLE_MODE_FREE);

	return bt->keys[in_index].value.handle_mode;
}

bool Animation::bezier_track_calculate_handles(int in_track, int in_index, HandleMode in_mode, HandleSetMode in_set_mode, Vector2 *out_in_handle, Vector2 *out_out_handle) {
	RETURN_VALUE_IF_BAD_INDEX(in_track, (int)tracks.size(), false);
	Track *t = tracks[in_track];
	RETURN_VALUE_IF(t->type != TYPE_BEZIER, false);

	BezierTrack *bt = static_cast<BezierTrack *>(t);
	RETURN_VALUE_IF_BAD_INDEX(in_index, (int)bt->keys.size(), false);

	int prev_key = MAX(0, in_index - 1);
	int next_key = MIN((int)bt->keys.size() - 1, in_index + 1);
	if (prev_key == next_key) {
		return false;
	}

	float time = bt->keys[in_index].time;
	float prev_time = bt->keys[prev_key].time;
	float prev_value = bt->keys[prev_key].value.value;
	float next_time = bt->keys[next_key].time;
	float next_value = bt->keys[next_key].value.value;

	return bezier_track_calculate_handles(time, prev_time, prev_value, next_time, next_value, in_mode, in_set_mode, out_in_handle, out_out_handle);
}

namespace animation_bezier_handles {

// The key being edited and the keys on either side. An end key counts as its own neighbor on the missing side.
struct Neighborhood {
	float time;
	float prev_time;
	float prev_value;
	float next_time;
	float next_value;
};

struct HandlePair {
	Vector2 incoming;
	Vector2 outgoing;
};

// Balanced handles point at the neighbors. Reset lays them flat and auto tilts them along the line
// between the two neighbors.
HandlePair balanced(const Neighborhood &in_around, Animation::HandleSetMode in_set_mode) {
	HandlePair handles;
	if (in_set_mode == Animation::HANDLE_SET_MODE_RESET) {
		const real_t reach = 1.0 / 3.0;
		handles.incoming = Vector2((in_around.prev_time - in_around.time) * reach, 0);
		handles.outgoing = Vector2((in_around.next_time - in_around.time) * reach, 0);
	} else if (in_set_mode == Animation::HANDLE_SET_MODE_AUTO) {
		const real_t reach = 1.0 / 6.0;
		const real_t slope = (in_around.next_value - in_around.prev_value) / (in_around.next_time - in_around.prev_time);
		handles.incoming.x = (in_around.prev_time - in_around.time) * reach;
		handles.incoming.y = handles.incoming.x * slope;
		handles.outgoing.x = (in_around.next_time - in_around.time) * reach;
		handles.outgoing.y = handles.outgoing.x * slope;
	}
	return handles;
}

// The time to the nearer neighbor. A neighbor at the same time as the key is an end key's missing side and is skipped.
real_t nearest_interval(const Neighborhood &in_around) {
	const real_t prev_interval = Math::abs(in_around.time - in_around.prev_time);
	const real_t next_interval = Math::abs(in_around.time - in_around.next_time);
	if (Math::is_zero_approx(prev_interval)) {
		return next_interval;
	}
	if (Math::is_zero_approx(next_interval)) {
		return prev_interval;
	}
	return MIN(prev_interval, next_interval);
}

// Mirrored handles have equal length on both sides. They reach a quarter of the way to the nearer neighbor.
HandlePair mirrored(const Neighborhood &in_around, Animation::HandleSetMode in_set_mode) {
	const real_t reach = 1.0 / 4.0;
	const real_t min_time = nearest_interval(in_around);
	HandlePair handles;
	if (in_set_mode == Animation::HANDLE_SET_MODE_RESET) {
		handles.incoming = Vector2(-min_time * reach, 0);
		handles.outgoing = Vector2(min_time * reach, 0);
	} else if (in_set_mode == Animation::HANDLE_SET_MODE_AUTO) {
		const real_t slope = (in_around.next_value - in_around.prev_value) / min_time;
		handles.incoming.x = -min_time * reach;
		handles.incoming.y = handles.incoming.x * slope;
		handles.outgoing.x = min_time * reach;
		handles.outgoing.y = handles.outgoing.x * slope;
	}
	return handles;
}

} // namespace animation_bezier_handles

bool Animation::bezier_track_calculate_handles(float in_time, float in_prev_time, float in_prev_value, float in_next_time, float in_next_value, HandleMode in_mode, HandleSetMode in_set_mode, Vector2 *out_in_handle, Vector2 *out_out_handle) {
	RETURN_VALUE_IF(in_mode == HANDLE_MODE_FREE, false);
	RETURN_VALUE_IF(in_set_mode == HANDLE_SET_MODE_NONE, false);

	const animation_bezier_handles::Neighborhood around = { in_time, in_prev_time, in_prev_value, in_next_time, in_next_value };
	// Linear handles stay at zero length.
	animation_bezier_handles::HandlePair handles;
	if (in_mode == HANDLE_MODE_BALANCED) {
		handles = animation_bezier_handles::balanced(around, in_set_mode);
	} else if (in_mode == HANDLE_MODE_MIRRORED) {
		handles = animation_bezier_handles::mirrored(around, in_set_mode);
	}

	if (out_in_handle != nullptr) {
		*out_in_handle = handles.incoming;
	}
	if (out_out_handle != nullptr) {
		*out_out_handle = handles.outgoing;
	}
	return true;
}

#endif // TOOLS_ENABLED

namespace animation_bezier_curve {

// One cubic segment between two bezier keys. The x axis is the time since the first key and the y axis is the value.
struct Segment {
	Vector2 start;
	Vector2 start_handle;
	Vector2 end_handle;
	Vector2 end;
};

// The x of a bezier curve does not grow evenly with its parameter. Bisection finds the parameter whose
// x is closest to the wanted time, and a straight line across the small gap left gives the value.
real_t value_at_time(const Segment &in_segment, double in_time) {
	const int bisection_steps = 10;
	real_t low = 0.0;
	real_t high = 1.0;
	for (int step = 0; step < bisection_steps; step++) {
		const real_t middle = (low + high) / 2;
		const Vector2 point = in_segment.start.bezier_interpolate(in_segment.start_handle, in_segment.end_handle, in_segment.end, middle);
		if (point.x < in_time) {
			low = middle;
		} else {
			high = middle;
		}
	}

	const Vector2 low_point = in_segment.start.bezier_interpolate(in_segment.start_handle, in_segment.end_handle, in_segment.end, low);
	const Vector2 high_point = in_segment.start.bezier_interpolate(in_segment.start_handle, in_segment.end_handle, in_segment.end, high);
	const real_t blend = (in_time - low_point.x) / (high_point.x - low_point.x);
	return low_point.lerp(high_point, blend).y;
}

} // namespace animation_bezier_curve

real_t Animation::bezier_track_interpolate(int in_track, double in_time) const {
	RETURN_VALUE_IF_BAD_UNSIGNED_INDEX((uint32_t)in_track, tracks.size(), 0);
	const Track *track = tracks[in_track];
	RETURN_VALUE_IF(track->type != TYPE_BEZIER, 0);
	const LocalVector<TKey<BezierKey>> &keys = static_cast<const BezierTrack *>(track)->keys;

	// Keys past the animation length do not count. With none left there is nothing to blend, and with one the value is constant.
	const int usable_keys = _find(keys, length) + 1;
	if (usable_keys <= 0) {
		return 0;
	}
	if (usable_keys == 1) {
		return keys[0].value.value;
	}

	// Bezier tracks never loop, so a time outside the keys holds the first or the last value.
	const int before = _find(keys, in_time);
	if (before < 0) {
		return keys[0].value.value;
	}
	if (before >= (int)keys.size() - 1) {
		return keys[keys.size() - 1].value.value;
	}

	const TKey<BezierKey> &from = keys[before];
	const TKey<BezierKey> &to = keys[before + 1];
	const real_t duration = to.time - from.time;
	const Vector2 start(0, from.value.value);
	const Vector2 end(duration, to.value.value);
	const animation_bezier_curve::Segment segment = { start, start + from.value.out_handle, end + to.value.in_handle, end };
	return animation_bezier_curve::value_at_time(segment, in_time - from.time);
}

int Animation::audio_track_insert_key(int in_track, double in_time, const Ref<Resource> &in_stream, real_t in_start_offset, real_t in_end_offset) {
	RETURN_VALUE_IF_BAD_UNSIGNED_INDEX((uint32_t)in_track, tracks.size(), -1);
	Track *t = tracks[in_track];
	RETURN_VALUE_IF(t->type != TYPE_AUDIO, -1);

	AudioTrack *at = static_cast<AudioTrack *>(t);

	TKey<AudioKey> k;
	k.time = in_time;
	k.value.stream = in_stream;
	k.value.start_offset = in_start_offset;
	if (k.value.start_offset < 0) {
		k.value.start_offset = 0;
	}
	k.value.end_offset = in_end_offset;
	if (k.value.end_offset < 0) {
		k.value.end_offset = 0;
	}

	int key = at->insert_key(k);

	emit_changed();

	return key;
}

void Animation::audio_track_set_key_stream(int in_track, int in_key, const Ref<Resource> &in_stream) {
	RETURN_IF_BAD_UNSIGNED_INDEX((uint32_t)in_track, tracks.size());
	Track *t = tracks[in_track];
	RETURN_IF(t->type != TYPE_AUDIO);

	AudioTrack *at = static_cast<AudioTrack *>(t);

	RETURN_IF_BAD_UNSIGNED_INDEX((uint32_t)in_key, at->keys.size());

	at->keys[in_key].value.stream = in_stream;

	emit_changed();
}

void Animation::audio_track_set_key_start_offset(int in_track, int in_key, real_t in_offset_arg) {
	RETURN_IF_BAD_UNSIGNED_INDEX((uint32_t)in_track, tracks.size());
	Track *t = tracks[in_track];
	RETURN_IF(t->type != TYPE_AUDIO);

	AudioTrack *at = static_cast<AudioTrack *>(t);

	RETURN_IF_BAD_UNSIGNED_INDEX((uint32_t)in_key, at->keys.size());

	if (in_offset_arg < 0) {
		in_offset_arg = 0;
	}

	at->keys[in_key].value.start_offset = in_offset_arg;

	emit_changed();
}

void Animation::audio_track_set_key_end_offset(int in_track, int in_key, real_t in_offset_arg) {
	RETURN_IF_BAD_UNSIGNED_INDEX((uint32_t)in_track, tracks.size());
	Track *t = tracks[in_track];
	RETURN_IF(t->type != TYPE_AUDIO);

	AudioTrack *at = static_cast<AudioTrack *>(t);

	RETURN_IF_BAD_UNSIGNED_INDEX((uint32_t)in_key, at->keys.size());

	if (in_offset_arg < 0) {
		in_offset_arg = 0;
	}

	at->keys[in_key].value.end_offset = in_offset_arg;

	emit_changed();
}

Ref<Resource> Animation::audio_track_get_key_stream(int in_track, int in_key) const {
	RETURN_VALUE_IF_BAD_UNSIGNED_INDEX((uint32_t)in_track, tracks.size(), Ref<Resource>());
	const Track *t = tracks[in_track];
	RETURN_VALUE_IF(t->type != TYPE_AUDIO, Ref<Resource>());

	const AudioTrack *at = static_cast<const AudioTrack *>(t);

	RETURN_VALUE_IF_BAD_UNSIGNED_INDEX((uint32_t)in_key, at->keys.size(), Ref<Resource>());

	return at->keys[in_key].value.stream;
}

real_t Animation::audio_track_get_key_start_offset(int in_track, int in_key) const {
	RETURN_VALUE_IF_BAD_UNSIGNED_INDEX((uint32_t)in_track, tracks.size(), 0);
	const Track *t = tracks[in_track];
	RETURN_VALUE_IF(t->type != TYPE_AUDIO, 0);

	const AudioTrack *at = static_cast<const AudioTrack *>(t);

	RETURN_VALUE_IF_BAD_UNSIGNED_INDEX((uint32_t)in_key, at->keys.size(), 0);

	return at->keys[in_key].value.start_offset;
}

real_t Animation::audio_track_get_key_end_offset(int in_track, int in_key) const {
	RETURN_VALUE_IF_BAD_UNSIGNED_INDEX((uint32_t)in_track, tracks.size(), 0);
	const Track *t = tracks[in_track];
	RETURN_VALUE_IF(t->type != TYPE_AUDIO, 0);

	const AudioTrack *at = static_cast<const AudioTrack *>(t);

	RETURN_VALUE_IF_BAD_UNSIGNED_INDEX((uint32_t)in_key, at->keys.size(), 0);

	return at->keys[in_key].value.end_offset;
}

void Animation::audio_track_set_use_blend(int in_track, bool in_enable) {
	RETURN_IF_BAD_UNSIGNED_INDEX((uint32_t)in_track, tracks.size());
	Track *t = tracks[in_track];
	RETURN_IF(t->type != TYPE_AUDIO);

	AudioTrack *at = static_cast<AudioTrack *>(t);

	at->use_blend = in_enable;
	emit_changed();
}

bool Animation::audio_track_is_use_blend(int in_track) const {
	RETURN_VALUE_IF_BAD_UNSIGNED_INDEX((uint32_t)in_track, tracks.size(), false);
	Track *t = tracks[in_track];
	RETURN_VALUE_IF(t->type != TYPE_AUDIO, false);

	AudioTrack *at = static_cast<AudioTrack *>(t);

	return at->use_blend;
}

//

int Animation::animation_track_insert_key(int in_track, double in_time, const StringName &in_animation) {
	RETURN_VALUE_IF_BAD_UNSIGNED_INDEX((uint32_t)in_track, tracks.size(), -1);
	Track *t = tracks[in_track];
	RETURN_VALUE_IF(t->type != TYPE_ANIMATION, -1);

	AnimationTrack *at = static_cast<AnimationTrack *>(t);

	TKey<StringName> k;
	k.time = in_time;
	k.value = in_animation;

	int key = at->insert_key(k);

	emit_changed();

	return key;
}

void Animation::animation_track_set_key_animation(int in_track, int in_key, const StringName &in_animation) {
	RETURN_IF_BAD_UNSIGNED_INDEX((uint32_t)in_track, tracks.size());
	Track *t = tracks[in_track];
	RETURN_IF(t->type != TYPE_ANIMATION);

	AnimationTrack *at = static_cast<AnimationTrack *>(t);

	RETURN_IF_BAD_UNSIGNED_INDEX((uint32_t)in_key, at->keys.size());

	at->keys[in_key].value = in_animation;

	emit_changed();
}

StringName Animation::animation_track_get_key_animation(int in_track, int in_key) const {
	RETURN_VALUE_IF_BAD_UNSIGNED_INDEX((uint32_t)in_track, tracks.size(), StringName());
	const Track *t = tracks[in_track];
	RETURN_VALUE_IF(t->type != TYPE_ANIMATION, StringName());

	const AnimationTrack *at = static_cast<const AnimationTrack *>(t);

	RETURN_VALUE_IF_BAD_UNSIGNED_INDEX((uint32_t)in_key, at->keys.size(), StringName());

	return at->keys[in_key].value;
}

void Animation::set_length(double in_length_arg) {
	if (in_length_arg < ANIM_MIN_LENGTH) {
		in_length_arg = ANIM_MIN_LENGTH;
	}
	length = in_length_arg;
	emit_changed();
}

void Animation::set_loop_mode(Animation::LoopMode in_loop_mode) {
	loop_mode = in_loop_mode;
	emit_changed();
}

void Animation::track_set_imported(int in_track, bool in_imported) {
	RETURN_IF_BAD_UNSIGNED_INDEX((uint32_t)in_track, tracks.size());
	tracks[in_track]->imported = in_imported;
}

bool Animation::track_is_imported(int in_track) const {
	RETURN_VALUE_IF_BAD_UNSIGNED_INDEX((uint32_t)in_track, tracks.size(), false);
	return tracks[in_track]->imported;
}

void Animation::track_set_enabled(int in_track, bool in_enabled) {
	RETURN_IF_BAD_UNSIGNED_INDEX((uint32_t)in_track, tracks.size());
	tracks[in_track]->enabled = in_enabled;
	emit_changed();
}

bool Animation::track_is_enabled(int in_track) const {
	RETURN_VALUE_IF_BAD_UNSIGNED_INDEX((uint32_t)in_track, tracks.size(), false);
	return tracks[in_track]->enabled;
}

void Animation::track_move_up(int in_track) {
	if (in_track >= 0 && in_track < ((int)tracks.size() - 1)) {
		SWAP(tracks[in_track], tracks[in_track + 1]);
	}

	emit_changed();
}

void Animation::track_move_down(int in_track) {
	if (in_track > 0 && (uint32_t)in_track < tracks.size()) {
		SWAP(tracks[in_track], tracks[in_track - 1]);
	}

	emit_changed();
}

void Animation::track_move_to(int in_track, int in_to_index) {
	RETURN_IF_BAD_UNSIGNED_INDEX((uint32_t)in_track, tracks.size());
	RETURN_IF_BAD_UNSIGNED_INDEX((uint32_t)in_to_index, tracks.size() + 1);
	if (in_track == in_to_index || in_track == in_to_index - 1) {
		return;
	}

	Track *track = tracks[in_track];
	tracks.remove_at(in_track);
	// Take into account that the position of the tracks that come after the one removed will change.
	tracks.insert(in_to_index > in_track ? in_to_index - 1 : in_to_index, track);

	emit_changed();
}

void Animation::track_swap(int in_track, int in_with_track) {
	RETURN_IF_BAD_UNSIGNED_INDEX((uint32_t)in_track, tracks.size());
	RETURN_IF_BAD_UNSIGNED_INDEX((uint32_t)in_with_track, tracks.size());
	if (in_track == in_with_track) {
		return;
	}
	SWAP(tracks[in_track], tracks[in_with_track]);

	emit_changed();
}

void Animation::set_step(real_t in_step_arg) {
	step = in_step_arg;
	emit_changed();
}

real_t Animation::get_step() const {
	return step;
}

void Animation::copy_track(int in_track, Ref<Animation> in_to_animation) {
	RETURN_IF(in_to_animation.is_null());
	RETURN_IF_BAD_INDEX(in_track, get_track_count());
	int dst_track = in_to_animation->get_track_count();
	in_to_animation->add_track(track_get_type(in_track));

	in_to_animation->track_set_path(dst_track, track_get_path(in_track));
	in_to_animation->track_set_imported(dst_track, track_is_imported(in_track));
	in_to_animation->track_set_enabled(dst_track, track_is_enabled(in_track));
	in_to_animation->track_set_interpolation_type(dst_track, track_get_interpolation_type(in_track));
	in_to_animation->track_set_interpolation_loop_wrap(dst_track, track_get_interpolation_loop_wrap(in_track));
	if (track_get_type(in_track) == TYPE_VALUE) {
		in_to_animation->value_track_set_update_mode(dst_track, value_track_get_update_mode(in_track));
	}
	if (track_get_type(in_track) == TYPE_AUDIO) {
		in_to_animation->audio_track_set_use_blend(dst_track, audio_track_is_use_blend(in_track));
	}

	for (int i = 0; i < track_get_key_count(in_track); i++) {
		in_to_animation->track_insert_key(dst_track, track_get_key_time(in_track, i), track_get_key_value(in_track, i), track_get_key_transition(in_track, i));
	}
}

void Animation::register_members() {
	ClassRegistry::bind_method(D_METHOD("add_track", "type", "at_position"), &Animation::add_track, DEFVAL(-1));
	ClassRegistry::bind_method(D_METHOD("remove_track", "track_idx"), &Animation::remove_track);
	ClassRegistry::bind_method(D_METHOD("get_track_count"), &Animation::get_track_count);
	ClassRegistry::bind_method(D_METHOD("track_get_type", "track_idx"), &Animation::track_get_type);
	ClassRegistry::bind_method(D_METHOD("track_get_path", "track_idx"), &Animation::track_get_path);
	ClassRegistry::bind_method(D_METHOD("track_set_path", "track_idx", "path"), &Animation::track_set_path);
	ClassRegistry::bind_method(D_METHOD("find_track", "path", "type"), &Animation::find_track);

	ClassRegistry::bind_method(D_METHOD("track_move_up", "track_idx"), &Animation::track_move_up);
	ClassRegistry::bind_method(D_METHOD("track_move_down", "track_idx"), &Animation::track_move_down);
	ClassRegistry::bind_method(D_METHOD("track_move_to", "track_idx", "to_idx"), &Animation::track_move_to);
	ClassRegistry::bind_method(D_METHOD("track_swap", "track_idx", "with_idx"), &Animation::track_swap);

	ClassRegistry::bind_method(D_METHOD("track_set_imported", "track_idx", "imported"), &Animation::track_set_imported);
	ClassRegistry::bind_method(D_METHOD("track_is_imported", "track_idx"), &Animation::track_is_imported);

	ClassRegistry::bind_method(D_METHOD("track_set_enabled", "track_idx", "enabled"), &Animation::track_set_enabled);
	ClassRegistry::bind_method(D_METHOD("track_is_enabled", "track_idx"), &Animation::track_is_enabled);

	ClassRegistry::bind_method(D_METHOD("position_track_insert_key", "track_idx", "time", "position"), &Animation::position_track_insert_key);
	ClassRegistry::bind_method(D_METHOD("rotation_track_insert_key", "track_idx", "time", "rotation"), &Animation::rotation_track_insert_key);
	ClassRegistry::bind_method(D_METHOD("scale_track_insert_key", "track_idx", "time", "scale"), &Animation::scale_track_insert_key);
	ClassRegistry::bind_method(D_METHOD("blend_shape_track_insert_key", "track_idx", "time", "amount"), &Animation::blend_shape_track_insert_key);

	ClassRegistry::bind_method(D_METHOD("position_track_interpolate", "track_idx", "time_sec", "backward"), &Animation::position_track_interpolate, DEFVAL(false));
	ClassRegistry::bind_method(D_METHOD("rotation_track_interpolate", "track_idx", "time_sec", "backward"), &Animation::rotation_track_interpolate, DEFVAL(false));
	ClassRegistry::bind_method(D_METHOD("scale_track_interpolate", "track_idx", "time_sec", "backward"), &Animation::scale_track_interpolate, DEFVAL(false));
	ClassRegistry::bind_method(D_METHOD("blend_shape_track_interpolate", "track_idx", "time_sec", "backward"), &Animation::blend_shape_track_interpolate, DEFVAL(false));

	ClassRegistry::bind_method(D_METHOD("track_insert_key", "track_idx", "time", "key", "transition"), &Animation::track_insert_key, DEFVAL(1));
	ClassRegistry::bind_method(D_METHOD("track_remove_key", "track_idx", "key_idx"), &Animation::track_remove_key);
	ClassRegistry::bind_method(D_METHOD("track_remove_key_at_time", "track_idx", "time"), &Animation::track_remove_key_at_time);
	ClassRegistry::bind_method(D_METHOD("track_set_key_value", "track_idx", "key", "value"), &Animation::track_set_key_value);
	ClassRegistry::bind_method(D_METHOD("track_set_key_transition", "track_idx", "key_idx", "transition"), &Animation::track_set_key_transition);
	ClassRegistry::bind_method(D_METHOD("track_set_key_time", "track_idx", "key_idx", "time"), &Animation::track_set_key_time);
	ClassRegistry::bind_method(D_METHOD("track_get_key_transition", "track_idx", "key_idx"), &Animation::track_get_key_transition);

	ClassRegistry::bind_method(D_METHOD("track_get_key_count", "track_idx"), &Animation::track_get_key_count);
	ClassRegistry::bind_method(D_METHOD("track_get_key_value", "track_idx", "key_idx"), &Animation::track_get_key_value);
	ClassRegistry::bind_method(D_METHOD("track_get_key_time", "track_idx", "key_idx"), &Animation::track_get_key_time);
	ClassRegistry::bind_method(D_METHOD("track_find_key", "track_idx", "time", "find_mode", "limit", "backward"), &Animation::track_find_key, DEFVAL(FIND_MODE_NEAREST), DEFVAL(false), DEFVAL(false));

	ClassRegistry::bind_method(D_METHOD("track_set_interpolation_type", "track_idx", "interpolation"), &Animation::track_set_interpolation_type);
	ClassRegistry::bind_method(D_METHOD("track_get_interpolation_type", "track_idx"), &Animation::track_get_interpolation_type);

	ClassRegistry::bind_method(D_METHOD("track_set_interpolation_loop_wrap", "track_idx", "interpolation"), &Animation::track_set_interpolation_loop_wrap);
	ClassRegistry::bind_method(D_METHOD("track_get_interpolation_loop_wrap", "track_idx"), &Animation::track_get_interpolation_loop_wrap);

	ClassRegistry::bind_method(D_METHOD("track_is_compressed", "track_idx"), &Animation::track_is_compressed);

	ClassRegistry::bind_method(D_METHOD("value_track_set_update_mode", "track_idx", "mode"), &Animation::value_track_set_update_mode);
	ClassRegistry::bind_method(D_METHOD("value_track_get_update_mode", "track_idx"), &Animation::value_track_get_update_mode);

	ClassRegistry::bind_method(D_METHOD("value_track_interpolate", "track_idx", "time_sec", "backward"), &Animation::value_track_interpolate, DEFVAL(false));

	ClassRegistry::bind_method(D_METHOD("method_track_get_name", "track_idx", "key_idx"), &Animation::method_track_get_name);
	ClassRegistry::bind_method(D_METHOD("method_track_get_params", "track_idx", "key_idx"), &Animation::method_track_get_params);

	ClassRegistry::bind_method(D_METHOD("bezier_track_insert_key", "track_idx", "time", "value", "in_handle", "out_handle"), &Animation::bezier_track_insert_key, DEFVAL(Vector2()), DEFVAL(Vector2()));

	ClassRegistry::bind_method(D_METHOD("bezier_track_set_key_value", "track_idx", "key_idx", "value"), &Animation::bezier_track_set_key_value);
	ClassRegistry::bind_method(D_METHOD("bezier_track_set_key_in_handle", "track_idx", "key_idx", "in_handle", "balanced_value_time_ratio"), &Animation::bezier_track_set_key_in_handle, DEFVAL(1.0));
	ClassRegistry::bind_method(D_METHOD("bezier_track_set_key_out_handle", "track_idx", "key_idx", "out_handle", "balanced_value_time_ratio"), &Animation::bezier_track_set_key_out_handle, DEFVAL(1.0));

	ClassRegistry::bind_method(D_METHOD("bezier_track_get_key_value", "track_idx", "key_idx"), &Animation::bezier_track_get_key_value);
	ClassRegistry::bind_method(D_METHOD("bezier_track_get_key_in_handle", "track_idx", "key_idx"), &Animation::bezier_track_get_key_in_handle);
	ClassRegistry::bind_method(D_METHOD("bezier_track_get_key_out_handle", "track_idx", "key_idx"), &Animation::bezier_track_get_key_out_handle);

	ClassRegistry::bind_method(D_METHOD("bezier_track_interpolate", "track_idx", "time"), &Animation::bezier_track_interpolate);

	ClassRegistry::bind_method(D_METHOD("audio_track_insert_key", "track_idx", "time", "stream", "start_offset", "end_offset"), &Animation::audio_track_insert_key, DEFVAL(0), DEFVAL(0));
	ClassRegistry::bind_method(D_METHOD("audio_track_set_key_stream", "track_idx", "key_idx", "stream"), &Animation::audio_track_set_key_stream);
	ClassRegistry::bind_method(D_METHOD("audio_track_set_key_start_offset", "track_idx", "key_idx", "offset"), &Animation::audio_track_set_key_start_offset);
	ClassRegistry::bind_method(D_METHOD("audio_track_set_key_end_offset", "track_idx", "key_idx", "offset"), &Animation::audio_track_set_key_end_offset);
	ClassRegistry::bind_method(D_METHOD("audio_track_get_key_stream", "track_idx", "key_idx"), &Animation::audio_track_get_key_stream);
	ClassRegistry::bind_method(D_METHOD("audio_track_get_key_start_offset", "track_idx", "key_idx"), &Animation::audio_track_get_key_start_offset);
	ClassRegistry::bind_method(D_METHOD("audio_track_get_key_end_offset", "track_idx", "key_idx"), &Animation::audio_track_get_key_end_offset);
	ClassRegistry::bind_method(D_METHOD("audio_track_set_use_blend", "track_idx", "enable"), &Animation::audio_track_set_use_blend);
	ClassRegistry::bind_method(D_METHOD("audio_track_is_use_blend", "track_idx"), &Animation::audio_track_is_use_blend);

	ClassRegistry::bind_method(D_METHOD("animation_track_insert_key", "track_idx", "time", "animation"), &Animation::animation_track_insert_key);
	ClassRegistry::bind_method(D_METHOD("animation_track_set_key_animation", "track_idx", "key_idx", "animation"), &Animation::animation_track_set_key_animation);
	ClassRegistry::bind_method(D_METHOD("animation_track_get_key_animation", "track_idx", "key_idx"), &Animation::animation_track_get_key_animation);

	ClassRegistry::bind_method(D_METHOD("add_marker", "name", "time"), &Animation::add_marker);
	ClassRegistry::bind_method(D_METHOD("remove_marker", "name"), &Animation::remove_marker);
	ClassRegistry::bind_method(D_METHOD("has_marker", "name"), &Animation::has_marker);
	ClassRegistry::bind_method(D_METHOD("get_marker_at_time", "time"), &Animation::get_marker_at_time);
	ClassRegistry::bind_method(D_METHOD("get_next_marker", "time"), &Animation::get_next_marker);
	ClassRegistry::bind_method(D_METHOD("get_prev_marker", "time"), &Animation::get_prev_marker);
	ClassRegistry::bind_method(D_METHOD("get_marker_time", "name"), &Animation::get_marker_time);
	ClassRegistry::bind_method(D_METHOD("get_marker_names"), &Animation::get_marker_names);
	ClassRegistry::bind_method(D_METHOD("get_marker_color", "name"), &Animation::get_marker_color);
	ClassRegistry::bind_method(D_METHOD("set_marker_color", "name", "color"), &Animation::set_marker_color);

	ClassRegistry::bind_method(D_METHOD("set_length", "time_sec"), &Animation::set_length);
	ClassRegistry::bind_method(D_METHOD("get_length"), &Animation::get_length);

	ClassRegistry::bind_method(D_METHOD("set_loop_mode", "loop_mode"), &Animation::set_loop_mode);
	ClassRegistry::bind_method(D_METHOD("get_loop_mode"), &Animation::get_loop_mode);

	ClassRegistry::bind_method(D_METHOD("set_step", "size_sec"), &Animation::set_step);
	ClassRegistry::bind_method(D_METHOD("get_step"), &Animation::get_step);

	ClassRegistry::bind_method(D_METHOD("clear"), &Animation::clear);
	ClassRegistry::bind_method(D_METHOD("copy_track", "track_idx", "to_animation"), &Animation::copy_track);

	ClassRegistry::bind_method(D_METHOD("optimize", "allowed_velocity_err", "allowed_angular_err", "precision"), &Animation::optimize, DEFVAL(0.01), DEFVAL(0.01), DEFVAL(3));
	ClassRegistry::bind_method(D_METHOD("compress", "page_size", "fps", "split_tolerance"), &Animation::compress, DEFVAL(8192), DEFVAL(120), DEFVAL(4.0));

	ClassRegistry::bind_method(D_METHOD("is_capture_included"), &Animation::is_capture_included);

	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "length", PROPERTY_HINT_RANGE, "0.001,99999,0.001,suffix:s"), "set_length", "get_length");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "loop_mode", PROPERTY_HINT_ENUM, "None,Linear,Ping-Pong"), "set_loop_mode", "get_loop_mode");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "step", PROPERTY_HINT_RANGE, "0,4096,0.001,suffix:s"), "set_step", "get_step");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "capture_included", PROPERTY_HINT_NONE, "", PROPERTY_USAGE_NO_EDITOR), "", "is_capture_included");

	BIND_ENUM_VALUE(TYPE_VALUE);
	BIND_ENUM_VALUE(TYPE_POSITION_3D);
	BIND_ENUM_VALUE(TYPE_ROTATION_3D);
	BIND_ENUM_VALUE(TYPE_SCALE_3D);
	BIND_ENUM_VALUE(TYPE_BLEND_SHAPE);
	BIND_ENUM_VALUE(TYPE_METHOD);
	BIND_ENUM_VALUE(TYPE_BEZIER);
	BIND_ENUM_VALUE(TYPE_AUDIO);
	BIND_ENUM_VALUE(TYPE_ANIMATION);

	// MAKIMA sits after the angle types because the values are saved in files. Moving it next to CUBIC would break old files.
	BIND_ENUM_VALUE(INTERPOLATION_NEAREST);
	BIND_ENUM_VALUE(INTERPOLATION_LINEAR);
	BIND_ENUM_VALUE(INTERPOLATION_CUBIC);
	BIND_ENUM_VALUE(INTERPOLATION_LINEAR_ANGLE);
	BIND_ENUM_VALUE(INTERPOLATION_CUBIC_ANGLE);
	BIND_ENUM_VALUE(INTERPOLATION_MAKIMA);
	BIND_ENUM_VALUE(INTERPOLATION_MAKIMA_ANGLE);

	BIND_ENUM_VALUE(UPDATE_CONTINUOUS);
	BIND_ENUM_VALUE(UPDATE_DISCRETE);
	BIND_ENUM_VALUE(UPDATE_CAPTURE);

	BIND_ENUM_VALUE(LOOP_NONE);
	BIND_ENUM_VALUE(LOOP_LINEAR);
	BIND_ENUM_VALUE(LOOP_PINGPONG);

	BIND_ENUM_VALUE(LOOPED_FLAG_NONE);
	BIND_ENUM_VALUE(LOOPED_FLAG_END);
	BIND_ENUM_VALUE(LOOPED_FLAG_START);

	BIND_ENUM_VALUE(FIND_MODE_NEAREST);
	BIND_ENUM_VALUE(FIND_MODE_APPROX);
	BIND_ENUM_VALUE(FIND_MODE_EXACT);
}

void Animation::free_tracks() {
	for (Track *track : tracks) {
		heap_delete(track);
	}
	tracks.clear();
}

void Animation::clear() {
	free_tracks();
	refresh_capture_flag();
	loop_mode = LOOP_NONE;
	length = 1;
	compression.enabled = false;
	compression.bounds.clear();
	compression.pages.clear();
	compression.fps = 120;
	emit_changed();
}

Animation::Animation() {
}

Animation::~Animation() {
	free_tracks();
}
