/**************************************************************************/
/*  audio_stream_interactive.h                                            */

#pragma once

#include "scene/resources/audio/audio_stream.h"

class AudioStreamPlaybackInteractive;

class AudioStreamInteractive : public AudioStream {
	ORBLIT_CLASS(AudioStreamInteractive, AudioStream)
	OBJ_SAVE_TYPE(AudioStream)
public:
	enum TransitionFromTime {
		TRANSITION_FROM_TIME_IMMEDIATE,
		TRANSITION_FROM_TIME_NEXT_BEAT,
		TRANSITION_FROM_TIME_NEXT_BAR,
		TRANSITION_FROM_TIME_END,
		TRANSITION_FROM_TIME_MAX
	};

	enum TransitionToTime {
		TRANSITION_TO_TIME_SAME_POSITION,
		TRANSITION_TO_TIME_START,
		TRANSITION_TO_TIME_PREVIOUS_POSITION,
		TRANSITION_TO_TIME_MAX,
	};

	enum FadeMode {
		FADE_DISABLED,
		FADE_IN,
		FADE_OUT,
		FADE_CROSS,
		FADE_AUTOMATIC,
		FADE_MAX
	};

	enum AutoAdvanceMode {
		AUTO_ADVANCE_DISABLED,
		AUTO_ADVANCE_ENABLED,
		AUTO_ADVANCE_RETURN_TO_HOLD,
	};

	enum {
		CLIP_ANY = -1
	};

private:
	friend class AudioStreamPlaybackInteractive;
	int sample_rate = 44100;
	bool stereo = true;
	int initial_clip = 0;

	double time = 0;

	enum {
		MAX_CLIPS = 63, // Because we use bitmasks for transition matching.
		MAX_TRANSITIONS = 63,
	};

	struct Clip {
		StringName name;
		Ref<AudioStream> stream;

		AutoAdvanceMode auto_advance = AUTO_ADVANCE_DISABLED;
		int auto_advance_next_clip = 0;
	};

	Clip clips[MAX_CLIPS];

	struct Transition {
		TransitionFromTime from_time = TRANSITION_FROM_TIME_NEXT_BEAT;
		TransitionToTime to_time = TRANSITION_TO_TIME_START;
		FadeMode fade_mode = FADE_AUTOMATIC;
		float fade_beats = 1;
		bool use_filler_clip = false;
		int filler_clip = 0;
		bool hold_previous = false;
	};

	struct TransitionKey {
		uint32_t from_clip;
		uint32_t to_clip;
		bool operator==(const TransitionKey &in_key) const {
			return from_clip == in_key.from_clip && to_clip == in_key.to_clip;
		}
		TransitionKey(uint32_t in_from_clip = 0, uint32_t in_to_clip = 0) {
			from_clip = in_from_clip;
			to_clip = in_to_clip;
		}
	};

	struct TransitionKeyHasher {
		static _FORCE_INLINE_ uint32_t hash(const TransitionKey &in_key) {
			uint32_t h = hash_murmur3_one_32(in_key.from_clip);
			return hash_murmur3_one_32(in_key.to_clip, h);
		}
	};

	HashMap<TransitionKey, Transition, TransitionKeyHasher> transition_map;

	uint64_t version = 1; // Used to stop playback instances for incompatibility.
	int clip_count = 0;

	HashSet<AudioStreamPlaybackInteractive *> playbacks;

#ifdef TOOLS_ENABLED

	mutable String stream_name_cache;
	String _get_streams_hint() const;
	PackedStringArray _get_linked_undo_properties(const String &in_property, const Variant &in_new_value) const;
	void _inspector_array_swap_clip(uint32_t in_item_a, uint32_t in_item_b);

#endif

	void _set_transitions(const Dictionary &in_transitions);
	Dictionary _get_transitions() const;

public:
	// CLIPS
	void set_clip_count(int in_count);
	int get_clip_count() const;

	void set_initial_clip(int in_clip);
	int get_initial_clip() const;

	void set_clip_name(int in_clip, const StringName &in_name_arg);
	StringName get_clip_name(int in_clip) const;

	void set_clip_stream(int in_clip, const Ref<AudioStream> &in_stream);
	Ref<AudioStream> get_clip_stream(int in_clip) const;

	void set_clip_auto_advance(int in_clip, AutoAdvanceMode in_mode);
	AutoAdvanceMode get_clip_auto_advance(int in_clip) const;

	void set_clip_auto_advance_next_clip(int in_clip, int in_index);
	int get_clip_auto_advance_next_clip(int in_clip) const;

	// TRANSITIONS

	void add_transition(int in_from_clip, int in_to_clip, TransitionFromTime in_from_time, TransitionToTime in_to_time, FadeMode in_fade_mode, float in_fade_beats, bool in_use_filler_flip = false, int in_filler_clip = -1, bool in_hold_previous = false);
	TransitionFromTime get_transition_from_time(int in_from_clip, int in_to_clip) const;
	TransitionToTime get_transition_to_time(int in_from_clip, int in_to_clip) const;
	FadeMode get_transition_fade_mode(int in_from_clip, int in_to_clip) const;
	float get_transition_fade_beats(int in_from_clip, int in_to_clip) const;
	bool is_transition_using_filler_clip(int in_from_clip, int in_to_clip) const;
	int get_transition_filler_clip(int in_from_clip, int in_to_clip) const;
	bool is_transition_holding_previous(int in_from_clip, int in_to_clip) const;

	bool has_transition(int in_from_clip, int in_to_clip) const;
	void erase_transition(int in_from_clip, int in_to_clip);

	PackedInt32Array get_transition_list() const;

	virtual Ref<AudioStreamPlayback> instantiate_playback() override;
	virtual double get_length() const override { return 0; }
	virtual bool is_meta_stream() const override { return true; }

	AudioStreamInteractive();

protected:
	virtual void get_parameter_list(List<Parameter> *out_parameters) override;

	static void register_members();
	void _validate_property(PropertyInfo &out_property) const;
};

DECLARE_VARIANT_ENUM(AudioStreamInteractive::TransitionFromTime)
DECLARE_VARIANT_ENUM(AudioStreamInteractive::TransitionToTime)
DECLARE_VARIANT_ENUM(AudioStreamInteractive::AutoAdvanceMode)
DECLARE_VARIANT_ENUM(AudioStreamInteractive::FadeMode)

class AudioStreamPlaybackInteractive : public AudioStreamPlayback {
	ORBLIT_CLASS(AudioStreamPlaybackInteractive, AudioStreamPlayback)
	friend class AudioStreamInteractive;

private:
	Ref<AudioStreamInteractive> stream;
	uint64_t version = 0;

	enum {
		BUFFER_SIZE = 1024
	};

	AudioFrame mix_buffer[BUFFER_SIZE];
	AudioFrame temp_buffer[BUFFER_SIZE];

	struct State {
		Ref<AudioStream> stream;
		Ref<AudioStreamPlayback> playback;
		bool active = false;
		double fade_wait = 0; // Time to wait until fade kicks-in
		double fade_volume = 1.0;
		double fade_speed = 0; // Fade speed, negative or positive
		int auto_advance = -1;
		bool first_mix = true;
		double previous_position = 0;

		void reset_fade() {
			fade_wait = 0;
			fade_volume = 1.0;
			fade_speed = 0;
		}
	};

	State states[AudioStreamInteractive::MAX_CLIPS];
	int playback_current = -1;

	bool active = false;
	int return_memory = -1;

	void _mix_internal(int in_frames);
	void _mix_internal_state(int in_state_idx, int in_frames);

	void _queue(int in_to_clip_index, bool in_is_auto_advance);

	int switch_request = -1;

protected:
	static void register_members();

public:
	virtual void start(double in_from_pos = 0.0) override;
	virtual void stop() override;
	virtual bool is_playing() const override;
	virtual int get_loop_count() const override; // times it looped
	virtual double get_playback_position() const override;
	virtual void seek(double in_time) override;
	virtual int mix(AudioFrame *in_buffer_arg, float in_rate_scale, int in_frames) override;

	virtual void tag_used_streams() override;

	void switch_to_clip_by_name(const StringName &in_name_arg);
	void switch_to_clip(int in_index);
	int get_current_clip_index() const;

	virtual void set_parameter(const StringName &in_name_arg, const Variant &in_value) override;
	virtual Variant get_parameter(const StringName &in_name_arg) const override;

	AudioStreamPlaybackInteractive();
	~AudioStreamPlaybackInteractive();
};
