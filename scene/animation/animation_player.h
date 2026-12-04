/**************************************************************************/
/*  animation_player.h                                                    */

#pragma once

#include "scene/animation/animation_mixer.h"
#include "scene/resources/animation.h"

class AnimationPlayer : public AnimationMixer {
	ORBLIT_CLASS(AnimationPlayer, AnimationMixer);

private:
	AHashMap<StringName, StringName> animation_next_set; // For auto advance.

	StringName finished_anim;

	float speed_scale = 1.0;
	double default_blend_time = 0.0;

	bool auto_capture = true;
	double auto_capture_duration = -1.0;
	Tween::TransitionType auto_capture_transition_type = Tween::TRANS_LINEAR;
	Tween::EaseType auto_capture_ease_type = Tween::EASE_IN;

	struct PlaybackData {
		bool is_enabled = false;
		String animation_name;
		double animation_length = 0.0;
		double pos = 0.0;
		float speed_scale = 1.0;
		double start_time = 0.0;
		double end_time = 0.0;
		double get_start_time() const {
			if (is_enabled && (Animation::is_less_approx(start_time, 0) || Animation::is_greater_approx(start_time, animation_length))) {
				return 0;
			}
			return start_time;
		}
		double get_end_time() const {
			if (is_enabled && (Animation::is_less_approx(end_time, 0) || Animation::is_greater_approx(end_time, animation_length))) {
				return animation_length;
			}
			return end_time;
		}
	};

	struct Blend {
		PlaybackData data;
		double blend_time = 0.0;
		double blend_left = 0.0;
	};

	struct Playback {
		PlaybackData current;
		StringName assigned;
		bool seeked = false;
		bool internal_seeked = false;
		bool started = false;
		LocalVector<Blend> blend;
	} playback;

	struct BlendKey {
		StringName from;
		StringName to;
		static uint32_t hash(const BlendKey &in_key) {
			return hash_one_uint64((uint64_t(in_key.from.hash()) << 32) | uint32_t(in_key.to.hash()));
		}
		bool operator==(const BlendKey &bk) const {
			return from == bk.from && to == bk.to;
		}
		bool operator<(const BlendKey &bk) const {
			if (from == bk.from) {
				return StringName::AlphCompare()(to, bk.to);
			} else {
				return StringName::AlphCompare()(from, bk.from);
			}
		}
	};

	HashMap<BlendKey, double, BlendKey> blend_times;

	List<StringName> playback_queue;
	ObjectID tmp_from;
	bool end_reached = false;
	bool end_notify = false;

	StringName autoplay;

	bool movie_quit_on_finish = false;
	bool clear_cache_on_stop = true;

	void _play(const StringName &in_name_arg, double in_custom_blend = -1, float in_custom_scale = 1.0, bool in_from_end = false);
	void _capture(const StringName &in_name_arg, bool in_from_end = false, double in_duration = -1.0, Tween::TransitionType in_trans_type = Tween::TRANS_LINEAR, Tween::EaseType in_ease_type = Tween::EASE_IN);
	void _process_playback_data(PlaybackData &cd, double in_delta_arg, float in_blend, bool in_seeked, bool in_internal_seeked, bool in_started, bool in_is_current = false);
	void _blend_playback_data(double in_delta_arg, bool in_started);
	void _stop_internal(bool in_reset, bool in_keep_state);
	void _check_immediately_after_start();

	float get_current_blend_amount();

	bool playing = false;

protected:
	bool _set(const StringName &in_name_arg, const Variant &in_value);
	bool _get(const StringName &in_name_arg, Variant &out_ret) const;
	virtual void _validate_property(PropertyInfo &in_property) const override;
	void _get_property_list(List<PropertyInfo> *in_list_arg) const;
	void _notification(int in_what);

	static void register_members();

	// Make animation instances.
	virtual bool _blend_pre_process(double in_delta_arg, int in_track_count, const AHashMap<EntityPath, int> &in_track_map) override;
	virtual void _blend_capture(double in_delta_arg) override;
	virtual void _blend_post_process() override;

	virtual void _animation_changed(const StringName &in_name_arg) override;
	virtual void _animation_removed(const StringName &in_name_arg, const StringName &in_library) override;
	virtual void _rename_animation(const StringName &in_from_name, const StringName &in_to_name) override;

public:
	void animation_set_next(const StringName &in_animation, const StringName &in_next);
	StringName animation_get_next(const StringName &in_animation) const;

	void set_blend_time(const StringName &in_animation1, const StringName &in_animation2, double in_time);
	double get_blend_time(const StringName &in_animation1, const StringName &in_animation2) const;

	void set_default_blend_time(double in_default);
	double get_default_blend_time() const;

	void set_auto_capture(bool in_auto_capture);
	bool is_auto_capture() const;
	void set_auto_capture_duration(double in_auto_capture_duration);
	double get_auto_capture_duration() const;
	void set_auto_capture_transition_type(Tween::TransitionType in_auto_capture_transition_type);
	Tween::TransitionType get_auto_capture_transition_type() const;
	void set_auto_capture_ease_type(Tween::EaseType in_auto_capture_ease_type);
	Tween::EaseType get_auto_capture_ease_type() const;

#ifdef TOOLS_ENABLED
	void get_argument_options(const StringName &in_function, int in_idx_arg, List<String> *out_options) const override;
#endif

	void play(const StringName &in_name_arg = StringName(), double in_custom_blend = -1, float in_custom_scale = 1.0, bool in_from_end = false);
	void play_section_with_markers(const StringName &in_name_arg = StringName(), const StringName &in_start_marker = StringName(), const StringName &in_end_marker = StringName(), double in_custom_blend = -1, float in_custom_scale = 1.0, bool in_from_end = false);
	void play_section(const StringName &in_name_arg = StringName(), double in_start_time = -1, double in_end_time = -1, double in_custom_blend = -1, float in_custom_scale = 1.0, bool in_from_end = false);
	void play_backwards(const StringName &in_name_arg = StringName(), double in_custom_blend = -1);
	void play_section_with_markers_backwards(const StringName &in_name_arg = StringName(), const StringName &in_start_marker = StringName(), const StringName &in_end_marker = StringName(), double in_custom_blend = -1);
	void play_section_backwards(const StringName &in_name_arg = StringName(), double in_start_time = -1, double in_end_time = -1, double in_custom_blend = -1);
	void play_with_capture(const StringName &in_name_arg = StringName(), double in_duration = -1.0, double in_custom_blend = -1, float in_custom_scale = 1.0, bool in_from_end = false, Tween::TransitionType in_trans_type = Tween::TRANS_LINEAR, Tween::EaseType in_ease_type = Tween::EASE_IN);
	void queue(const StringName &in_name_arg);
	TypedArray<StringName> get_queue();
	void clear_queue();
	void pause();
	void stop(bool in_keep_state = false);
	bool is_playing() const;
	StringName get_current_animation() const;
	void set_current_animation(const StringName &in_animation);
	StringName get_assigned_animation() const;
	void set_assigned_animation(const StringName &in_animation);
	bool is_valid() const;

	void set_speed_scale(float in_speed);
	float get_speed_scale() const;
	float get_playing_speed() const;

	void set_autoplay(const StringName &in_name_arg);
	StringName get_autoplay() const;

	void set_movie_quit_on_finish_enabled(bool in_enabled);
	bool is_movie_quit_on_finish_enabled() const;

	void set_clear_cache_on_stop_enabled(bool in_enabled);
	bool is_clear_cache_on_stop_enabled() const;

	void seek_internal(double in_time, bool in_update = false, bool in_update_only = false, bool in_is_internal_seek = false);
	void seek(double in_time, bool in_update = false, bool in_update_only = false);

	double get_current_animation_position() const;
	double get_current_animation_length() const;

	void set_section_with_markers(const StringName &in_start_marker = StringName(), const StringName &in_end_marker = StringName());
	void set_section(double in_start_time = -1, double in_end_time = -1);
	void reset_section();

	double get_section_start_time() const;
	double get_section_end_time() const;
	bool has_section() const;

	virtual void advance(double in_time) override;

	AnimationPlayer();
	~AnimationPlayer();
};
