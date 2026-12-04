/**************************************************************************/
/*  audio_stream_wav.h                                                    */

#pragma once

#include "scene/resources/audio/audio_stream.h"
#include "scene/resources/audio/wav_codecs.h"

class AudioStreamPlaybackWAV;

// A sample held in memory: raw 8 or 16 bit PCM, IMA ADPCM or QOA. Loading a
// .wav file converts it into one of these formats.
class AudioStreamWAV : public AudioStream {
	ORBLIT_CLASS(AudioStreamWAV, AudioStream);
	RES_BASE_EXTENSION("sample")

public:
	enum Format {
		FORMAT_8_BITS,
		FORMAT_16_BITS,
		FORMAT_IMA_ADPCM,
		FORMAT_QOA,
	};

	// Keep the ResourceImporterWAV `edit/loop_mode` enum hint in sync with these options.
	enum LoopMode {
		LOOP_DISABLED,
		LOOP_FORWARD,
		LOOP_PINGPONG,
		LOOP_BACKWARD
	};

private:
	friend class AudioStreamPlaybackWAV;

	Format format = FORMAT_8_BITS;
	LoopMode loop_mode = LOOP_DISABLED;
	bool stereo = false;
	int64_t loop_begin = 0;
	int64_t loop_end = 0;
	uint32_t mix_rate = 44100;
	TightLocalVector<uint8_t, uint64_t> data;

	Dictionary tags;

	// Number of frames in the data, counting a stereo pair as one frame.
	uint64_t get_frame_count() const;

protected:
	static void register_members();

public:
	// Decodes a .wav file held in memory. `options` takes the keys of the WAV importer
	// (`edit/*`, `force/*` and `compress/mode`) and returns null when the file is not usable.
	static Ref<AudioStreamWAV> load_from_buffer(const Vector<uint8_t> &in_stream_data, const Dictionary &in_options);
	static Ref<AudioStreamWAV> load_from_file(const String &in_path, const Dictionary &in_options);

	void set_format(Format in_format_arg);
	Format get_format() const;

	void set_loop_mode(LoopMode in_loop_mode);
	LoopMode get_loop_mode() const;

	void set_loop_begin(int in_frame_arg);
	int get_loop_begin() const;

	void set_loop_end(int in_frame_arg);
	int get_loop_end() const;

	void set_mix_rate(int in_hz);
	int get_mix_rate() const;

	void set_stereo(bool in_enable);
	bool is_stereo() const;

	void set_tags(const Dictionary &in_tags);
	virtual Dictionary get_tags() const override;

	virtual double get_length() const override;

	virtual bool is_monophonic() const override;

	void set_data(const Vector<uint8_t> &in_data_arg);
	Vector<uint8_t> get_data() const;

	Error save_to_wav(const String &in_path);

	virtual Ref<AudioStreamPlayback> instantiate_playback() override;

	virtual bool can_be_sampled() const override {
		return true;
	}
	virtual Ref<AudioSample> generate_sample() const override;
};

DECLARE_VARIANT_ENUM(AudioStreamWAV::Format)
DECLARE_VARIANT_ENUM(AudioStreamWAV::LoopMode)

// Plays an AudioStreamWAV. `offset` is the frame being played and `sign` the
// direction, so a loop that bounces only has to flip `sign`.
class AudioStreamPlaybackWAV : public AudioStreamPlaybackResampled {
	ORBLIT_CLASS(AudioStreamPlaybackWAV, AudioStreamPlaybackResampled);
	friend class AudioStreamWAV;

	// The frames one mix call may play and how it wraps at their edges.
	struct Window {
		int64_t length = 0;
		int64_t begin_limit = 0;
		int64_t end_limit = 0;
		AudioStreamWAV::LoopMode loop_mode = AudioStreamWAV::LOOP_DISABLED;
		int64_t loop_begin = 0;
		int64_t loop_end = 0;
	};

	Ref<AudioStreamWAV> base;
	WavCodecs::ImaAdpcmDecoder ima;
	WavCodecs::QoaDecoder qoa;

	int64_t offset = 0;
	int8_t sign = 1;
	bool active = false;

	bool as_sample = false;
	Ref<AudioSamplePlayback> sample_playback;

	Window make_window() const;
	void handle_backward_edge(const Window &in_window);
	void handle_forward_edge(const Window &in_window);

	// Writes `in_count` frames from `offset` and moves `offset` past them.
	template <bool IsStereo>
	void decode_frames(AudioFrame *out_frames, int in_count);

protected:
	virtual int _mix_internal(AudioFrame *in_buffer_arg, int in_frames) override;
	virtual float get_stream_sampling_rate() override;

public:
	virtual void start(double in_from_pos = 0.0) override;
	virtual void stop() override;
	virtual bool is_playing() const override;

	virtual int get_loop_count() const override;

	virtual double get_playback_position() const override;
	virtual void seek(double in_time) override;

	virtual void tag_used_streams() override;

	virtual void set_is_sample(bool in_is_sample) override;
	virtual bool get_is_sample() const override;
	virtual Ref<AudioSamplePlayback> get_sample_playback() const override;
	virtual void set_sample_playback(const Ref<AudioSamplePlayback> &in_playback) override;
};
