/**************************************************************************/
/*  audio_driver_dummy.h                                                  */

#pragma once

#include "core/containers/safe_refcount.h"
#include "core/os/mutex.h"
#include "core/os/thread.h"
#include "systems/audio/audio_driver.h"

class AudioDriverDummy : public AudioDriver {
	Thread thread;
	Mutex mutex;

	int32_t *samples_in = nullptr;

	static void thread_func(void *in_udata);

	uint32_t buffer_frames = 4096;
	int32_t mix_rate = -1;
	SpeakerMode speaker_mode = SPEAKER_MODE_STEREO;

	int channels;

	SafeFlag active;
	SafeFlag exit_thread;

	bool use_threads = true;

	static AudioDriverDummy *singleton;

public:
	virtual const char *get_name() const override {
		return "Dummy";
	}

	virtual Error init() override;
	virtual void start() override;
	virtual int get_mix_rate() const override;
	virtual SpeakerMode get_speaker_mode() const override;

	virtual void lock() override;
	virtual void unlock() override;
	virtual void finish() override;

	void set_use_threads(bool in_use_threads);
	void set_speaker_mode(SpeakerMode in_mode);
	void set_mix_rate(int in_rate);

	uint32_t get_channels() const;

	void mix_audio(int in_frames, int32_t *in_buffer_arg);

	static AudioDriverDummy *get_dummy_singleton() { return singleton; }

	AudioDriverDummy();
	~AudioDriverDummy() {}
};
