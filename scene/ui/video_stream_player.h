/**************************************************************************/
/*  video_stream_player.h                                                 */

#pragma once

#include "scene/resources/video_stream.h"
#include "scene/ui/control.h"
#include "systems/audio/audio_rb_resampler.h"

class VideoStreamPlayer : public Control {
	ORBLIT_CLASS(VideoStreamPlayer, Control);

	Ref<VideoStreamPlayback> playback;
	Ref<VideoStream> stream;

	int sp_get_channel_count() const;
	bool mix(AudioFrame *in_buffer_arg, int in_frames);

	Ref<Texture2D> texture;
	Size2 texture_size;
	void texture_changed(const Ref<Texture2D> &in_texture);

	AudioRBResampler resampler;
	Vector<AudioFrame> mix_buffer;
	int wait_resampler = 0;
	int wait_resampler_limit = 2;

	bool paused = false;
	bool paused_from_tree = false;
	bool autoplay = false;
	float volume = 1.0;
	float speed_scale = 1.0;
	bool expand = false;
	bool loop = false;
	bool first_frame = false;
	int buffering_ms = 500;
	int audio_track = 0;
	int bus_index = 0;

	StringName bus;

	void _mix_audio();
	static int _audio_mix_callback(void *in_udata, const float *in_data_arg, int in_frames);
	static void _mix_audios(void *in_self);

protected:
	static void register_members();
	void _notification(int in_notification);

public:
	Size2 get_minimum_size() const override;
	void set_expand(bool in_expand);
	bool has_expand() const;

	Ref<Texture2D> get_video_texture() const;

	void set_stream(const Ref<VideoStream> &in_stream);
	Ref<VideoStream> get_stream() const;

	void play();
	void stop();
	bool is_playing() const;

	void set_loop(bool in_loop);
	bool has_loop() const;

	void set_paused(bool in_paused);
	bool is_paused() const;

	void set_volume(float in_vol);
	float get_volume() const;

	void set_volume_db(float in_db);
	float get_volume_db() const;

	void set_speed_scale(float in_speed_scale);
	float get_speed_scale() const;

	String get_stream_name() const;
	double get_stream_length() const;
	double get_stream_position() const;
	void set_stream_position(double in_position);

	void set_autoplay(bool in_enable);
	bool has_autoplay() const;

	void set_audio_track(int in_track);
	int get_audio_track() const;

	void set_buffering_msec(int in_msec);
	int get_buffering_msec() const;

	void set_bus(const StringName &in_bus);
	StringName get_bus() const;

	~VideoStreamPlayer();
};
