/**************************************************************************/
/*  animation_properties.cpp                                              */

#include "scene/resources/animation.h"

#include <initializer_list>

// An Animation is saved as a flat list of internal properties instead of its
// typed members. The names and shapes are part of the resource file format.
//
//   _compression     Dictionary with fps, bounds, pages and format_version.
//                    Present only after compress(). It must be set before any
//                    track exists.
//   markers          Array of Dictionary with name, time and color.
//   tracks/N/type    Name of the track type. Setting it appends track N, so
//                    tracks have to be set in order.
//   tracks/N/path    Entity path the track animates.
//   tracks/N/imported, enabled, loop_wrap, interp
//                    Plain track settings. A compressed track stores only
//                    compressed_track, the index of its data, and always uses
//                    linear interpolation.
//   tracks/N/use_blend
//                    Audio tracks only.
//   tracks/N/keys    The keys. The shape depends on the track type. See the
//                    read and write functions of each type below.
//
// The saved names stay the same so older files still load.

namespace animation_properties {

// A flat transform key starts with its time and transition.
constexpr int KEY_HEADER = 2;

// The value part of a flat key: how many floats it takes and how they map to
// the value.
template <typename Value>
struct FlatValue;

template <>
struct FlatValue<Vector3> {
	static constexpr int COMPONENTS = 3;
	static void load(const real_t *in_fields, Vector3 &out_value) {
		out_value.x = in_fields[0];
		out_value.y = in_fields[1];
		out_value.z = in_fields[2];
	}
	static void store(const Vector3 &in_value, real_t *out_fields) {
		out_fields[0] = in_value.x;
		out_fields[1] = in_value.y;
		out_fields[2] = in_value.z;
	}
};

template <>
struct FlatValue<Quaternion> {
	static constexpr int COMPONENTS = 4;
	static void load(const real_t *in_fields, Quaternion &out_value) {
		out_value.x = in_fields[0];
		out_value.y = in_fields[1];
		out_value.z = in_fields[2];
		out_value.w = in_fields[3];
	}
	static void store(const Quaternion &in_value, real_t *out_fields) {
		out_fields[0] = in_value.x;
		out_fields[1] = in_value.y;
		out_fields[2] = in_value.z;
		out_fields[3] = in_value.w;
	}
};

template <>
struct FlatValue<float> {
	static constexpr int COMPONENTS = 1;
	static void load(const real_t *in_fields, float &out_value) {
		out_value = in_fields[0];
	}
	static void store(const float &in_value, real_t *out_fields) {
		out_fields[0] = in_value;
	}
};

struct TrackTypeName {
	Animation::TrackType type;
	const char *name;
};

constexpr TrackTypeName TRACK_TYPE_NAMES[] = {
	{ Animation::TYPE_POSITION_3D, "position_3d" },
	{ Animation::TYPE_ROTATION_3D, "rotation_3d" },
	{ Animation::TYPE_SCALE_3D, "scale_3d" },
	{ Animation::TYPE_BLEND_SHAPE, "blend_shape" },
	{ Animation::TYPE_VALUE, "value" },
	{ Animation::TYPE_METHOD, "method" },
	{ Animation::TYPE_BEZIER, "bezier" },
	{ Animation::TYPE_AUDIO, "audio" },
	{ Animation::TYPE_ANIMATION, "animation" },
};

// True when the dictionary holds every one of the names.
bool has_keys(const Dictionary &in_dict, std::initializer_list<const char *> in_names) {
	for (const char *name : in_names) {
		if (!in_dict.has(name)) {
			return false;
		}
	}
	return true;
}

} // namespace animation_properties

// Reads and writes the properties above. It is a friend of Animation because
// the track types are private.
struct AnimationPropertyCodec {
	using ReadField = bool (*)(Animation &, int in_track, const Variant &in_value);
	using WriteField = bool (*)(const Animation &, int in_track, Variant &out_value);

	// One saved field of a track. A missing function means the field cannot be
	// read, or written, in that direction.
	struct TrackField {
		const char *name;
		ReadField read;
		WriteField write;
	};

	static const TrackField TRACK_FIELDS[];

	static bool read_compression(Animation &io_anim, const Variant &in_value);
	static bool write_compression(const Animation &in_anim, Variant &out_value);
	static bool read_markers(Animation &io_anim, const Variant &in_value);
	static Array write_markers(const Animation &in_anim);

	static bool read_track_property(Animation &io_anim, const String &in_name, const Variant &in_value);
	static bool write_track_property(const Animation &in_anim, const String &in_name, Variant &out_value);

	static bool read_track_type(Animation &io_anim, const Variant &in_value);
	static bool write_track_type(const Animation &in_anim, int in_track, Variant &out_value);
	static bool read_compressed_index(Animation &io_anim, int in_track, const Variant &in_value);
	static bool write_compressed_index(const Animation &in_anim, int in_track, Variant &out_value);

	static bool read_keys(Animation &io_anim, int in_track, const Variant &in_value);
	static bool write_keys(const Animation &in_anim, int in_track, Variant &out_value);

	template <typename Value>
	static bool read_flat_keys(LocalVector<Animation::TKey<Value>> &out_keys, const Variant &in_value);
	template <typename Value>
	static Vector<real_t> write_flat_keys(const Animation &in_anim, int in_track, Error (Animation::*in_get_key)(int, int, Value *) const);
	template <typename Value>
	static Vector<real_t> write_key_times(const LocalVector<Animation::TKey<Value>> &in_keys);

	static bool read_value_keys(Animation &io_anim, Animation::ValueTrack &io_track, const Variant &in_value);
	static Dictionary write_value_keys(const Animation &in_anim, int in_track);
	static bool read_method_keys(Animation &io_anim, int in_track, const Variant &in_value);
	static bool read_bezier_keys(Animation::BezierTrack &io_track, const Variant &in_value);
	static Dictionary write_bezier_keys(const Animation::BezierTrack &in_track);
	static bool read_audio_keys(Animation::AudioTrack &io_track, const Variant &in_value);
	static Dictionary write_audio_keys(const Animation::AudioTrack &in_track);
	static bool read_animation_keys(Animation::AnimationTrack &io_track, const Variant &in_value);
	static Dictionary write_animation_keys(const Animation::AnimationTrack &in_track);

	// The times, transitions and values of the keys of a track, read through
	// the public accessors. Value and method tracks share this shape.
	static Dictionary write_timed_values(const Animation &in_anim, int in_track);
};

bool AnimationPropertyCodec::read_compression(Animation &io_anim, const Variant &in_value) {
	RETURN_VALUE_IF_MSG(io_anim.tracks.size() > 0, false, "Compression can only be set before any track exists.");
	Dictionary comp = in_value;
	RETURN_VALUE_IF_MSG(!animation_properties::has_keys(comp, { "fps", "bounds", "pages", "format_version" }), false, "The compression data needs fps, bounds, pages and format_version.");
	const uint32_t format_version = comp["format_version"];
	RETURN_VALUE_IF_MSG(format_version > Animation::Compression::FORMAT_VERSION, false, "The compression data was written by a newer version.");

	Animation::Compression &compression = io_anim.compression;
	compression.fps = comp["fps"];
	const Array bounds = comp["bounds"];
	compression.bounds.resize(bounds.size());
	for (int i = 0; i < bounds.size(); i++) {
		compression.bounds[i] = bounds[i];
	}
	const Array pages = comp["pages"];
	compression.pages.resize(pages.size());
	for (int i = 0; i < pages.size(); i++) {
		const Dictionary page = pages[i];
		RETURN_VALUE_IF_MSG(!animation_properties::has_keys(page, { "data", "time_offset" }), false, "A compression page needs data and time_offset.");
		compression.pages[i].data = page["data"];
		compression.pages[i].time_offset = page["time_offset"];
	}
	compression.enabled = true;
	return true;
}

bool AnimationPropertyCodec::write_compression(const Animation &in_anim, Variant &out_value) {
	const Animation::Compression &compression = in_anim.compression;
	if (!compression.enabled) {
		return false;
	}
	Dictionary comp;
	comp["fps"] = compression.fps;
	Array bounds;
	bounds.resize(compression.bounds.size());
	for (uint32_t i = 0; i < compression.bounds.size(); i++) {
		bounds[i] = compression.bounds[i];
	}
	comp["bounds"] = bounds;
	Array pages;
	pages.resize(compression.pages.size());
	for (uint32_t i = 0; i < compression.pages.size(); i++) {
		Dictionary page;
		page["data"] = compression.pages[i].data;
		page["time_offset"] = compression.pages[i].time_offset;
		pages[i] = page;
	}
	comp["pages"] = pages;
	comp["format_version"] = Animation::Compression::FORMAT_VERSION;
	out_value = comp;
	return true;
}

bool AnimationPropertyCodec::read_markers(Animation &io_anim, const Variant &in_value) {
	const Array markers = in_value;
	for (const Dictionary marker : markers) {
		RETURN_VALUE_IF_MSG(!animation_properties::has_keys(marker, { "name", "time" }), false, "A marker needs a name and a time.");
		const StringName name = marker["name"];
		const double time = marker["time"];
		io_anim._marker_insert(time, io_anim.marker_names, Animation::MarkerKey(time, name));
		io_anim.marker_times.insert(name, time);
		Color color(1, 1, 1);
		if (marker.has("color")) {
			color = marker["color"];
		}
		io_anim.marker_colors.insert(name, color);
	}
	return true;
}

Array AnimationPropertyCodec::write_markers(const Animation &in_anim) {
	Array markers;
	for (const KeyValue<StringName, double> &entry : in_anim.marker_times) {
		Dictionary marker;
		marker["name"] = entry.key;
		marker["time"] = entry.value;
		marker["color"] = in_anim.marker_colors[entry.key];
		markers.push_back(marker);
	}
	return markers;
}

bool AnimationPropertyCodec::read_track_type(Animation &io_anim, const Variant &in_value) {
	const String type = in_value;
	for (const animation_properties::TrackTypeName &entry : animation_properties::TRACK_TYPE_NAMES) {
		if (type == entry.name) {
			io_anim.add_track(entry.type);
			return true;
		}
	}
	return false;
}

bool AnimationPropertyCodec::write_track_type(const Animation &in_anim, int in_track, Variant &out_value) {
	const Animation::TrackType type = in_anim.track_get_type(in_track);
	for (const animation_properties::TrackTypeName &entry : animation_properties::TRACK_TYPE_NAMES) {
		if (entry.type == type) {
			out_value = entry.name;
			return true;
		}
	}
	return false;
}

bool AnimationPropertyCodec::read_compressed_index(Animation &io_anim, int in_track, const Variant &in_value) {
	const int index = in_value;
	RETURN_VALUE_IF(!io_anim.compression.enabled, false);
	RETURN_VALUE_IF_BAD_UNSIGNED_INDEX((uint32_t)index, io_anim.compression.bounds.size(), false);
	Animation::Track *track = io_anim.tracks[in_track];
	// Compressed tracks only support linear interpolation.
	track->interpolation = Animation::INTERPOLATION_LINEAR;
	if (!track->is_compressible()) {
		return false;
	}
	track->compressed_track = index;
	return true;
}

bool AnimationPropertyCodec::write_compressed_index(const Animation &in_anim, int in_track, Variant &out_value) {
	RETURN_VALUE_IF(!in_anim.compression.enabled, false);
	const Animation::Track *track = in_anim.tracks[in_track];
	if (!track->is_compressible()) {
		out_value = Variant();
		RETURN_VALUE_AFTER_ERROR(false);
	}
	out_value = track->compressed_track;
	return true;
}

const AnimationPropertyCodec::TrackField AnimationPropertyCodec::TRACK_FIELDS[] = {
	{ "type",
			nullptr, // The type of an existing track cannot change.
			write_track_type },
	{ "path",
			[](Animation &io_anim, int in_track, const Variant &in_value) {
				io_anim.track_set_path(in_track, in_value);
				return true;
			},
			[](const Animation &in_anim, int in_track, Variant &out_value) {
				out_value = in_anim.track_get_path(in_track);
				return true;
			} },
	{ "compressed_track", read_compressed_index, write_compressed_index },
	{ "use_blend",
			[](Animation &io_anim, int in_track, const Variant &in_value) {
				if (io_anim.track_get_type(in_track) == Animation::TYPE_AUDIO) {
					io_anim.audio_track_set_use_blend(in_track, in_value);
				}
				return true;
			},
			[](const Animation &in_anim, int in_track, Variant &out_value) {
				if (in_anim.track_get_type(in_track) == Animation::TYPE_AUDIO) {
					out_value = in_anim.audio_track_is_use_blend(in_track);
				}
				return true;
			} },
	{ "interp",
			[](Animation &io_anim, int in_track, const Variant &in_value) {
				io_anim.track_set_interpolation_type(in_track, Animation::InterpolationType(in_value.operator int()));
				return true;
			},
			[](const Animation &in_anim, int in_track, Variant &out_value) {
				out_value = in_anim.track_get_interpolation_type(in_track);
				return true;
			} },
	{ "loop_wrap",
			[](Animation &io_anim, int in_track, const Variant &in_value) {
				io_anim.track_set_interpolation_loop_wrap(in_track, in_value);
				return true;
			},
			[](const Animation &in_anim, int in_track, Variant &out_value) {
				out_value = in_anim.track_get_interpolation_loop_wrap(in_track);
				return true;
			} },
	{ "imported",
			[](Animation &io_anim, int in_track, const Variant &in_value) {
				io_anim.track_set_imported(in_track, in_value);
				return true;
			},
			[](const Animation &in_anim, int in_track, Variant &out_value) {
				out_value = in_anim.track_is_imported(in_track);
				return true;
			} },
	{ "enabled",
			[](Animation &io_anim, int in_track, const Variant &in_value) {
				io_anim.track_set_enabled(in_track, in_value);
				return true;
			},
			[](const Animation &in_anim, int in_track, Variant &out_value) {
				out_value = in_anim.track_is_enabled(in_track);
				return true;
			} },
	{ "keys", read_keys, write_keys },
	// Older files name the keys of a track "key_values". They are read, never written.
	{ "key_values", read_keys, nullptr },
};

bool AnimationPropertyCodec::read_track_property(Animation &io_anim, const String &in_name, const Variant &in_value) {
	const int track = in_name.get_slicec('/', 1).to_int();
	const String field = in_name.get_slicec('/', 2);

	if (io_anim.tracks.size() == (uint32_t)track && field == "type") {
		return read_track_type(io_anim, in_value);
	}
	RETURN_VALUE_IF_BAD_UNSIGNED_INDEX((uint32_t)track, io_anim.tracks.size(), false);

	for (const TrackField &entry : TRACK_FIELDS) {
		if (field == entry.name) {
			return entry.read != nullptr && entry.read(io_anim, track, in_value);
		}
	}
	return false;
}

bool AnimationPropertyCodec::write_track_property(const Animation &in_anim, const String &in_name, Variant &out_value) {
	const int track = in_name.get_slicec('/', 1).to_int();
	const String field = in_name.get_slicec('/', 2);
	RETURN_VALUE_IF_BAD_UNSIGNED_INDEX((uint32_t)track, in_anim.tracks.size(), false);

	for (const TrackField &entry : TRACK_FIELDS) {
		if (field == entry.name) {
			return entry.write != nullptr && entry.write(in_anim, track, out_value);
		}
	}
	return false;
}

bool AnimationPropertyCodec::read_keys(Animation &io_anim, int in_track, const Variant &in_value) {
	Animation::Track *track = io_anim.tracks[in_track];
	switch (track->type) {
		case Animation::TYPE_POSITION_3D:
			return read_flat_keys(static_cast<Animation::PositionTrack *>(track)->keys, in_value);
		case Animation::TYPE_ROTATION_3D:
			return read_flat_keys(static_cast<Animation::RotationTrack *>(track)->keys, in_value);
		case Animation::TYPE_SCALE_3D:
			return read_flat_keys(static_cast<Animation::ScaleTrack *>(track)->keys, in_value);
		case Animation::TYPE_BLEND_SHAPE:
			return read_flat_keys(static_cast<Animation::BlendShapeTrack *>(track)->keys, in_value);
		case Animation::TYPE_VALUE:
			return read_value_keys(io_anim, *static_cast<Animation::ValueTrack *>(track), in_value);
		case Animation::TYPE_METHOD:
			return read_method_keys(io_anim, in_track, in_value);
		case Animation::TYPE_BEZIER:
			return read_bezier_keys(*static_cast<Animation::BezierTrack *>(track), in_value);
		case Animation::TYPE_AUDIO:
			return read_audio_keys(*static_cast<Animation::AudioTrack *>(track), in_value);
		case Animation::TYPE_ANIMATION:
			return read_animation_keys(*static_cast<Animation::AnimationTrack *>(track), in_value);
	}
	return false;
}

bool AnimationPropertyCodec::write_keys(const Animation &in_anim, int in_track, Variant &out_value) {
	const Animation::Track *track = in_anim.tracks[in_track];
	switch (track->type) {
		case Animation::TYPE_POSITION_3D:
			out_value = write_flat_keys<Vector3>(in_anim, in_track, &Animation::position_track_get_key);
			return true;
		case Animation::TYPE_ROTATION_3D:
			out_value = write_flat_keys<Quaternion>(in_anim, in_track, &Animation::rotation_track_get_key);
			return true;
		case Animation::TYPE_SCALE_3D:
			out_value = write_flat_keys<Vector3>(in_anim, in_track, &Animation::scale_track_get_key);
			return true;
		case Animation::TYPE_BLEND_SHAPE:
			out_value = write_flat_keys<float>(in_anim, in_track, &Animation::blend_shape_track_get_key);
			return true;
		case Animation::TYPE_VALUE:
			out_value = write_value_keys(in_anim, in_track);
			return true;
		case Animation::TYPE_METHOD:
			out_value = write_timed_values(in_anim, in_track);
			return true;
		case Animation::TYPE_BEZIER:
			out_value = write_bezier_keys(*static_cast<const Animation::BezierTrack *>(track));
			return true;
		case Animation::TYPE_AUDIO:
			out_value = write_audio_keys(*static_cast<const Animation::AudioTrack *>(track));
			return true;
		case Animation::TYPE_ANIMATION:
			out_value = write_animation_keys(*static_cast<const Animation::AnimationTrack *>(track));
			return true;
	}
	return false;
}

// Transform tracks save one flat array of floats: time, transition, then the
// value components of every key.
template <typename Value>
bool AnimationPropertyCodec::read_flat_keys(LocalVector<Animation::TKey<Value>> &out_keys, const Variant &in_value) {
	constexpr int STRIDE = animation_properties::KEY_HEADER + animation_properties::FlatValue<Value>::COMPONENTS;
	const Vector<real_t> flat = in_value;
	RETURN_VALUE_IF_MSG(flat.size() % STRIDE != 0, false, "The key array does not hold a whole number of keys.");

	const uint32_t count = flat.size() / STRIDE;
	out_keys.resize(count);
	const real_t *fields = flat.ptr();
	for (uint32_t i = 0; i < count; i++, fields += STRIDE) {
		out_keys[i].time = fields[0];
		out_keys[i].transition = fields[1];
		animation_properties::FlatValue<Value>::load(fields + animation_properties::KEY_HEADER, out_keys[i].value);
	}
	return true;
}

// The keys are read through the public accessors, which also decode keys of
// compressed tracks.
template <typename Value>
Vector<real_t> AnimationPropertyCodec::write_flat_keys(const Animation &in_anim, int in_track, Error (Animation::*in_get_key)(int, int, Value *) const) {
	constexpr int STRIDE = animation_properties::KEY_HEADER + animation_properties::FlatValue<Value>::COMPONENTS;
	const int count = in_anim.track_get_key_count(in_track);
	Vector<real_t> flat;
	flat.resize(count * STRIDE);
	real_t *fields = flat.ptrw();
	for (int i = 0; i < count; i++, fields += STRIDE) {
		Value value{};
		(in_anim.*in_get_key)(in_track, i, &value);
		fields[0] = in_anim.track_get_key_time(in_track, i);
		fields[1] = in_anim.track_get_key_transition(in_track, i);
		animation_properties::FlatValue<Value>::store(value, fields + animation_properties::KEY_HEADER);
	}
	return flat;
}

template <typename Value>
Vector<real_t> AnimationPropertyCodec::write_key_times(const LocalVector<Animation::TKey<Value>> &in_keys) {
	Vector<real_t> times;
	times.resize(in_keys.size());
	real_t *out = times.ptrw();
	for (uint32_t i = 0; i < in_keys.size(); i++) {
		out[i] = in_keys[i].time;
	}
	return times;
}

// Value tracks save times, values and optional transitions. The update mode is
// "update", or the older boolean "cont".
bool AnimationPropertyCodec::read_value_keys(Animation &io_anim, Animation::ValueTrack &io_track, const Variant &in_value) {
	Dictionary d = in_value;
	RETURN_VALUE_IF_MSG(!animation_properties::has_keys(d, { "times", "values" }), false, "Value track keys need times and values.");
	if (d.has("cont")) {
		const bool continuous = d["cont"];
		io_track.update_mode = continuous ? Animation::UPDATE_CONTINUOUS : Animation::UPDATE_DISCRETE;
	}
	if (d.has("update")) {
		io_track.update_mode = Animation::UpdateMode(CLAMP(int(d["update"]), 0, 3));
	}
	io_anim.capture_included = io_anim.capture_included || io_track.update_mode == Animation::UPDATE_CAPTURE;

	const Vector<real_t> times = d["times"];
	const Array values = d["values"];
	RETURN_VALUE_IF(times.size() != values.size(), false);
	if (times.is_empty()) {
		return true;
	}

	const int count = times.size();
	io_track.keys.resize(count);
	for (int i = 0; i < count; i++) {
		io_track.keys[i].time = times[i];
		io_track.keys[i].value = values[i];
	}
	if (d.has("transitions")) {
		const Vector<real_t> transitions = d["transitions"];
		RETURN_VALUE_IF(transitions.size() != count, false);
		for (int i = 0; i < count; i++) {
			io_track.keys[i].transition = transitions[i];
		}
	}
	return true;
}

Dictionary AnimationPropertyCodec::write_value_keys(const Animation &in_anim, int in_track) {
	Dictionary keys = write_timed_values(in_anim, in_track);
	keys["update"] = in_anim.value_track_get_update_mode(in_track);
	return keys;
}

// Method tracks replace all their keys. Inserting a key sorts it by time, so
// transitions are matched to keys by position after the inserts.
bool AnimationPropertyCodec::read_method_keys(Animation &io_anim, int in_track, const Variant &in_value) {
	while (io_anim.track_get_key_count(in_track) > 0) {
		io_anim.track_remove_key(in_track, 0);
	}
	Dictionary d = in_value;
	RETURN_VALUE_IF_MSG(!animation_properties::has_keys(d, { "times", "values" }), false, "Method track keys need times and values.");
	const Vector<real_t> times = d["times"];
	const Array values = d["values"];
	RETURN_VALUE_IF(times.size() != values.size(), false);
	if (times.is_empty()) {
		return true;
	}

	const int count = times.size();
	for (int i = 0; i < count; i++) {
		io_anim.track_insert_key(in_track, times[i], values[i]);
	}
	if (d.has("transitions")) {
		const Vector<real_t> transitions = d["transitions"];
		RETURN_VALUE_IF(transitions.size() != count, false);
		for (int i = 0; i < count; i++) {
			io_anim.track_set_key_transition(in_track, i, transitions[i]);
		}
	}
	return true;
}

Dictionary AnimationPropertyCodec::write_timed_values(const Animation &in_anim, int in_track) {
	const int count = in_anim.track_get_key_count(in_track);
	Vector<real_t> times;
	Vector<real_t> transitions;
	Array values;
	times.resize(count);
	transitions.resize(count);
	values.resize(count);
	real_t *out_times = times.ptrw();
	real_t *out_transitions = transitions.ptrw();
	for (int i = 0; i < count; i++) {
		out_times[i] = in_anim.track_get_key_time(in_track, i);
		out_transitions[i] = in_anim.track_get_key_transition(in_track, i);
		values[i] = in_anim.track_get_key_value(in_track, i);
	}
	Dictionary keys;
	keys["times"] = times;
	keys["transitions"] = transitions;
	keys["values"] = values;
	return keys;
}

// Bezier tracks save times and, per key, five floats: value, in handle x and y,
// out handle x and y. Handle modes only exist in editor builds. A missing or
// short list of handle modes leaves the remaining handles free.
bool AnimationPropertyCodec::read_bezier_keys(Animation::BezierTrack &io_track, const Variant &in_value) {
	constexpr int POINT_STRIDE = 5;
	Dictionary d = in_value;
	RETURN_VALUE_IF_MSG(!animation_properties::has_keys(d, { "times", "points" }), false, "Bezier track keys need times and points.");
	const Vector<real_t> times = d["times"];
	const Vector<real_t> points = d["points"];
#ifdef TOOLS_ENABLED
	Vector<int> handle_modes;
	if (d.has("handle_modes")) {
		handle_modes = d["handle_modes"];
	}
#endif // TOOLS_ENABLED
	RETURN_VALUE_IF(times.size() * POINT_STRIDE != points.size(), false);
	if (times.is_empty()) {
		return true;
	}

	io_track.keys.resize(times.size());
	for (int i = 0; i < times.size(); i++) {
		const real_t *point = points.ptr() + i * POINT_STRIDE;
		Animation::TKey<Animation::BezierKey> &key = io_track.keys[i];
		key.time = times[i];
		key.transition = 0; // Bezier keys have no transition.
		key.value.value = point[0];
		key.value.in_handle = Vector2(point[1], point[2]);
		key.value.out_handle = Vector2(point[3], point[4]);
#ifdef TOOLS_ENABLED
		key.value.handle_mode = i < handle_modes.size() ? static_cast<Animation::HandleMode>(handle_modes[i]) : Animation::HANDLE_MODE_FREE;
#endif // TOOLS_ENABLED
	}
	return true;
}

Dictionary AnimationPropertyCodec::write_bezier_keys(const Animation::BezierTrack &in_track) {
	constexpr int POINT_STRIDE = 5;
	const uint32_t count = in_track.keys.size();
	Vector<real_t> points;
	points.resize(count * POINT_STRIDE);
	real_t *point = points.ptrw();
#ifdef TOOLS_ENABLED
	Vector<int> handle_modes;
	handle_modes.resize(count);
	int *modes = handle_modes.ptrw();
#endif // TOOLS_ENABLED
	for (uint32_t i = 0; i < count; i++, point += POINT_STRIDE) {
		const Animation::BezierKey &key = in_track.keys[i].value;
		point[0] = key.value;
		point[1] = key.in_handle.x;
		point[2] = key.in_handle.y;
		point[3] = key.out_handle.x;
		point[4] = key.out_handle.y;
#ifdef TOOLS_ENABLED
		modes[i] = static_cast<int>(key.handle_mode);
#endif // TOOLS_ENABLED
	}

	Dictionary keys;
	keys["times"] = write_key_times(in_track.keys);
	keys["points"] = points;
#ifdef TOOLS_ENABLED
	keys["handle_modes"] = handle_modes;
#endif // TOOLS_ENABLED
	return keys;
}

// Audio tracks save times and one clip dictionary per key. A clip without all
// of its fields is skipped, so the saved list can be shorter than the times.
bool AnimationPropertyCodec::read_audio_keys(Animation::AudioTrack &io_track, const Variant &in_value) {
	Dictionary d = in_value;
	RETURN_VALUE_IF_MSG(!animation_properties::has_keys(d, { "times", "clips" }), false, "Audio track keys need times and clips.");
	const Vector<real_t> times = d["times"];
	const Array clips = d["clips"];
	RETURN_VALUE_IF(clips.size() != times.size(), false);
	if (times.is_empty()) {
		return true;
	}

	io_track.keys.clear();
	for (int i = 0; i < times.size(); i++) {
		const Dictionary clip = clips[i];
		if (!Animation::audio_key_is_complete(clip)) {
			continue;
		}
		Animation::TKey<Animation::AudioKey> key;
		key.time = times[i];
		key.value = Animation::audio_key_from_dictionary(clip);
		io_track.keys.push_back(key);
	}
	return true;
}

Dictionary AnimationPropertyCodec::write_audio_keys(const Animation::AudioTrack &in_track) {
	Array clips;
	for (uint32_t i = 0; i < in_track.keys.size(); i++) {
		clips.push_back(Animation::audio_key_to_dictionary(in_track.keys[i].value));
	}
	Dictionary keys;
	keys["times"] = write_key_times(in_track.keys);
	keys["clips"] = clips;
	return keys;
}

// Animation tracks save times and the name of the animation to play at each.
bool AnimationPropertyCodec::read_animation_keys(Animation::AnimationTrack &io_track, const Variant &in_value) {
	Dictionary d = in_value;
	RETURN_VALUE_IF_MSG(!animation_properties::has_keys(d, { "times", "clips" }), false, "Animation track keys need times and clips.");
	const Vector<real_t> times = d["times"];
	const Vector<String> clips = d["clips"];
	RETURN_VALUE_IF(clips.size() != times.size(), false);
	if (times.is_empty()) {
		return true;
	}

	io_track.keys.resize(times.size());
	for (int i = 0; i < times.size(); i++) {
		Animation::TKey<StringName> key;
		key.time = times[i];
		key.value = clips[i];
		io_track.keys[i] = key;
	}
	return true;
}

Dictionary AnimationPropertyCodec::write_animation_keys(const Animation::AnimationTrack &in_track) {
	Vector<String> clips;
	clips.resize(in_track.keys.size());
	String *out = clips.ptrw();
	for (uint32_t i = 0; i < in_track.keys.size(); i++) {
		out[i] = in_track.keys[i].value;
	}
	Dictionary keys;
	keys["times"] = write_key_times(in_track.keys);
	keys["clips"] = clips;
	return keys;
}

bool Animation::_set(const StringName &in_name_arg, const Variant &in_value) {
	if (in_name_arg == CACHED_NAME("_compression")) {
		return AnimationPropertyCodec::read_compression(*this, in_value);
	}
	if (in_name_arg == CACHED_NAME("markers")) {
		return AnimationPropertyCodec::read_markers(*this, in_value);
	}
	const String prop_name = in_name_arg;
	if (prop_name.begins_with("tracks/")) {
		return AnimationPropertyCodec::read_track_property(*this, prop_name, in_value);
	}
	return false;
}

bool Animation::_get(const StringName &in_name_arg, Variant &out_ret) const {
	if (in_name_arg == CACHED_NAME("_compression")) {
		return AnimationPropertyCodec::write_compression(*this, out_ret);
	}
	if (in_name_arg == CACHED_NAME("markers")) {
		out_ret = AnimationPropertyCodec::write_markers(*this);
		return true;
	}
	if (in_name_arg == CACHED_NAME("length")) {
		out_ret = length;
		return true;
	}
	if (in_name_arg == CACHED_NAME("loop_mode")) {
		out_ret = loop_mode;
		return true;
	}
	if (in_name_arg == CACHED_NAME("step")) {
		out_ret = step;
		return true;
	}
	const String prop_name = in_name_arg;
	if (prop_name.begins_with("tracks/")) {
		return AnimationPropertyCodec::write_track_property(*this, prop_name, out_ret);
	}
	return false;
}

void Animation::_get_property_list(List<PropertyInfo> *in_list_arg) const {
	const auto add = [in_list_arg](Variant::Type in_type, const String &in_name) {
		in_list_arg->push_back(PropertyInfo(in_type, in_name, PROPERTY_HINT_NONE, "", PROPERTY_USAGE_NO_EDITOR | PROPERTY_USAGE_INTERNAL));
	};

	if (compression.enabled) {
		add(Variant::DICTIONARY, "_compression");
	}
	add(Variant::ARRAY, "markers");
	for (uint32_t i = 0; i < tracks.size(); i++) {
		const String prefix = "tracks/" + itos(i) + "/";
		add(Variant::STRING, prefix + "type");
		add(Variant::BOOL, prefix + "imported");
		add(Variant::BOOL, prefix + "enabled");
		add(Variant::ENTITY_PATH, prefix + "path");
		if (track_is_compressed(i)) {
			add(Variant::INT, prefix + "compressed_track");
		} else {
			add(Variant::INT, prefix + "interp");
			add(Variant::BOOL, prefix + "loop_wrap");
			add(Variant::ARRAY, prefix + "keys");
		}
		if (track_get_type(i) == TYPE_AUDIO) {
			add(Variant::BOOL, prefix + "use_blend");
		}
	}
}
