/**************************************************************************/
/*  animation_mixer.h                                                     */

#pragma once

#include "core/containers/a_hash_map.h"
#include "scene/animation/tween.h"
#include "scene/resources/animation.h"
#include "scene/resources/animation_library.h"
#include "scene/resources/audio/audio_stream_polyphonic.h"
#include "scene/stage/entity.h"

class AnimatedValuesBackup;
class AnimationPlayer;
class Entity3D;

class AnimationMixer : public Entity {
	ORBLIT_CLASS(AnimationMixer, Entity);
	friend AnimatedValuesBackup;
#ifdef TOOLS_ENABLED
	bool editing = false;
	bool dummy = false;
#endif // TOOLS_ENABLED

	bool reset_on_save = true;
	bool is_ORBLIT_VIRTUAL_CALL_post_process_key_value = true;

public:
	enum AnimationCallbackModeProcess {
		ANIMATION_CALLBACK_MODE_PROCESS_PHYSICS,
		ANIMATION_CALLBACK_MODE_PROCESS_IDLE,
		ANIMATION_CALLBACK_MODE_PROCESS_MANUAL,
	};

	enum AnimationCallbackModeMethod {
		ANIMATION_CALLBACK_MODE_METHOD_DEFERRED,
		ANIMATION_CALLBACK_MODE_METHOD_IMMEDIATE,
	};

	enum AnimationCallbackModeDiscrete {
		ANIMATION_CALLBACK_MODE_DISCRETE_DOMINANT,
		ANIMATION_CALLBACK_MODE_DISCRETE_RECESSIVE,
		ANIMATION_CALLBACK_MODE_DISCRETE_FORCE_CONTINUOUS,
	};

	/* Data. */
	struct AnimationLibraryData {
		StringName name;
		Ref<AnimationLibrary> library;
		bool operator<(const AnimationLibraryData &in_data_arg) const { return name.string() < in_data_arg.name.string(); }
	};

	struct AnimationData {
		Ref<Animation> animation;
		StringName animation_library;
		uint64_t last_update = 0;
	};

	struct PlaybackInfo {
		double time = 0.0;
		double delta = 0.0;
		double start = 0.0;
		double end = 0.0;
		bool seeked = false;
		bool is_external_seeking = false;
		Animation::LoopedFlag looped_flag = Animation::LOOPED_FLAG_NONE;
		real_t weight = 0.0;
		// A copy, because the node instance reuses its weights for the next blend before the mixer reads these.
		LocalVector<real_t> track_weights;
	};

	struct AnimationInstance {
		Ref<Animation> animation;
		PlaybackInfo playback_info;
	};

protected:
	/* Data lists. */
	LocalVector<AnimationLibraryData> animation_libraries;
	AHashMap<StringName, AnimationData> animation_set; // HashMap<Library name + Animation name, AnimationData>

	TypedArray<StringName> _get_animation_library_list() const;
	// Bound as a string array, not a TypedArray<StringName>.
	Vector<String> _get_animation_list() const {
		Vector<String> ret;
		LocalVector<StringName> animations = get_sorted_animation_list();
		ret.resize(animations.size());
		for (uint32_t i = 0; i < animations.size(); ++i) {
			ret.write[i] = animations[i];
		}
		return ret;
	}

	// For caches.
	uint64_t animation_set_update_pass = 1;
	void _animation_set_cache_update();

	// Signals.
	virtual void _animation_added(const StringName &in_name_arg, const StringName &in_library);
	virtual void _animation_removed(const StringName &in_name_arg, const StringName &in_library);
	virtual void _animation_renamed(const StringName &in_name_arg, const StringName &in_to_name, const StringName &in_library);
	virtual void _animation_changed(const StringName &in_name_arg);

	/* General settings for animation. */
	AnimationCallbackModeProcess callback_mode_process = ANIMATION_CALLBACK_MODE_PROCESS_IDLE;
	AnimationCallbackModeMethod callback_mode_method = ANIMATION_CALLBACK_MODE_METHOD_DEFERRED;
	AnimationCallbackModeDiscrete callback_mode_discrete = ANIMATION_CALLBACK_MODE_DISCRETE_RECESSIVE;
	int audio_max_polyphony = 32;
	EntityPath root_node;

	bool processing = false;
	bool active = true;

	void _set_process(bool in_process, bool in_force = false);

	/* Caches for blending. */
	bool cache_valid = false;
	uint64_t setup_pass = 1;

	struct TrackCache {
		bool root_motion = false;
		uint64_t setup_pass = 0;
		Animation::TrackType type = Animation::TrackType::TYPE_ANIMATION;
		EntityPath path;
		int blend_idx = -1;
		ObjectID object_id;
		real_t total_weight = 0.0;
		uint64_t animation_instance_weight_applied_at = 0;

		TrackCache() = default;
		TrackCache(const TrackCache &in_other) :
				root_motion(in_other.root_motion),
				setup_pass(in_other.setup_pass),
				type(in_other.type),
				object_id(in_other.object_id),
				total_weight(in_other.total_weight),
				animation_instance_weight_applied_at(in_other.animation_instance_weight_applied_at) {}

		virtual ~TrackCache() {}
	};

	struct TrackCacheTransform : public TrackCache {
#ifndef SPATIAL_DISABLED
		ObjectID skeleton_id;
#endif // SPATIAL_DISABLED
		int bone_idx = -1;
		bool loc_used = false;
		bool rot_used = false;
		bool scale_used = false;
		Vector3 init_loc = Vector3(0, 0, 0);
		Quaternion init_rot = Quaternion(0, 0, 0, 1);
		Vector3 init_scale = Vector3(1, 1, 1);
		Vector3 loc;
		Quaternion rot;
		Vector3 scale;

		TrackCacheTransform(const TrackCacheTransform &in_other) :
				TrackCache(in_other),
#ifndef SPATIAL_DISABLED
				skeleton_id(in_other.skeleton_id),
#endif
				bone_idx(in_other.bone_idx),
				loc_used(in_other.loc_used),
				rot_used(in_other.rot_used),
				scale_used(in_other.scale_used),
				init_loc(in_other.init_loc),
				init_rot(in_other.init_rot),
				init_scale(in_other.init_scale),
				loc(in_other.loc),
				rot(in_other.rot),
				scale(in_other.scale) {
		}

		TrackCacheTransform() {
			type = Animation::TYPE_POSITION_3D;
		}
	};

	struct RootMotionCache {
		Vector3 loc = Vector3(0, 0, 0);
		Quaternion rot = Quaternion(0, 0, 0, 1);
		Vector3 scale = Vector3(1, 1, 1);
	};

	struct TrackCacheBlendShape : public TrackCache {
		float init_value = 0;
		float value = 0;
		int shape_index = -1;

		TrackCacheBlendShape(const TrackCacheBlendShape &in_other) :
				TrackCache(in_other),
				init_value(in_other.init_value),
				value(in_other.value),
				shape_index(in_other.shape_index) {}

		TrackCacheBlendShape() { type = Animation::TYPE_BLEND_SHAPE; }
	};

	struct TrackCacheValue : public TrackCache {
		Variant init_value;
		Variant value;
		Vector<StringName> subpath;

		bool is_init = false;
		bool use_continuous = false;
		bool use_discrete = false;
		bool is_using_angle = false;
		bool is_variant_interpolatable = true;

		Variant element_size;

		TrackCacheValue(const TrackCacheValue &in_other) :
				TrackCache(in_other),
				init_value(in_other.init_value),
				value(in_other.value),
				subpath(in_other.subpath),
				is_init(in_other.is_init),
				use_continuous(in_other.use_continuous),
				use_discrete(in_other.use_discrete),
				is_using_angle(in_other.is_using_angle),
				is_variant_interpolatable(in_other.is_variant_interpolatable),
				element_size(in_other.element_size) {}

		TrackCacheValue() { type = Animation::TYPE_VALUE; }
		~TrackCacheValue() {
			// Clear ref to avoid leaking.
			init_value = Variant();
			value = Variant();
		}
	};

	struct TrackCacheMethod : public TrackCache {
		TrackCacheMethod() { type = Animation::TYPE_METHOD; }
	};

	// Audio stream information for each audio stream placed on the track.
	struct PlayingAudioStreamInfo {
		AudioStreamPlaybackPolyphonic::ID index = -1; // ID retrieved from AudioStreamPlaybackPolyphonic.
		double start = 0.0;
		double len = 0.0;
	};

	// Audio track information for mixng and ending.
	struct PlayingAudioTrackInfo {
		AHashMap<int, PlayingAudioStreamInfo> stream_info;
		double length = 0.0;
		double time = 0.0;
		real_t volume = 0.0;
		bool loop = false;
		bool backward = false;
		bool use_blend = false;
	};

	struct TrackCacheAudio : public TrackCache {
		Ref<AudioStreamPolyphonic> audio_stream;
		Ref<AudioStreamPlaybackPolyphonic> audio_stream_playback;
		HashMap<ObjectID, PlayingAudioTrackInfo> playing_streams; // Key is Animation resource ObjectID.
		AuSE::PlaybackType playback_type;
		StringName bus;

		TrackCacheAudio(const TrackCacheAudio &in_other) :
				TrackCache(in_other),
				audio_stream(in_other.audio_stream),
				audio_stream_playback(in_other.audio_stream_playback),
				playing_streams(in_other.playing_streams),
				playback_type(in_other.playback_type) {}

		TrackCacheAudio() {
			type = Animation::TYPE_AUDIO;
		}
	};

	struct TrackCacheAnimation : public TrackCache {
		bool playing = false;

		TrackCacheAnimation() {
			type = Animation::TYPE_ANIMATION;
		}
	};

	RootMotionCache root_motion_cache;
	AHashMap<Animation::TrackCacheID, TrackCache *, HashHasher> track_cache;
	AHashMap<Ref<Animation>, LocalVector<TrackCache *>> animation_track_num_to_track_cache;
	HashSet<TrackCache *> playing_caches;
	Vector<Entity *> playing_audio_stream_players;

	// Helpers.
	void _clear_caches(bool in_clear_track_cache = true);
	void _clear_audio_streams();
	void _clear_playing_caches();
	void _init_root_motion_cache();
	bool _update_caches();
	void _create_track_num_to_track_cache_for_animation(const Ref<Animation> &in_animation);

	/* Audio. */
	AuSE::PlaybackType playback_type;

	/* Blending processor. */
	LocalVector<AnimationInstance> animation_instances;
	uint64_t animation_instance_weight_pass_counter = 0;
	AHashMap<EntityPath, int> track_map;
	uint64_t track_map_version = 1;
	int track_count = 0;
	bool deterministic = false;

	/* Root motion accumulator for Skeleton3D. */
	EntityPath root_motion_track;
	bool root_motion_local = false;
	Vector3 root_motion_position = Vector3(0, 0, 0);
	Quaternion root_motion_rotation = Quaternion(0, 0, 0, 1);
	Vector3 root_motion_scale = Vector3(0, 0, 0);
	Vector3 root_motion_position_accumulator = Vector3(0, 0, 0);
	Quaternion root_motion_rotation_accumulator = Quaternion(0, 0, 0, 1);
	Vector3 root_motion_scale_accumulator = Vector3(1, 1, 1);

	bool _set(const StringName &in_name_arg, const Variant &in_value);
	bool _get(const StringName &in_name_arg, Variant &out_ret) const;
	virtual uint32_t _get_libraries_property_usage() const;
	void _get_property_list(List<PropertyInfo> *in_list_arg) const;
	void _notification(int in_what);
	virtual void _validate_property(PropertyInfo &in_property) const;

#ifdef TOOLS_ENABLED
	virtual void get_argument_options(const StringName &in_function, int in_idx_arg, List<String> *out_options) const override;
#endif

	static void register_members();
	void _node_removed(Entity *in_node_arg);

	// Helper for extended class.
	virtual void _set_active(bool in_active);
	virtual void _remove_animation(const StringName &in_name_arg);
	virtual void _rename_animation(const StringName &in_from_name, const StringName &in_to_name);

	/* Blending processor. */
	virtual void _process_animation(double in_delta_arg, bool in_update_only = false);

	// For post process with retrieved key value during blending.
	virtual Variant _post_process_key_value(const Ref<Animation> &in_anim, int in_track, Variant &in_value, ObjectID in_object_id, int in_object_sub_idx = -1);
	Variant post_process_key_value(const Ref<Animation> &in_anim, int in_track, Variant in_value, ObjectID in_object_id, int in_object_sub_idx = -1);
	ORBLIT_VIRTUAL5RC(Variant, _post_process_key_value, Ref<Animation>, int, Variant, ObjectID, int);

	void _blend_init();
	virtual bool _blend_pre_process(double in_delta_arg, int in_track_count, const AHashMap<EntityPath, int> &in_track_map);
	virtual void _blend_capture(double in_delta_arg);
	void _blend_calc_total_weight(); // For indeterministic blending.
	void _blend_process(double in_delta_arg, bool in_update_only = false);
	void _blend_apply();
	virtual void _blend_post_process();
	void _call_object(ObjectID in_object_id, const StringName &in_method, const Vector<Variant> &in_params, bool in_deferred);

	/* Capture feature. */
	struct CaptureCache {
		Ref<Animation> animation;
		double remain = 0.0;
		double step = 0.0;
		Tween::TransitionType trans_type = Tween::TRANS_LINEAR;
		Tween::EaseType ease_type = Tween::EASE_IN;

		void clear() {
			animation.unref();
			remain = 0.0;
			step = 0.0;
		}

		~CaptureCache() {
			clear();
		}
	} capture_cache;
	void blend_capture(double in_delta_arg); // To blend capture track with all other animations.

private:
	struct CacheBuild;
	struct CacheSource;
	struct CacheTarget;
	struct BlendStep;

	/* Building the caches. */
	String _get_warning_label() const;
	void _cache_animation_tracks(const CacheBuild &in_build, const StringName &in_name);
	void _cache_track(const CacheBuild &in_build, const CacheSource &in_source);
	void _delete_track_cache(const Animation::TrackCacheID &in_id);
	void _drop_stale_track_cache(const Animation::TrackCacheID &in_id, Animation::TrackType in_cache_type);
	void _drop_unused_track_caches();
	void _index_track_caches();
	[[nodiscard]] TrackCache *_new_track_cache(const CacheBuild &in_build, const CacheSource &in_source);
	[[nodiscard]] TrackCache *_new_value_cache(const CacheBuild &in_build, const CacheSource &in_source, const CacheTarget &in_target);
	[[nodiscard]] TrackCache *_new_audio_cache(Entity *in_player);
	static int _find_reset_track(const CacheBuild &in_build, const CacheSource &in_source);
	static void _warn_if_oneshot(const CacheBuild &in_build, const CacheSource &in_source, const Entity *in_entity);
	void _update_track_cache(const CacheBuild &in_build, const CacheSource &in_source, TrackCache *io_cache);
	static void _update_value_cache(const CacheBuild &in_build, const CacheSource &in_source, TrackCacheValue &io_cache);
#ifndef SPATIAL_DISABLED
	static void _mark_transform_channel(TrackCacheTransform &io_cache, Animation::TrackType in_type);
	static bool _try_take_bone_rest(TrackCacheTransform &io_cache, Entity3D *in_entity, const EntityPath &in_path);
	[[nodiscard]] static TrackCache *_new_transform_cache(const CacheBuild &in_build, const CacheSource &in_source, Entity *in_entity);
	[[nodiscard]] static TrackCache *_new_blend_shape_cache(const CacheBuild &in_build, const CacheSource &in_source, Entity *in_entity);
#endif // SPATIAL_DISABLED

	/* Mixing. */
	void _reset_root_motion_output();
	void _reset_track_mix(TrackCache *io_cache);
	void _start_weight_pass();
	void _add_instance_weight(const AnimationInstance &in_instance, const LocalVector<TrackCache *> &in_caches);
	void _blend_instance(const BlendStep &in_step, const AnimationInstance &in_instance, const LocalVector<TrackCache *> &in_caches);
	void _blend_track(const BlendStep &in_step, int in_track, TrackCache *io_cache, real_t in_blend);
#ifndef SPATIAL_DISABLED
	void _blend_position(const BlendStep &in_step, int in_track, TrackCacheTransform &io_cache, real_t in_blend);
	void _blend_rotation(const BlendStep &in_step, int in_track, TrackCacheTransform &io_cache, real_t in_blend);
	void _blend_scale(const BlendStep &in_step, int in_track, TrackCacheTransform &io_cache, real_t in_blend);
	void _blend_blend_shape(const BlendStep &in_step, int in_track, TrackCacheBlendShape &io_cache, real_t in_blend);
#endif // SPATIAL_DISABLED
	void _blend_value(const BlendStep &in_step, int in_track, TrackCacheValue &io_cache, real_t in_blend);
	void _write_discrete_keys(const BlendStep &in_step, int in_track, TrackCacheValue &io_cache);
	void _hold_nearest_key(const BlendStep &in_step, int in_track, TrackCacheValue &io_cache);
	void _mix_value(const BlendStep &in_step, int in_track, TrackCacheValue &io_cache, real_t in_blend);
	void _blend_method(const BlendStep &in_step, int in_track, const TrackCacheMethod &in_cache);
	static int _get_audio_key_to_play(const BlendStep &in_step, int in_track);
	void _blend_audio(const BlendStep &in_step, int in_track, TrackCacheAudio &io_cache, real_t in_blend);
	bool _try_attach_audio_playback(Entity *in_player, TrackCacheAudio &io_cache);
	void _start_audio_key(const BlendStep &in_step, int in_track, int in_key, TrackCacheAudio &io_cache);
	void _blend_sub_animation(const BlendStep &in_step, int in_track, TrackCacheAnimation &io_cache);
	void _seek_sub_animation(const BlendStep &in_step, int in_track, TrackCacheAnimation &io_cache, AnimationPlayer *in_player);
	void _trigger_sub_animation(const BlendStep &in_step, int in_track, TrackCacheAnimation &io_cache, AnimationPlayer *in_player);

	/* Writing to the targets. */
#ifndef SPATIAL_DISABLED
	void _apply_transform(const TrackCacheTransform &in_cache);
	static void _apply_entity_transform(const TrackCacheTransform &in_cache);
	static void _read_transform(TrackCacheTransform &io_cache);
	static void _read_entity_transform(TrackCacheTransform &io_cache);
#endif // SPATIAL_DISABLED
	static void _trim_unblended_elements(TrackCacheValue &io_cache);
	void _apply_value(TrackCacheValue &io_cache, bool in_unmixed);
	static bool _has_audio_ended(const Ref<AudioStreamPlaybackPolyphonic> &in_playback, const PlayingAudioTrackInfo &in_track_info, const PlayingAudioStreamInfo &in_stream);
	static void _mix_audio_streams(const Ref<AudioStreamPlaybackPolyphonic> &in_playback, PlayingAudioTrackInfo &io_track_info);
	static void _apply_audio(TrackCacheAudio &io_cache);
	static void _read_value(TrackCacheValue &io_cache);

	/* Libraries and capture. */
	bool _try_replace_animation(const StringName &in_name, const Ref<Animation> &in_animation, const StringName &in_library);
	bool _try_erase_unclaimed_animations();
	void _connect_library_names(const Ref<AnimationLibrary> &in_library, const StringName &in_name);
	void _disconnect_library_names(const Ref<AnimationLibrary> &in_library);
	bool _try_capture_track(const Ref<Animation> &in_reference, int in_track);

public:
	/* Data lists. */
	void get_animation_library_list(LocalVector<StringName> *in_animations) const;
	Ref<AnimationLibrary> get_animation_library(const StringName &in_name_arg) const;
	bool has_animation_library(const StringName &in_name_arg) const;
	const StringName &find_animation_library(const Ref<Animation> &in_animation) const;
	Error add_animation_library(const StringName &in_name_arg, const Ref<AnimationLibrary> &in_animation_library);
	void remove_animation_library(const StringName &in_name_arg);
	void rename_animation_library(const StringName &in_name_arg, const StringName &in_new_name);

	LocalVector<StringName> get_sorted_animation_list() const;
	void get_animation_list(LocalVector<StringName> *in_animations) const;
	const Ref<Animation> &get_animation(const StringName &in_name_arg) const;
	const Ref<Animation> &get_animation_or_null(const StringName &in_name_arg) const;
	bool has_animation(const StringName &in_name_arg) const;
	StringName find_animation(const Ref<Animation> &in_animation) const;

	/* General settings for animation. */
	void set_active(bool in_active);
	bool is_active() const;

	void set_deterministic(bool in_deterministic);
	bool is_deterministic() const;

	void set_root_node(const EntityPath &in_path);
	EntityPath get_root_node() const;

	void set_callback_mode_process(AnimationCallbackModeProcess in_mode);
	AnimationCallbackModeProcess get_callback_mode_process() const;

	void set_callback_mode_method(AnimationCallbackModeMethod in_mode);
	AnimationCallbackModeMethod get_callback_mode_method() const;

	void set_callback_mode_discrete(AnimationCallbackModeDiscrete in_mode);
	AnimationCallbackModeDiscrete get_callback_mode_discrete() const;

	/* Audio. */
	void set_audio_max_polyphony(int in_audio_max_polyphony);
	int get_audio_max_polyphony() const;

	/* Root motion accumulator for Skeleton3D. */
	void set_root_motion_track(const EntityPath &in_track);
	EntityPath get_root_motion_track() const;

	void set_root_motion_local(bool in_enabled);
	bool is_root_motion_local() const;

	Vector3 get_root_motion_position() const;
	Quaternion get_root_motion_rotation() const;
	Vector3 get_root_motion_scale() const;

	Vector3 get_root_motion_position_accumulator() const;
	Quaternion get_root_motion_rotation_accumulator() const;
	Vector3 get_root_motion_scale_accumulator() const;

	/* Blending processor. */
	void make_animation_instance(const StringName &in_name_arg, const PlaybackInfo &in_playback_info);
	void clear_animation_instances();
	virtual void advance(double in_time);
	virtual void clear_caches(); // Must be called by hand if an animation was modified after added.

	/* Capture feature. */
	void capture(const StringName &in_name_arg, double in_duration, Tween::TransitionType in_trans_type = Tween::TRANS_LINEAR, Tween::EaseType in_ease_type = Tween::EASE_IN);

	/* Reset on save. */
	void set_reset_on_save_enabled(bool in_enabled);
	bool is_reset_on_save_enabled() const;
	bool can_apply_reset() const;
	void _build_backup_track_cache();
	Ref<AnimatedValuesBackup> make_backup();
	void restore(const Ref<AnimatedValuesBackup> &in_backup);
	void reset();

#ifdef TOOLS_ENABLED
	Ref<AnimatedValuesBackup> apply_reset(bool in_user_initiated = false);

	void set_editing(bool in_editing);
	bool is_editing() const;

	void set_dummy(bool in_dummy);
	bool is_dummy() const;
#endif // TOOLS_ENABLED

	AnimationMixer();
	~AnimationMixer();
};

class AnimatedValuesBackup : public RefCounted {
	ORBLIT_CLASS(AnimatedValuesBackup, RefCounted);

	AHashMap<Animation::TrackCacheID, AnimationMixer::TrackCache *, HashHasher> data;

public:
	void set_data(const AHashMap<Animation::TrackCacheID, AnimationMixer::TrackCache *, HashHasher> &in_data_arg);
	AHashMap<Animation::TrackCacheID, AnimationMixer::TrackCache *, HashHasher> get_data() const;

	void clear_data();

	AnimationMixer::TrackCache *get_cache_copy(AnimationMixer::TrackCache *in_cache) const;

	~AnimatedValuesBackup() { clear_data(); }
};

DECLARE_VARIANT_ENUM(AnimationMixer::AnimationCallbackModeProcess);
DECLARE_VARIANT_ENUM(AnimationMixer::AnimationCallbackModeMethod);
DECLARE_VARIANT_ENUM(AnimationMixer::AnimationCallbackModeDiscrete);
