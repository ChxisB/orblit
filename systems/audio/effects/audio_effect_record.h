/**************************************************************************/
/*  audio_effect_record.h                                                 */

#pragma once

#include "core/containers/safe_refcount.h"
#include "core/os/thread.h"
#include "scene/resources/audio/audio_stream_wav.h"
#include "systems/audio/audio_effect.h"

class AudioEffectRecord;

// Copies the audio of a bus into a ring buffer on the audio thread. A worker
// thread empties the ring into a growing array, so the audio thread never
// allocates while it mixes.
class AudioEffectRecordInstance : public AudioEffectInstance {
	ORBLIT_CLASS(AudioEffectRecordInstance, AudioEffectInstance);
	friend class AudioEffectRecord;

	SafeFlag recording;
	Thread worker;

	Vector<AudioFrame> ring;
	// Needs a ring size that is a power of two, so an index wraps with a mask.
	unsigned int ring_mask = 0;
	// Frame counters grow without bound and wrap around. Only their difference is meaningful.
	SafeNumeric<unsigned int> frames_written;
	unsigned int frames_read = 0;

	// Interleaved left and right samples, in the order they were mixed.
	Vector<float> recording_data;

	void drain_ring();
	void run_worker();

public:
	// Clears the old recording and starts the worker.
	void start();
	// Stops the worker and keeps every frame the audio thread has written so far.
	void stop();
	virtual void process(const AudioFrame *in_src_frames, AudioFrame *in_dst_frames, int in_frame_count) override;
	// A recorder must keep running while the bus is silent, or the recording would skip the gaps.
	virtual bool process_silence() const override;
};

class AudioEffectRecord : public AudioEffect {
	ORBLIT_CLASS(AudioEffectRecord, AudioEffect);

	// How much audio the ring holds while the worker is slow to wake up.
	enum {
		RING_BUFFER_MS = 1500
	};

	Ref<AudioEffectRecordInstance> current_instance;
	AudioStreamWAV::Format format = AudioStreamWAV::FORMAT_16_BITS;

protected:
	static void register_members();

public:
	// Starts a recorder for a bus. A new instance replaces the old one, so the
	// old recording stops and a recording in progress does not carry over.
	Ref<AudioEffectInstance> instantiate() override;
	void set_recording_active(bool in_record);
	bool is_recording_active() const;
	void set_format(AudioStreamWAV::Format in_format);
	AudioStreamWAV::Format get_format() const;
	// Returns null when nothing was recorded.
	Ref<AudioStreamWAV> get_recording() const;
	~AudioEffectRecord();
};
