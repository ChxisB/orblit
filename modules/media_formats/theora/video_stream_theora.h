/**************************************************************************/
/*  video_stream_theora.h                                                 */

#pragma once

#include "theora_media.h"

#include "core/io/resource_loader.h"

class ImageTexture;

class VideoStreamPlaybackTheora : public VideoStreamPlayback {
	ORBLIT_CLASS(VideoStreamPlaybackTheora, VideoStreamPlayback);

	// The picture being decoded and when it is due. A seek starts it over.
	struct Progress {
		bool picture_ready = false;
		bool picture_repeats = false;
		bool video_done = false;
		bool audio_done = false;
		double next_time = 0;
		double shown_time = -1;
	};

	TheoraMedia media;
	Progress progress;
	Ref<ImageTexture> texture;
	Vector<uint8_t> frame_data;
	Rect2i region;
	double time = 0;
	double delay_compensation = 0;
	int audio_track = 0;
	bool playing = false;
	bool paused = false;

	void _restart_progress();
	void _prepare_picture();
	void _decode_until(double in_clock);
	bool _mix_audio();
	void _decode_video(double in_clock);
	void _show_due_picture(double in_clock);
	void _draw_picture();
	double get_time() const;

public:
	virtual void play() override;
	virtual void stop() override;
	virtual bool is_playing() const override;

	virtual void set_paused(bool in_paused) override;
	virtual bool is_paused() const override;

	virtual double get_length() const override;

	virtual double get_playback_position() const override;
	virtual void seek(double in_time) override;

	void set_file(const String &in_file);

	virtual Ref<Texture2D> get_texture() const override;
	virtual void update(double in_delta_arg) override;

	virtual int get_channels() const override;
	virtual int get_mix_rate() const override;

	virtual void set_audio_track(int in_idx_arg) override;

	VideoStreamPlaybackTheora();
};

class VideoStreamTheora : public VideoStream {
	ORBLIT_CLASS(VideoStreamTheora, VideoStream);

public:
	Ref<VideoStreamPlayback> instantiate_playback() override;
};

class ResourceFormatLoaderTheora : public ResourceFormatLoader {
	ORBLIT_SOFTCLASS(ResourceFormatLoaderTheora, ResourceFormatLoader);

public:
	virtual Ref<Resource> load(const String &in_path, const String &in_original_path = "", Error *out_error_arg = nullptr, bool in_use_sub_threads = false, float *out_progress = nullptr, CacheMode in_cache_mode = CACHE_MODE_REUSE) override;
	virtual void get_recognized_extensions(List<String> *in_extensions) const override;
	virtual bool handles_type(const String &in_type_arg) const override;
	virtual String get_resource_type(const String &in_path) const override;
};
