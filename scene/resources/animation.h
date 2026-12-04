/**************************************************************************/
/*  animation.h                                                           */

#pragma once

#include "core/containers/fixed_vector.h"
#include "core/containers/local_vector.h"
#include "core/containers/pair.h"
#include "core/io/resource.h"

#define ANIM_MIN_LENGTH 0.001

class Animation : public Resource {
	ORBLIT_CLASS(Animation, Resource);
	RES_BASE_EXTENSION("anim");

public:
	typedef uint64_t TrackCacheID;

	static inline String PARAMETERS_BASE_PATH = "parameters/";
	static constexpr real_t DEFAULT_STEP = 1.0 / 30;

	enum TrackType : uint8_t {
		TYPE_VALUE, // Set a value in a property, can be interpolated.
		TYPE_POSITION_3D, // Position 3D track, can be compressed.
		TYPE_ROTATION_3D, // Rotation 3D track, can be compressed.
		TYPE_SCALE_3D, // Scale 3D track, can be compressed.
		TYPE_BLEND_SHAPE, // Blend Shape track, can be compressed.
		TYPE_METHOD, // Call any method on a specific node.
		TYPE_BEZIER, // Bezier curve.
		TYPE_AUDIO,
		TYPE_ANIMATION,
	};

	// The values are saved in files, so MAKIMA stays after the angle types instead of next to CUBIC.
	enum InterpolationType : uint8_t {
		INTERPOLATION_NEAREST,
		INTERPOLATION_LINEAR,
		INTERPOLATION_CUBIC,
		INTERPOLATION_LINEAR_ANGLE,
		INTERPOLATION_CUBIC_ANGLE,
		INTERPOLATION_MAKIMA,
		INTERPOLATION_MAKIMA_ANGLE,
	};

	enum UpdateMode : uint8_t {
		UPDATE_CONTINUOUS,
		UPDATE_DISCRETE,
		UPDATE_CAPTURE,
	};

	enum LoopMode : uint8_t {
		LOOP_NONE,
		LOOP_LINEAR,
		LOOP_PINGPONG,
	};

	// LoopedFlag is used in Animataion to "process the keys at both ends correct".
	enum LoopedFlag : uint8_t {
		LOOPED_FLAG_NONE,
		LOOPED_FLAG_END,
		LOOPED_FLAG_START,
	};

	enum FindMode : uint8_t {
		FIND_MODE_NEAREST,
		FIND_MODE_APPROX,
		FIND_MODE_EXACT,
	};

#ifdef TOOLS_ENABLED
	enum HandleMode {
		HANDLE_MODE_FREE,
		HANDLE_MODE_LINEAR,
		HANDLE_MODE_BALANCED,
		HANDLE_MODE_MIRRORED,
	};
	enum HandleSetMode {
		HANDLE_SET_MODE_NONE,
		HANDLE_SET_MODE_RESET,
		HANDLE_SET_MODE_AUTO,
	};
#endif // TOOLS_ENABLED

private:
	struct Key {
		real_t transition = 1.0;
		double time = 0.0; // Time in secs.
	};

	// Transform key holds either Vector3 or Quaternion.
	template <typename T>
	struct TKey : public Key {
		T value;
	};

public:
	// One animated target. Every subclass keeps its keys in a typed vector. The virtual functions
	// cover what needs no key type, so callers do not switch on the track type for them.
	struct Track {
		TrackType type = TrackType::TYPE_ANIMATION;
		InterpolationType interpolation = INTERPOLATION_LINEAR;
		bool loop_wrap = true;
		EntityPath path; // Path to something.
		StringName concatenated_path;
		bool imported = false;
		bool enabled = true;
		// Index of the packed data once a transform track is compressed, otherwise -1. The plain
		// key vector is empty while this is set. Other track types are never compressed.
		int32_t compressed_track = -1;

		TrackCacheID get_unique_id() const {
			// A StringName allocates a 40 byte block (sizeof(StringName::_Data)), so no other
			// StringName block starts within 40 bytes of this one. get_cache_type() returns a value
			// below 9, so adding it to the address keeps the id unique per track and cache type.
			// This breaks if sizeof(StringName::_Data) shrinks below the largest cache type.
			return (TrackCacheID)(concatenated_path.data_unique_pointer()) + get_cache_type(type);
		}

		bool is_compressible() const {
			return type == TYPE_POSITION_3D || type == TYPE_ROTATION_3D || type == TYPE_SCALE_3D || type == TYPE_BLEND_SHAPE;
		}

		// Bezier, audio and animation keys ignore their transition.
		bool uses_transition() const {
			return type == TYPE_POSITION_3D || type == TYPE_ROTATION_3D || type == TYPE_SCALE_3D || type == TYPE_BLEND_SHAPE || type == TYPE_VALUE || type == TYPE_METHOD;
		}

		// The number of keys held in memory. A compressed track holds none.
		virtual uint32_t key_count() const = 0;
		virtual Key *key_at(uint32_t in_index) = 0;
		virtual const Key *key_at(uint32_t in_index) const = 0;
		virtual void remove_key_at(uint32_t in_index) = 0;
		// Moves a key to a new time and keeps the keys in time order.
		virtual void move_key(uint32_t in_index, double in_time) = 0;
		// The key value as scripts see it.
		virtual Variant key_value(uint32_t in_index) const = 0;
		// Replaces a key value. Returns false and leaves the key alone when the value does not fit.
		virtual bool set_key_value(uint32_t in_index, const Variant &in_value) = 0;
		// Adds a key made from a script value. Returns its index, or -1 when the value does not fit.
		virtual int insert_key_from(double in_time, const Variant &in_value, real_t in_transition) = 0;
		virtual ~Track() {}
	};

private:
	// A track whose keys sit in one vector, ordered by time.
	template <typename K>
	struct KeyedTrack : public Track {
		LocalVector<K> keys;

		uint32_t key_count() const override { return keys.size(); }
		Key *key_at(uint32_t in_index) override { return &keys[in_index]; }
		const Key *key_at(uint32_t in_index) const override { return &keys[in_index]; }
		void remove_key_at(uint32_t in_index) override { keys.remove_at(in_index); }

		// Adds a key in time order and returns its index. A key at nearly the same time is
		// replaced and keeps the transition of the key it replaces.
		int insert_key(const K &in_key) {
			int index = keys.size();
			while (index > 0) {
				K &previous = keys[index - 1];
				if (Math::is_equal_approx(previous.time, in_key.time)) {
					const real_t transition = previous.transition;
					previous = in_key;
					previous.transition = transition;
					return index - 1;
				}
				if (previous.time < in_key.time) {
					break;
				}
				index--;
			}
			keys.insert(index, in_key);
			return index;
		}

		void move_key(uint32_t in_index, double in_time) override {
			K key = keys[in_index];
			key.time = in_time;
			keys.remove_at(in_index);
			insert_key(key);
		}

		Variant key_value(uint32_t in_index) const override { return Animation::key_to_variant(keys[in_index]); }

		bool set_key_value(uint32_t in_index, const Variant &in_value) override { return Animation::key_from_variant(in_value, keys[in_index]); }

		int insert_key_from(double in_time, const Variant &in_value, real_t in_transition) override {
			K key;
			key.time = in_time;
			if (uses_transition()) {
				key.transition = in_transition;
			}
			if (!Animation::key_from_variant(in_value, key)) {
				return -1;
			}
			return insert_key(key);
		}
	};

	// The four transform tracks can be compressed. PACKED_COMPONENTS is how many 16 bit values
	// one compressed key packs. rest_value is what an unreadable track answers.
	struct PositionTrack final : public KeyedTrack<TKey<Vector3>> {
		using Value = Vector3;
		static constexpr TrackType TRACK_TYPE = TYPE_POSITION_3D;
		static constexpr uint32_t PACKED_COMPONENTS = 3;
		static constexpr const char *LABEL = "3D Position Track";
		static Value rest_value() { return Vector3(0, 0, 0); }
		PositionTrack() { type = TRACK_TYPE; }
	};

	struct RotationTrack final : public KeyedTrack<TKey<Quaternion>> {
		using Value = Quaternion;
		static constexpr TrackType TRACK_TYPE = TYPE_ROTATION_3D;
		static constexpr uint32_t PACKED_COMPONENTS = 3;
		static constexpr const char *LABEL = "3D Rotation Track";
		static Value rest_value() { return Quaternion(0, 0, 0, 1); }
		RotationTrack() { type = TRACK_TYPE; }
	};

	struct ScaleTrack final : public KeyedTrack<TKey<Vector3>> {
		using Value = Vector3;
		static constexpr TrackType TRACK_TYPE = TYPE_SCALE_3D;
		static constexpr uint32_t PACKED_COMPONENTS = 3;
		static constexpr const char *LABEL = "3D Scale Track";
		static Value rest_value() { return Vector3(1, 1, 1); }
		ScaleTrack() { type = TRACK_TYPE; }
	};

	struct BlendShapeTrack final : public KeyedTrack<TKey<float>> {
		using Value = float;
		static constexpr TrackType TRACK_TYPE = TYPE_BLEND_SHAPE;
		static constexpr uint32_t PACKED_COMPONENTS = 1;
		static constexpr const char *LABEL = "Blend Shape Track";
		static Value rest_value() { return 0; }
		BlendShapeTrack() { type = TRACK_TYPE; }
	};

	struct ValueTrack final : public KeyedTrack<TKey<Variant>> {
		UpdateMode update_mode = UPDATE_CONTINUOUS;

		ValueTrack() {
			type = TYPE_VALUE;
		}
	};

	struct MethodKey : public Key {
		StringName method;
		Vector<Variant> params;
	};

	struct MethodTrack final : public KeyedTrack<MethodKey> {
		MethodTrack() { type = TYPE_METHOD; }
		// A key can be updated from a part of the dictionary. A new key needs all of it.
		bool set_key_value(uint32_t in_index, const Variant &in_value) override;
	};

	struct BezierKey {
		Vector2 in_handle; // Relative (x always <0)
		Vector2 out_handle; // Relative (x always >0)
		real_t value = 0.0;
#ifdef TOOLS_ENABLED
		HandleMode handle_mode = HANDLE_MODE_FREE;
#endif // TOOLS_ENABLED
	};

	struct BezierTrack final : public KeyedTrack<TKey<BezierKey>> {
		BezierTrack() {
			type = TYPE_BEZIER;
		}
	};

	struct AudioKey {
		Ref<Resource> stream;
		real_t start_offset = 0.0; // Offset from start.
		real_t end_offset = 0.0; // Offset from end, if 0 then full length or infinite.
		AudioKey() {
		}
	};

	struct AudioTrack final : public KeyedTrack<TKey<AudioKey>> {
		bool use_blend = true;

		AudioTrack() {
			type = TYPE_AUDIO;
		}
	};

	struct AnimationTrack final : public KeyedTrack<TKey<StringName>> {
		AnimationTrack() {
			type = TYPE_ANIMATION;
		}
	};

	struct MarkerKey {
		double time;
		StringName name;
		MarkerKey(double in_time, const StringName &in_name_arg) :
				time(in_time), name(in_name_arg) {}
		MarkerKey() = default;
	};

	LocalVector<MarkerKey> marker_names; // time -> name
	HashMap<StringName, double> marker_times; // name -> time
	HashMap<StringName, Color> marker_colors; // name -> color

	LocalVector<Track *> tracks;

	// Reads and writes the saved properties. See animation_properties.cpp.
	friend struct AnimationPropertyCodec;

	// Removes keys that the keys around them already reproduce. See animation_optimization.cpp.
	friend struct AnimationOptimizer;

	// The dictionary form of an audio key, used by property paths and the key accessors.
	static bool audio_key_is_complete(const Dictionary &in_dict);
	static AudioKey audio_key_from_dictionary(const Dictionary &in_dict);
	static Dictionary audio_key_to_dictionary(const AudioKey &in_key);

#ifdef TOOLS_ENABLED
	HashSet<StringName> folded_groups;
	bool folded_groups_dirty = false; // Set when changing folding state to access .cfg to store the state.
#endif // TOOLS_ENABLED

	// How each key type converts to and from the values scripts see. key_from_variant returns
	// false and leaves the key alone when the value does not fit.
	static Variant key_to_variant(const TKey<Vector3> &in_key);
	static Variant key_to_variant(const TKey<Quaternion> &in_key);
	static Variant key_to_variant(const TKey<float> &in_key);
	static Variant key_to_variant(const TKey<Variant> &in_key);
	static Variant key_to_variant(const TKey<StringName> &in_key);
	static Variant key_to_variant(const TKey<BezierKey> &in_key);
	static Variant key_to_variant(const TKey<AudioKey> &in_key);
	static Variant key_to_variant(const MethodKey &in_key);
	static bool key_from_variant(const Variant &in_value, TKey<Vector3> &out_key);
	static bool key_from_variant(const Variant &in_value, TKey<Quaternion> &out_key);
	static bool key_from_variant(const Variant &in_value, TKey<float> &out_key);
	static bool key_from_variant(const Variant &in_value, TKey<Variant> &out_key);
	static bool key_from_variant(const Variant &in_value, TKey<StringName> &out_key);
	static bool key_from_variant(const Variant &in_value, TKey<BezierKey> &out_key);
	static bool key_from_variant(const Variant &in_value, TKey<AudioKey> &out_key);
	static bool key_from_variant(const Variant &in_value, MethodKey &out_key);

	static Track *create_track(TrackType in_type);

	// Calls a function with the typed key vector of a track. Used where a query must read the
	// keys directly, because a virtual call per key would slow it down.
	template <typename Visitor>
	static auto visit_keys(const Track *in_track, Visitor &&in_visitor);

	// The bodies of the position, rotation, scale and blend shape accessors.
	template <typename TrackT>
	int insert_transform_key(int in_track, double in_time, const typename TrackT::Value &in_value);
	template <typename TrackT>
	Error get_transform_key(int in_track, int in_key, typename TrackT::Value *out_value) const;
	template <typename TrackT>
	Variant transform_key_value(int in_track, int in_key) const;
	template <typename TrackT>
	Error interpolate_transform_track(int in_track, double in_time, typename TrackT::Value *out_value, bool in_backward) const;
	template <typename Value>
	Value decode_compressed_value(uint32_t in_compressed_track, const Vector3i &in_value) const;
	template <typename Value>
	bool interpolate_compressed_value(uint32_t in_compressed_track, double in_time, Value &out_value) const;
	template <typename TrackT>
	typename TrackT::Value interpolate_or_rest(int in_track, double in_time, bool in_backward) const;

	int _marker_insert(double in_time, LocalVector<MarkerKey> &in_keys, const MarkerKey &in_value);
	int find_marker_at(double in_time) const;

	template <typename K>

	inline int _find(const LocalVector<K> &in_keys, double in_time, bool in_backward = false, bool in_limit = false) const;

	_FORCE_INLINE_ Vector3 _interpolate(const Vector3 &in_a_arg, const Vector3 &in_b_arg, real_t in_c) const;
	_FORCE_INLINE_ Quaternion _interpolate(const Quaternion &in_a_arg, const Quaternion &in_b_arg, real_t in_c) const;
	_FORCE_INLINE_ Variant _interpolate(const Variant &in_a_arg, const Variant &in_b_arg, real_t in_c) const;
	_FORCE_INLINE_ real_t _interpolate(const real_t &in_a_arg, const real_t &in_b_arg, real_t in_c) const;
	_FORCE_INLINE_ Variant _interpolate_angle(const Variant &in_a_arg, const Variant &in_b_arg, real_t in_c) const;

	_FORCE_INLINE_ Vector3 _cubic_interpolate_in_time(const Vector3 &in_pre_a, const Vector3 &in_a_arg, const Vector3 &in_b_arg, const Vector3 &in_post_b, real_t in_c, real_t in_pre_a_t, real_t in_b_t, real_t in_post_b_t) const;
	_FORCE_INLINE_ Quaternion _cubic_interpolate_in_time(const Quaternion &in_pre_a, const Quaternion &in_a_arg, const Quaternion &in_b_arg, const Quaternion &in_post_b, real_t in_c, real_t in_pre_a_t, real_t in_b_t, real_t in_post_b_t) const;
	_FORCE_INLINE_ Variant _cubic_interpolate_in_time(const Variant &in_pre_a, const Variant &in_a_arg, const Variant &in_b_arg, const Variant &in_post_b, real_t in_c, real_t in_pre_a_t, real_t in_b_t, real_t in_post_b_t) const;
	_FORCE_INLINE_ real_t _cubic_interpolate_in_time(const real_t &in_pre_a, const real_t &in_a_arg, const real_t &in_b_arg, const real_t &in_post_b, real_t in_c, real_t in_pre_a_t, real_t in_b_t, real_t in_post_b_t) const;
	_FORCE_INLINE_ Variant _cubic_interpolate_angle_in_time(const Variant &in_pre_a, const Variant &in_a_arg, const Variant &in_b_arg, const Variant &in_post_b, real_t in_c, real_t in_pre_a_t, real_t in_b_t, real_t in_post_b_t) const;

	_FORCE_INLINE_ Vector3 _makima_interpolate_in_time(const Vector3 &in_pre_pre_a, const Vector3 &in_pre_a, const Vector3 &in_a_arg, const Vector3 &in_b_arg, const Vector3 &in_post_b, const Vector3 &in_post_post_b, real_t in_c, real_t in_pre_pre_a_t, real_t in_pre_a_t, real_t in_b_t, real_t in_post_b_t, real_t in_post_post_b_t) const;
	_FORCE_INLINE_ Quaternion _makima_interpolate_in_time(const Quaternion &in_pre_pre_a, const Quaternion &in_pre_a, const Quaternion &in_a_arg, const Quaternion &in_b_arg, const Quaternion &in_post_b, const Quaternion &in_post_post_b, real_t in_c, real_t in_pre_pre_a_t, real_t in_pre_a_t, real_t in_b_t, real_t in_post_b_t, real_t in_post_post_b_t) const;
	_FORCE_INLINE_ Variant _makima_interpolate_in_time(const Variant &in_pre_pre_a, const Variant &in_pre_a, const Variant &in_a_arg, const Variant &in_b_arg, const Variant &in_post_b, const Variant &in_post_post_b, real_t in_c, real_t in_pre_pre_a_t, real_t in_pre_a_t, real_t in_b_t, real_t in_post_b_t, real_t in_post_post_b_t) const;
	_FORCE_INLINE_ real_t _makima_interpolate_in_time(const real_t &in_pre_pre_a, const real_t &in_pre_a, const real_t &in_a_arg, const real_t &in_b_arg, const real_t &in_post_b, const real_t &in_post_post_b, real_t in_c, real_t in_pre_pre_a_t, real_t in_pre_a_t, real_t in_b_t, real_t in_post_b_t, real_t in_post_post_b_t) const;
	_FORCE_INLINE_ Variant _makima_interpolate_angle_in_time(const Variant &in_pre_pre_a, const Variant &in_pre_a, const Variant &in_a_arg, const Variant &in_b_arg, const Variant &in_post_b, const Variant &in_post_post_b, real_t in_c, real_t in_pre_pre_a_t, real_t in_pre_a_t, real_t in_b_t, real_t in_post_b_t, real_t in_post_post_b_t) const;

	typedef Pair<int, double> FetchedKey; // Int is the key index, double is the key time adjusted for the loop mode.
	static constexpr uint32_t MAX_FETCHED_KEYS = 6; // 4 for cubic, 6 for makima.
	typedef FixedVector<FetchedKey, MAX_FETCHED_KEYS> FetchedKeys;

	// Fetch looped key with wrapping or clamping.
	template <typename T>
	_FORCE_INLINE_ FetchedKey _fetch_key(const LocalVector<TKey<T>> &in_keys, int in_len_arg, int in_index, bool in_loop_wrap) const;

	// Fetch keys based on current time. If in_margin = 0, returns [from, to]. If in_margin = 1, returns [pre_from, from, to, post_to].
	// If in_margin = 2, returns [pre_pre_from, pre_from, from, to, post_to, post_post_to].
	// The in_backward only effect with Discrete track in AnimationMixer's API.
	template <typename T>
	_FORCE_INLINE_ FetchedKeys _fetch_keys(const LocalVector<TKey<T>> &in_keys, int in_len_arg, double in_time, bool in_loop_wrap, int in_margin, bool in_backward) const;

	template <typename T>
	_FORCE_INLINE_ double _get_interpolation_weighted_time(const LocalVector<TKey<T>> &in_keys, const FetchedKey &in_key_0, const FetchedKey &in_key_1, double in_time) const;
	template <typename T>
	_FORCE_INLINE_ T _interpolate_linear(const LocalVector<TKey<T>> &in_keys, const FetchedKey &in_key_0, const FetchedKey &in_key_1, double in_time) const;
	template <typename T>
	_FORCE_INLINE_ T _interpolate_linear_angle(const LocalVector<TKey<T>> &in_keys, const FetchedKey &in_key_0, const FetchedKey &in_key_1, double in_time) const;
	template <typename T>
	_FORCE_INLINE_ T _interpolate_cubic(const LocalVector<TKey<T>> &in_keys, const FetchedKey &in_key_m1, const FetchedKey &in_key_0, const FetchedKey &in_key_1, const FetchedKey &in_key_2, double in_time) const;
	template <typename T>
	_FORCE_INLINE_ T _interpolate_cubic_angle(const LocalVector<TKey<T>> &in_keys, const FetchedKey &in_key_m1, const FetchedKey &in_key_0, const FetchedKey &in_key_1, const FetchedKey &in_key_2, double in_time) const;
	template <typename T>
	_FORCE_INLINE_ T _interpolate_makima(const LocalVector<TKey<T>> &in_keys, const FetchedKey &in_key_m2, const FetchedKey &in_key_m1, const FetchedKey &in_key_0, const FetchedKey &in_key_1, const FetchedKey &in_key_2, const FetchedKey &in_key_3, double in_time) const;
	template <typename T>
	_FORCE_INLINE_ T _interpolate_makima_angle(const LocalVector<TKey<T>> &in_keys, const FetchedKey &in_key_m2, const FetchedKey &in_key_m1, const FetchedKey &in_key_0, const FetchedKey &in_key_1, const FetchedKey &in_key_2, const FetchedKey &in_key_3, double in_time) const;

	template <typename T>
	_FORCE_INLINE_ T _interpolate(const LocalVector<TKey<T>> &in_keys, double in_time, InterpolationType in_interp, bool in_loop_wrap, bool *in_ok_arg, bool in_backward = false) const;

	// A span of time to read keys from. A forward window holds the keys after `from` up to and
	// including `to`. A backward window holds the keys from `from` up to but not including `to`.
	struct KeyWindow {
		double from;
		double to;
		bool backward;
	};

	// One key query from the playhead: the window it covers and the loop region it plays in.
	struct RangeQuery {
		KeyWindow window;
		double loop_start;
		double loop_end;
		LoopedFlag looped_flag;
	};

	// Adds the indices of the keys inside the window to the output, in the window's direction.
	template <typename T>
	static void append_window_indices(const LocalVector<T> &in_keys, const KeyWindow &in_window, LocalVector<int> *out_indices);
	void append_track_window_indices(const Track *in_track, const KeyWindow &in_window, LocalVector<int> *out_indices) const;
	void append_exact_key_index(int in_track, double in_time, LocalVector<int> *out_indices) const;

	// Fold the query into the loop. Each returns true when it has already added every key.
	bool collect_linear_loop_keys(int in_track, RangeQuery &io_query, LocalVector<int> *out_indices) const;
	bool collect_pingpong_loop_keys(const Track *in_track, RangeQuery &io_query, LocalVector<int> *out_indices) const;

	double length = 1.0;
	real_t step = DEFAULT_STEP;
	LoopMode loop_mode = LOOP_NONE;
	bool capture_included = false;
	void refresh_capture_flag();
	void free_tracks();

	// Compressed tracks keep their keys in pages of packed bits. The page format
	// and the encoder are described in animation_compression.cpp.
	struct Compression {
		enum {
			FORMAT_VERSION = 1
		};
		struct Page {
			Vector<uint8_t> data;
			double time_offset;
		};

		uint32_t fps = 120;
		LocalVector<Page> pages;
		LocalVector<AABB> bounds; // One box per compressed track. Only position and scale tracks use it.
		bool enabled = false;

		// The last page that starts at or before a time, or null when there is none.
		const Page *page_at(double in_time) const;
	} compression;

	// The keys on both sides of a lookup time in a compressed track.
	struct CompressedKeyPair {
		Vector3i current;
		Vector3i next;
		double current_time = 0.0;
		double next_time = 0.0;
		// Index of the current key, counted from the start of its page.
		uint32_t current_index = 0;
	};

	void attach_compressed_track(uint32_t in_track, uint32_t in_compressed_index);
	bool interpolate_compressed_rotation(uint32_t in_compressed_track, double in_time, Quaternion &out_rotation) const;
	bool interpolate_compressed_vector(uint32_t in_compressed_track, double in_time, Vector3 &out_vector) const;
	bool interpolate_compressed_blend_shape(uint32_t in_compressed_track, double in_time, float &out_blend_shape) const;
	template <uint32_t COMPONENTS>
	bool compressed_keys_around(uint32_t in_compressed_track, double in_time, CompressedKeyPair &out_keys) const;
	template <uint32_t COMPONENTS>
	bool compressed_key_at(uint32_t in_compressed_track, int in_index, Vector3i &out_values, double &out_time) const;
	template <uint32_t COMPONENTS>
	double compressed_key_time(uint32_t in_compressed_track, int in_index) const;
	template <uint32_t COMPONENTS>
	int compressed_find_key(uint32_t in_compressed_track, double in_time, FindMode in_find_mode) const;
	int compressed_key_count(uint32_t in_compressed_track) const;
	template <uint32_t COMPONENTS>
	void compressed_key_indices_in_range(uint32_t in_compressed_track, double in_time, double in_delta, LocalVector<int> *out_indices) const;
	Quaternion decode_rotation(const Vector3i &in_value) const;
	Vector3 decode_vector(uint32_t in_compressed_track, const Vector3i &in_value) const;
	float decode_blend_shape(const Vector3i &in_value) const;

protected:
	bool _set(const StringName &in_name_arg, const Variant &in_value);
	bool _get(const StringName &in_name_arg, Variant &out_ret) const;
	void _get_property_list(List<PropertyInfo> *in_list_arg) const;

	virtual void reset_state() override;

	static void register_members();

public:
	int add_track(TrackType in_type_arg, int in_at_pos = -1);
	void remove_track(int in_track);

	_FORCE_INLINE_ const LocalVector<Track *> &get_tracks() {
		return tracks;
	}

	bool is_capture_included() const;

	int get_track_count() const;
	TrackType track_get_type(int in_track) const;

	void track_set_path(int in_track, const EntityPath &in_path);
	EntityPath track_get_path(int in_track) const;
	int find_track(const EntityPath &in_path, const TrackType in_type_arg) const;

	TrackCacheID track_get_unique_id(int in_track) const;

	void track_move_up(int in_track);
	void track_move_down(int in_track);
	void track_move_to(int in_track, int in_to_index);
	void track_swap(int in_track, int in_with_track);

	void track_set_imported(int in_track, bool in_imported);
	bool track_is_imported(int in_track) const;

	void track_set_enabled(int in_track, bool in_enabled);
	bool track_is_enabled(int in_track) const;

	int track_insert_key(int in_track, double in_time, const Variant &in_key, real_t in_transition = 1);
	void track_set_key_transition(int in_track, int in_key_idx, real_t in_transition);
	void track_set_key_value(int in_track, int in_key_idx, const Variant &in_value);
	void track_set_key_time(int in_track, int in_key_idx, double in_time);
	int track_find_key(int in_track, double in_time, FindMode in_find_mode = FIND_MODE_NEAREST, bool in_limit = false, bool in_backward = false) const;
	void track_remove_key(int in_track, int in_idx_arg);
	void track_remove_key_at_time(int in_track, double in_time);
	int track_get_key_count(int in_track) const;
	Variant track_get_key_value(int in_track, int in_key_idx) const;
	double track_get_key_time(int in_track, int in_key_idx) const;
	real_t track_get_key_transition(int in_track, int in_key_idx) const;
	bool track_is_compressed(int in_track) const;

	int position_track_insert_key(int in_track, double in_time, const Vector3 &in_position);
	Error position_track_get_key(int in_track, int in_key, Vector3 *out_position) const;
	Error try_position_track_interpolate(int in_track, double in_time, Vector3 *out_interpolation, bool in_backward = false) const;
	Vector3 position_track_interpolate(int in_track, double in_time, bool in_backward = false) const;

	int rotation_track_insert_key(int in_track, double in_time, const Quaternion &in_rotation);
	Error rotation_track_get_key(int in_track, int in_key, Quaternion *out_rotation) const;
	Error try_rotation_track_interpolate(int in_track, double in_time, Quaternion *out_interpolation, bool in_backward = false) const;
	Quaternion rotation_track_interpolate(int in_track, double in_time, bool in_backward = false) const;

	int scale_track_insert_key(int in_track, double in_time, const Vector3 &in_scale);
	Error scale_track_get_key(int in_track, int in_key, Vector3 *out_scale) const;
	Error try_scale_track_interpolate(int in_track, double in_time, Vector3 *out_interpolation, bool in_backward = false) const;
	Vector3 scale_track_interpolate(int in_track, double in_time, bool in_backward = false) const;

	int blend_shape_track_insert_key(int in_track, double in_time, float in_blend);
	Error blend_shape_track_get_key(int in_track, int in_key, float *out_blend) const;
	Error try_blend_shape_track_interpolate(int in_track, double in_time, float *out_blend, bool in_backward = false) const;
	float blend_shape_track_interpolate(int in_track, double in_time, bool in_backward = false) const;

	void track_set_interpolation_type(int in_track, InterpolationType in_interp);
	InterpolationType track_get_interpolation_type(int in_track) const;

	Array make_default_bezier_key(float in_value);
	int bezier_track_insert_key(int in_track, double in_time, real_t in_value, const Vector2 &in_in_handle, const Vector2 &in_out_handle);
	void bezier_track_set_key_value(int in_track, int in_index, real_t in_value);
	void bezier_track_set_key_in_handle(int in_track, int in_index, const Vector2 &in_handle_arg, real_t in_balanced_value_time_ratio = 1.0);
	void bezier_track_set_key_out_handle(int in_track, int in_index, const Vector2 &in_handle_arg, real_t in_balanced_value_time_ratio = 1.0);
	real_t bezier_track_get_key_value(int in_track, int in_index) const;
	Vector2 bezier_track_get_key_in_handle(int in_track, int in_index) const;
	Vector2 bezier_track_get_key_out_handle(int in_track, int in_index) const;
#ifdef TOOLS_ENABLED
	void bezier_track_set_key_handle_mode(int in_track, int in_index, HandleMode in_mode, HandleSetMode in_set_mode = HANDLE_SET_MODE_NONE);
	HandleMode bezier_track_get_key_handle_mode(int in_track, int in_index) const;
	bool bezier_track_calculate_handles(int in_track, int in_index, HandleMode in_mode, HandleSetMode in_set_mode, Vector2 *out_in_handle, Vector2 *out_out_handle);
	bool bezier_track_calculate_handles(float in_time, float in_prev_time, float in_prev_value, float in_next_time, float in_next_value, HandleMode in_mode, HandleSetMode in_set_mode, Vector2 *out_in_handle, Vector2 *out_out_handle);
#endif // TOOLS_ENABLED

	real_t bezier_track_interpolate(int in_track, double in_time) const;

	int audio_track_insert_key(int in_track, double in_time, const Ref<Resource> &in_stream, real_t in_start_offset = 0, real_t in_end_offset = 0);
	void audio_track_set_key_stream(int in_track, int in_key, const Ref<Resource> &in_stream);
	void audio_track_set_key_start_offset(int in_track, int in_key, real_t in_offset_arg);
	void audio_track_set_key_end_offset(int in_track, int in_key, real_t in_offset_arg);
	Ref<Resource> audio_track_get_key_stream(int in_track, int in_key) const;
	real_t audio_track_get_key_start_offset(int in_track, int in_key) const;
	real_t audio_track_get_key_end_offset(int in_track, int in_key) const;
	void audio_track_set_use_blend(int in_track, bool in_enable);
	bool audio_track_is_use_blend(int in_track) const;

	int animation_track_insert_key(int in_track, double in_time, const StringName &in_animation);
	void animation_track_set_key_animation(int in_track, int in_key, const StringName &in_animation);
	StringName animation_track_get_key_animation(int in_track, int in_key) const;

	void track_set_interpolation_loop_wrap(int in_track, bool in_enable);
	bool track_get_interpolation_loop_wrap(int in_track) const;

	Variant value_track_interpolate(int in_track, double in_time, bool in_backward = false) const;
	void value_track_set_update_mode(int in_track, UpdateMode in_mode);
	UpdateMode value_track_get_update_mode(int in_track) const;

	Vector<Variant> method_track_get_params(int in_track, int in_key_idx) const;
	StringName method_track_get_name(int in_track, int in_key_idx) const;

	void copy_track(int in_track, Ref<Animation> in_to_animation);

	void track_get_key_indices_in_range(int in_track, double in_time, double in_delta_arg, double in_start, double in_end_arg, LocalVector<int> *out_indices, Animation::LoopedFlag in_looped_flag = Animation::LOOPED_FLAG_NONE) const;

	void add_marker(const StringName &in_name_arg, double in_time);
	void remove_marker(const StringName &in_name_arg);
	bool has_marker(const StringName &in_name_arg) const;
	StringName get_marker_at_time(double in_time) const;
	StringName get_next_marker(double in_time) const;
	StringName get_prev_marker(double in_time) const;
	double get_marker_time(const StringName &in_time) const;
	PackedStringArray get_marker_names() const;
	Color get_marker_color(const StringName &in_name_arg) const;
	void set_marker_color(const StringName &in_name_arg, const Color &in_color);

	void set_length(double in_length_arg);
	_FORCE_INLINE_ double get_length() const { return length; }

	void set_loop_mode(LoopMode in_loop_mode);
	_FORCE_INLINE_ LoopMode get_loop_mode() const { return loop_mode; }

	void set_step(real_t in_step_arg);
	real_t get_step() const;

	void clear();

	void optimize(real_t in_allowed_velocity_err = 0.01, real_t in_allowed_angular_err = 0.01, int in_precision = 3);
	void compress(uint32_t in_page_size = 8192, uint32_t in_fps = 120, float in_split_tolerance = 4.0); // 4.0 seems to be the split tolerance sweet spot from many tests.

#ifdef TOOLS_ENABLED
	const HashSet<StringName> &editor_get_folded_groups() const { return folded_groups; }
	void editor_clear_folded_groups() { folded_groups.clear(); }
	void editor_add_folded_group(const StringName &in_group_name) { folded_groups.insert(in_group_name); }
	void editor_remove_folded_group(const StringName &in_group_name) { folded_groups.erase(in_group_name); }
	bool editor_is_group_folded(const StringName &in_group_name) const { return folded_groups.has(in_group_name); }
	void editor_set_group_folded(const StringName &in_group_name, bool in_folded) {
		if (editor_is_group_folded(in_group_name) == in_folded) {
			return; // Do nothing.
		}
		if (in_folded) {
			editor_add_folded_group(in_group_name);
		} else {
			editor_remove_folded_group(in_group_name);
		}
		folded_groups_dirty = true;
	}
	bool editor_is_folding_dirty() const { return folded_groups_dirty; }
	void editor_set_folding_dirty(bool in_dirty) { folded_groups_dirty = in_dirty; }
#endif // TOOLS_ENABLED

	// Helper functions for Rotation.
	static double interpolate_via_rest(double in_from, double in_to, double in_weight, double in_rest = 0.0); // Deterministic slerp to prevent to cross the inverted rest axis.
	static Quaternion interpolate_via_rest(const Quaternion &in_from, const Quaternion &in_to, real_t in_weight, const Quaternion &in_rest = Quaternion()); // Deterministic slerp to prevent to cross the inverted rest axis.

	// Helper functions for Variant.
	static bool is_variant_interpolatable(const Variant in_value);
	static bool needs_type_cast(const Variant &in_from, const Variant &in_to);
	static bool validate_type_match(const Variant &in_from, Variant &out_to);

	static Variant cast_to_blendwise(const Variant in_value);
	static Variant cast_from_blendwise(const Variant in_value, const Variant::Type in_type_arg);

	static Variant string_to_array(const Variant in_value);
	static Variant array_to_string(const Variant in_value);

	static Variant add_variant(const Variant &a, const Variant &b);
	static Variant subtract_variant(const Variant &a, const Variant &b);
	static Variant blend_variant(const Variant &a, const Variant &b, float c);
	static Variant interpolate_variant(const Variant &a, const Variant &b, float c, bool in_snap_array_element = false);
	static Variant cubic_interpolate_in_time_variant(const Variant &pre_a, const Variant &a, const Variant &b, const Variant &post_b, float c, real_t in_pre_a_t, real_t in_b_t, real_t in_post_b_t, bool in_snap_array_element = false);
	static Variant makima_interpolate_in_time_variant(const Variant &pre_pre_a, const Variant &pre_a, const Variant &a, const Variant &b, const Variant &post_b, const Variant &post_post_b, float c, real_t in_pre_pre_a_t, real_t in_pre_a_t, real_t in_b_t, real_t in_post_b_t, real_t in_post_post_b_t, bool in_snap_array_element = false);

	static double akima_extrapolate(double in_edge, double in_edge_next);
	static double makima_tangent(double in_p0, double in_p1, double in_p2, double in_p3);
	static double makima_interpolate_in_time(double in_from, double in_to, double in_pre, double in_post, double in_pre_pre, double in_post_post, double in_weight,
			double in_to_t, double in_pre_t, double in_post_t, double in_pre_pre_t, double in_post_post_t);
	static double makima_interpolate_angle_in_time(double in_from, double in_to, double in_pre, double in_post, double in_pre_pre, double in_post_post, double in_weight,
			double in_to_t, double in_pre_t, double in_post_t, double in_pre_pre_t, double in_post_post_t);
	static Vector2 makima_interpolate_in_time(const Vector2 &in_from, const Vector2 &in_to, const Vector2 &in_pre, const Vector2 &in_post, const Vector2 &in_pre_pre, const Vector2 &in_post_post, real_t in_weight,
			real_t in_to_t, real_t in_pre_t, real_t in_post_t, real_t in_pre_pre_t, real_t in_post_post_t);
	static Vector3 makima_interpolate_in_time(const Vector3 &in_from, const Vector3 &in_to, const Vector3 &in_pre, const Vector3 &in_post, const Vector3 &in_pre_pre, const Vector3 &in_post_post, real_t in_weight,
			real_t in_to_t, real_t in_pre_t, real_t in_post_t, real_t in_pre_pre_t, real_t in_post_post_t);
	static Vector4 makima_interpolate_in_time(const Vector4 &in_from, const Vector4 &in_to, const Vector4 &in_pre, const Vector4 &in_post, const Vector4 &in_pre_pre, const Vector4 &in_post_post, real_t in_weight,
			real_t in_to_t, real_t in_pre_t, real_t in_post_t, real_t in_pre_pre_t, real_t in_post_post_t);
	static Quaternion spherical_makima_interpolate_in_time(const Quaternion &in_from, const Quaternion &in_to, const Quaternion &in_pre, const Quaternion &in_post, const Quaternion &in_pre_pre, const Quaternion &in_post_post, real_t in_weight,
			real_t in_to_t, real_t in_pre_t, real_t in_post_t, real_t in_pre_pre_t, real_t in_post_post_t);

	static bool is_less_or_equal_approx(double a, double b) {
		return a < b || Math::is_equal_approx(a, b);
	}

	static bool is_less_approx(double a, double b) {
		return a < b && !Math::is_equal_approx(a, b);
	}

	static bool is_greater_or_equal_approx(double a, double b) {
		return a > b || Math::is_equal_approx(a, b);
	}

	static bool is_greater_approx(double a, double b) {
		return a > b && !Math::is_equal_approx(a, b);
	}

	static TrackType get_cache_type(TrackType in_type_arg);

	Animation();
	~Animation();
};

DECLARE_VARIANT_ENUM(Animation::TrackType);
DECLARE_VARIANT_ENUM(Animation::InterpolationType);
DECLARE_VARIANT_ENUM(Animation::UpdateMode);
DECLARE_VARIANT_ENUM(Animation::LoopMode);
DECLARE_VARIANT_ENUM(Animation::LoopedFlag);
DECLARE_VARIANT_ENUM(Animation::FindMode);
#ifdef TOOLS_ENABLED
DECLARE_VARIANT_ENUM(Animation::HandleMode);
DECLARE_VARIANT_ENUM(Animation::HandleSetMode);
#endif // TOOLS_ENABLED
