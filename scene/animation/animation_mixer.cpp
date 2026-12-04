/**************************************************************************/
/*  animation_mixer.cpp                                                   */

#include "animation_mixer.h"

#include "core/config/engine.h"
#include "core/config/project_settings.h"
#include "core/object/callable_mp.h"
#include "core/object/class_registry.h"
#include "core/string/string_name.h"
#include "scene/animation/animation_player.h"
#include "scene/audio/audio_stream_player.h"
#include "scene/planar/audio_stream_player_planar.h"
#include "scene/resources/animation.h"
#include "scene/resources/audio/audio_stream.h"
#include "systems/audio/audio_system.h"

#ifndef SPATIAL_DISABLED
#include "scene/spatial/audio_stream_player_spatial.h"
#include "scene/spatial/entity_spatial.h"
#include "scene/spatial/mesh_instance_spatial.h"
#include "scene/spatial/skeleton_spatial.h"
#endif // SPATIAL_DISABLED

#ifdef TOOLS_ENABLED
#include "editor/editor_undo_redo_manager.h"
#endif // TOOLS_ENABLED

bool AnimationMixer::_set(const StringName &in_name_arg, const Variant &in_value) {
	String name = in_name_arg;

	if (name.begins_with("libraries/")) {
		String which = name.get_slicec('/', 1);
		if (has_animation_library(which)) {
			remove_animation_library(which);
		}
		add_animation_library(which, in_value);
		emit_signal(CACHED_NAME("animation_libraries_updated"));
	} else {
		return false;
	}

	return true;
}

bool AnimationMixer::_get(const StringName &in_name_arg, Variant &out_ret) const {
	String name = in_name_arg;

	if (name.begins_with("libraries/")) {
		String which = name.get_slicec('/', 1);
		if (has_animation_library(which)) {
			out_ret = get_animation_library(which);
		} else {
			return false;
		}
	} else {
		return false;
	}

	return true;
}

uint32_t AnimationMixer::_get_libraries_property_usage() const {
	return PROPERTY_USAGE_STORAGE;
}

void AnimationMixer::_get_property_list(List<PropertyInfo> *in_list_arg) const {
	for (uint32_t i = 0; i < animation_libraries.size(); i++) {
		const String path = vformat("libraries/%s", animation_libraries[i].name);
		in_list_arg->push_back(PropertyInfo(Variant::OBJECT, path, PROPERTY_HINT_RESOURCE_TYPE, AnimationLibrary::get_static_class_name(), _get_libraries_property_usage()));
	}
}

void AnimationMixer::_validate_property(PropertyInfo &in_property) const {
#ifdef TOOLS_ENABLED // `editing` is surrounded by TOOLS_ENABLED so this should also be.
	if (Engine::get_singleton()->is_editor_hint() && editing && (in_property.name == "active" || in_property.name == "deterministic" || in_property.name == "root_motion_track")) {
		in_property.usage |= PROPERTY_USAGE_READ_ONLY;
		return;
	}
#endif // TOOLS_ENABLED
	if (root_motion_track.is_empty() && in_property.name == "root_motion_local") {
		in_property.usage = PROPERTY_USAGE_NONE;
	}
}

/* Data lists. */

namespace animation_mixer_detail {

// The name an animation is played by. The unnamed library adds no prefix.
StringName join_animation_name(const StringName &in_library, const StringName &in_animation) {
	if (in_library == StringName()) {
		return in_animation;
	}
	return String(in_library) + "/" + String(in_animation);
}

} // namespace animation_mixer_detail

// Returns true when a known name now means a different animation.
bool AnimationMixer::_try_replace_animation(const StringName &in_name, const Ref<Animation> &in_animation, const StringName &in_library) {
	AnimationData *saved_data = animation_set.getptr(in_name);
	if (!saved_data) {
		saved_data = &animation_set.insert(in_name, AnimationData())->value;
		saved_data->animation = in_animation;
		saved_data->animation_library = in_library;
		saved_data->last_update = animation_set_update_pass;
		cache_valid = false;
		return false;
	}
	// An earlier library has already claimed the name in this pass.
	if (saved_data->last_update == animation_set_update_pass) {
		return false;
	}
	saved_data->last_update = animation_set_update_pass;
	if (saved_data->animation == in_animation && saved_data->animation_library == in_library) {
		return false;
	}
	saved_data->animation = in_animation;
	saved_data->animation_library = in_library;
	return true;
}

// Returns true when a name no library provides any more was dropped.
bool AnimationMixer::_try_erase_unclaimed_animations() {
	LocalVector<StringName> gone;
	for (const KeyValue<StringName, AnimationData> &entry : animation_set) {
		if (entry.value.last_update != animation_set_update_pass) {
			gone.push_back(entry.key);
		}
	}
	for (const StringName &name : gone) {
		animation_set.erase(name);
	}
	return !gone.is_empty();
}

void AnimationMixer::_animation_set_cache_update() {
	animation_set_update_pass++;
	bool stale = false;
	for (const AnimationLibraryData &lib : animation_libraries) {
		for (const KeyValue<StringName, Ref<Animation>> &entry : lib.library->animations) {
			const StringName name = animation_mixer_detail::join_animation_name(lib.name, entry.key);
			stale = _try_replace_animation(name, entry.value, lib.name) || stale;
		}
	}
	stale = _try_erase_unclaimed_animations() || stale;

	// New names only need the caches rebuilt. A change means they must be dropped.
	if (stale) {
		_clear_caches();
	}
	emit_signal(CACHED_NAME("animation_list_changed"));
}

void AnimationMixer::_animation_added(const StringName &in_name_arg, const StringName &in_library) {
	_animation_set_cache_update();
}

void AnimationMixer::_animation_removed(const StringName &in_name_arg, const StringName &in_library) {
	const StringName name = animation_mixer_detail::join_animation_name(in_library, in_name_arg);
	// The library may hold an animation whose name another library owns.
	if (!animation_set.has(name)) {
		return;
	}
	_animation_set_cache_update();
	_remove_animation(name);
}

void AnimationMixer::_animation_renamed(const StringName &in_name_arg, const StringName &in_to_name, const StringName &in_library) {
	const StringName from_name = animation_mixer_detail::join_animation_name(in_library, in_name_arg);
	if (!animation_set.has(from_name)) {
		return;
	}
	_animation_set_cache_update();
	_rename_animation(from_name, animation_mixer_detail::join_animation_name(in_library, in_to_name));
}

void AnimationMixer::_animation_changed(const StringName &in_name_arg) {
	_clear_caches();
}

void AnimationMixer::_set_active(bool in_active) {
	//
}

void AnimationMixer::_remove_animation(const StringName &in_name_arg) {
	//
}

void AnimationMixer::_rename_animation(const StringName &in_from_name, const StringName &in_to_name) {
	//
}

TypedArray<StringName> AnimationMixer::_get_animation_library_list() const {
	TypedArray<StringName> ret;
	for (const AnimationLibraryData &lib : animation_libraries) {
		ret.push_back(lib.name);
	}
	return ret;
}

void AnimationMixer::get_animation_library_list(LocalVector<StringName> *in_libraries) const {
	for (const AnimationLibraryData &lib : animation_libraries) {
		in_libraries->push_back(lib.name);
	}
}

Ref<AnimationLibrary> AnimationMixer::get_animation_library(const StringName &in_name_arg) const {
	for (const AnimationLibraryData &lib : animation_libraries) {
		if (lib.name == in_name_arg) {
			return lib.library;
		}
	}
	RETURN_VALUE_AFTER_ERROR(Ref<AnimationLibrary>());
}

bool AnimationMixer::has_animation_library(const StringName &in_name_arg) const {
	for (const AnimationLibraryData &lib : animation_libraries) {
		if (lib.name == in_name_arg) {
			return true;
		}
	}

	return false;
}

const StringName &AnimationMixer::find_animation_library(const Ref<Animation> &in_animation) const {
	for (const KeyValue<StringName, AnimationData> &E : animation_set) {
		if (E.value.animation == in_animation) {
			return E.value.animation_library;
		}
	}
	const static StringName empty = StringName();
	return empty;
}

// These signals carry the library's name, so a rename connects them again.
void AnimationMixer::_connect_library_names(const Ref<AnimationLibrary> &in_library, const StringName &in_name) {
	in_library->connect(CACHED_NAME("animation_added"), member_callable(this, &AnimationMixer::_animation_added).bind(in_name));
	in_library->connect(CACHED_NAME("animation_removed"), member_callable(this, &AnimationMixer::_animation_removed).bind(in_name));
	in_library->connect(CACHED_NAME("animation_renamed"), member_callable(this, &AnimationMixer::_animation_renamed).bind(in_name));
}

void AnimationMixer::_disconnect_library_names(const Ref<AnimationLibrary> &in_library) {
	in_library->disconnect(CACHED_NAME("animation_added"), member_callable(this, &AnimationMixer::_animation_added));
	in_library->disconnect(CACHED_NAME("animation_removed"), member_callable(this, &AnimationMixer::_animation_removed));
	in_library->disconnect(CACHED_NAME("animation_renamed"), member_callable(this, &AnimationMixer::_animation_renamed));
}

Error AnimationMixer::add_animation_library(const StringName &in_name_arg, const Ref<AnimationLibrary> &in_animation_library) {
	RETURN_VALUE_IF(in_animation_library.is_null(), ERR_INVALID_PARAMETER);
#ifdef DEBUG_ENABLED
	RETURN_VALUE_IF_MSG(String(in_name_arg).contains_char('/') || String(in_name_arg).contains_char(':') || String(in_name_arg).contains_char(',') || String(in_name_arg).contains_char('['), ERR_INVALID_PARAMETER, "Invalid animation name: " + String(in_name_arg) + ".");
#endif

	int insert_pos = 0;

	for (const AnimationLibraryData &lib : animation_libraries) {
		RETURN_VALUE_IF_MSG(lib.name == in_name_arg, ERR_ALREADY_EXISTS, "Can't add animation library twice with name: " + String(in_name_arg));
		RETURN_VALUE_IF_MSG(lib.library == in_animation_library, ERR_ALREADY_EXISTS, "Can't add animation library twice (adding as '" + in_name_arg.string() + "', exists as '" + lib.name.string() + "'.");

		if (lib.name.string() >= in_name_arg.string()) {
			break;
		}

		insert_pos++;
	}

	AnimationLibraryData ald;
	ald.name = in_name_arg;
	ald.library = in_animation_library;

	animation_libraries.insert(insert_pos, ald);

	_connect_library_names(ald.library, in_name_arg);
	ald.library->connect(SCENE_NAME(animation_changed), member_callable(this, &AnimationMixer::_animation_changed));

	_animation_set_cache_update();

	notify_property_list_changed();

	return OK;
}

void AnimationMixer::remove_animation_library(const StringName &in_name_arg) {
	int at_pos = -1;

	for (uint32_t i = 0; i < animation_libraries.size(); i++) {
		if (animation_libraries[i].name == in_name_arg) {
			at_pos = i;
			break;
		}
	}

	RETURN_IF(at_pos == -1);

	_disconnect_library_names(animation_libraries[at_pos].library);
	animation_libraries[at_pos].library->disconnect(SCENE_NAME(animation_changed), member_callable(this, &AnimationMixer::_animation_changed));

	animation_libraries.remove_at(at_pos);
	_animation_set_cache_update();

	notify_property_list_changed();
}

void AnimationMixer::rename_animation_library(const StringName &in_name_arg, const StringName &in_new_name) {
	if (in_name_arg == in_new_name) {
		return;
	}
#ifdef DEBUG_ENABLED
	RETURN_IF_MSG(String(in_new_name).contains_char('/') || String(in_new_name).contains_char(':') || String(in_new_name).contains_char(',') || String(in_new_name).contains_char('['), "Invalid animation library name: " + String(in_new_name) + ".");
#endif

	bool found = false;
	for (AnimationLibraryData &lib : animation_libraries) {
		RETURN_IF_MSG(lib.name == in_new_name, "Can't rename animation library to another existing name: " + String(in_new_name) + ".");
		if (lib.name == in_name_arg) {
			found = true;
			lib.name = in_new_name;
			_disconnect_library_names(lib.library);
			_connect_library_names(lib.library, in_new_name);

			for (const KeyValue<StringName, Ref<Animation>> &K : lib.library->animations) {
				_rename_animation(animation_mixer_detail::join_animation_name(in_name_arg, K.key), animation_mixer_detail::join_animation_name(in_new_name, K.key));
			}
		}
	}

	RETURN_IF(!found);

	animation_libraries.sort(); // Must keep alphabetical order.

	_animation_set_cache_update(); // Update cache.

	notify_property_list_changed();
}

LocalVector<StringName> AnimationMixer::get_sorted_animation_list() const {
	LocalVector<StringName> animations;
	get_animation_list(&animations);
	animations.sort_custom<StringName::AlphCompare>();
	return animations;
}

void AnimationMixer::get_animation_list(LocalVector<StringName> *in_animations) const {
	in_animations->reserve(in_animations->size() + animation_set.size());
	for (const KeyValue<StringName, AnimationData> &E : animation_set) {
		in_animations->push_back(E.key);
	}
}

const Ref<Animation> &AnimationMixer::get_animation(const StringName &in_name_arg) const {
	const Ref<Animation> &animation = get_animation_or_null(in_name_arg);
	RETURN_VALUE_IF_MSG(animation.is_null(), animation, vformat("Animation not found: \"%s\".", in_name_arg));
	return animation;
}

const Ref<Animation> &AnimationMixer::get_animation_or_null(const StringName &in_name_arg) const {
	const AnimationData *ad = animation_set.getptr(in_name_arg);
	if (!ad) {
		const static Ref<Animation> empty = Ref<Animation>();
		return empty;
	}
	return ad->animation;
}

bool AnimationMixer::has_animation(const StringName &in_name_arg) const {
	return animation_set.has(in_name_arg);
}

StringName AnimationMixer::find_animation(const Ref<Animation> &in_animation) const {
	for (const KeyValue<StringName, AnimationData> &E : animation_set) {
		if (E.value.animation == in_animation) {
			return E.key;
		}
	}
	return StringName();
}

/* General settings for animation. */

void AnimationMixer::_set_process(bool in_process, bool in_force) {
	if (processing == in_process && !in_force) {
		return;
	}

	switch (callback_mode_process) {
		case ANIMATION_CALLBACK_MODE_PROCESS_PHYSICS:
#ifdef TOOLS_ENABLED
			set_internal_step_enabled(in_process && active && !editing);
#else
			set_internal_step_enabled(in_process && active);
#endif // TOOLS_ENABLED
			break;
		case ANIMATION_CALLBACK_MODE_PROCESS_IDLE:
#ifdef TOOLS_ENABLED
			set_internal_frame_enabled(in_process && active && !editing);
#else
			set_internal_frame_enabled(in_process && active);
#endif // TOOLS_ENABLED
			break;
		case ANIMATION_CALLBACK_MODE_PROCESS_MANUAL:
			break;
	}

	processing = in_process;
}

void AnimationMixer::set_active(bool in_active) {
	if (active == in_active) {
		return;
	}

	active = in_active;
	_set_active(active);
	_set_process(processing, true);

	if (!active && is_inside_stage()) {
		_clear_caches();
	}
}

bool AnimationMixer::is_active() const {
	return active;
}

void AnimationMixer::set_root_node(const EntityPath &in_path) {
	root_node = in_path;
	_clear_caches();
}

EntityPath AnimationMixer::get_root_node() const {
	return root_node;
}

void AnimationMixer::set_deterministic(bool in_deterministic) {
	deterministic = in_deterministic;
	_clear_caches();
}

bool AnimationMixer::is_deterministic() const {
	return deterministic;
}

void AnimationMixer::set_callback_mode_process(AnimationCallbackModeProcess in_mode) {
	if (callback_mode_process == in_mode) {
		return;
	}

	bool was_active = is_active();
	if (was_active) {
		set_active(false);
	}

	callback_mode_process = in_mode;

	if (was_active) {
		set_active(true);
	}
}

AnimationMixer::AnimationCallbackModeProcess AnimationMixer::get_callback_mode_process() const {
	return callback_mode_process;
}

void AnimationMixer::set_callback_mode_method(AnimationCallbackModeMethod in_mode) {
	callback_mode_method = in_mode;
	emit_signal(CACHED_NAME("mixer_updated"));
}

AnimationMixer::AnimationCallbackModeMethod AnimationMixer::get_callback_mode_method() const {
	return callback_mode_method;
}

void AnimationMixer::set_callback_mode_discrete(AnimationCallbackModeDiscrete in_mode) {
	callback_mode_discrete = in_mode;
	_clear_caches();
	emit_signal(CACHED_NAME("mixer_updated"));
}

AnimationMixer::AnimationCallbackModeDiscrete AnimationMixer::get_callback_mode_discrete() const {
	return callback_mode_discrete;
}

void AnimationMixer::set_audio_max_polyphony(int in_audio_max_polyphony) {
	RETURN_IF(in_audio_max_polyphony < 0 || in_audio_max_polyphony > 128);
	audio_max_polyphony = in_audio_max_polyphony;
}

int AnimationMixer::get_audio_max_polyphony() const {
	return audio_max_polyphony;
}

#ifdef TOOLS_ENABLED
void AnimationMixer::set_editing(bool in_editing) {
	if (editing == in_editing) {
		return;
	}

	editing = in_editing;
	_set_process(processing, true);

	if (editing && is_inside_stage()) {
		_clear_caches();
	}

	notify_property_list_changed(); // To make active readonly.
}

bool AnimationMixer::is_editing() const {
	return editing;
}

void AnimationMixer::set_dummy(bool in_dummy) {
	dummy = in_dummy;
}

bool AnimationMixer::is_dummy() const {
	return dummy;
}
#endif // TOOLS_ENABLED

/* Caches for blending. */

void AnimationMixer::_clear_caches(bool in_clear_track_cache) {
	_init_root_motion_cache();
	_clear_audio_streams();
	_clear_playing_caches();
	capture_cache.clear();
	if (!in_clear_track_cache) {
		return;
	}
	for (KeyValue<Animation::TrackCacheID, TrackCache *> &K : track_cache) {
		heap_delete(K.value);
	}
	track_cache.clear();
	animation_track_num_to_track_cache.clear();
	cache_valid = false;
	emit_signal(CACHED_NAME("caches_cleared"));
}

void AnimationMixer::_clear_audio_streams() {
	for (int i = 0; i < playing_audio_stream_players.size(); i++) {
		playing_audio_stream_players[i]->call(CACHED_NAME("stop"));
		playing_audio_stream_players[i]->call(CACHED_NAME("set_stream"), Ref<AudioStream>());
	}
	playing_audio_stream_players.clear();

	// Unref the playback handle so it doesn't keep the AudioStreamPlaybackPolyphonic
	// alive after the AudioStreamPlayer node may have been deleted while stopped.
	// It is re-acquired lazily on the next play.
	for (KeyValue<Animation::TrackCacheID, TrackCache *> &K : track_cache) {
		if (K.value->type == Animation::TYPE_AUDIO) {
			static_cast<TrackCacheAudio *>(K.value)->audio_stream_playback.unref();
		}
	}
}

void AnimationMixer::_clear_playing_caches() {
	for (const TrackCache *E : playing_caches) {
		Object *t_obj = ObjectRegistry::get_instance(E->object_id);
		if (t_obj) {
			t_obj->call(CACHED_NAME("stop"), true);
		}
	}
	playing_caches.clear();
}

void AnimationMixer::_init_root_motion_cache() {
	root_motion_cache = RootMotionCache();
	_reset_root_motion_output();
}

void AnimationMixer::_create_track_num_to_track_cache_for_animation(const Ref<Animation> &in_animation) {
	if (animation_track_num_to_track_cache.has(in_animation)) {
		// In AnimationMixer::_update_caches, it retrieves all animations via AnimationMixer::get_animation_list
		// Since multiple AnimationLibraries can share the same Animation, it is possible that the cache is already created.
		return;
	}
	LocalVector<TrackCache *> &track_num_to_track_cache = animation_track_num_to_track_cache.insert_new(in_animation, LocalVector<TrackCache *>())->value;
	const LocalVector<Animation::Track *> &tracks = in_animation->get_tracks();

	track_num_to_track_cache.resize(tracks.size());
	for (uint32_t i = 0; i < tracks.size(); i++) {
		TrackCache **track_ptr = track_cache.getptr(tracks[i]->get_unique_id());
		if (track_ptr == nullptr) {
			track_num_to_track_cache[i] = nullptr;
		} else {
			track_num_to_track_cache[i] = *track_ptr;
		}
	}
}

namespace animation_mixer_detail {

bool is_angle_interpolation(Animation::InterpolationType in_type) {
	return in_type == Animation::INTERPOLATION_LINEAR_ANGLE || in_type == Animation::INTERPOLATION_CUBIC_ANGLE || in_type == Animation::INTERPOLATION_MAKIMA_ANGLE;
}

// A bezier key is an array that starts with the value.
Variant get_first_key_value(const Ref<Animation> &in_animation, int in_track) {
	const Variant value = in_animation->track_get_key_value(in_track, 0);
	if (in_animation->track_get_type(in_track) == Animation::TYPE_VALUE) {
		return value;
	}
	return (value.operator Array())[0];
}

real_t get_track_weight(const Span<real_t> &in_track_weights, real_t in_weight, int in_blend_index) {
	if (in_blend_index < static_cast<int>(in_track_weights.size())) {
		return in_track_weights[in_blend_index] * in_weight;
	}
	return in_weight;
}

// Folds a time back into the played range the way a looping animation does.
double fold_into_range(Animation::LoopMode in_mode, double in_time, double in_start, double in_end) {
	if (in_mode == Animation::LOOP_LINEAR) {
		return Math::fposmod(in_time - in_start, in_end - in_start) + in_start;
	}
	return Math::pingpong(in_time - in_start, in_end - in_start) + in_start;
}

// Samples go straight to the audio driver, outside the polyphonic mix.
void play_as_sample(const Ref<AudioStreamPlaybackPolyphonic> &in_playback, const Ref<AudioStream> &in_stream) {
	if (in_playback->get_sample_playback().is_valid()) {
		AudioSystem::get_singleton()->stop_sample_playback(in_playback->get_sample_playback());
	}
	Ref<AudioSamplePlayback> sample_playback;
	sample_playback.instantiate();
	sample_playback->stream = in_stream;
	in_playback->set_sample_playback(sample_playback);
	AudioSystem::get_singleton()->start_sample_playback(sample_playback);
}

} // namespace animation_mixer_detail

struct AnimationMixer::CacheBuild {
	Entity *root = nullptr;
	Ref<Animation> reset_animation;
	String label;
	bool check_paths = false;
	bool check_angles = false;
};

struct AnimationMixer::CacheSource {
	Ref<Animation> animation;
	StringName name;
	int track = 0;
	EntityPath path;
	Animation::TrackType type = Animation::TYPE_VALUE;
};

struct AnimationMixer::CacheTarget {
	Entity *entity = nullptr;
	Ref<Resource> resource;
	Vector<StringName> subpath;

	// A path that runs through a resource property writes to the resource.
	ObjectID get_object_id() const {
		return resource.is_valid() ? resource->get_instance_id() : entity->get_instance_id();
	}
};

String AnimationMixer::_get_warning_label() const {
#ifdef TOOLS_ENABLED
	const Entity *scene_owner = get_owner();
	if (scene_owner && !scene_owner->get_scene_file_path().is_empty()) {
		return vformat("AnimationMixer (at: %s)", scene_owner->get_scene_file_path().get_file());
	}
#endif // TOOLS_ENABLED
	return "AnimationMixer";
}

bool AnimationMixer::_update_caches() {
	if (unlikely(++setup_pass == 0)) {
		setup_pass = 1;
	}
	root_motion_cache = RootMotionCache();

	CacheBuild build;
	build.check_paths = GET_PROJECT_SETTING_CACHED(bool, "animation/warnings/check_invalid_track_paths");
	build.check_angles = GET_PROJECT_SETTING_CACHED(bool, "animation/warnings/check_angle_interpolation_type_conflicting");
	build.root = get_entity_or_null(root_node);
	if (!build.root) {
		PRINT_WARNING_ONCE(vformat("'%s' is an invalid root_node path, caches will not be built, please check the root_node assignment on: %s", root_node, get_path()));
		cache_valid = false;
		return false;
	}
	build.label = _get_warning_label();
	if (has_animation(SCENE_NAME(RESET))) {
		build.reset_animation = get_animation(SCENE_NAME(RESET));
	}

	LocalVector<StringName> names;
	get_animation_list(&names);
	for (const StringName &name : names) {
		_cache_animation_tracks(build, name);
	}
	_drop_unused_track_caches();
	_index_track_caches();

	animation_track_num_to_track_cache.clear();
	for (const StringName &name : names) {
		_create_track_num_to_track_cache_for_animation(get_animation(name));
	}
	cache_valid = true;
	return true;
}

void AnimationMixer::_cache_animation_tracks(const CacheBuild &in_build, const StringName &in_name) {
	CacheSource source;
	source.animation = get_animation(in_name);
	source.name = in_name;
	for (int i = 0; i < source.animation->get_track_count(); i++) {
		if (!source.animation->track_is_enabled(i)) {
			continue;
		}
		source.track = i;
		source.path = source.animation->track_get_path(i);
		(void)source.path.hash(); // Computes the hash once, so later comparisons are fast.
		source.type = source.animation->track_get_type(i);
		_cache_track(in_build, source);
	}
}

void AnimationMixer::_cache_track(const CacheBuild &in_build, const CacheSource &in_source) {
	const Animation::TrackCacheID id = in_source.animation->track_get_unique_id(in_source.track);
	_drop_stale_track_cache(id, Animation::get_cache_type(in_source.type));

	TrackCache **existing = track_cache.getptr(id);
	if (existing) {
		_update_track_cache(in_build, in_source, *existing);
		(*existing)->setup_pass = setup_pass;
		return;
	}
	TrackCache *track = _new_track_cache(in_build, in_source);
	if (!track) {
		return;
	}
	track->path = in_source.path;
	track->setup_pass = setup_pass;
	track_cache[id] = track;
}

void AnimationMixer::_delete_track_cache(const Animation::TrackCacheID &in_id) {
	TrackCache *track = track_cache[in_id];
	playing_caches.erase(track);
	heap_delete(track);
	track_cache.erase(in_id);
}

void AnimationMixer::_drop_stale_track_cache(const Animation::TrackCacheID &in_id, Animation::TrackType in_cache_type) {
	TrackCache **found = track_cache.getptr(in_id);
	if (found && ((*found)->type != in_cache_type || ObjectRegistry::get_instance((*found)->object_id) == nullptr)) {
		_delete_track_cache(in_id);
	}
}

void AnimationMixer::_drop_unused_track_caches() {
	LocalVector<Animation::TrackCacheID> unused;
	for (const KeyValue<Animation::TrackCacheID, TrackCache *> &entry : track_cache) {
		if (entry.value->setup_pass != setup_pass) {
			unused.push_back(entry.key);
		}
	}
	for (const Animation::TrackCacheID &id : unused) {
		_delete_track_cache(id);
	}
}

void AnimationMixer::_index_track_caches() {
	track_map.clear();
	int index = 0;
	for (const KeyValue<Animation::TrackCacheID, TrackCache *> &entry : track_cache) {
		track_map[entry.value->path] = index++;
	}
	// Caches that share a path also share its blend weight.
	for (KeyValue<Animation::TrackCacheID, TrackCache *> &entry : track_cache) {
		entry.value->blend_idx = track_map[entry.value->path];
	}
	if (++track_map_version == 0) {
		track_map_version = 1;
	}
	track_count = index;
}

AnimationMixer::TrackCache *AnimationMixer::_new_track_cache(const CacheBuild &in_build, const CacheSource &in_source) {
	CacheTarget target;
	target.entity = in_build.root->get_entity_and_resource(in_source.path, target.resource, target.subpath);
	if (!target.entity) {
		if (in_build.check_paths) {
			PRINT_EDITOR_WARNING(in_build.label + ": '" + String(in_source.name) + "', couldn't resolve track:  '" + String(in_source.path) + "'. This warning can be disabled in Project Settings.");
		}
		return nullptr;
	}

	switch (in_source.type) {
		case Animation::TYPE_BEZIER:
		case Animation::TYPE_VALUE:
			return _new_value_cache(in_build, in_source, target);
#ifndef SPATIAL_DISABLED
		case Animation::TYPE_POSITION_3D:
		case Animation::TYPE_ROTATION_3D:
		case Animation::TYPE_SCALE_3D:
			return _new_transform_cache(in_build, in_source, target.entity);
		case Animation::TYPE_BLEND_SHAPE:
			return _new_blend_shape_cache(in_build, in_source, target.entity);
#endif // SPATIAL_DISABLED
		case Animation::TYPE_METHOD: {
			TrackCacheMethod *method = heap_new(TrackCacheMethod);
			method->object_id = target.get_object_id();
			return method;
		}
		case Animation::TYPE_AUDIO:
			return _new_audio_cache(target.entity);
		case Animation::TYPE_ANIMATION: {
			TrackCacheAnimation *sub_animation = heap_new(TrackCacheAnimation);
			sub_animation->object_id = target.entity->get_instance_id();
			return sub_animation;
		}
		default: {
			PRINT_ERROR("Animation corrupted (invalid track type).");
			return nullptr;
		}
	}
}

// The RESET track that holds the initial value for this source, or -1.
int AnimationMixer::_find_reset_track(const CacheBuild &in_build, const CacheSource &in_source) {
	const Ref<Animation> &reset_animation = in_build.reset_animation;
	if (reset_animation.is_null()) {
		return -1;
	}
	const int track = reset_animation->find_track(in_source.path, in_source.type);
	if (track < 0 || !reset_animation->track_is_enabled(track) || reset_animation->track_get_key_count(track) == 0) {
		return -1;
	}
	return track;
}

AnimationMixer::TrackCache *AnimationMixer::_new_value_cache(const CacheBuild &in_build, const CacheSource &in_source, const CacheTarget &in_target) {
	const Ref<Animation> &animation = in_source.animation;
	// The first key gives the type to blend from, so a track without keys cannot be cached.
	if (animation->track_get_key_count(in_source.track) == 0) {
		PRINT_WARNING_VERBOSE(in_build.label + ": '" + String(in_source.name) + "', Value Track:  '" + String(in_source.path) + "' must have at least one key to cache for blending.");
		return nullptr;
	}

	TrackCacheValue *value = heap_new(TrackCacheValue);
	value->object_id = in_target.get_object_id();
	value->subpath = in_target.subpath;
	value->is_using_angle = animation_mixer_detail::is_angle_interpolation(animation->track_get_interpolation_type(in_source.track));
	value->init_value = animation_mixer_detail::get_first_key_value(animation, in_source.track);
	value->init_value.zero();
	value->is_variant_interpolatable = Animation::is_variant_interpolatable(value->init_value);

	const int reset_track = _find_reset_track(in_build, in_source);
	if (reset_track >= 0) {
		value->init_value = animation_mixer_detail::get_first_key_value(in_build.reset_animation, reset_track);
	}
	if (in_source.type == Animation::TYPE_VALUE && callback_mode_discrete == ANIMATION_CALLBACK_MODE_DISCRETE_FORCE_CONTINUOUS) {
		_warn_if_oneshot(in_build, in_source, in_target.entity);
	}
	return value;
}

void AnimationMixer::_warn_if_oneshot(const CacheBuild &in_build, const CacheSource &in_source, const Entity *in_entity) {
	PropertyInfo property;
	ClassRegistry::get_property_info(in_entity->get_class_name(), in_source.path.get_concatenated_subnames(), &property);
	if (property.hint == PROPERTY_HINT_ONESHOT) {
		PRINT_EDITOR_WARNING(vformat("%s: '%s', Value Track: '%s' is oneshot property, but will be continuously updated. Consider setting a value other than ANIMATION_CALLBACK_MODE_DISCRETE_FORCE_CONTINUOUS to AnimationMixer.callback_mode_dominant.", in_build.label, String(in_source.name), String(in_source.path)));
	}
}

#ifndef SPATIAL_DISABLED
void AnimationMixer::_mark_transform_channel(TrackCacheTransform &io_cache, Animation::TrackType in_type) {
	if (in_type == Animation::TYPE_POSITION_3D) {
		io_cache.loc_used = true;
	} else if (in_type == Animation::TYPE_ROTATION_3D) {
		io_cache.rot_used = true;
	} else if (in_type == Animation::TYPE_SCALE_3D) {
		io_cache.scale_used = true;
	}
}

// Bones start from their rest pose. Returns false when the path names no bone.
bool AnimationMixer::_try_take_bone_rest(TrackCacheTransform &io_cache, Entity3D *in_entity, const EntityPath &in_path) {
	Skeleton3D *skeleton = Object::cast_to<Skeleton3D>(in_entity);
	if (!skeleton || in_path.get_subname_count() != 1) {
		return false;
	}
	io_cache.skeleton_id = skeleton->get_instance_id();
	const int bone = skeleton->find_bone(in_path.get_subname(0));
	if (bone == -1) {
		return false;
	}
	const Transform3D rest = skeleton->get_bone_rest(bone);
	io_cache.bone_idx = bone;
	io_cache.init_loc = rest.origin;
	io_cache.init_rot = rest.basis.get_rotation_quaternion();
	io_cache.init_scale = rest.basis.get_scale();
	return true;
}

AnimationMixer::TrackCache *AnimationMixer::_new_transform_cache(const CacheBuild &in_build, const CacheSource &in_source, Entity *in_entity) {
	Entity3D *entity_3d = Object::cast_to<Entity3D>(in_entity);
	if (!entity_3d) {
		PRINT_ERROR(in_build.label + ": '" + String(in_source.name) + "', transform track does not point to Entity3D:  '" + String(in_source.path) + "'.");
		return nullptr;
	}

	TrackCacheTransform *transform = heap_new(TrackCacheTransform);
	transform->object_id = entity_3d->get_instance_id();
	_mark_transform_channel(*transform, in_source.type);
	if (_try_take_bone_rest(*transform, entity_3d, in_source.path)) {
		return transform;
	}

	const int reset_track = _find_reset_track(in_build, in_source);
	if (reset_track < 0) {
		return transform;
	}
	const Variant initial = in_build.reset_animation->track_get_key_value(reset_track, 0);
	if (in_source.type == Animation::TYPE_POSITION_3D) {
		transform->init_loc = initial;
	} else if (in_source.type == Animation::TYPE_ROTATION_3D) {
		transform->init_rot = initial;
	} else {
		transform->init_scale = initial;
	}
	return transform;
}

AnimationMixer::TrackCache *AnimationMixer::_new_blend_shape_cache(const CacheBuild &in_build, const CacheSource &in_source, Entity *in_entity) {
	const String prefix = in_build.label + ": '" + String(in_source.name) + "', blend shape track ";
	if (in_source.path.get_subname_count() != 1) {
		PRINT_ERROR(prefix + "does not contain a blend shape subname:  '" + String(in_source.path) + "'.");
		return nullptr;
	}
	MeshInstance3D *mesh = Object::cast_to<MeshInstance3D>(in_entity);
	if (!mesh) {
		PRINT_ERROR(prefix + "does not point to MeshInstance3D:  '" + String(in_source.path) + "'.");
		return nullptr;
	}
	const StringName shape_name = in_source.path.get_subname(0);
	const int shape_index = mesh->find_blend_shape_by_name(shape_name);
	if (shape_index == -1) {
		PRINT_ERROR(prefix + "points to a non-existing name:  '" + String(shape_name) + "'.");
		return nullptr;
	}

	TrackCacheBlendShape *blend_shape = heap_new(TrackCacheBlendShape);
	blend_shape->object_id = mesh->get_instance_id();
	blend_shape->shape_index = shape_index;
	const int reset_track = _find_reset_track(in_build, in_source);
	if (reset_track >= 0) {
		blend_shape->init_value = in_build.reset_animation->track_get_key_value(reset_track, 0);
	}
	return blend_shape;
}
#endif // SPATIAL_DISABLED

AnimationMixer::TrackCache *AnimationMixer::_new_audio_cache(Entity *in_player) {
	TrackCacheAudio *audio = heap_new(TrackCacheAudio);
	audio->object_id = in_player->get_instance_id();
	audio->audio_stream.instantiate();
	audio->audio_stream->set_polyphony(audio_max_polyphony);
	audio->playback_type = (AuSE::PlaybackType)(int)(in_player->call(CACHED_NAME("get_playback_type")));
	audio->bus = (StringName)(in_player->call(CACHED_NAME("get_bus")));
	return audio;
}

// Folds another animation's track into a cache that already exists for this target.
void AnimationMixer::_update_track_cache(const CacheBuild &in_build, const CacheSource &in_source, TrackCache *io_cache) {
	if (io_cache->type == Animation::TYPE_VALUE) {
		_update_value_cache(in_build, in_source, *static_cast<TrackCacheValue *>(io_cache));
		return;
	}
#ifndef SPATIAL_DISABLED
	if (io_cache->type != Animation::TYPE_POSITION_3D) {
		return;
	}
	TrackCacheTransform &transform = *static_cast<TrackCacheTransform *>(io_cache);
	if (transform.setup_pass != setup_pass) {
		transform.loc_used = false;
		transform.rot_used = false;
		transform.scale_used = false;
	}
	_mark_transform_channel(transform, in_source.type);
#endif // SPATIAL_DISABLED
}

void AnimationMixer::_update_value_cache(const CacheBuild &in_build, const CacheSource &in_source, TrackCacheValue &io_cache) {
	// One angle track makes the whole target blend as an angle.
	const bool was_using_angle = io_cache.is_using_angle;
	if (in_source.type == Animation::TYPE_VALUE) {
		if (io_cache.init_value.is_string() && in_source.animation->value_track_get_update_mode(in_source.track) != Animation::UPDATE_DISCRETE) {
			PRINT_EDITOR_WARNING_ONCE(in_build.label + ": '" + String(in_source.name) + "', Value Track: '" + String(in_source.path) + "' blends String types. This is an experimental algorithm.");
		}
		io_cache.is_using_angle = was_using_angle || animation_mixer_detail::is_angle_interpolation(in_source.animation->track_get_interpolation_type(in_source.track));
	}
	if (in_build.check_angles && was_using_angle != io_cache.is_using_angle) {
		PRINT_EDITOR_WARNING(in_build.label + ": '" + String(in_source.name) + "', Value Track: '" + String(in_source.path) + "' has different interpolation types for rotation between some animations which may be blended together. Blending prioritizes angle interpolation, so the blending result uses the shortest path referenced to the initial (RESET animation) value.");
	}
}

/* Blending processor. */

void AnimationMixer::_process_animation(double in_delta_arg, bool in_update_only) {
	_blend_init();
	if (cache_valid && _blend_pre_process(in_delta_arg, track_count, track_map)) {
		_blend_capture(in_delta_arg);
		_blend_calc_total_weight();
		_blend_process(in_delta_arg, in_update_only);
		clear_animation_instances();
		_blend_apply();
		_blend_post_process();
		emit_signal(CACHED_NAME("mixer_applied"));
	} else {
		clear_animation_instances();
	}
}

Variant AnimationMixer::_post_process_key_value(const Ref<Animation> &in_anim, int in_track, Variant &in_value, ObjectID in_object_id, int in_object_sub_idx) {
#ifndef SPATIAL_DISABLED
	switch (in_anim->track_get_type(in_track)) {
		case Animation::TYPE_POSITION_3D: {
			if (in_object_sub_idx >= 0) {
				Skeleton3D *skel = ObjectRegistry::get_instance<Skeleton3D>(in_object_id);
				if (skel) {
					return Vector3(in_value) * skel->get_motion_scale();
				}
			}
			return in_value;
		} break;
		default: {
		} break;
	}
#endif // SPATIAL_DISABLED
	return in_value;
}

Variant AnimationMixer::post_process_key_value(const Ref<Animation> &in_anim, int in_track, Variant in_value, ObjectID in_object_id, int in_object_sub_idx) {
	if (is_ORBLIT_VIRTUAL_CALL_post_process_key_value) {
		Variant res;
		if (ORBLIT_VIRTUAL_CALL(_post_process_key_value, in_anim, in_track, in_value, in_object_id, in_object_sub_idx, res)) {
			return res;
		}
		is_ORBLIT_VIRTUAL_CALL_post_process_key_value = false;
	}
	return _post_process_key_value(in_anim, in_track, in_value, in_object_id, in_object_sub_idx);
}

void AnimationMixer::_reset_root_motion_output() {
	root_motion_position = Vector3(0, 0, 0);
	root_motion_rotation = Quaternion(0, 0, 0, 1);
	root_motion_scale = Vector3(0, 0, 0);
	root_motion_position_accumulator = Vector3(0, 0, 0);
	root_motion_rotation_accumulator = Quaternion(0, 0, 0, 1);
	root_motion_scale_accumulator = Vector3(1, 1, 1);
}

void AnimationMixer::_blend_init() {
	_reset_root_motion_output();
	if (!cache_valid && !_update_caches()) {
		return;
	}
	for (const KeyValue<Animation::TrackCacheID, TrackCache *> &entry : track_cache) {
		entry.value->total_weight = 0.0;
		_reset_track_mix(entry.value);
	}
}

// Puts a cache back to its initial value, ready for this pass to add to it.
void AnimationMixer::_reset_track_mix(TrackCache *io_cache) {
	switch (io_cache->type) {
		case Animation::TYPE_POSITION_3D: {
			TrackCacheTransform *transform = static_cast<TrackCacheTransform *>(io_cache);
			if (transform->root_motion) {
				root_motion_cache = RootMotionCache();
			}
			transform->loc = transform->init_loc;
			transform->rot = transform->init_rot;
			transform->scale = transform->init_scale;
		} break;
		case Animation::TYPE_BLEND_SHAPE: {
			TrackCacheBlendShape *blend_shape = static_cast<TrackCacheBlendShape *>(io_cache);
			blend_shape->value = blend_shape->init_value;
		} break;
		case Animation::TYPE_VALUE: {
			TrackCacheValue *value = static_cast<TrackCacheValue *>(io_cache);
			value->value = Animation::cast_to_blendwise(value->init_value);
			value->element_size = value->init_value.is_string() ? (real_t)(value->init_value.operator String()).length() : 0;
			value->use_continuous = false;
			value->use_discrete = false;
		} break;
		case Animation::TYPE_AUDIO: {
			for (KeyValue<ObjectID, PlayingAudioTrackInfo> &playing : static_cast<TrackCacheAudio *>(io_cache)->playing_streams) {
				playing.value.volume = 0.0;
			}
		} break;
		default: {
		} break;
	}
}

bool AnimationMixer::_blend_pre_process(double in_delta_arg, int in_track_count, const AHashMap<EntityPath, int> &in_track_map) {
	return true;
}

void AnimationMixer::_blend_post_process() {
	// Subclasses react here once the targets are written.
}

void AnimationMixer::_blend_capture(double in_delta_arg) {
	blend_capture(in_delta_arg);
}

void AnimationMixer::blend_capture(double in_delta_arg) {
	if (capture_cache.animation.is_null()) {
		return;
	}
	capture_cache.remain -= in_delta_arg * capture_cache.step;
	if (Animation::is_less_or_equal_approx(capture_cache.remain, 0)) {
		animation_track_num_to_track_cache.erase(capture_cache.animation);
		capture_cache.clear();
		return;
	}

	// The captured pose fades out as the other animations fade in.
	const real_t weight = Tween::run_equation(capture_cache.trans_type, capture_cache.ease_type, capture_cache.remain, 0.0, 1.0, 1.0);
	const real_t others = 1.0 - weight;
	for (AnimationInstance &instance : animation_instances) {
		instance.playback_info.weight *= others;
	}
	AnimationInstance captured;
	captured.animation = capture_cache.animation;
	captured.playback_info.weight = weight;
	animation_instances.push_back(captured);
}

// Starts a new pass number. Zero marks a cache no pass has reached, so it is skipped.
void AnimationMixer::_start_weight_pass() {
	if (likely(++animation_instance_weight_pass_counter != 0)) {
		return;
	}
	for (KeyValue<Animation::TrackCacheID, TrackCache *> &entry : track_cache) {
		if (entry.value) {
			entry.value->animation_instance_weight_applied_at = 0;
		}
	}
	animation_instance_weight_pass_counter = 1;
}

void AnimationMixer::_blend_calc_total_weight() {
	for (const AnimationInstance &instance : animation_instances) {
		if (Math::is_zero_approx(instance.playback_info.weight)) {
			continue;
		}
		const LocalVector<TrackCache *> *caches = animation_track_num_to_track_cache.getptr(instance.animation);
		CONTINUE_IF_EDITOR_MSG(!caches, "No animation in cache.");
		_add_instance_weight(instance, *caches);
	}
}

void AnimationMixer::_add_instance_weight(const AnimationInstance &in_instance, const LocalVector<TrackCache *> &in_caches) {
	_start_weight_pass();
	const LocalVector<Animation::Track *> &tracks = in_instance.animation->get_tracks();
	for (uint32_t i = 0; i < tracks.size(); i++) {
		if (!tracks[i]->enabled) {
			continue;
		}
		// Position, rotation and scale tracks share one cache, so it counts once.
		TrackCache *track = in_caches[i];
		if (track == nullptr || track->animation_instance_weight_applied_at == animation_instance_weight_pass_counter) {
			continue;
		}
		const int blend_idx = track->blend_idx;
		CONTINUE_IF(blend_idx < 0 || blend_idx >= track_count);
		track->total_weight += animation_mixer_detail::get_track_weight(in_instance.playback_info.track_weights, in_instance.playback_info.weight, blend_idx);
		track->animation_instance_weight_applied_at = animation_instance_weight_pass_counter;
	}
}

// The animation instance being mixed, and how this pass plays it.
struct AnimationMixer::BlendStep {
	Ref<Animation> animation;
	Animation::Track *const *tracks = nullptr;
	double time = 0.0;
	double delta = 0.0;
	double start = 0.0;
	double end = 0.0;
	real_t weight = 0.0;
	Animation::LoopedFlag looped_flag = Animation::LOOPED_FLAG_NONE;
	bool seeked = false;
	bool external_seek = false;
	bool backward = false;
	bool seeked_backward = false;
	bool update_only = false;
	bool can_call = true;

	void load(const AnimationInstance &in_instance) {
		const PlaybackInfo &info = in_instance.playback_info;
		animation = in_instance.animation;
		tracks = animation->get_tracks().ptr();
		time = info.time;
		delta = info.delta;
		start = info.start;
		end = info.end;
		weight = info.weight;
		looped_flag = info.looped_flag;
		seeked = info.seeked;
		external_seek = info.is_external_seeking;
		backward = std::signbit(delta);
	}

	// A jump to a time is not movement, unless something outside is scrubbing.
	bool moves_root() const {
		return !seeked || external_seek;
	}

	Animation::FindMode get_seek_mode() const {
		return external_seek ? Animation::FIND_MODE_NEAREST : Animation::FIND_MODE_EXACT;
	}

	void get_fired_keys(int in_track, LocalVector<int> &out_keys) const {
		animation->track_get_key_indices_in_range(in_track, time, delta, start, end, &out_keys, looped_flag);
	}

	// Where the last pass left off, folded back into the played range.
	double get_previous_time() const {
		const double previous = time - delta;
		const bool outside = backward ? Animation::is_greater_approx(previous, end) : Animation::is_less_approx(previous, start);
		if (!outside) {
			return previous;
		}
		const Animation::LoopMode loop_mode = animation->get_loop_mode();
		if (loop_mode == Animation::LOOP_NONE) {
			return backward ? end : start;
		}
		return animation_mixer_detail::fold_into_range(loop_mode, previous, start, end);
	}

	// Calls in_add for each span played since the last pass. A loop wrap makes two.
	// Stops and returns false when in_add does.
	template <typename Add>
	bool for_each_played_span(Add in_add) const {
		double from = get_previous_time();
		const bool wrapped = backward ? Animation::is_less_approx(from, time) : Animation::is_greater_approx(from, time);
		if (wrapped) {
			if (!in_add(from, backward ? start : end)) {
				return false;
			}
			from = backward ? end : start;
		}
		return in_add(from, time);
	}
};

void AnimationMixer::_blend_process(double in_delta_arg, bool in_update_only) {
	BlendStep step;
	step.update_only = in_update_only;
	step.seeked_backward = std::signbit(in_delta_arg);
#ifdef TOOLS_ENABLED
	step.can_call = is_inside_stage() && !Engine::get_singleton()->is_editor_hint();
#endif // TOOLS_ENABLED
	for (const AnimationInstance &instance : animation_instances) {
		const LocalVector<TrackCache *> *caches = animation_track_num_to_track_cache.getptr(instance.animation);
		CONTINUE_IF_EDITOR_MSG(!caches, "No animation in cache.");
		step.load(instance);
		_blend_instance(step, instance, *caches);
	}
	is_ORBLIT_VIRTUAL_CALL_post_process_key_value = true;
}

void AnimationMixer::_blend_instance(const BlendStep &in_step, const AnimationInstance &in_instance, const LocalVector<TrackCache *> &in_caches) {
	const int count = in_step.animation->get_tracks().size();
	for (int i = 0; i < count; i++) {
		TrackCache *track = in_step.tracks[i]->enabled ? in_caches[i] : nullptr;
		if (track == nullptr) {
			continue;
		}
		const int blend_idx = track->blend_idx;
		CONTINUE_IF(blend_idx < 0 || blend_idx >= track_count);
		real_t blend = animation_mixer_detail::get_track_weight(in_instance.playback_info.track_weights, in_step.weight, blend_idx);
		if (!deterministic) {
			// Weights are normalized, so a target no animation reached is left alone.
			if (Math::is_zero_approx(track->total_weight)) {
				continue;
			}
			blend = blend / track->total_weight;
		}
		track->root_motion = root_motion_track == in_step.tracks[i]->path;
		_blend_track(in_step, i, track, blend);
	}
}

void AnimationMixer::_blend_track(const BlendStep &in_step, int in_track, TrackCache *io_cache, real_t in_blend) {
	const Animation::TrackType type = in_step.tracks[in_track]->type;
	// Audio ends are watched even at zero weight.
	if (type == Animation::TYPE_AUDIO) {
		_blend_audio(in_step, in_track, *static_cast<TrackCacheAudio *>(io_cache), in_blend);
		return;
	}
	if (Math::is_zero_approx(in_blend)) {
		return;
	}
	switch (type) {
#ifndef SPATIAL_DISABLED
		case Animation::TYPE_POSITION_3D:
			_blend_position(in_step, in_track, *static_cast<TrackCacheTransform *>(io_cache), in_blend);
			break;
		case Animation::TYPE_ROTATION_3D:
			_blend_rotation(in_step, in_track, *static_cast<TrackCacheTransform *>(io_cache), in_blend);
			break;
		case Animation::TYPE_SCALE_3D:
			_blend_scale(in_step, in_track, *static_cast<TrackCacheTransform *>(io_cache), in_blend);
			break;
		case Animation::TYPE_BLEND_SHAPE:
			_blend_blend_shape(in_step, in_track, *static_cast<TrackCacheBlendShape *>(io_cache), in_blend);
			break;
#endif // SPATIAL_DISABLED
		case Animation::TYPE_BEZIER:
		case Animation::TYPE_VALUE:
			_blend_value(in_step, in_track, *static_cast<TrackCacheValue *>(io_cache), in_blend);
			break;
		case Animation::TYPE_METHOD:
			_blend_method(in_step, in_track, *static_cast<TrackCacheMethod *>(io_cache));
			break;
		case Animation::TYPE_ANIMATION:
			_blend_sub_animation(in_step, in_track, *static_cast<TrackCacheAnimation *>(io_cache));
			break;
		default:
			break;
	}
}

#ifndef SPATIAL_DISABLED
void AnimationMixer::_blend_position(const BlendStep &in_step, int in_track, TrackCacheTransform &io_cache, real_t in_blend) {
	const Ref<Animation> &animation = in_step.animation;
	const auto sample = [&](double in_time, Vector3 &out_position) {
		if (animation->try_position_track_interpolate(in_track, in_time, &out_position) != OK) {
			return false;
		}
		out_position = post_process_key_value(animation, in_track, out_position, io_cache.object_id, io_cache.bone_idx);
		return true;
	};

	if (io_cache.root_motion && in_step.moves_root()) {
		// Local root motion measures movement against the way the root faces.
		const int rotation_track = root_motion_local ? animation->find_track(animation->track_get_path(in_track), Animation::TYPE_ROTATION_3D) : -1;
		const bool readable = in_step.for_each_played_span([&](double in_from, double in_to) {
			Vector3 from;
			if (!sample(in_from, from)) {
				return false;
			}
			Vector3 to;
			sample(in_to, to);
			Vector3 moved = to - from;
			if (rotation_track >= 0) {
				Quaternion facing;
				animation->try_rotation_track_interpolate(rotation_track, in_to, &facing);
				facing = post_process_key_value(animation, rotation_track, facing, io_cache.object_id, io_cache.bone_idx);
				moved = facing.xform_inv(moved);
			}
			root_motion_cache.loc += moved * in_blend;
			return true;
		});
		if (!readable) {
			return;
		}
	}

	Vector3 position;
	if (sample(in_step.time, position)) {
		io_cache.loc += (position - io_cache.init_loc) * in_blend;
	}
}

void AnimationMixer::_blend_rotation(const BlendStep &in_step, int in_track, TrackCacheTransform &io_cache, real_t in_blend) {
	const Ref<Animation> &animation = in_step.animation;
	const auto sample = [&](double in_time, Quaternion &out_rotation) {
		if (animation->try_rotation_track_interpolate(in_track, in_time, &out_rotation) != OK) {
			return false;
		}
		out_rotation = post_process_key_value(animation, in_track, out_rotation, io_cache.object_id, io_cache.bone_idx);
		return true;
	};

	if (io_cache.root_motion && in_step.moves_root()) {
		const bool readable = in_step.for_each_played_span([&](double in_from, double in_to) {
			Quaternion from;
			if (!sample(in_from, from)) {
				return false;
			}
			Quaternion to;
			sample(in_to, to);
			root_motion_cache.rot = Animation::interpolate_via_rest(root_motion_cache.rot, to, in_blend, from);
			return true;
		});
		if (!readable) {
			return;
		}
	}

	Quaternion rotation;
	if (sample(in_step.time, rotation)) {
		io_cache.rot = Animation::interpolate_via_rest(io_cache.rot, rotation, in_blend, io_cache.init_rot);
	}
}

void AnimationMixer::_blend_scale(const BlendStep &in_step, int in_track, TrackCacheTransform &io_cache, real_t in_blend) {
	const Ref<Animation> &animation = in_step.animation;
	const auto sample = [&](double in_time, Vector3 &out_scale) {
		if (animation->try_scale_track_interpolate(in_track, in_time, &out_scale) != OK) {
			return false;
		}
		out_scale = post_process_key_value(animation, in_track, out_scale, io_cache.object_id, io_cache.bone_idx);
		return true;
	};

	if (io_cache.root_motion && in_step.moves_root()) {
		const bool readable = in_step.for_each_played_span([&](double in_from, double in_to) {
			Vector3 from;
			if (!sample(in_from, from)) {
				return false;
			}
			Vector3 to;
			sample(in_to, to);
			root_motion_cache.scale += (to - from) * in_blend;
			return true;
		});
		if (!readable) {
			return;
		}
	}

	Vector3 scale;
	if (sample(in_step.time, scale)) {
		io_cache.scale += (scale - io_cache.init_scale) * in_blend;
	}
}

void AnimationMixer::_blend_blend_shape(const BlendStep &in_step, int in_track, TrackCacheBlendShape &io_cache, real_t in_blend) {
	float value;
	if (in_step.animation->try_blend_shape_track_interpolate(in_track, in_step.time, &value) != OK) {
		return;
	}
	value = post_process_key_value(in_step.animation, in_track, value, io_cache.object_id, io_cache.shape_index);
	io_cache.value += (value - io_cache.init_value) * in_blend;
}
#endif // SPATIAL_DISABLED

void AnimationMixer::_blend_value(const BlendStep &in_step, int in_track, TrackCacheValue &io_cache, real_t in_blend) {
	const bool discrete = in_step.tracks[in_track]->type == Animation::TYPE_VALUE && in_step.animation->value_track_get_update_mode(in_track) == Animation::UPDATE_DISCRETE;
	if (discrete && callback_mode_discrete != ANIMATION_CALLBACK_MODE_DISCRETE_FORCE_CONTINUOUS) {
		_write_discrete_keys(in_step, in_track, io_cache);
		return;
	}
	io_cache.use_continuous = true;
	if (io_cache.is_variant_interpolatable) {
		_mix_value(in_step, in_track, io_cache, in_blend);
	} else {
		_hold_nearest_key(in_step, in_track, io_cache);
	}
}

// Discrete keys go to the target as they are passed, not through the mix.
void AnimationMixer::_write_discrete_keys(const BlendStep &in_step, int in_track, TrackCacheValue &io_cache) {
	const Ref<Animation> &animation = in_step.animation;
	const auto write = [&](int in_key) {
		io_cache.use_discrete = true;
		const Variant value = post_process_key_value(animation, in_track, animation->track_get_key_value(in_track, in_key), io_cache.object_id);
		Object *target = ObjectRegistry::get_instance(io_cache.object_id);
		if (target) {
			target->set_indexed(io_cache.subpath, value);
		}
	};

	if (in_step.seeked) {
		const int key = animation->track_find_key(in_track, in_step.time, in_step.get_seek_mode(), false, in_step.seeked_backward);
		if (key >= 0) {
			write(key);
		}
		return;
	}
	LocalVector<int> keys;
	in_step.get_fired_keys(in_track, keys);
	for (int key : keys) {
		write(key);
	}
}

// A value that cannot be interpolated takes the nearest key, written when applied.
void AnimationMixer::_hold_nearest_key(const BlendStep &in_step, int in_track, TrackCacheValue &io_cache) {
	const Ref<Animation> &animation = in_step.animation;
	const int key = animation->track_find_key(in_track, in_step.time, Animation::FIND_MODE_NEAREST, false, in_step.backward);
	if (key < 0) {
		return;
	}
	const Variant value = post_process_key_value(animation, in_track, animation->track_get_key_value(in_track, key), io_cache.object_id);
	if (value != Variant()) {
		io_cache.value = value;
	}
}

void AnimationMixer::_mix_value(const BlendStep &in_step, int in_track, TrackCacheValue &io_cache, real_t in_blend) {
	const Ref<Animation> &animation = in_step.animation;
	Variant value;
	if (in_step.tracks[in_track]->type == Animation::TYPE_VALUE) {
		// A discrete track forced continuous looks towards the key it is heading for.
		const bool discrete = animation->value_track_get_update_mode(in_track) == Animation::UPDATE_DISCRETE;
		value = animation->value_track_interpolate(in_track, in_step.time, discrete && in_step.backward);
	} else {
		value = animation->bezier_track_interpolate(in_track, in_step.time);
	}
	value = post_process_key_value(animation, in_track, value, io_cache.object_id);
	if (value == Variant()) {
		return;
	}

	// Angles turn the short way from the initial value, as quaternions do.
	if (io_cache.is_using_angle) {
		io_cache.value = Animation::interpolate_via_rest((double)io_cache.value, (double)value, in_blend, (double)io_cache.init_value);
		return;
	}
	value = Animation::cast_to_blendwise(value);
	if (io_cache.init_value.is_array()) {
		io_cache.element_size = MAX(io_cache.element_size.operator int(), (value.operator Array()).size());
	} else if (io_cache.init_value.is_string()) {
		const real_t length = Animation::subtract_variant((real_t)(value.operator Array()).size(), (real_t)(io_cache.init_value.operator String()).length());
		io_cache.element_size = Animation::blend_variant(io_cache.element_size, length, in_blend);
	}
	value = Animation::subtract_variant(value, Animation::cast_to_blendwise(io_cache.init_value));
	io_cache.value = Animation::blend_variant(io_cache.value, value, in_blend);
}

void AnimationMixer::_blend_method(const BlendStep &in_step, int in_track, const TrackCacheMethod &in_cache) {
	if (!in_step.can_call || in_step.update_only) {
		return;
	}
	const Ref<Animation> &animation = in_step.animation;
	const auto call_key = [&](int in_key) {
		const StringName method = animation->method_track_get_name(in_track, in_key);
		const Vector<Variant> params = animation->method_track_get_params(in_track, in_key);
		_call_object(in_cache.object_id, method, params, callback_mode_method == ANIMATION_CALLBACK_MODE_METHOD_DEFERRED);
	};

	if (in_step.seeked) {
		const int key = animation->track_find_key(in_track, in_step.time, in_step.get_seek_mode(), true);
		if (key >= 0) {
			call_key(key);
		}
		return;
	}
	LocalVector<int> keys;
	in_step.get_fired_keys(in_track, keys);
	for (int key : keys) {
		call_key(key);
	}
}

// The key that starts playing this pass, or -1.
int AnimationMixer::_get_audio_key_to_play(const BlendStep &in_step, int in_track) {
	if (in_step.seeked) {
		// A seek can land inside a key, which then plays from the middle.
		return in_step.animation->track_find_key(in_track, in_step.time, Animation::FIND_MODE_NEAREST, true);
	}
	LocalVector<int> keys;
	in_step.get_fired_keys(in_track, keys);
	return keys.is_empty() ? -1 : keys[keys.size() - 1];
}

void AnimationMixer::_blend_audio(const BlendStep &in_step, int in_track, TrackCacheAudio &io_cache, real_t in_blend) {
	if (!Object::cast_to<Entity>(ObjectRegistry::get_instance(io_cache.object_id))) {
		io_cache.playing_streams.clear();
		return;
	}
	const Ref<Animation> &animation = in_step.animation;
	PlayingAudioTrackInfo &info = io_cache.playing_streams[animation->get_instance_id()];
	info.length = animation->get_length();
	info.time = in_step.time;
	info.volume += in_blend;
	info.loop = animation->get_loop_mode() != Animation::LOOP_NONE;
	info.backward = in_step.backward;
	info.use_blend = animation->audio_track_is_use_blend(in_track);
	if (in_step.update_only) {
		return;
	}

	const int key = _get_audio_key_to_play(in_step, in_track);
	// Seeking restarts a key that is already playing, so it does not play twice.
	if (in_step.seeked && info.stream_info.has(key)) {
		if (io_cache.audio_stream_playback.is_valid()) {
			io_cache.audio_stream_playback->stop_stream(info.stream_info[key].index);
		}
		info.stream_info.erase(key);
	}
	if (key >= 0) {
		_start_audio_key(in_step, in_track, key, io_cache);
	}
}

// Hands the player our polyphonic stream. Returns false when it gives no playback.
bool AnimationMixer::_try_attach_audio_playback(Entity *in_player, TrackCacheAudio &io_cache) {
	if (in_player->call(CACHED_NAME("get_stream")) != io_cache.audio_stream) {
		in_player->call(CACHED_NAME("set_stream"), io_cache.audio_stream);
		io_cache.audio_stream_playback.unref();
		if (!playing_audio_stream_players.has(in_player)) {
			playing_audio_stream_players.push_back(in_player);
		}
	}
	if (!in_player->call(CACHED_NAME("is_playing"))) {
		in_player->call(CACHED_NAME("play"));
	}
	if (!in_player->call(CACHED_NAME("has_stream_playback"))) {
		io_cache.audio_stream_playback.unref();
		return false;
	}
	if (io_cache.audio_stream_playback.is_null()) {
		io_cache.audio_stream_playback = in_player->call(CACHED_NAME("get_stream_playback"));
	}
	return io_cache.audio_stream_playback.is_valid();
}

void AnimationMixer::_start_audio_key(const BlendStep &in_step, int in_track, int in_key, TrackCacheAudio &io_cache) {
	const Ref<Animation> &animation = in_step.animation;
	const Ref<AudioStream> stream = animation->audio_track_get_key_stream(in_track, in_key);
	Entity *player = Object::cast_to<Entity>(ObjectRegistry::get_instance(io_cache.object_id));
	if (stream.is_null() || !player) {
		return;
	}
	double start_offset = animation->audio_track_get_key_start_offset(in_track, in_key);
	const double end_offset = animation->audio_track_get_key_end_offset(in_track, in_key);
	const double length = stream->get_length();
	if (in_step.seeked) {
		start_offset += in_step.time - animation->track_get_key_time(in_track, in_key);
	}
	if (!_try_attach_audio_playback(player, io_cache)) {
		return;
	}
	if (player->call(CACHED_NAME("get_is_sample"))) {
		animation_mixer_detail::play_as_sample(io_cache.audio_stream_playback, stream);
		return;
	}

	PlayingAudioStreamInfo playing;
	playing.index = io_cache.audio_stream_playback->play_stream(stream, start_offset, 0, 1.0, io_cache.playback_type, io_cache.bus);
	playing.start = in_step.time;
	// An end offset cuts the stream off early. Zero length means play to the end.
	playing.len = length != 0 && Animation::is_greater_approx(end_offset, 0) ? length - start_offset - end_offset : 0;
	io_cache.playing_streams[animation->get_instance_id()].stream_info[in_key] = playing;
}

void AnimationMixer::_blend_sub_animation(const BlendStep &in_step, int in_track, TrackCacheAnimation &io_cache) {
	AnimationPlayer *player = Object::cast_to<AnimationPlayer>(ObjectRegistry::get_instance(io_cache.object_id));
	if (!player) {
		return;
	}
	if (in_step.seeked) {
		_seek_sub_animation(in_step, in_track, io_cache, player);
	} else {
		_trigger_sub_animation(in_step, in_track, io_cache, player);
	}
}

// Keys name a whole animation, so the sub player takes the range of this one.
void AnimationMixer::_seek_sub_animation(const BlendStep &in_step, int in_track, TrackCacheAnimation &io_cache, AnimationPlayer *in_player) {
	const Ref<Animation> &animation = in_step.animation;
	const int key = animation->track_find_key(in_track, in_step.time, Animation::FIND_MODE_NEAREST, true);
	if (key < 0) {
		return;
	}
	const double key_time = animation->track_get_key_time(in_track, key);
	const StringName name = animation->animation_track_get_key_animation(in_track, key);
	const Ref<Animation> &sub_animation = in_player->get_animation_or_null(name);
	if (name == CACHED_NAME("[stop]") || sub_animation.is_null()) {
		return;
	}

	const double offset = in_step.time - key_time;
	const Animation::LoopMode loop_mode = sub_animation->get_loop_mode();
	double position = in_step.start;
	if (loop_mode == Animation::LOOP_NONE) {
		const bool over = in_step.backward ? Animation::is_less_or_equal_approx(in_step.time, key_time + in_step.start) : Animation::is_greater_or_equal_approx(in_step.time, key_time + in_step.end);
		if (!in_step.external_seek && over) {
			return;
		}
		position = MIN(in_step.end, offset);
	} else {
		position = animation_mixer_detail::fold_into_range(loop_mode, offset, in_step.start, in_step.end);
	}

	// Scrubbing a stopped player moves its pose without starting it.
	if (in_player->is_playing() || !in_step.external_seek) {
		in_player->seek(position, false, in_step.update_only);
		in_player->play(name);
		io_cache.playing = true;
		playing_caches.insert(&io_cache);
	} else {
		in_player->set_assigned_animation(name);
		in_player->seek(position, true, in_step.update_only);
	}
}

void AnimationMixer::_trigger_sub_animation(const BlendStep &in_step, int in_track, TrackCacheAnimation &io_cache, AnimationPlayer *in_player) {
	LocalVector<int> keys;
	in_step.get_fired_keys(in_track, keys);
	if (keys.is_empty()) {
		return;
	}
	const StringName name = in_step.animation->animation_track_get_key_animation(in_track, keys[keys.size() - 1]);
	if (name != CACHED_NAME("[stop]") && in_player->has_animation(name)) {
		in_player->play(name);
		io_cache.playing = true;
		playing_caches.insert(&io_cache);
		return;
	}
	if (playing_caches.has(&io_cache)) {
		playing_caches.erase(&io_cache);
		in_player->stop();
		io_cache.playing = false;
	}
}

void AnimationMixer::_blend_apply() {
	for (const KeyValue<Animation::TrackCacheID, TrackCache *> &entry : track_cache) {
		TrackCache *track = entry.value;
		const bool unmixed = Math::is_zero_approx(track->total_weight);
		if (!deterministic && unmixed) {
			continue;
		}
		switch (track->type) {
#ifndef SPATIAL_DISABLED
			case Animation::TYPE_POSITION_3D:
				_apply_transform(*static_cast<TrackCacheTransform *>(track));
				break;
			case Animation::TYPE_BLEND_SHAPE: {
				TrackCacheBlendShape *blend_shape = static_cast<TrackCacheBlendShape *>(track);
				MeshInstance3D *mesh = ObjectRegistry::get_instance<MeshInstance3D>(blend_shape->object_id);
				if (mesh) {
					mesh->set_blend_shape_value(blend_shape->shape_index, blend_shape->value);
				}
			} break;
#endif // SPATIAL_DISABLED
			case Animation::TYPE_VALUE:
				_apply_value(*static_cast<TrackCacheValue *>(track), unmixed);
				break;
			case Animation::TYPE_AUDIO:
				_apply_audio(*static_cast<TrackCacheAudio *>(track));
				break;
			default:
				break; // The other types act while blending.
		}
	}
}

#ifndef SPATIAL_DISABLED
void AnimationMixer::_apply_transform(const TrackCacheTransform &in_cache) {
	if (in_cache.root_motion) {
		// Root motion is reported, for the game to move the character with.
		root_motion_position = root_motion_cache.loc;
		root_motion_rotation = root_motion_cache.rot;
		root_motion_scale = root_motion_cache.scale - Vector3(1, 1, 1);
		root_motion_position_accumulator = in_cache.loc;
		root_motion_rotation_accumulator = in_cache.rot;
		root_motion_scale_accumulator = in_cache.scale;
		return;
	}
	if (!in_cache.skeleton_id.is_valid()) {
		_apply_entity_transform(in_cache);
		return;
	}
	if (in_cache.bone_idx < 0) {
		return;
	}
	Skeleton3D *skeleton = ObjectRegistry::get_instance<Skeleton3D>(in_cache.skeleton_id);
	if (!skeleton) {
		return;
	}
	if (in_cache.loc_used) {
		skeleton->set_bone_pose_position(in_cache.bone_idx, in_cache.loc);
	}
	if (in_cache.rot_used) {
		skeleton->set_bone_pose_rotation(in_cache.bone_idx, in_cache.rot);
	}
	if (in_cache.scale_used) {
		skeleton->set_bone_pose_scale(in_cache.bone_idx, in_cache.scale);
	}
}

void AnimationMixer::_apply_entity_transform(const TrackCacheTransform &in_cache) {
	Entity3D *entity = ObjectRegistry::get_instance<Entity3D>(in_cache.object_id);
	if (!entity) {
		return;
	}
	// One write when every channel is animated.
	if (in_cache.loc_used && in_cache.rot_used && in_cache.scale_used) {
		entity->set_transform(Transform3D(Basis(in_cache.rot).scaled_local(in_cache.scale), in_cache.loc));
		return;
	}
	if (in_cache.loc_used) {
		entity->set_position(in_cache.loc);
	}
	if (in_cache.rot_used) {
		entity->set_rotation(in_cache.rot.get_euler());
	}
	if (in_cache.scale_used) {
		entity->set_scale(in_cache.scale);
	}
}
#endif // SPATIAL_DISABLED

// Cuts a blended array or string down to the length the weights add up to.
void AnimationMixer::_trim_unblended_elements(TrackCacheValue &io_cache) {
	const int blended_size = (int)Math::round(Math::abs(io_cache.element_size.operator real_t()));
	Array elements = io_cache.value;
	if (blended_size >= elements.size()) {
		return;
	}
	const real_t weight = Math::abs(io_cache.total_weight);
	if (weight >= 1.0) {
		elements.resize(blended_size);
	} else if (io_cache.init_value.is_string()) {
		elements.resize(Animation::interpolate_variant((io_cache.init_value.operator String()).length(), blended_size, weight));
	}
}

void AnimationMixer::_apply_value(TrackCacheValue &io_cache, bool in_unmixed) {
	const bool forced = callback_mode_discrete == ANIMATION_CALLBACK_MODE_DISCRETE_FORCE_CONTINUOUS;
	if (forced) {
		io_cache.is_init = false;
	} else if (!io_cache.use_continuous && (io_cache.use_discrete || !deterministic)) {
		// Only discrete keys ran, so there is no initial value to go back to.
		io_cache.is_init = true;
	}

	// Leave what a discrete key wrote.
	if (io_cache.is_init && (in_unmixed || !io_cache.use_continuous)) {
		return;
	}
	if (!in_unmixed && callback_mode_discrete == ANIMATION_CALLBACK_MODE_DISCRETE_DOMINANT && io_cache.use_discrete) {
		return;
	}
	if (!forced) {
		// With nothing continuous this write is a reset, made once.
		io_cache.is_init = !io_cache.use_continuous;
	}

	if (io_cache.value.is_array()) {
		_trim_unblended_elements(io_cache);
	}
	Object *target = ObjectRegistry::get_instance(io_cache.object_id);
	if (target) {
		target->set_indexed(io_cache.subpath, Animation::cast_from_blendwise(io_cache.value, io_cache.init_value.get_type()));
	}
}

bool AnimationMixer::_has_audio_ended(const Ref<AudioStreamPlaybackPolyphonic> &in_playback, const PlayingAudioTrackInfo &in_track_info, const PlayingAudioStreamInfo &in_stream) {
	if (in_playback.is_null() || !in_playback->is_stream_playing(in_stream.index)) {
		return true;
	}
	// Outside a loop, time moving back past the key means it has not started.
	const bool before_key = in_track_info.backward ? Animation::is_greater_approx(in_track_info.time, in_stream.start) : Animation::is_less_approx(in_track_info.time, in_stream.start);
	if (!in_track_info.loop && before_key) {
		return true;
	}
	if (!Animation::is_greater_approx(in_stream.len, 0)) {
		return false;
	}
	// Time played since the key, counting one trip around the loop.
	double played = 0.0;
	if (!in_track_info.backward) {
		played = Animation::is_greater_approx(in_stream.start, in_track_info.time) ? (in_track_info.length - in_stream.start) + in_track_info.time : in_track_info.time - in_stream.start;
	} else {
		played = Animation::is_less_approx(in_stream.start, in_track_info.time) ? (in_track_info.length - in_track_info.time) + in_stream.start : in_stream.start - in_track_info.time;
	}
	return Animation::is_greater_approx(played, in_stream.len);
}

// Stops the streams that are over and sets the volume of the rest.
void AnimationMixer::_mix_audio_streams(const Ref<AudioStreamPlaybackPolyphonic> &in_playback, PlayingAudioTrackInfo &io_track_info) {
	const float volume_db = Math::linear_to_db(io_track_info.use_blend ? io_track_info.volume : 1.0);
	LocalVector<int> ended;
	for (const KeyValue<int, PlayingAudioStreamInfo> &entry : io_track_info.stream_info) {
		if (!_has_audio_ended(in_playback, io_track_info, entry.value)) {
			in_playback->set_stream_volume(entry.value.index, volume_db);
			continue;
		}
		if (in_playback.is_valid()) {
			in_playback->stop_stream(entry.value.index);
		}
		ended.push_back(entry.key);
	}
	for (int key : ended) {
		io_track_info.stream_info.erase(key);
	}
}

void AnimationMixer::_apply_audio(TrackCacheAudio &io_cache) {
	LocalVector<ObjectID> silent;
	for (KeyValue<ObjectID, PlayingAudioTrackInfo> &entry : io_cache.playing_streams) {
		_mix_audio_streams(io_cache.audio_stream_playback, entry.value);
		if (entry.value.stream_info.is_empty()) {
			silent.push_back(entry.key);
		}
	}
	for (const ObjectID &animation_id : silent) {
		io_cache.playing_streams.erase(animation_id);
	}
}

void AnimationMixer::_call_object(ObjectID in_object_id, const StringName &in_method, const Vector<Variant> &in_params, bool in_deferred) {
	// Separate function to use alloca() more efficiently
	const Variant **argptrs = (const Variant **)alloca(sizeof(Variant *) * in_params.size());
	const Variant *args = in_params.ptr();
	uint32_t argcount = in_params.size();
	for (uint32_t i = 0; i < argcount; i++) {
		argptrs[i] = &args[i];
	}
	Object *t_obj = ObjectRegistry::get_instance(in_object_id);
	if (!t_obj) {
		return;
	}
	if (in_deferred) {
		Callable(t_obj, in_method).call_deferredp(argptrs, argcount);
	} else {
		Callable::CallError ce;
		t_obj->callp(in_method, argptrs, argcount, ce);
	}
}

void AnimationMixer::make_animation_instance(const StringName &in_name_arg, const PlaybackInfo &in_playback_info) {
	const Ref<Animation> &animation = get_animation_or_null(in_name_arg);
	RETURN_IF(animation.is_null());

	AnimationInstance ai;
	ai.animation = animation;
	ai.playback_info = in_playback_info;

	animation_instances.push_back(std::move(ai));
}

void AnimationMixer::clear_animation_instances() {
	animation_instances.clear();
}

void AnimationMixer::advance(double in_time) {
	_process_animation(in_time);
}

void AnimationMixer::clear_caches() {
	_clear_caches();
}

/* Root motion. */

void AnimationMixer::set_root_motion_track(const EntityPath &in_track) {
	root_motion_track = in_track;
	notify_property_list_changed();
}

EntityPath AnimationMixer::get_root_motion_track() const {
	return root_motion_track;
}

void AnimationMixer::set_root_motion_local(bool in_enabled) {
	root_motion_local = in_enabled;
}

bool AnimationMixer::is_root_motion_local() const {
	return root_motion_local;
}

Vector3 AnimationMixer::get_root_motion_position() const {
	return root_motion_position;
}

Quaternion AnimationMixer::get_root_motion_rotation() const {
	return root_motion_rotation;
}

Vector3 AnimationMixer::get_root_motion_scale() const {
	return root_motion_scale;
}

Vector3 AnimationMixer::get_root_motion_position_accumulator() const {
	return root_motion_position_accumulator;
}

Quaternion AnimationMixer::get_root_motion_rotation_accumulator() const {
	return root_motion_rotation_accumulator;
}

Vector3 AnimationMixer::get_root_motion_scale_accumulator() const {
	return root_motion_scale_accumulator;
}

/* Reset on save. */

void AnimationMixer::set_reset_on_save_enabled(bool in_enabled) {
	reset_on_save = in_enabled;
}

bool AnimationMixer::is_reset_on_save_enabled() const {
	return reset_on_save;
}

bool AnimationMixer::can_apply_reset() const {
	return has_animation(SCENE_NAME(RESET));
}

// Loads each cache with what its target holds now.
void AnimationMixer::_build_backup_track_cache() {
	for (const KeyValue<Animation::TrackCacheID, TrackCache *> &entry : track_cache) {
		TrackCache *track = entry.value;
		track->total_weight = 1.0;
		switch (track->type) {
#ifndef SPATIAL_DISABLED
			case Animation::TYPE_POSITION_3D:
				_read_transform(*static_cast<TrackCacheTransform *>(track));
				break;
			case Animation::TYPE_BLEND_SHAPE: {
				TrackCacheBlendShape *blend_shape = static_cast<TrackCacheBlendShape *>(track);
				MeshInstance3D *mesh = ObjectRegistry::get_instance<MeshInstance3D>(blend_shape->object_id);
				if (mesh) {
					blend_shape->value = mesh->get_blend_shape_value(blend_shape->shape_index);
				}
			} break;
#endif // SPATIAL_DISABLED
			case Animation::TYPE_VALUE:
				_read_value(*static_cast<TrackCacheValue *>(track));
				break;
			case Animation::TYPE_AUDIO: {
				Entity *player = Object::cast_to<Entity>(ObjectRegistry::get_instance(track->object_id));
				if (player) {
					player->call(CACHED_NAME("set_stream"), Ref<AudioStream>());
				}
			} break;
			default:
				break; // The other types hold no value.
		}
	}
}

#ifndef SPATIAL_DISABLED
void AnimationMixer::_read_transform(TrackCacheTransform &io_cache) {
	if (io_cache.root_motion) {
		return;
	}
	if (!io_cache.skeleton_id.is_valid()) {
		_read_entity_transform(io_cache);
		return;
	}
	if (io_cache.bone_idx < 0) {
		return;
	}
	const Skeleton3D *skeleton = ObjectRegistry::get_instance<Skeleton3D>(io_cache.skeleton_id);
	if (!skeleton) {
		return;
	}
	if (io_cache.loc_used) {
		io_cache.loc = skeleton->get_bone_pose_position(io_cache.bone_idx);
	}
	if (io_cache.rot_used) {
		io_cache.rot = skeleton->get_bone_pose_rotation(io_cache.bone_idx);
	}
	if (io_cache.scale_used) {
		io_cache.scale = skeleton->get_bone_pose_scale(io_cache.bone_idx);
	}
}

void AnimationMixer::_read_entity_transform(TrackCacheTransform &io_cache) {
	const Entity3D *entity = ObjectRegistry::get_instance<Entity3D>(io_cache.object_id);
	if (!entity) {
		return;
	}
	if (io_cache.loc_used) {
		io_cache.loc = entity->get_position();
	}
	if (io_cache.rot_used) {
		io_cache.rot = entity->get_quaternion();
	}
	if (io_cache.scale_used) {
		io_cache.scale = entity->get_scale();
	}
}
#endif // SPATIAL_DISABLED

void AnimationMixer::_read_value(TrackCacheValue &io_cache) {
	const Object *target = ObjectRegistry::get_instance(io_cache.object_id);
	if (target) {
		io_cache.value = Animation::cast_to_blendwise(target->get_indexed(io_cache.subpath));
	}
	io_cache.use_continuous = true;
	io_cache.use_discrete = false;
	if (io_cache.init_value.is_array()) {
		io_cache.element_size = MAX(io_cache.element_size.operator int(), (io_cache.value.operator Array()).size());
	} else if (io_cache.init_value.is_string()) {
		io_cache.element_size = (real_t)(io_cache.value.operator Array()).size();
	}
}

Ref<AnimatedValuesBackup> AnimationMixer::make_backup() {
	Ref<AnimatedValuesBackup> backup;
	backup.instantiate();

	Ref<Animation> reset_anim = animation_set[SCENE_NAME(RESET)].animation;
	RETURN_VALUE_IF(reset_anim.is_null(), Ref<AnimatedValuesBackup>());

	_blend_init();
	PlaybackInfo pi;
	pi.time = 0;
	pi.delta = 0;
	pi.start = 0;
	pi.end = reset_anim->get_length();
	pi.seeked = true;
	pi.weight = 1.0;
	make_animation_instance(SCENE_NAME(RESET), pi);
	_build_backup_track_cache();

	backup->set_data(AHashMap<Animation::TrackCacheID, TrackCache *, HashHasher>(track_cache));
	clear_animation_instances();

	return backup;
}

void AnimationMixer::reset() {
	RETURN_IF(!can_apply_reset());

	Ref<Animation> reset_anim = animation_set[SCENE_NAME(RESET)].animation;
	RETURN_IF(reset_anim.is_null());

	Entity *root_node_object = get_entity_or_null(root_node);
	RETURN_IF_NULL(root_node_object);

	AnimationPlayer *aux_player = heap_new(AnimationPlayer);
	root_node_object->add_child(aux_player);
	Ref<AnimationLibrary> al;
	al.instantiate();
	al->add_animation(SCENE_NAME(RESET), reset_anim);
	aux_player->set_reset_on_save_enabled(false);
	aux_player->set_root_node(aux_player->get_path_to(root_node_object));
	aux_player->add_animation_library("", al);
	aux_player->set_assigned_animation(SCENE_NAME(RESET));
	aux_player->seek(0.0f, true);
	aux_player->queue_destroy();
}

void AnimationMixer::restore(const Ref<AnimatedValuesBackup> &in_backup) {
	RETURN_IF(in_backup.is_null());
	track_cache = in_backup->get_data();
	_blend_apply();
	track_cache = AHashMap<Animation::TrackCacheID, AnimationMixer::TrackCache *, HashHasher>();
	cache_valid = false;
}

#ifdef TOOLS_ENABLED
Ref<AnimatedValuesBackup> AnimationMixer::apply_reset(bool in_user_initiated) {
	if (!in_user_initiated && dummy) {
		return Ref<AnimatedValuesBackup>();
	}
	RETURN_VALUE_IF(!can_apply_reset(), Ref<AnimatedValuesBackup>());

	Ref<Animation> reset_anim = animation_set[SCENE_NAME(RESET)].animation;
	RETURN_VALUE_IF(reset_anim.is_null(), Ref<AnimatedValuesBackup>());

	Ref<AnimatedValuesBackup> backup_current = make_backup();
	if (in_user_initiated) {
		EditorUndoRedoManager *ur = EditorUndoRedoManager::get_singleton();
		ur->create_action(TTR("Animation Apply Reset"));
		ur->add_do_method(this, "_reset");
		ur->add_undo_method(this, "_restore", backup_current);
		ur->commit_action();
	} else {
		reset();
	}

	return backup_current;
}
#endif // TOOLS_ENABLED

/* Capture feature. */

// Adds a key holding the target's current value. Returns false for a track that captures nothing.
bool AnimationMixer::_try_capture_track(const Ref<Animation> &in_reference, int in_track) {
	if (!in_reference->track_is_enabled(in_track) || in_reference->track_get_type(in_track) != Animation::TYPE_VALUE || in_reference->value_track_get_update_mode(in_track) != Animation::UPDATE_CAPTURE) {
		return false;
	}
	// A track whose target could not be resolved has no cache entry.
	TrackCache **cache = track_cache.getptr(in_reference->track_get_unique_id(in_track));
	if (!cache) {
		return false;
	}
	const TrackCacheValue *value_cache = static_cast<TrackCacheValue *>(*cache);
	const Object *target = ObjectRegistry::get_instance(value_cache->object_id);
	if (!target) {
		return false;
	}
	const Ref<Animation> &captured = capture_cache.animation;
	const int added = captured->add_track(Animation::TYPE_VALUE);
	captured->track_set_path(added, in_reference->track_get_path(in_track));
	captured->track_insert_key(added, 0, target->get_indexed(value_cache->subpath));
	captured->value_track_set_update_mode(added, Animation::UPDATE_CONTINUOUS);
	captured->track_set_interpolation_type(added, Animation::INTERPOLATION_LINEAR);
	return true;
}

void AnimationMixer::capture(const StringName &in_name_arg, double in_duration, Tween::TransitionType in_trans_type, Tween::EaseType in_ease_type) {
	RETURN_IF(!active);
	const Ref<Animation> &reference_animation = get_animation_or_null(in_name_arg);
	RETURN_IF(reference_animation.is_null());
	RETURN_IF(in_duration <= 0);

	if (!cache_valid) {
		_update_caches(); // The capture needs the target object ids.
	}

	capture_cache.remain = 1.0;
	capture_cache.step = 1.0 / in_duration;
	capture_cache.trans_type = in_trans_type;
	capture_cache.ease_type = in_ease_type;
	if (capture_cache.animation.is_valid()) {
		animation_track_num_to_track_cache.erase(capture_cache.animation);
	}
	capture_cache.animation.instantiate();

	bool captured = false;
	for (int i = 0; i < reference_animation->get_track_count(); i++) {
		captured = _try_capture_track(reference_animation, i) || captured;
	}
	if (captured) {
		_create_track_num_to_track_cache_for_animation(capture_cache.animation);
	} else {
		capture_cache.clear();
	}
}

/* General functions. */

void AnimationMixer::_node_removed(Entity *in_node_arg) {
	_clear_caches();
}

void AnimationMixer::_notification(int in_what) {
	switch (in_what) {
		case NOTIFICATION_ENTER_STAGE: {
			if (!processing) {
				set_internal_step_enabled(false);
				set_internal_frame_enabled(false);
			}
			_clear_caches();
		} break;

		case NOTIFICATION_INTERNAL_FRAME: {
			if (active && callback_mode_process == ANIMATION_CALLBACK_MODE_PROCESS_IDLE) {
				_process_animation(get_frame_delta());
			}
		} break;

		case NOTIFICATION_INTERNAL_STEP: {
			if (active && callback_mode_process == ANIMATION_CALLBACK_MODE_PROCESS_PHYSICS) {
				_process_animation(get_step_delta());
			}
		} break;

		case NOTIFICATION_EXIT_STAGE: {
			_clear_caches();
		} break;
	}
}

#ifdef TOOLS_ENABLED
void AnimationMixer::get_argument_options(const StringName &in_function, int in_idx_arg, List<String> *out_options) const {
	const String pf = in_function;
	if (in_idx_arg == 0) {
		if (pf == "get_animation" || pf == "has_animation") {
			for (const StringName &name : get_sorted_animation_list()) {
				out_options->push_back(String(name).quote());
			}
		} else if (pf == "get_animation_library" || pf == "has_animation_library" || pf == "remove_animation_library" || pf == "rename_animation_library") {
			LocalVector<StringName> al;
			get_animation_library_list(&al);
			for (const StringName &name : al) {
				out_options->push_back(String(name).quote());
			}
		}
	}
	Entity::get_argument_options(in_function, in_idx_arg, out_options);
}
#endif

void AnimationMixer::register_members() {
	/* Data lists. */
	ClassRegistry::bind_method(D_METHOD("add_animation_library", "name", "library"), &AnimationMixer::add_animation_library);
	ClassRegistry::bind_method(D_METHOD("remove_animation_library", "name"), &AnimationMixer::remove_animation_library);
	ClassRegistry::bind_method(D_METHOD("rename_animation_library", "name", "newname"), &AnimationMixer::rename_animation_library);
	ClassRegistry::bind_method(D_METHOD("has_animation_library", "name"), &AnimationMixer::has_animation_library);
	ClassRegistry::bind_method(D_METHOD("get_animation_library", "name"), &AnimationMixer::get_animation_library);
	ClassRegistry::bind_method(D_METHOD("get_animation_library_list"), &AnimationMixer::_get_animation_library_list);

	ClassRegistry::bind_method(D_METHOD("has_animation", "name"), &AnimationMixer::has_animation);
	ClassRegistry::bind_method(D_METHOD("get_animation", "name"), &AnimationMixer::get_animation);
	ClassRegistry::bind_method(D_METHOD("get_animation_list"), &AnimationMixer::_get_animation_list);

	/* General settings for animation. */
	ClassRegistry::bind_method(D_METHOD("set_active", "active"), &AnimationMixer::set_active);
	ClassRegistry::bind_method(D_METHOD("is_active"), &AnimationMixer::is_active);

	ClassRegistry::bind_method(D_METHOD("set_deterministic", "deterministic"), &AnimationMixer::set_deterministic);
	ClassRegistry::bind_method(D_METHOD("is_deterministic"), &AnimationMixer::is_deterministic);

	ClassRegistry::bind_method(D_METHOD("set_root_node", "path"), &AnimationMixer::set_root_node);
	ClassRegistry::bind_method(D_METHOD("get_root_node"), &AnimationMixer::get_root_node);

	ClassRegistry::bind_method(D_METHOD("set_callback_mode_process", "mode"), &AnimationMixer::set_callback_mode_process);
	ClassRegistry::bind_method(D_METHOD("get_callback_mode_process"), &AnimationMixer::get_callback_mode_process);

	ClassRegistry::bind_method(D_METHOD("set_callback_mode_method", "mode"), &AnimationMixer::set_callback_mode_method);
	ClassRegistry::bind_method(D_METHOD("get_callback_mode_method"), &AnimationMixer::get_callback_mode_method);

	ClassRegistry::bind_method(D_METHOD("set_callback_mode_discrete", "mode"), &AnimationMixer::set_callback_mode_discrete);
	ClassRegistry::bind_method(D_METHOD("get_callback_mode_discrete"), &AnimationMixer::get_callback_mode_discrete);

	/* Audio. */
	ClassRegistry::bind_method(D_METHOD("set_audio_max_polyphony", "max_polyphony"), &AnimationMixer::set_audio_max_polyphony);
	ClassRegistry::bind_method(D_METHOD("get_audio_max_polyphony"), &AnimationMixer::get_audio_max_polyphony);

	/* Root motion accumulator for Skeleton3D. */
	ClassRegistry::bind_method(D_METHOD("set_root_motion_track", "path"), &AnimationMixer::set_root_motion_track);
	ClassRegistry::bind_method(D_METHOD("get_root_motion_track"), &AnimationMixer::get_root_motion_track);
	ClassRegistry::bind_method(D_METHOD("set_root_motion_local", "enabled"), &AnimationMixer::set_root_motion_local);
	ClassRegistry::bind_method(D_METHOD("is_root_motion_local"), &AnimationMixer::is_root_motion_local);

	ClassRegistry::bind_method(D_METHOD("get_root_motion_position"), &AnimationMixer::get_root_motion_position);
	ClassRegistry::bind_method(D_METHOD("get_root_motion_rotation"), &AnimationMixer::get_root_motion_rotation);
	ClassRegistry::bind_method(D_METHOD("get_root_motion_scale"), &AnimationMixer::get_root_motion_scale);
	ClassRegistry::bind_method(D_METHOD("get_root_motion_position_accumulator"), &AnimationMixer::get_root_motion_position_accumulator);
	ClassRegistry::bind_method(D_METHOD("get_root_motion_rotation_accumulator"), &AnimationMixer::get_root_motion_rotation_accumulator);
	ClassRegistry::bind_method(D_METHOD("get_root_motion_scale_accumulator"), &AnimationMixer::get_root_motion_scale_accumulator);

	/* Blending processor. */
	ClassRegistry::bind_method(D_METHOD("clear_caches"), &AnimationMixer::clear_caches);
	ClassRegistry::bind_method(D_METHOD("advance", "delta"), &AnimationMixer::advance);
	ORBLIT_VIRTUAL_BIND(_post_process_key_value, "animation", "track", "value", "object_id", "object_sub_idx");

	/* Capture feature. */
	ClassRegistry::bind_method(D_METHOD("capture", "name", "duration", "trans_type", "ease_type"), &AnimationMixer::capture, DEFVAL(Tween::TRANS_LINEAR), DEFVAL(Tween::EASE_IN));

	/* Reset on save. */
	ClassRegistry::bind_method(D_METHOD("set_reset_on_save_enabled", "enabled"), &AnimationMixer::set_reset_on_save_enabled);
	ClassRegistry::bind_method(D_METHOD("is_reset_on_save_enabled"), &AnimationMixer::is_reset_on_save_enabled);

	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "active"), "set_active", "is_active");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "deterministic"), "set_deterministic", "is_deterministic");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "reset_on_save", PROPERTY_HINT_NONE, ""), "set_reset_on_save_enabled", "is_reset_on_save_enabled");
	ADD_PROPERTY(PropertyInfo(Variant::ENTITY_PATH, "root_node"), "set_root_node", "get_root_node");

	ADD_GROUP("Root Motion", "root_motion_");
	ADD_PROPERTY(PropertyInfo(Variant::ENTITY_PATH, "root_motion_track"), "set_root_motion_track", "get_root_motion_track");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "root_motion_local"), "set_root_motion_local", "is_root_motion_local");

	ADD_GROUP("Audio", "audio_");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "audio_max_polyphony", PROPERTY_HINT_RANGE, "1,127,1"), "set_audio_max_polyphony", "get_audio_max_polyphony");

	ADD_GROUP("Callback Mode", "callback_mode_");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "callback_mode_process", PROPERTY_HINT_ENUM, "Physics,Idle,Manual"), "set_callback_mode_process", "get_callback_mode_process");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "callback_mode_method", PROPERTY_HINT_ENUM, "Deferred,Immediate"), "set_callback_mode_method", "get_callback_mode_method");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "callback_mode_discrete", PROPERTY_HINT_ENUM, "Dominant,Recessive,Force Continuous"), "set_callback_mode_discrete", "get_callback_mode_discrete");

	BIND_ENUM_VALUE(ANIMATION_CALLBACK_MODE_PROCESS_PHYSICS);
	BIND_ENUM_VALUE(ANIMATION_CALLBACK_MODE_PROCESS_IDLE);
	BIND_ENUM_VALUE(ANIMATION_CALLBACK_MODE_PROCESS_MANUAL);

	BIND_ENUM_VALUE(ANIMATION_CALLBACK_MODE_METHOD_DEFERRED);
	BIND_ENUM_VALUE(ANIMATION_CALLBACK_MODE_METHOD_IMMEDIATE);

	BIND_ENUM_VALUE(ANIMATION_CALLBACK_MODE_DISCRETE_DOMINANT);
	BIND_ENUM_VALUE(ANIMATION_CALLBACK_MODE_DISCRETE_RECESSIVE);
	BIND_ENUM_VALUE(ANIMATION_CALLBACK_MODE_DISCRETE_FORCE_CONTINUOUS);

	ADD_SIGNAL(MethodInfo("animation_list_changed"));
	ADD_SIGNAL(MethodInfo("animation_libraries_updated"));
	ADD_SIGNAL(MethodInfo("animation_finished", PropertyInfo(Variant::STRING_NAME, "anim_name")));
	ADD_SIGNAL(MethodInfo("animation_started", PropertyInfo(Variant::STRING_NAME, "anim_name")));
	ADD_SIGNAL(MethodInfo("caches_cleared"));
	ADD_SIGNAL(MethodInfo("mixer_applied"));
	ADD_SIGNAL(MethodInfo("mixer_updated")); // For updating dummy player.

	ClassRegistry::bind_method(D_METHOD("_reset"), &AnimationMixer::reset);
	ClassRegistry::bind_method(D_METHOD("_restore", "backup"), &AnimationMixer::restore);

	// Lookups by resource, which players and trees both need.
	ClassRegistry::bind_method(D_METHOD("find_animation", "animation"), &AnimationMixer::find_animation);
	ClassRegistry::bind_method(D_METHOD("find_animation_library", "animation"), &AnimationMixer::find_animation_library);
}

AnimationMixer::AnimationMixer() {
	root_node = EntityPath("..");
}

AnimationMixer::~AnimationMixer() {
}

void AnimatedValuesBackup::set_data(const AHashMap<Animation::TrackCacheID, AnimationMixer::TrackCache *, HashHasher> &in_data_arg) {
	clear_data();

	for (const KeyValue<Animation::TrackCacheID, AnimationMixer::TrackCache *> &E : in_data_arg) {
		AnimationMixer::TrackCache *track = get_cache_copy(E.value);
		if (!track) {
			continue; // Some types of tracks do not get a copy and must be ignored.
		}

		data.insert(E.key, track);
	}
}

AHashMap<Animation::TrackCacheID, AnimationMixer::TrackCache *, HashHasher> AnimatedValuesBackup::get_data() const {
	AHashMap<Animation::TrackCacheID, AnimationMixer::TrackCache *, HashHasher> ret;
	for (const KeyValue<Animation::TrackCacheID, AnimationMixer::TrackCache *> &E : data) {
		AnimationMixer::TrackCache *track = get_cache_copy(E.value);
		CONTINUE_IF(!track); // Backup shouldn't contain tracks that cannot be copied, this is a mistake.

		ret.insert(E.key, track);
	}
	return ret;
}

void AnimatedValuesBackup::clear_data() {
	for (KeyValue<Animation::TrackCacheID, AnimationMixer::TrackCache *> &K : data) {
		heap_delete(K.value);
	}
	data.clear();
}

AnimationMixer::TrackCache *AnimatedValuesBackup::get_cache_copy(AnimationMixer::TrackCache *in_cache) const {
	switch (in_cache->type) {
		case Animation::TYPE_BEZIER:
		case Animation::TYPE_VALUE: {
			AnimationMixer::TrackCacheValue *src = static_cast<AnimationMixer::TrackCacheValue *>(in_cache);
			AnimationMixer::TrackCacheValue *tc = heap_new(AnimationMixer::TrackCacheValue(*src));
			return tc;
		}

		case Animation::TYPE_POSITION_3D:
		case Animation::TYPE_ROTATION_3D:
		case Animation::TYPE_SCALE_3D: {
			AnimationMixer::TrackCacheTransform *src = static_cast<AnimationMixer::TrackCacheTransform *>(in_cache);
			AnimationMixer::TrackCacheTransform *tc = heap_new(AnimationMixer::TrackCacheTransform(*src));
			return tc;
		}

		case Animation::TYPE_BLEND_SHAPE: {
			AnimationMixer::TrackCacheBlendShape *src = static_cast<AnimationMixer::TrackCacheBlendShape *>(in_cache);
			AnimationMixer::TrackCacheBlendShape *tc = heap_new(AnimationMixer::TrackCacheBlendShape(*src));
			return tc;
		}

		case Animation::TYPE_AUDIO: {
			AnimationMixer::TrackCacheAudio *src = static_cast<AnimationMixer::TrackCacheAudio *>(in_cache);
			AnimationMixer::TrackCacheAudio *tc = heap_new(AnimationMixer::TrackCacheAudio(*src));
			return tc;
		}

		case Animation::TYPE_METHOD:
		case Animation::TYPE_ANIMATION: {
			// Nothing to do here.
		} break;
	}
	return nullptr;
}
