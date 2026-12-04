/**************************************************************************/
/*  audio_driver_web.h                                                    */

#pragma once

#include "js.h"

#include "core/os/mutex.h"
#include "core/os/thread.h"
#include "systems/audio/audio_driver.h"

class AudioDriverWeb : public AudioDriver {
private:
	struct AudioContext {
		bool inited = false;
		float output_latency = 0.0;
		int state = -1;
		int channel_count = 0;
		int mix_rate = 0;
	};
	static AudioContext audio_context;

	float *output_rb = nullptr;
	float *input_rb = nullptr;

	int buffer_length = 0;
	int mix_rate = 0;
	int channel_count = 0;

	WASM_EXPORT static void _state_change_callback(int in_state_arg);
	WASM_EXPORT static void _latency_update_callback(float in_latency);
	WASM_EXPORT static void _sample_playback_finished_callback(const char *in_playback_object_id);

	static AudioDriverWeb *singleton;

protected:
	void _audio_driver_process(int in_from = 0, int in_samples_arg = 0);
	void _audio_driver_capture(int in_from = 0, int in_samples_arg = 0);
	float *get_output_rb() const { return output_rb; }
	float *get_input_rb() const { return input_rb; }

	virtual Error create(int &in_buffer_samples, int in_channels_arg) = 0;
	virtual void start(float *in_out_buf, int in_out_buf_size, float *in_in_buf, int in_in_buf_size) = 0;
	virtual void finish_driver() {}

public:
	static bool is_available();

	virtual Error init() final;
	virtual void start() final;
	virtual void finish() final;

	virtual int get_mix_rate() const override;
	virtual SpeakerMode get_speaker_mode() const override;
	virtual float get_latency() override;

	virtual Error input_start() override;
	virtual Error input_stop() override;

	static void resume();

	// Samples.
	virtual bool is_stream_registered_as_sample(const Ref<AudioStream> &in_stream) const override;
	virtual void register_sample(const Ref<AudioSample> &in_sample) override;
	virtual void unregister_sample(const Ref<AudioSample> &in_sample) override;
	virtual void start_sample_playback(const Ref<AudioSamplePlayback> &in_playback) override;
	virtual void stop_sample_playback(const Ref<AudioSamplePlayback> &in_playback) override;
	virtual void set_sample_playback_pause(const Ref<AudioSamplePlayback> &in_playback, bool in_paused) override;
	virtual bool is_sample_playback_active(const Ref<AudioSamplePlayback> &in_playback) override;
	virtual double get_sample_playback_position(const Ref<AudioSamplePlayback> &in_playback) override;
	virtual void update_sample_playback_pitch_scale(const Ref<AudioSamplePlayback> &in_playback, float in_pitch_scale = 0.0f) override;
	virtual void set_sample_playback_bus_volumes_linear(const Ref<AudioSamplePlayback> &in_playback, const HashMap<StringName, Vector<AudioFrame>> &in_bus_volumes) override;

	virtual void set_sample_bus_count(int in_count) override;
	virtual void remove_sample_bus(int in_index) override;
	virtual void add_sample_bus(int in_at_pos = -1) override;
	virtual void move_sample_bus(int in_bus, int in_to_pos) override;
	virtual void set_sample_bus_send(int in_bus, const StringName &in_send) override;
	virtual void set_sample_bus_volume_db(int in_bus, float in_volume_db) override;
	virtual void set_sample_bus_solo(int in_bus, bool in_enable) override;
	virtual void set_sample_bus_mute(int in_bus, bool in_enable) override;

	AudioDriverWeb() {}
};

#ifdef THREADS_ENABLED
class AudioDriverWorklet : public AudioDriverWeb {
private:
	enum {
		STATE_LOCK,
		STATE_PROCESS,
		STATE_SAMPLES_IN,
		STATE_SAMPLES_OUT,
		STATE_MAX,
	};
	Mutex mutex;
	Thread thread;
	bool quit = false;
	int32_t state[STATE_MAX] = { 0 };

	static void _audio_thread_func(void *in_data_arg);

protected:
	virtual Error create(int &in_buffer_size, int in_output_channels) override;
	virtual void start(float *in_out_buf, int in_out_buf_size, float *in_in_buf, int in_in_buf_size) override;
	virtual void finish_driver() override;

public:
	virtual const char *get_name() const override {
		return "AudioWorklet";
	}

	virtual void lock() override;
	virtual void unlock() override;
};

#else

class AudioDriverWorklet : public AudioDriverWeb {
private:
	static void _process_callback(int in_pos_arg, int in_samples_arg);
	static void _capture_callback(int in_pos_arg, int in_samples_arg);

	static AudioDriverWorklet *singleton;

protected:
	virtual Error create(int &in_buffer_size, int in_output_channels) override;
	virtual void start(float *in_out_buf, int in_out_buf_size, float *in_in_buf, int in_in_buf_size) override;

public:
	virtual const char *get_name() const override {
		return "AudioWorklet";
	}

	virtual void lock() override {}
	virtual void unlock() override {}

	static AudioDriverWorklet *get_singleton() { return singleton; }

	AudioDriverWorklet() { singleton = this; }
};

#endif // THREADS_ENABLED

class AudioDriverScriptProcessor : public AudioDriverWeb {
private:
	static void _process_callback();

	static AudioDriverScriptProcessor *singleton;

protected:
	virtual Error create(int &in_buffer_size, int in_output_channels) override;
	virtual void start(float *in_out_buf, int in_out_buf_size, float *in_in_buf, int in_in_buf_size) override;

public:
	virtual const char *get_name() const override { return "ScriptProcessor"; }

	virtual void lock() override {}
	virtual void unlock() override {}

	static AudioDriverScriptProcessor *get_singleton() { return singleton; }

	AudioDriverScriptProcessor() { singleton = this; }
};
