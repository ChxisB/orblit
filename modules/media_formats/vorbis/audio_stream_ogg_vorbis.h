/**************************************************************************/
/*  audio_stream_ogg_vorbis.h                                             */

#pragma once

#include "core/variant/variant.h"
#include "scene/resources/audio/audio_stream.h"

#include "modules/media_formats/ogg/ogg_packet_sequence.h"

#include <vorbis/codec.h>

class AudioStreamOggVorbis;

class AudioStreamPlaybackOggVorbis : public AudioStreamPlaybackResampled {
	ORBLIT_CLASS(AudioStreamPlaybackOggVorbis, AudioStreamPlaybackResampled);

	uint32_t frames_mixed = 0;
	bool active = false;
	bool looping_override = false;
	bool looping = false;
	int loops = 0;

	enum {
		FADE_SIZE = 256
	};
	AudioFrame loop_fade[FADE_SIZE];
	int loop_fade_remaining = FADE_SIZE;

	vorbis_info info;
	vorbis_comment comment;
	vorbis_dsp_state dsp_state;
	vorbis_block block;

	bool info_is_allocated = false;
	bool comment_is_allocated = false;
	bool dsp_state_is_allocated = false;
	bool block_is_allocated = false;

	bool ready = false;

	bool have_samples_left = false;
	bool have_packets_left = false;

	friend class AudioStreamOggVorbis;

	Ref<OggPacketSequence> vorbis_data;
	Ref<OggPacketSequencePlayback> vorbis_data_playback;
	Ref<AudioStreamOggVorbis> vorbis_stream;

	bool _is_sample = false;
	Ref<AudioSamplePlayback> sample_playback;

	int _mix_frames(AudioFrame *in_buffer_arg, int in_frames);
	int _mix_frames_vorbis(AudioFrame *in_buffer_arg, int in_frames);

	// Allocates vorbis data structures. Returns true upon success, false on failure.
	bool _alloc_vorbis();

protected:
	virtual int _mix_internal(AudioFrame *in_buffer_arg, int in_frames) override;
	virtual float get_stream_sampling_rate() override;

public:
	virtual void start(double in_from_pos = 0.0) override;
	virtual void stop() override;
	virtual bool is_playing() const override;

	virtual int get_loop_count() const override; //times it looped

	virtual double get_playback_position() const override;
	virtual void seek(double in_time) override;

	virtual void tag_used_streams() override;

	virtual void set_parameter(const StringName &in_name_arg, const Variant &in_value) override;
	virtual Variant get_parameter(const StringName &in_name_arg) const override;

	virtual void set_is_sample(bool in_is_sample) override;
	virtual bool get_is_sample() const override;
	virtual Ref<AudioSamplePlayback> get_sample_playback() const override;
	virtual void set_sample_playback(const Ref<AudioSamplePlayback> &in_playback) override;

	AudioStreamPlaybackOggVorbis() {}
	~AudioStreamPlaybackOggVorbis();
};

class AudioStreamOggVorbis : public AudioStream {
	ORBLIT_CLASS(AudioStreamOggVorbis, AudioStream);
	OBJ_SAVE_TYPE(AudioStream); // Saves derived classes with common type so they can be interchanged.
	RES_BASE_EXTENSION("oggvorbisstr");

	friend class AudioStreamPlaybackOggVorbis;

	int channels = 1;
	double length = 0.0;
	bool loop = false;
	double loop_offset = 0.0;

	// Performs a seek to the beginning of the stream, should not be called during playback!
	// Also causes allocation and deallocation.
	void maybe_update_info();

	Ref<OggPacketSequence> packet_sequence;

	double bpm = 0;
	int beat_count = 0;
	int bar_beats = 4;
	Dictionary tags;

protected:
	static void register_members();

public:
	static Ref<AudioStreamOggVorbis> load_from_file(const String &in_path);
	static Ref<AudioStreamOggVorbis> load_from_buffer(const Vector<uint8_t> &in_stream_data);

	void set_loop(bool in_enable);
	virtual bool has_loop() const override;

	void set_loop_offset(double in_seconds);
	double get_loop_offset() const;

	void set_bpm(double in_bpm);
	virtual double get_bpm() const override;

	void set_beat_count(int in_beat_count);
	virtual int get_beat_count() const override;

	void set_bar_beats(int in_bar_beats);
	virtual int get_bar_beats() const override;

	void set_tags(const Dictionary &in_tags);
	virtual Dictionary get_tags() const override;

	virtual Ref<AudioStreamPlayback> instantiate_playback() override;

	void set_packet_sequence(Ref<OggPacketSequence> in_packet_sequence);
	Ref<OggPacketSequence> get_packet_sequence() const;

	virtual double get_length() const override; //if supported, otherwise return 0

	virtual bool is_monophonic() const override;

	virtual void get_parameter_list(List<Parameter> *out_parameters) override;

	virtual bool can_be_sampled() const override {
		return true;
	}
	virtual Ref<AudioSample> generate_sample() const override;
};
