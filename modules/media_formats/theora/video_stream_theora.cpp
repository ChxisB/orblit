/**************************************************************************/
/*  video_stream_theora.cpp                                               */

#include "video_stream_theora.h"

#include "core/config/project_settings.h"
#include "core/io/image.h"
#include "scene/resources/image_texture.h"

#include <plugins/misc/yuv2rgb.h>

void VideoStreamPlaybackTheora::set_file(const String &in_file) {
	RETURN_IF(playing);
	media.release();
	RETURN_IF_MSG(!media.reader.open(in_file), "Cannot open file '" + in_file + "'.");
	if (!media.read_headers(audio_track)) {
		media.release();
		RETURN_AFTER_ERROR_MSG("File '" + in_file + "' has no video stream.");
	}
	media.start_decoders();
	_prepare_picture();
	media.measure();
	_restart_progress();
	seek(0);
}

void VideoStreamPlaybackTheora::_prepare_picture() {
	const th_info &info = media.video.info;
	region = Rect2i(info.pic_x, info.pic_y, info.pic_width, info.pic_height);
	texture->set_image(Image::create_empty(region.size.x, region.size.y, false, Image::FORMAT_RGBA8));
	frame_data.resize(region.size.x * region.size.y * 4);
}

void VideoStreamPlaybackTheora::_restart_progress() {
	progress = Progress();
	progress.audio_done = !media.audio.present;
}

void VideoStreamPlaybackTheora::update(double in_delta_arg) {
	if (!media.reader.is_open() || !playing || paused) {
		return;
	}

	time += in_delta_arg;
	const double clock = get_time();
	_decode_until(clock);

	if (!progress.picture_ready && progress.video_done && progress.audio_done) {
		stop();
		return;
	}
	_show_due_picture(clock);
}

// Decodes until the mixer takes no more and the next picture is known, or the
// file ends.
void VideoStreamPlaybackTheora::_decode_until(double in_clock) {
	bool mixer_full = false;
	while ((!mixer_full && !progress.audio_done) || (!progress.picture_ready && !progress.video_done)) {
		if (!mixer_full && !progress.audio_done) {
			mixer_full = _mix_audio();
		}
		_decode_video(in_clock);
		if ((!progress.picture_ready || !mixer_full) && !media.feed_pages()) {
			media.audio.ended = true;
			media.video.ended = true;
			break;
		}
	}
}

// Sends decoded audio to the mixer. True once it takes no more.
bool VideoStreamPlaybackTheora::_mix_audio() {
	while (media.audio.flush(mix_callback, mix_udata)) {
		if (!media.audio.take_samples() && !media.audio.decode_packet()) {
			progress.audio_done = media.audio.ended;
			return false;
		}
	}
	return true;
}

// Decodes queued packets until a picture is due after the clock.
void VideoStreamPlaybackTheora::_decode_video(double in_clock) {
	ogg_packet packet;
	while (!progress.picture_ready && !progress.video_done) {
		if (ogg_stream_packetout(&media.video.stream, &packet) <= 0) {
			progress.video_done = media.video.ended;
			break;
		}
		double picture_time = 0;
		const TheoraPicture picture = media.video.decode(packet, picture_time);
		if (picture == TheoraPicture::NONE) {
			continue;
		}
		progress.next_time = picture_time;
		if (picture_time > in_clock) {
			progress.picture_repeats = picture == TheoraPicture::REPEAT;
			progress.picture_ready = true;
		}
	}
}

// The next picture waits until the one on screen has had its time.
void VideoStreamPlaybackTheora::_show_due_picture(double in_clock) {
	if (!progress.picture_ready || in_clock < progress.shown_time) {
		return;
	}
	if (!progress.picture_repeats) {
		_draw_picture();
	}
	progress.picture_repeats = false;
	progress.picture_ready = false;
	progress.shown_time = progress.next_time;
}

void VideoStreamPlaybackTheora::_draw_picture() {
	th_ycbcr_buffer yuv;
	th_decode_ycbcr_out(media.video.decoder, yuv);

	// Chroma has half the columns in 4:2:2 and 4:2:0, and half the rows in 4:2:0.
	const th_pixel_fmt format = media.video.info.pixel_fmt;
	const int column_shift = format == TH_PF_444 ? 0 : 1;
	const int row_shift = format == TH_PF_420 ? 1 : 0;
	const int luma = region.position.y * yuv[0].stride + region.position.x;
	const int chroma = (region.position.y >> row_shift) * yuv[1].stride + (region.position.x >> column_shift);

	const auto convert = format == TH_PF_444 ? yuv444_2_rgb8888 : (format == TH_PF_422 ? yuv422_2_rgb8888 : yuv420_2_rgb8888);
	convert(frame_data.ptrw(), yuv[0].data + luma, yuv[1].data + chroma, yuv[2].data + chroma, region.size.x, region.size.y, yuv[0].stride, yuv[1].stride, region.size.x << 2);

	// The image shares the pixel buffer instead of copying it.
	texture->update(Image::create_from_data(region.size.x, region.size.y, false, Image::FORMAT_RGBA8, frame_data));
}

void VideoStreamPlaybackTheora::seek(double in_time) {
	if (!media.reader.is_open() || in_time >= media.length) {
		return;
	}

	_restart_progress();
	media.rewind_tracks();
	const TheoraSeekPoint point = media.find_seek_point(in_time);
	media.reader.seek(point.position);
	time = in_time;

	double picture_time = 0;
	if (!media.skip_to(in_time, point, picture_time)) {
		return;
	}
	if (is_playing()) {
		_draw_picture();
		progress.shown_time = picture_time;
	} else {
		progress.next_time = progress.shown_time;
		progress.picture_ready = true;
	}
}

void VideoStreamPlaybackTheora::play() {
	if (playing) {
		return;
	}

	playing = true;
	delay_compensation = (double)GET_PROJECT_SETTING("audio/video/video_delay_compensation_ms") / 1000.0;
}

void VideoStreamPlaybackTheora::stop() {
	playing = false;
	seek(0);
}

bool VideoStreamPlaybackTheora::is_playing() const {
	return playing;
}

void VideoStreamPlaybackTheora::set_paused(bool in_paused) {
	paused = in_paused;
}

bool VideoStreamPlaybackTheora::is_paused() const {
	return paused;
}

double VideoStreamPlaybackTheora::get_time() const {
	// FIXME: the mixer's output latency belongs here too. Subtracting it broke
	// playback once the latency stopped reading as zero.
	return time - delay_compensation;
}

double VideoStreamPlaybackTheora::get_playback_position() const {
	return get_time();
}

double VideoStreamPlaybackTheora::get_length() const {
	return media.length;
}

Ref<Texture2D> VideoStreamPlaybackTheora::get_texture() const {
	return texture;
}

int VideoStreamPlaybackTheora::get_channels() const {
	return media.audio.info.channels;
}

int VideoStreamPlaybackTheora::get_mix_rate() const {
	return media.audio.info.rate;
}

void VideoStreamPlaybackTheora::set_audio_track(int in_idx_arg) {
	audio_track = in_idx_arg;
}

VideoStreamPlaybackTheora::VideoStreamPlaybackTheora() {
	texture.instantiate();
}
