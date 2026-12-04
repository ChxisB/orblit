/**************************************************************************/
/*  audio_system.h                                                        */

#pragma once

#include "core/containers/safe_list.h"
#include "core/variant/variant.h"
#include "systems/audio/audio_bus_layout.h"
#include "systems/audio/audio_effect.h"
#include "systems/audio/audio_filter_sw.h"
#include "systems/audio/audio_frame.h"
#include "systems/audio/audio_system_constants.h"
#include "systems/audio/audio_system_enums.h"
#include "systems/audio/audio_system_types.h" // IWYU pragma: keep. Included to have a dedicated file to move stuff over.

class AudioSample;
class AudioStream;
class AudioStreamPlayback;
class AudioSamplePlayback;
class AudioBusLayout;

class AudioSystem : public Object {
	ORBLIT_CLASS(AudioSystem, Object);

public:
	typedef void (*AudioCallback)(void *in_userdata);

private:
	static constexpr uint64_t AUDIO_DRIVER_SLEEP_DELAY_MSEC = 3000;

	uint64_t mix_time = 0;
	int mix_size = 0;

	uint32_t buffer_size = 0;
	uint64_t mix_count = 0;
	uint64_t mix_frames = 0;
#ifdef DEBUG_ENABLED
	SafeNumeric<uint64_t> prof_time;
#endif

	float channel_disable_threshold_db = 0.0f;
	uint32_t channel_disable_frames = 0;

	int channel_count = 0;
	int to_mix = 0;

	float playback_speed_scale = 1.0f;

	bool tag_used_audio_streams = false;

#ifdef DEBUG_ENABLED
	bool debug_mute = false;
#endif // DEBUG_ENABLED

	bool input_device_active = false;
	int input_buffer_ofs = 0;

	struct Bus {
		StringName name;
		bool solo = false;
		bool mute = false;
		bool bypass = false;

		bool soloed = false;

		// Each channel is a stereo pair.
		struct Channel {
			bool used = false;
			bool active = false;
			AudioFrame peak_volume = AudioFrame(AuSC::AUDIO_MIN_PEAK_DB, AuSC::AUDIO_MIN_PEAK_DB);
			Vector<AudioFrame> buffer;
			Vector<Ref<AudioEffectInstance>> effect_instances;
			uint64_t last_mix_with_audio = 0;
			Channel() {}
		};

		Vector<Channel> channels;

		struct Effect {
			Ref<AudioEffect> effect;
			bool enabled = false;
#ifdef DEBUG_ENABLED
			uint64_t prof_time = 0;
#endif
		};

		Vector<Effect> effects;
		float volume_db = 0.0f;
		StringName send;
		int index_cache = 0;
	};

	struct AudioStreamPlaybackBusDetails {
		bool bus_active[AuSC::MAX_BUSES_PER_PLAYBACK] = {};
		StringName bus[AuSC::MAX_BUSES_PER_PLAYBACK];
		AudioFrame volume[AuSC::MAX_BUSES_PER_PLAYBACK][AuSC::MAX_CHANNELS_PER_BUS];
	};

	struct AudioStreamPlaybackListNode {
		// A playback starts as PLAYING. Pausing and stopping are asked for from the main thread
		// as a FADE_OUT state. The mix thread fades it out, then settles it as PAUSED or
		// removes it. Freeing is not realtime safe, so the main thread frees removed nodes.
		enum PlaybackState {
			PAUSED = 0, // Kept, so it can resume.
			PLAYING = 1,
			FADE_OUT_TO_PAUSE = 2,
			FADE_OUT_TO_DELETION = 3,
			AWAITING_DELETION = 4,
		};
		SafeNumeric<float> pitch_scale;
		SafeNumeric<float> highshelf_gain;
		// Only read while highshelf_gain is not zero.
		SafeNumeric<float> attenuation_filter_cutoff_hz;
		// A left and right filter for each channel.
		AudioFilterSW::Processor filter_process[8];
		// Set before the node is listed and never changed, so both threads can read it.
		Ref<AudioStreamPlayback> stream_playback;
		std::atomic<PlaybackState> state = AWAITING_DELETION;
		// Stops the two threads from both removing the node.
		SafeFlag removed_from_playback_list;
		// Replaced as a whole, never edited in place.
		std::atomic<AudioStreamPlaybackBusDetails *> bus_details = nullptr;
		// What the last mix used. Only the mix thread touches it.
		AudioStreamPlaybackBusDetails *prev_bus_details = nullptr;
		// Frames held back for the next mix, to fade out a stream that ends suddenly.
		AudioFrame lookahead[AuSC::LOOKAHEAD_BUFFER_SIZE];
	};

	// A volume change to spread over one block.
	struct VolumeRamp {
		AudioFrame from;
		AudioFrame to;
	};

	SafeList<AudioStreamPlaybackListNode *> playback_list;
	SafeNumeric<int32_t> playback_stream_count;
	SafeList<AudioStreamPlaybackBusDetails *> bus_details_graveyard;
	uint64_t playback_stream_idle_since_msec = 0;
	bool output_driver_sleeping = false;
	void _delete_stream_playback(Ref<AudioStreamPlayback> in_playback);
	void _delete_stream_playback_list_node(AudioStreamPlaybackListNode *in_node_arg);
	void _set_output_driver_sleep(bool in_enable);

	void _cleanup_lists();

	// The second wait before old bus details are freed.
	SafeList<AudioStreamPlaybackBusDetails *> bus_details_graveyard_frame_old;

	// Where each channel's effects write their output.
	Vector<Vector<AudioFrame>> temp_buffer;
	Vector<AudioFrame> mix_buffer;
	Vector<Bus *> buses;
	HashMap<StringName, Bus *> bus_map;

	void _update_bus_effects(int in_bus);

	static AudioSystem *singleton;

	void init_channels_and_buffers();

	void _mix_step();
	bool _mark_soloed_buses();
	bool _try_mix_playback(AudioStreamPlaybackListNode *io_playback);
	void _read_stream(AudioStreamPlaybackListNode *io_playback);
	void _mix_to_buses(AudioStreamPlaybackListNode *io_playback, AudioStreamPlaybackBusDetails &io_details, bool in_fading_out);
	void _fade_out_dropped_buses(AudioStreamPlaybackListNode *io_playback, const AudioStreamPlaybackBusDetails &in_details);
	void _mix_ramped(AudioFrame *io_out, const VolumeRamp &in_ramp, AudioStreamPlaybackListNode *io_playback, int in_channel);
	void _settle_playback_state(AudioStreamPlaybackListNode *io_playback);

	void _finish_bus(Bus *io_bus, bool in_solo_mode);
	void _silence_unused_channels(Bus *io_bus);
	void _process_effects(Bus *io_bus);
	void _apply_bus_volume(Bus *io_bus, int in_channel, float in_volume, const Bus *in_send);
	void _write_master_to_output(int32_t *out_samples, int in_from, int in_count) const;

	Bus *_get_send_target(const Bus *in_bus) const;
	Bus *_create_bus() const;
	void _allocate_channels(Bus *io_bus) const;
	String _get_unused_bus_name(const String &in_name_arg, int in_bus_count) const;
	void _mark_edited();
	static AudioStreamPlaybackBusDetails *_try_create_bus_details(const HashMap<StringName, Vector<AudioFrame>> &in_bus_volumes);
	void _update_output_sleep();
#ifdef DEBUG_ENABLED
	void _report_profile();
	void _reset_profile();
#endif // DEBUG_ENABLED

	// Should only be called on the main thread.
	AudioStreamPlaybackListNode *_find_playback_list_node(Ref<AudioStreamPlayback> in_playback);

	struct CallbackItem {
		AudioCallback callback;
		void *userdata = nullptr;
		bool is_playing = false;
	};

	SafeList<CallbackItem *> update_callback_list;
	SafeList<CallbackItem *> mix_callback_list;
	SafeList<CallbackItem *> listener_changed_callback_list;

	friend class AudioDriver;
	void _driver_process(int in_frames, int32_t *in_buffer_arg);

	LocalVector<Ref<AudioSamplePlayback>> sample_playback_list;

protected:
	static void register_members();

public:
	_FORCE_INLINE_ int get_channel_count() const {
		switch (get_speaker_mode()) {
			case AuSE::SPEAKER_MODE_STEREO:
				return 1;
			case AuSE::SPEAKER_SURROUND_31:
				return 2;
			case AuSE::SPEAKER_SURROUND_51:
				return 3;
			case AuSE::SPEAKER_SURROUND_71:
				return 4;
		}
		RETURN_VALUE_AFTER_ERROR(1);
	}

	// Do not use from outside audio thread.
	bool thread_has_channel_mix_buffer(int in_bus, int in_buffer_arg) const;
	AudioFrame *thread_get_channel_mix_buffer(int in_bus, int in_buffer_arg);
	int thread_get_mix_buffer_size() const;
	int thread_find_bus_index(const StringName &in_name_arg);

#ifdef DEBUG_ENABLED
	void set_debug_mute(bool in_mute);
	bool get_debug_mute() const;
#endif // DEBUG_ENABLED

	void set_bus_count(int in_count);
	int get_bus_count() const;

	void remove_bus(int in_index);
	void add_bus(int in_at_pos = -1);

	void move_bus(int in_bus, int in_to_pos);

	void set_bus_name(int in_bus, const String &in_name_arg);
	String get_bus_name(int in_bus) const;
	int get_bus_index(const StringName &in_bus_name) const;

	int get_bus_channels(int in_bus) const;

	void set_bus_volume_db(int in_bus, float in_volume_db);
	float get_bus_volume_db(int in_bus) const;

	void set_bus_volume_linear(int in_bus, float in_volume_linear);
	float get_bus_volume_linear(int in_bus) const;

	void set_bus_send(int in_bus, const StringName &in_send);
	StringName get_bus_send(int in_bus) const;

	void set_bus_solo(int in_bus, bool in_enable);
	bool is_bus_solo(int in_bus) const;

	void set_bus_mute(int in_bus, bool in_enable);
	bool is_bus_mute(int in_bus) const;

	void set_bus_bypass_effects(int in_bus, bool in_enable);
	bool is_bus_bypassing_effects(int in_bus) const;

	void add_bus_effect(int in_bus, const Ref<AudioEffect> &in_effect, int in_at_pos = -1);
	void remove_bus_effect(int in_bus, int in_effect);

	int get_bus_effect_count(int in_bus);
	Ref<AudioEffect> get_bus_effect(int in_bus, int in_effect);
	Ref<AudioEffectInstance> get_bus_effect_instance(int in_bus, int in_effect, int in_channel = 0);

	void swap_bus_effects(int in_bus, int in_effect, int in_by_effect);

	void set_bus_effect_enabled(int in_bus, int in_effect, bool in_enabled);
	bool is_bus_effect_enabled(int in_bus, int in_effect) const;

	float get_bus_peak_volume_left_db(int in_bus, int in_channel) const;
	float get_bus_peak_volume_right_db(int in_bus, int in_channel) const;

	bool is_bus_channel_active(int in_bus, int in_channel) const;

	void set_playback_speed_scale(float in_scale);
	float get_playback_speed_scale() const;

	// Convenience method.
	void start_playback_stream(Ref<AudioStreamPlayback> in_playback, const StringName &in_bus, Vector<AudioFrame> in_volume_db_vector, float in_start_time = 0, float in_pitch_scale = 1);
	// Expose all parameters.
	void start_playback_stream(Ref<AudioStreamPlayback> in_playback, const HashMap<StringName, Vector<AudioFrame>> &in_bus_volumes, float in_start_time = 0, float in_pitch_scale = 1, float in_highshelf_gain = 0, float in_attenuation_cutoff_hz = 0);
	void stop_playback_stream(Ref<AudioStreamPlayback> in_playback);

	void set_playback_bus_exclusive(Ref<AudioStreamPlayback> in_playback, const StringName &in_bus, Vector<AudioFrame> in_volumes);
	void set_playback_bus_volumes_linear(Ref<AudioStreamPlayback> in_playback, const HashMap<StringName, Vector<AudioFrame>> &in_bus_volumes);
	void set_playback_all_bus_volumes_linear(Ref<AudioStreamPlayback> in_playback, Vector<AudioFrame> in_volumes);
	void set_playback_pitch_scale(Ref<AudioStreamPlayback> in_playback, float in_pitch_scale);
	void set_playback_paused(Ref<AudioStreamPlayback> in_playback, bool in_paused);
	void set_playback_highshelf_params(Ref<AudioStreamPlayback> in_playback, float in_gain, float in_attenuation_cutoff_hz);

	bool is_playback_active(Ref<AudioStreamPlayback> in_playback);
	float get_playback_position(Ref<AudioStreamPlayback> in_playback);
	bool is_playback_paused(Ref<AudioStreamPlayback> in_playback);

	uint64_t get_mix_count() const;
	uint64_t get_mixed_frames() const;

	String get_driver_name() const;

	void notify_listener_changed();

	virtual void init();
	virtual void finish();
	virtual void update();
	virtual void load_default_bus_layout();

	/* MISC config */

	virtual void lock();
	virtual void unlock();

	virtual AuSE::SpeakerMode get_speaker_mode() const;
	virtual float get_mix_rate() const;
	virtual float get_input_mix_rate() const;

	virtual float read_output_peak_db() const;

	static AudioSystem *get_singleton();

	virtual double get_output_latency() const;
	virtual double get_time_to_next_mix() const;
	virtual double get_time_since_last_mix() const;

	void add_listener_changed_callback(AudioCallback in_callback, void *in_userdata);
	void remove_listener_changed_callback(AudioCallback in_callback, void *in_userdata);

	void add_update_callback(AudioCallback in_callback, void *in_userdata);
	void remove_update_callback(AudioCallback in_callback, void *in_userdata);

	void add_mix_callback(AudioCallback in_callback, void *in_userdata);
	void remove_mix_callback(AudioCallback in_callback, void *in_userdata);
	void set_mix_callback_state(AudioCallback in_callback, void *in_userdata, bool in_is_playing);

	void set_bus_layout(const Ref<AudioBusLayout> &in_bus_layout);
	Ref<AudioBusLayout> generate_bus_layout() const;

	PackedStringArray get_output_device_list();
	String get_output_device();
	void set_output_device(const String &in_name_arg);

	PackedStringArray get_input_device_list();
	String get_input_device();
	void set_input_device(const String &in_name_arg);
	Error set_input_device_active(bool in_is_active);
	int get_input_frames_available();
	int get_input_buffer_length_frames();
	PackedVector2Array get_input_frames(int in_frames);

	void set_enable_tagging_used_audio_streams(bool in_enable);

#ifdef TOOLS_ENABLED
	virtual void get_argument_options(const StringName &in_function, int in_idx_arg, List<String> *out_options) const override;
#endif

	AuSE::PlaybackType get_default_playback_type() const;

	bool is_stream_registered_as_sample(const Ref<AudioStream> &in_stream);
	void register_stream_as_sample(const Ref<AudioStream> &in_stream);
	void unregister_stream_as_sample(const Ref<AudioStream> &in_stream);
	void register_sample(const Ref<AudioSample> &in_sample);
	void unregister_sample(const Ref<AudioSample> &in_sample);
	void start_sample_playback(const Ref<AudioSamplePlayback> &in_playback);
	void stop_sample_playback(const Ref<AudioSamplePlayback> &in_playback);
	void set_sample_playback_pause(const Ref<AudioSamplePlayback> &in_playback, bool in_paused);
	bool is_sample_playback_active(const Ref<AudioSamplePlayback> &in_playback);
	double get_sample_playback_position(const Ref<AudioSamplePlayback> &in_playback);
	void update_sample_playback_pitch_scale(const Ref<AudioSamplePlayback> &in_playback, float in_pitch_scale = 0.0f);

	AudioSystem();
	virtual ~AudioSystem();
};

VARIANT_ENUM_CAST_EXT(AuSE::SpeakerMode, AudioSystem::SpeakerMode);
VARIANT_ENUM_CAST_EXT(AuSE::PlaybackType, AudioSystem::PlaybackType);
