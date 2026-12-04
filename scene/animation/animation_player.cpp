/**************************************************************************/
/*  animation_player.cpp                                                  */

#include "animation_player.h"

#include "core/config/engine.h"
#include "core/object/callable_mp.h"
#include "core/object/class_registry.h"
#include "core/os/os.h"
#include "scene/stage/stage.h"

bool AnimationPlayer::_set(const StringName &in_name_arg, const Variant &in_value) {
	String name = in_name_arg;
	if (name.begins_with("playback/play")) { // For backward compatibility.
		set_current_animation(in_value);
	} else if (name.begins_with("next/")) {
		String which = name.get_slicec('/', 1);
		animation_set_next(which, in_value);
	} else if (in_name_arg == SCENE_NAME(blend_times)) {
		Array array = in_value;
		int len = array.size();
		RETURN_VALUE_IF(len % 3, false);

		for (int i = 0; i < len / 3; i++) {
			StringName from = array[i * 3 + 0];
			StringName to = array[i * 3 + 1];
			float time = array[i * 3 + 2];
			set_blend_time(from, to, time);
		}
	} else {
		return false;
	}
	return true;
}

bool AnimationPlayer::_get(const StringName &in_name_arg, Variant &out_ret) const {
	String name = in_name_arg;

	if (name == "playback/play") { // For backward compatibility.

		out_ret = get_current_animation();

	} else if (name.begins_with("next/")) {
		String which = name.get_slicec('/', 1);
		out_ret = animation_get_next(which);

	} else if (in_name_arg == SCENE_NAME(blend_times)) {
		Vector<BlendKey> keys;
		for (const KeyValue<BlendKey, double> &E : blend_times) {
			keys.ordered_insert(E.key);
		}

		Array array;
		for (int i = 0; i < keys.size(); i++) {
			array.push_back(keys[i].from);
			array.push_back(keys[i].to);
			array.push_back(blend_times.get(keys[i]));
		}

		out_ret = array;
	} else {
		return false;
	}

	return true;
}

void AnimationPlayer::_validate_property(PropertyInfo &in_property) const {
	if (Engine::get_singleton()->is_editor_hint() && in_property.name == "current_animation") {
		List<String> names;

		for (const KeyValue<StringName, AnimationData> &E : animation_set) {
			names.push_back(E.key);
		}
		names.push_front("[stop]");
		String hint;
		for (List<String>::Element *E = names.front(); E; E = E->next()) {
			if (E != names.front()) {
				hint += ",";
			}
			hint += E->get();
		}

		in_property.hint_string = hint;
	} else if (!auto_capture && in_property.name.begins_with("playback_auto_capture_")) {
		in_property.usage = PROPERTY_USAGE_NONE;
	}
}

void AnimationPlayer::_get_property_list(List<PropertyInfo> *in_list_arg) const {
	List<PropertyInfo> anim_names;

	for (const KeyValue<StringName, AnimationData> &E : animation_set) {
		AHashMap<StringName, StringName>::ConstIterator F = animation_next_set.find(E.key);
		if (F && F->value != StringName()) {
			anim_names.push_back(PropertyInfo(Variant::STRING, "next/" + String(E.key), PROPERTY_HINT_NONE, "", PROPERTY_USAGE_NO_EDITOR | PROPERTY_USAGE_INTERNAL));
		}
	}

	for (const PropertyInfo &E : anim_names) {
		in_list_arg->push_back(E);
	}

	in_list_arg->push_back(PropertyInfo(Variant::ARRAY, "blend_times", PROPERTY_HINT_NONE, "", PROPERTY_USAGE_NO_EDITOR | PROPERTY_USAGE_INTERNAL));
}

void AnimationPlayer::_notification(int in_what) {
	switch (in_what) {
		case NOTIFICATION_START: {
			if (!Engine::get_singleton()->is_editor_hint() && animation_set.has(autoplay)) {
				set_active(active);
				play(autoplay);
				_check_immediately_after_start();
			}
		} break;
	}
}

void AnimationPlayer::_process_playback_data(PlaybackData &cd, double in_delta_arg, float in_blend, bool in_seeked, bool in_internal_seeked, bool in_started, bool in_is_current) {
	double speed = speed_scale * cd.speed_scale;
	bool backwards = std::signbit(speed); // Negative zero means playing backwards too.
	double delta = in_started ? 0 : in_delta_arg * speed;
	double next_pos = cd.pos + delta;

	double start = cd.get_start_time();
	double end = cd.get_end_time();
	AnimationData *in_from = &animation_set[cd.animation_name];

	Animation::LoopedFlag looped_flag = Animation::LOOPED_FLAG_NONE;

	switch (in_from->animation->get_loop_mode()) {
		case Animation::LOOP_NONE: {
			if (Animation::is_less_approx(next_pos, start)) {
				next_pos = start;
			} else if (Animation::is_greater_approx(next_pos, end)) {
				next_pos = end;
			}
			delta = next_pos - cd.pos; // Fix delta (after determination of backwards because negative zero is lost here).
		} break;

		case Animation::LOOP_LINEAR: {
			if (Animation::is_less_approx(next_pos, start) && Animation::is_greater_or_equal_approx(cd.pos, start)) {
				looped_flag = Animation::LOOPED_FLAG_START;
			}
			if (Animation::is_greater_approx(next_pos, end) && Animation::is_less_or_equal_approx(cd.pos, end)) {
				looped_flag = Animation::LOOPED_FLAG_END;
			}
			next_pos = Math::fposmod(next_pos - start, end - start) + start;
		} break;

		case Animation::LOOP_PINGPONG: {
			if (Animation::is_less_approx(next_pos, start) && Animation::is_greater_or_equal_approx(cd.pos, start)) {
				cd.speed_scale *= -1.0;
				looped_flag = Animation::LOOPED_FLAG_START;
			}
			if (Animation::is_greater_approx(next_pos, end) && Animation::is_less_or_equal_approx(cd.pos, end)) {
				cd.speed_scale *= -1.0;
				looped_flag = Animation::LOOPED_FLAG_END;
			}
			next_pos = Math::pingpong(next_pos - start, end - start) + start;
		} break;

		default:
			break;
	}

	double prev_pos = cd.pos; // The animation may be changed during process, so it is safer that the state is changed before process.

	// End detection.
	if (in_is_current) {
		if (in_from->animation->get_loop_mode() == Animation::LOOP_NONE) {
			if (!backwards && Animation::is_less_or_equal_approx(prev_pos, end) && Math::is_equal_approx(next_pos, end)) {
				// Playback finished.
				next_pos = end; // Snap to the edge.
				end_reached = true;
				end_notify = Animation::is_less_approx(prev_pos, end); // Notify only if not already at the end.
				in_blend = 1.0;
			}
			if (backwards && Animation::is_greater_or_equal_approx(prev_pos, start) && Math::is_equal_approx(next_pos, start)) {
				// Playback finished.
				next_pos = start; // Snap to the edge.
				end_reached = true;
				end_notify = Animation::is_greater_approx(prev_pos, start); // Notify only if not already at the beginning.
				in_blend = 1.0;
			}
		}
	}

	cd.pos = next_pos;

	PlaybackInfo pi;
	if (in_started) {
		pi.time = prev_pos;
		pi.delta = 0;
		pi.start = start;
		pi.end = end;
		pi.seeked = true;
	} else {
		pi.time = next_pos;
		pi.delta = delta;
		pi.start = start;
		pi.end = end;
		pi.seeked = in_seeked;
	}
	if (Math::is_zero_approx(pi.delta) && backwards) {
		pi.delta = -0.0; // Sign is needed to handle converted Continuous track from Discrete track correctly.
	}
	// Immediately after playback, discrete keys should be retrieved with EXACT mode since behind keys must be ignored at that time.
	pi.is_external_seeking = !in_internal_seeked && !in_started;
	pi.looped_flag = looped_flag;
	pi.weight = in_blend;
	make_animation_instance(cd.animation_name, pi);
}

float AnimationPlayer::get_current_blend_amount() {
	Playback &c = playback;
	float blend = 1.0;
	for (const Blend &b : c.blend) {
		blend = blend - b.blend_left;
	}
	return MAX(0, blend);
}

void AnimationPlayer::_blend_playback_data(double in_delta_arg, bool in_started) {
	Playback &c = playback;

	bool seeked = c.seeked; // The animation may be changed during process, so it is safer that the state is changed before process.
	bool internal_seeked = c.internal_seeked;

	if (!Math::is_zero_approx(in_delta_arg)) {
		c.seeked = false;
		c.internal_seeked = false;
	}

	// Second, process current animation to check if the animation end reached.
	_process_playback_data(c.current, in_delta_arg, get_current_blend_amount(), seeked, internal_seeked, in_started, true);

	// Finally, if not end the animation, do blending.
	if (end_reached) {
		playback.blend.clear();
		if (end_notify) {
			finished_anim = playback.assigned;
		}
		return;
	}
	LocalVector<int> to_erase;
	for (uint32_t i = 0; i < c.blend.size(); i++) {
		Blend &b = c.blend[i];
		b.blend_left = MAX(0, b.blend_left - Math::abs(speed_scale * in_delta_arg) / b.blend_time);
		if (Animation::is_less_or_equal_approx(b.blend_left, 0)) {
			to_erase.push_back(i);
			b.blend_left = CMP_EPSILON; // May want to play last frame.
		}
		// Note: There may be issues if an animation event triggers an animation change while this blend is active,
		// so it is best to use "deferred" calls instead of "immediate" for animation events that can trigger new animations.
		_process_playback_data(b.data, in_delta_arg, b.blend_left, false, false, false);
	}
	for (int i = (int)to_erase.size() - 1; i >= 0; i--) {
		c.blend.remove_at(to_erase[i]);
	}
}

bool AnimationPlayer::_blend_pre_process(double in_delta_arg, int in_track_count, const AHashMap<EntityPath, int> &in_track_map) {
	if (!playback.current.is_enabled) {
		_set_process(false);
		return false;
	}

	if (!animation_set.has(playback.current.animation_name)) {
		// Removing its library takes the current animation away without a signal for it.
		_stop_internal(true, true);
		return false;
	}

	AnimationData *in_from = &animation_set[playback.current.animation_name];
	tmp_from = in_from->animation->get_instance_id();
	end_reached = false;
	end_notify = false;

	finished_anim = StringName();

	bool started = playback.started; // The animation may be changed during process, so it is safer that the state is changed before process.
	if (playback.started) {
		playback.started = false;
	}

	String prev_animation_name = playback.current.animation_name;
	_blend_playback_data(in_delta_arg, started);

	if (prev_animation_name != playback.current.animation_name) {
		return false; // Animation has been changed in the process (may be caused by method track), abort process.
	}

	return true;
}

void AnimationPlayer::_blend_capture(double in_delta_arg) {
	blend_capture(in_delta_arg * Math::abs(speed_scale));
}

void AnimationPlayer::_blend_post_process() {
	if (end_reached) {
		// If the method track changes current animation, the animation is not finished.
		if (tmp_from == animation_set[playback.current.animation_name].animation->get_instance_id()) {
			if (!playback_queue.is_empty()) {
				if (!finished_anim.is_empty()) {
					emit_signal(SCENE_NAME(animation_finished), finished_anim);
					// Abort if playback_queue is cleared by animation_finished signal.
					if (playback_queue.is_empty()) {
						end_reached = false;
						end_notify = false;
						tmp_from = ObjectID();
						return;
					}
				}
				const StringName old = playback.assigned;
				play(playback_queue.front()->get());
				const StringName &new_name = playback.assigned;
				playback_queue.pop_front();
				if (end_notify) {
					emit_signal(SCENE_NAME(animation_changed), old, new_name);
				}
			} else {
				_clear_caches(clear_cache_on_stop);
				playing = false;
				_set_process(false);
				if (end_notify) {
					if (!finished_anim.is_empty()) {
						emit_signal(SCENE_NAME(animation_finished), finished_anim);
					}
					emit_signal(CACHED_NAME("current_animation_changed"), "");
					if (movie_quit_on_finish && OS::get_singleton()->has_feature("movie")) {
						print_line(vformat("Movie Maker mode is enabled. Quitting on animation finish as requested by: %s", get_path()));
						get_stage()->quit();
					}
				}
			}
		}
		end_reached = false;
		end_notify = false;
	}
	tmp_from = ObjectID();
}

void AnimationPlayer::queue(const StringName &in_name_arg) {
	if (!is_playing()) {
		play(in_name_arg);
	} else {
		playback_queue.push_back(in_name_arg);
	}
}

TypedArray<StringName> AnimationPlayer::get_queue() {
	TypedArray<StringName> ret;
	for (const StringName &E : playback_queue) {
		ret.push_back(E);
	}

	return ret;
}

void AnimationPlayer::clear_queue() {
	playback_queue.clear();
}

void AnimationPlayer::play_backwards(const StringName &in_name_arg, double in_custom_blend) {
	play(in_name_arg, in_custom_blend, -1, true);
}

void AnimationPlayer::play_section_with_markers_backwards(const StringName &in_name_arg, const StringName &in_start_marker, const StringName &in_end_marker, double in_custom_blend) {
	play_section_with_markers(in_name_arg, in_start_marker, in_end_marker, in_custom_blend, -1, true);
}

void AnimationPlayer::play_section_backwards(const StringName &in_name_arg, double in_start_time, double in_end_time, double in_custom_blend) {
	play_section(in_name_arg, in_start_time, in_end_time, in_custom_blend, -1, true);
}

void AnimationPlayer::play(const StringName &in_name_arg, double in_custom_blend, float in_custom_scale, bool in_from_end) {
	if (auto_capture) {
		play_with_capture(in_name_arg, auto_capture_duration, in_custom_blend, in_custom_scale, in_from_end, auto_capture_transition_type, auto_capture_ease_type);
	} else {
		_play(in_name_arg, in_custom_blend, in_custom_scale, in_from_end);
	}
}

void AnimationPlayer::_play(const StringName &in_name_arg, double in_custom_blend, float in_custom_scale, bool in_from_end) {
	play_section_with_markers(in_name_arg, StringName(), StringName(), in_custom_blend, in_custom_scale, in_from_end);
}

void AnimationPlayer::play_section_with_markers(const StringName &in_name_arg, const StringName &in_start_marker, const StringName &in_end_marker, double in_custom_blend, float in_custom_scale, bool in_from_end) {
	StringName name = in_name_arg;

	if (name == StringName()) {
		name = playback.assigned;
	}

	AnimationData *ad = animation_set.getptr(name);
	RETURN_IF_NULL_MSG(ad, vformat("Animation not found: %s.", name));

	const Ref<Animation> &animation = ad->animation;

	RETURN_IF_MSG(in_start_marker == in_end_marker && in_start_marker, vformat("Start marker and end marker cannot be the same marker: %s.", in_start_marker));
	RETURN_IF_MSG(in_start_marker && !animation->has_marker(in_start_marker), vformat("Marker %s not found in animation: %s.", in_start_marker, name));
	RETURN_IF_MSG(in_end_marker && !animation->has_marker(in_end_marker), vformat("Marker %s not found in animation: %s.", in_end_marker, name));

	double start_time = in_start_marker ? animation->get_marker_time(in_start_marker) : -1;
	double end_time = in_end_marker ? animation->get_marker_time(in_end_marker) : -1;

	RETURN_IF_MSG(in_start_marker && in_end_marker && Animation::is_greater_approx(start_time, end_time), vformat("End marker %s is placed earlier than start marker %s in animation: %s.", in_end_marker, in_start_marker, name));

	if (in_start_marker && Animation::is_less_approx(start_time, 0)) {
		PRINT_EDITOR_WARNING(vformat("Negative time start marker: %s is invalid in the section, so the start of the animation: %s is used instead.", in_start_marker, playback.current.animation_name));
	}
	if (in_end_marker && Animation::is_less_approx(end_time, 0)) {
		PRINT_EDITOR_WARNING(vformat("Negative time end marker: %s is invalid in the section, so the end of the animation: %s is used instead.", in_end_marker, playback.current.animation_name));
	}

	play_section(name, start_time, end_time, in_custom_blend, in_custom_scale, in_from_end);
}

void AnimationPlayer::play_section(const StringName &in_name_arg, double in_start_time, double in_end_time, double in_custom_blend, float in_custom_scale, bool in_from_end) {
	StringName name = in_name_arg;

	if (name == StringName()) {
		name = playback.assigned;
	}

	RETURN_IF_MSG(!animation_set.has(name), vformat("Animation not found: %s.", name));
	RETURN_IF_MSG(in_start_time >= 0 && in_end_time >= 0 && Math::is_equal_approx(in_start_time, in_end_time), "Start time and end time must not equal to each other.");
	RETURN_IF_MSG(in_start_time >= 0 && in_end_time >= 0 && Animation::is_greater_approx(in_start_time, in_end_time), vformat("Start time %f is greater than end time %f.", in_start_time, in_end_time));

	Playback &c = playback;

	if (c.current.is_enabled) {
		double blend_time = 0.0;
		// Find if it can blend.
		BlendKey bk;
		bk.from = c.current.animation_name;
		bk.to = name;

		if (Animation::is_greater_or_equal_approx(in_custom_blend, 0)) {
			blend_time = in_custom_blend;
		} else if (blend_times.has(bk)) {
			blend_time = blend_times[bk];
		} else {
			bk.from = CACHED_NAME("*");
			if (blend_times.has(bk)) {
				blend_time = blend_times[bk];
			} else {
				bk.from = c.current.animation_name;
				bk.to = CACHED_NAME("*");

				if (blend_times.has(bk)) {
					blend_time = blend_times[bk];
				}
			}
		}

		if (Animation::is_less_approx(in_custom_blend, 0) && Math::is_zero_approx(blend_time) && default_blend_time) {
			blend_time = default_blend_time;
		}
		if (Animation::is_greater_approx(blend_time, 0)) {
			Blend b;
			b.data = c.current;
			b.blend_left = get_current_blend_amount();
			b.blend_time = blend_time;
			c.blend.push_back(b);
		} else {
			c.blend.clear();
		}
	}

	if (get_current_animation() != in_name_arg) {
		_clear_playing_caches();
	}

	c.current.is_enabled = true;
	c.current.animation_name = name;
	c.current.animation_length = animation_set[name].animation->get_length();
	c.current.speed_scale = in_custom_scale;
	c.current.start_time = in_start_time;
	c.current.end_time = in_end_time;

	double start = playback.current.get_start_time();
	double end = playback.current.get_end_time();

	if (!end_reached) {
		playback_queue.clear();
	}

	if (c.assigned != name) { // Reset.
		c.current.pos = in_from_end ? end : start;
		c.assigned = name;
		emit_signal(CACHED_NAME("current_animation_changed"), c.assigned);
	} else {
		if (in_from_end && Animation::is_less_or_equal_approx(c.current.pos, start)) {
			// Animation reset but played backwards, set position to the end.
			seek_internal(end, true, true, true);
		} else if (!in_from_end && Animation::is_greater_or_equal_approx(c.current.pos, end)) {
			// Animation resumed but already ended, set position to the beginning.
			seek_internal(start, true, true, true);
		} else if (playing) {
			return;
		}
	}

	c.seeked = false;
	c.started = true;

	_set_process(true); // Always process when starting an animation.
	playing = true;

	emit_signal(SCENE_NAME(animation_started), c.assigned);

	if (is_inside_stage() && Engine::get_singleton()->is_editor_hint()) {
		return; // No next in this case.
	}

	StringName next = animation_get_next(in_name_arg);
	if (next != StringName() && animation_set.has(next)) {
		queue(next);
	}
}

void AnimationPlayer::_capture(const StringName &in_name_arg, bool in_from_end, double in_duration, Tween::TransitionType in_trans_type, Tween::EaseType in_ease_type) {
	StringName name = in_name_arg;
	if (name == StringName()) {
		name = playback.assigned;
	}

	Ref<Animation> anim = get_animation(name);
	if (anim.is_null() || !anim->is_capture_included()) {
		return;
	}
	if (std::signbit(in_duration)) {
		double max_dur = 0;
		double current_pos = playback.current.pos;
		if (playback.assigned != name) {
			current_pos = in_from_end ? anim->get_length() : 0;
		}
		for (int i = 0; i < anim->get_track_count(); i++) {
			if (anim->track_get_type(i) != Animation::TYPE_VALUE) {
				continue;
			}
			if (anim->value_track_get_update_mode(i) != Animation::UPDATE_CAPTURE) {
				continue;
			}
			if (anim->track_get_key_count(i) == 0) {
				continue;
			}
			max_dur = MAX(max_dur, in_from_end ? current_pos - anim->track_get_key_time(i, anim->track_get_key_count(i) - 1) : anim->track_get_key_time(i, 0) - current_pos);
		}
		in_duration = max_dur;
	}
	if (Math::is_zero_approx(in_duration)) {
		return;
	}
	capture(name, in_duration, in_trans_type, in_ease_type);
}

void AnimationPlayer::play_with_capture(const StringName &in_name_arg, double in_duration, double in_custom_blend, float in_custom_scale, bool in_from_end, Tween::TransitionType in_trans_type, Tween::EaseType in_ease_type) {
	_capture(in_name_arg, in_from_end, in_duration, in_trans_type, in_ease_type);
	_play(in_name_arg, in_custom_blend, in_custom_scale, in_from_end);
}

bool AnimationPlayer::is_playing() const {
	return playing;
}

void AnimationPlayer::set_current_animation(const StringName &in_animation) {
	if (in_animation == CACHED_NAME("[stop]") || in_animation.is_empty()) {
		// It should be call deferred and handled only when is_playing() == true to prevent infinite loops caused by seeking within stop().
		// Especially when the key current_animation = "[stop]" is placed at the beginning of an animation,
		// this line is called when the animation changes, so is_playing() == true must be checked.
		if (is_playing()) {
			member_callable(this, &AnimationPlayer::stop).call_deferred(false);
		}
	} else if (!is_playing()) {
		play(in_animation);
	} else if (playback.assigned != in_animation) {
		float speed = playback.current.speed_scale;
		play(in_animation, -1.0, speed, std::signbit(speed));
	} else {
		// Same animation, do not replay from start.
	}
}

StringName AnimationPlayer::get_current_animation() const {
	return (is_playing() ? playback.assigned : StringName());
}

void AnimationPlayer::set_assigned_animation(const StringName &in_animation) {
	if (is_playing()) {
		float speed = playback.current.speed_scale;
		play(in_animation, -1.0, speed, std::signbit(speed));
	} else {
		RETURN_IF_MSG(!animation_set.has(in_animation), vformat("Animation not found: %s.", in_animation.string()));
		playback.current.pos = 0;
		playback.current.is_enabled = true;
		playback.current.animation_name = in_animation;
		playback.current.animation_length = animation_set[in_animation].animation->get_length();
		playback.current.start_time = -1;
		playback.current.end_time = -1;
		playback.assigned = in_animation;
		emit_signal(CACHED_NAME("current_animation_changed"), playback.assigned);
	}
}

StringName AnimationPlayer::get_assigned_animation() const {
	return playback.assigned;
}

void AnimationPlayer::pause() {
	_stop_internal(false, false);
}

void AnimationPlayer::stop(bool in_keep_state) {
	_stop_internal(true, in_keep_state);
}

void AnimationPlayer::set_speed_scale(float in_speed) {
	speed_scale = in_speed;
}

float AnimationPlayer::get_speed_scale() const {
	return speed_scale;
}

float AnimationPlayer::get_playing_speed() const {
	if (!playing) {
		return 0;
	}
	return speed_scale * playback.current.speed_scale;
}

void AnimationPlayer::seek_internal(double in_time, bool in_update, bool in_update_only, bool in_is_internal_seek) {
	if (!active) {
		return;
	}

	bool is_backward = Animation::is_less_approx(in_time, playback.current.pos);

	_check_immediately_after_start();

	playback.current.pos = in_time;
	if (!playback.current.is_enabled) {
		if (!playback.assigned.is_empty()) {
			AnimationData *ad = animation_set.getptr(playback.assigned);
			RETURN_IF_NULL_MSG(ad, vformat("Animation not found: %s.", playback.assigned));
			playback.current.is_enabled = true;
			playback.current.animation_name = playback.assigned;
			playback.current.animation_length = ad->animation->get_length();
		}
		if (!playback.current.is_enabled) {
			return; // There is no animation.
		}
	}

	double start = playback.current.get_start_time();
	double end = playback.current.get_end_time();

	// Clamp the seek position.
	in_time = CLAMP(in_time, start, end);

	playback.seeked = true;
	playback.internal_seeked = in_is_internal_seek;

	if (in_update) {
		_process_animation(is_backward ? -0.0 : 0.0, in_update_only);
		playback.seeked = false; // If animation was proceeded here, no more seek in internal process.
	}
}

void AnimationPlayer::seek(double in_time, bool in_update, bool in_update_only) {
	seek_internal(in_time, in_update, in_update_only);
}

void AnimationPlayer::advance(double in_time) {
	_check_immediately_after_start();
	AnimationMixer::advance(in_time);
}

void AnimationPlayer::_check_immediately_after_start() {
	if (playback.started) {
		_process_animation(0); // Force process current key for Discrete/Method/Audio/AnimationPlayback. Then, started flag is cleared.
	}
}

bool AnimationPlayer::is_valid() const {
	return playback.current.is_enabled;
}

double AnimationPlayer::get_current_animation_position() const {
	RETURN_VALUE_IF_MSG(!playback.current.is_enabled, 0, "AnimationPlayer has no current animation.");
	return playback.current.pos;
}

double AnimationPlayer::get_current_animation_length() const {
	RETURN_VALUE_IF_MSG(!playback.current.is_enabled, 0, "AnimationPlayer has no current animation.");
	return playback.current.animation_length;
}

void AnimationPlayer::set_section_with_markers(const StringName &in_start_marker, const StringName &in_end_marker) {
	RETURN_IF_MSG(!playback.current.is_enabled, "AnimationPlayer has no current animation.");
	RETURN_IF_MSG(in_start_marker == in_end_marker && in_start_marker, vformat("Start marker and end marker cannot be the same marker: %s.", in_start_marker));
	RETURN_IF_MSG(in_start_marker && !animation_set[playback.current.animation_name].animation->has_marker(in_start_marker), vformat("Marker %s not found in animation: %s.", in_start_marker, playback.current.animation_name));
	RETURN_IF_MSG(in_end_marker && !animation_set[playback.current.animation_name].animation->has_marker(in_end_marker), vformat("Marker %s not found in animation: %s.", in_end_marker, playback.current.animation_name));
	double start_time = in_start_marker ? animation_set[playback.current.animation_name].animation->get_marker_time(in_start_marker) : -1;
	double end_time = in_end_marker ? animation_set[playback.current.animation_name].animation->get_marker_time(in_end_marker) : -1;
	if (in_start_marker && Animation::is_less_approx(start_time, 0)) {
		PRINT_EDITOR_WARNING_ONCE(vformat("Marker %s time must be positive in animation: %s.", in_start_marker, playback.current.animation_name));
	}
	if (in_end_marker && Animation::is_less_approx(end_time, 0)) {
		PRINT_EDITOR_WARNING_ONCE(vformat("Marker %s time must be positive in animation: %s.", in_end_marker, playback.current.animation_name));
	}
	set_section(start_time, end_time);
}

void AnimationPlayer::set_section(double in_start_time, double in_end_time) {
	RETURN_IF_MSG(!playback.current.is_enabled, "AnimationPlayer has no current animation.");
	RETURN_IF_MSG(Animation::is_greater_or_equal_approx(in_start_time, 0) && Animation::is_greater_or_equal_approx(in_end_time, 0) && Animation::is_greater_or_equal_approx(in_start_time, in_end_time), vformat("Start time %f is greater than end time %f.", in_start_time, in_end_time));
	playback.current.start_time = in_start_time;
	playback.current.end_time = in_end_time;
	playback.current.pos = CLAMP(playback.current.pos, playback.current.get_start_time(), playback.current.get_end_time());
}

void AnimationPlayer::reset_section() {
	playback.current.start_time = -1;
	playback.current.end_time = -1;
}

double AnimationPlayer::get_section_start_time() const {
	RETURN_VALUE_IF_MSG(!playback.current.is_enabled, playback.current.start_time, "AnimationPlayer has no current animation.");
	return playback.current.get_start_time();
}

double AnimationPlayer::get_section_end_time() const {
	RETURN_VALUE_IF_MSG(!playback.current.is_enabled, playback.current.end_time, "AnimationPlayer has no current animation.");
	return playback.current.get_end_time();
}

bool AnimationPlayer::has_section() const {
	return Animation::is_greater_or_equal_approx(playback.current.start_time, 0) || Animation::is_greater_or_equal_approx(playback.current.end_time, 0);
}

void AnimationPlayer::set_autoplay(const StringName &in_name_arg) {
	if (is_inside_stage() && !Engine::get_singleton()->is_editor_hint()) {
		PRINT_WARNING("Setting autoplay after the node has been added to the scene has no effect.");
	}

	autoplay = in_name_arg;
}

StringName AnimationPlayer::get_autoplay() const {
	return autoplay;
}

void AnimationPlayer::set_movie_quit_on_finish_enabled(bool in_enabled) {
	movie_quit_on_finish = in_enabled;
}

bool AnimationPlayer::is_movie_quit_on_finish_enabled() const {
	return movie_quit_on_finish;
}

void AnimationPlayer::set_clear_cache_on_stop_enabled(bool in_enabled) {
	clear_cache_on_stop = in_enabled;
}

bool AnimationPlayer::is_clear_cache_on_stop_enabled() const {
	return clear_cache_on_stop;
}

void AnimationPlayer::_animation_changed(const StringName &in_name_arg) {
	AnimationMixer::_animation_changed(in_name_arg);
	// The name from the library has no library prefix, so it cannot be matched with the current name. Read the current animation again.
	if (playback.current.is_enabled && animation_set.has(playback.current.animation_name)) {
		playback.current.animation_length = animation_set[playback.current.animation_name].animation->get_length();
	}
}

void AnimationPlayer::_stop_internal(bool in_reset, bool in_keep_state) {
	_clear_caches(clear_cache_on_stop);
	Playback &c = playback;
	double start = c.current.is_enabled ? playback.current.get_start_time() : 0;
	if (in_reset) {
		c.blend.clear();
		if (in_keep_state) {
			c.current.pos = start;
		} else {
			seek_internal(start, true, true, true);
		}
		c.current.is_enabled = false;
		c.current.animation_name = String();
		c.current.speed_scale = 1;
		emit_signal(CACHED_NAME("current_animation_changed"), "");
	}
	_set_process(false);
	playback_queue.clear();
	playing = false;
}

void AnimationPlayer::animation_set_next(const StringName &in_animation, const StringName &in_next) {
	RETURN_IF_MSG(!animation_set.has(in_animation), vformat("Animation not found: %s.", in_animation));
	animation_next_set[in_animation] = in_next;
}

StringName AnimationPlayer::animation_get_next(const StringName &in_animation) const {
	const StringName *next = animation_next_set.getptr(in_animation);
	if (!next) {
		return StringName();
	}
	return *next;
}

void AnimationPlayer::set_default_blend_time(double in_default) {
	default_blend_time = in_default;
}

double AnimationPlayer::get_default_blend_time() const {
	return default_blend_time;
}

void AnimationPlayer::set_blend_time(const StringName &in_animation1, const StringName &in_animation2, double in_time) {
	RETURN_IF_MSG(!animation_set.has(in_animation1), vformat("Animation not found: %s.", in_animation1));
	RETURN_IF_MSG(!animation_set.has(in_animation2), vformat("Animation not found: %s.", in_animation2));
	RETURN_IF_MSG(in_time < 0, "Blend time cannot be smaller than 0.");

	BlendKey bk;
	bk.from = in_animation1;
	bk.to = in_animation2;
	if (Math::is_zero_approx(in_time)) {
		blend_times.erase(bk);
	} else {
		blend_times[bk] = in_time;
	}
}

double AnimationPlayer::get_blend_time(const StringName &in_animation1, const StringName &in_animation2) const {
	BlendKey bk;
	bk.from = in_animation1;
	bk.to = in_animation2;

	if (const double *blend_time = blend_times.getptr(bk)) {
		return *blend_time;
	} else {
		return 0;
	}
}

void AnimationPlayer::set_auto_capture(bool in_auto_capture) {
	auto_capture = in_auto_capture;
	notify_property_list_changed();
}

bool AnimationPlayer::is_auto_capture() const {
	return auto_capture;
}

void AnimationPlayer::set_auto_capture_duration(double in_auto_capture_duration) {
	auto_capture_duration = in_auto_capture_duration;
}

double AnimationPlayer::get_auto_capture_duration() const {
	return auto_capture_duration;
}

void AnimationPlayer::set_auto_capture_transition_type(Tween::TransitionType in_auto_capture_transition_type) {
	auto_capture_transition_type = in_auto_capture_transition_type;
}

Tween::TransitionType AnimationPlayer::get_auto_capture_transition_type() const {
	return auto_capture_transition_type;
}

void AnimationPlayer::set_auto_capture_ease_type(Tween::EaseType in_auto_capture_ease_type) {
	auto_capture_ease_type = in_auto_capture_ease_type;
}

Tween::EaseType AnimationPlayer::get_auto_capture_ease_type() const {
	return auto_capture_ease_type;
}

#ifdef TOOLS_ENABLED
void AnimationPlayer::get_argument_options(const StringName &in_function, int in_idx_arg, List<String> *out_options) const {
	const String pf = in_function;
	if (in_idx_arg == 0 && (pf == "play" || pf == "play_backwards" || pf == "has_animation" || pf == "queue")) {
		for (const StringName &name : get_sorted_animation_list()) {
			out_options->push_back(String(name).quote());
		}
	}
	AnimationMixer::get_argument_options(in_function, in_idx_arg, out_options);
}
#endif

void AnimationPlayer::_animation_removed(const StringName &in_name_arg, const StringName &in_library) {
	AnimationMixer::_animation_removed(in_name_arg, in_library);

	const StringName &name = in_library == StringName() ? in_name_arg : StringName(String(in_library) + "/" + String(in_name_arg));

	if (!animation_set.has(name)) {
		return; // No need to update because not the one from the library being used.
	}

	_animation_set_cache_update();

	// Erase blends if needed
	LocalVector<BlendKey> to_erase;
	for (const KeyValue<BlendKey, double> &E : blend_times) {
		const BlendKey &bk = E.key;
		if (bk.from == name || bk.to == name) {
			to_erase.push_back(bk);
		}
	}

	for (const BlendKey &bk : to_erase) {
		blend_times.erase(bk);
	}
}

void AnimationPlayer::_rename_animation(const StringName &in_from_name, const StringName &in_to_name) {
	AnimationMixer::_rename_animation(in_from_name, in_to_name);

	// Rename autoplay or blends if needed.
	LocalVector<BlendKey> to_erase;
	HashMap<BlendKey, double, BlendKey> to_insert;
	for (const KeyValue<BlendKey, double> &E : blend_times) {
		BlendKey bk = E.key;
		BlendKey new_bk = bk;
		bool erase = false;
		if (bk.from == in_from_name) {
			new_bk.from = in_to_name;
			erase = true;
		}
		if (bk.to == in_from_name) {
			new_bk.to = in_to_name;
			erase = true;
		}

		if (erase) {
			to_erase.push_back(bk);
			to_insert[new_bk] = E.value;
		}
	}

	for (const BlendKey &bk : to_erase) {
		blend_times.erase(bk);
	}

	while (to_insert.size()) {
		blend_times[to_insert.begin()->key] = to_insert.begin()->value;
		to_insert.remove(to_insert.begin());
	}

	if (autoplay == in_from_name) {
		autoplay = in_to_name;
	}
}

void AnimationPlayer::register_members() {
	ClassRegistry::bind_method(D_METHOD("animation_set_next", "animation_from", "animation_to"), &AnimationPlayer::animation_set_next);
	ClassRegistry::bind_method(D_METHOD("animation_get_next", "animation_from"), &AnimationPlayer::animation_get_next);

	ClassRegistry::bind_method(D_METHOD("set_blend_time", "animation_from", "animation_to", "sec"), &AnimationPlayer::set_blend_time);
	ClassRegistry::bind_method(D_METHOD("get_blend_time", "animation_from", "animation_to"), &AnimationPlayer::get_blend_time);

	ClassRegistry::bind_method(D_METHOD("set_default_blend_time", "sec"), &AnimationPlayer::set_default_blend_time);
	ClassRegistry::bind_method(D_METHOD("get_default_blend_time"), &AnimationPlayer::get_default_blend_time);

	ClassRegistry::bind_method(D_METHOD("set_auto_capture", "auto_capture"), &AnimationPlayer::set_auto_capture);
	ClassRegistry::bind_method(D_METHOD("is_auto_capture"), &AnimationPlayer::is_auto_capture);
	ClassRegistry::bind_method(D_METHOD("set_auto_capture_duration", "auto_capture_duration"), &AnimationPlayer::set_auto_capture_duration);
	ClassRegistry::bind_method(D_METHOD("get_auto_capture_duration"), &AnimationPlayer::get_auto_capture_duration);
	ClassRegistry::bind_method(D_METHOD("set_auto_capture_transition_type", "auto_capture_transition_type"), &AnimationPlayer::set_auto_capture_transition_type);
	ClassRegistry::bind_method(D_METHOD("get_auto_capture_transition_type"), &AnimationPlayer::get_auto_capture_transition_type);
	ClassRegistry::bind_method(D_METHOD("set_auto_capture_ease_type", "auto_capture_ease_type"), &AnimationPlayer::set_auto_capture_ease_type);
	ClassRegistry::bind_method(D_METHOD("get_auto_capture_ease_type"), &AnimationPlayer::get_auto_capture_ease_type);

	ClassRegistry::bind_method(D_METHOD("play", "name", "custom_blend", "custom_speed", "from_end"), &AnimationPlayer::play, DEFVAL(StringName()), DEFVAL(-1), DEFVAL(1.0), DEFVAL(false));
	ClassRegistry::bind_method(D_METHOD("play_section_with_markers", "name", "start_marker", "end_marker", "custom_blend", "custom_speed", "from_end"), &AnimationPlayer::play_section_with_markers, DEFVAL(StringName()), DEFVAL(StringName()), DEFVAL(StringName()), DEFVAL(-1), DEFVAL(1.0), DEFVAL(false));
	ClassRegistry::bind_method(D_METHOD("play_section", "name", "start_time", "end_time", "custom_blend", "custom_speed", "from_end"), &AnimationPlayer::play_section, DEFVAL(StringName()), DEFVAL(-1), DEFVAL(-1), DEFVAL(-1), DEFVAL(1.0), DEFVAL(false));
	ClassRegistry::bind_method(D_METHOD("play_backwards", "name", "custom_blend"), &AnimationPlayer::play_backwards, DEFVAL(StringName()), DEFVAL(-1));
	ClassRegistry::bind_method(D_METHOD("play_section_with_markers_backwards", "name", "start_marker", "end_marker", "custom_blend"), &AnimationPlayer::play_section_with_markers_backwards, DEFVAL(StringName()), DEFVAL(StringName()), DEFVAL(StringName()), DEFVAL(-1));
	ClassRegistry::bind_method(D_METHOD("play_section_backwards", "name", "start_time", "end_time", "custom_blend"), &AnimationPlayer::play_section_backwards, DEFVAL(StringName()), DEFVAL(-1), DEFVAL(-1), DEFVAL(-1));
	ClassRegistry::bind_method(D_METHOD("play_with_capture", "name", "duration", "custom_blend", "custom_speed", "from_end", "trans_type", "ease_type"), &AnimationPlayer::play_with_capture, DEFVAL(StringName()), DEFVAL(-1.0), DEFVAL(-1), DEFVAL(1.0), DEFVAL(false), DEFVAL(Tween::TRANS_LINEAR), DEFVAL(Tween::EASE_IN));
	ClassRegistry::bind_method(D_METHOD("pause"), &AnimationPlayer::pause);
	ClassRegistry::bind_method(D_METHOD("stop", "keep_state"), &AnimationPlayer::stop, DEFVAL(false));
	ClassRegistry::bind_method(D_METHOD("is_playing"), &AnimationPlayer::is_playing);
	ClassRegistry::bind_method(D_METHOD("is_animation_active"), &AnimationPlayer::is_valid);

	ClassRegistry::bind_method(D_METHOD("set_current_animation", "animation"), &AnimationPlayer::set_current_animation);
	ClassRegistry::bind_method(D_METHOD("get_current_animation"), &AnimationPlayer::get_current_animation);
	ClassRegistry::bind_method(D_METHOD("set_assigned_animation", "animation"), &AnimationPlayer::set_assigned_animation);
	ClassRegistry::bind_method(D_METHOD("get_assigned_animation"), &AnimationPlayer::get_assigned_animation);
	ClassRegistry::bind_method(D_METHOD("queue", "name"), &AnimationPlayer::queue);
	ClassRegistry::bind_method(D_METHOD("get_queue"), &AnimationPlayer::get_queue);
	ClassRegistry::bind_method(D_METHOD("clear_queue"), &AnimationPlayer::clear_queue);

	ClassRegistry::bind_method(D_METHOD("set_speed_scale", "speed"), &AnimationPlayer::set_speed_scale);
	ClassRegistry::bind_method(D_METHOD("get_speed_scale"), &AnimationPlayer::get_speed_scale);
	ClassRegistry::bind_method(D_METHOD("get_playing_speed"), &AnimationPlayer::get_playing_speed);

	ClassRegistry::bind_method(D_METHOD("set_autoplay", "name"), &AnimationPlayer::set_autoplay);
	ClassRegistry::bind_method(D_METHOD("get_autoplay"), &AnimationPlayer::get_autoplay);

	ClassRegistry::bind_method(D_METHOD("set_movie_quit_on_finish_enabled", "enabled"), &AnimationPlayer::set_movie_quit_on_finish_enabled);
	ClassRegistry::bind_method(D_METHOD("is_movie_quit_on_finish_enabled"), &AnimationPlayer::is_movie_quit_on_finish_enabled);

	ClassRegistry::bind_method(D_METHOD("set_clear_cache_on_stop_enabled", "enabled"), &AnimationPlayer::set_clear_cache_on_stop_enabled);
	ClassRegistry::bind_method(D_METHOD("is_clear_cache_on_stop_enabled"), &AnimationPlayer::is_clear_cache_on_stop_enabled);

	ClassRegistry::bind_method(D_METHOD("get_current_animation_position"), &AnimationPlayer::get_current_animation_position);
	ClassRegistry::bind_method(D_METHOD("get_current_animation_length"), &AnimationPlayer::get_current_animation_length);

	ClassRegistry::bind_method(D_METHOD("set_section_with_markers", "start_marker", "end_marker"), &AnimationPlayer::set_section_with_markers, DEFVAL(StringName()), DEFVAL(StringName()));
	ClassRegistry::bind_method(D_METHOD("set_section", "start_time", "end_time"), &AnimationPlayer::set_section, DEFVAL(-1), DEFVAL(-1));
	ClassRegistry::bind_method(D_METHOD("reset_section"), &AnimationPlayer::reset_section);

	ClassRegistry::bind_method(D_METHOD("get_section_start_time"), &AnimationPlayer::get_section_start_time);
	ClassRegistry::bind_method(D_METHOD("get_section_end_time"), &AnimationPlayer::get_section_end_time);
	ClassRegistry::bind_method(D_METHOD("has_section"), &AnimationPlayer::has_section);

	ClassRegistry::bind_method(D_METHOD("seek", "seconds", "update", "update_only"), &AnimationPlayer::seek, DEFVAL(false), DEFVAL(false));

	ADD_PROPERTY(PropertyInfo(Variant::STRING_NAME, "current_animation", PROPERTY_HINT_ENUM, "", PROPERTY_USAGE_EDITOR), "set_current_animation", "get_current_animation");
	ADD_PROPERTY(PropertyInfo(Variant::STRING_NAME, "assigned_animation", PROPERTY_HINT_NONE, "", PROPERTY_USAGE_NONE), "set_assigned_animation", "get_assigned_animation");
	ADD_PROPERTY(PropertyInfo(Variant::STRING_NAME, "autoplay", PROPERTY_HINT_NONE, "", PROPERTY_USAGE_NO_EDITOR), "set_autoplay", "get_autoplay");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "current_animation_length", PROPERTY_HINT_NONE, "", PROPERTY_USAGE_NONE), "", "get_current_animation_length");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "current_animation_position", PROPERTY_HINT_NONE, "", PROPERTY_USAGE_NONE), "", "get_current_animation_position");

	ADD_GROUP("Playback Options", "playback_");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "playback_auto_capture"), "set_auto_capture", "is_auto_capture");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "playback_auto_capture_duration", PROPERTY_HINT_NONE, "suffix:s"), "set_auto_capture_duration", "get_auto_capture_duration");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "playback_auto_capture_transition_type", PROPERTY_HINT_ENUM, "Linear,Sine,Quint,Quart,Quad,Expo,Elastic,Cubic,Circ,Bounce,Back,Spring"), "set_auto_capture_transition_type", "get_auto_capture_transition_type");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "playback_auto_capture_ease_type", PROPERTY_HINT_ENUM, "In,Out,InOut,OutIn"), "set_auto_capture_ease_type", "get_auto_capture_ease_type");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "playback_default_blend_time", PROPERTY_HINT_RANGE, "0,4096,0.01,suffix:s"), "set_default_blend_time", "get_default_blend_time");

	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "speed_scale", PROPERTY_HINT_RANGE, "-4,4,0.001,or_less,or_greater"), "set_speed_scale", "get_speed_scale");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "movie_quit_on_finish"), "set_movie_quit_on_finish_enabled", "is_movie_quit_on_finish_enabled");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "clear_cache_on_stop"), "set_clear_cache_on_stop_enabled", "is_clear_cache_on_stop_enabled");

	ADD_SIGNAL(MethodInfo("current_animation_changed", PropertyInfo(Variant::STRING_NAME, "anim_name")));
	ADD_SIGNAL(MethodInfo("animation_changed", PropertyInfo(Variant::STRING_NAME, "old_name"), PropertyInfo(Variant::STRING_NAME, "new_name")));
}

AnimationPlayer::AnimationPlayer() {
}

AnimationPlayer::~AnimationPlayer() {
}
