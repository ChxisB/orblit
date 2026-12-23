/**************************************************************************/
/*  theora_media.cpp                                                      */

#include "theora_media.h"

#include <cstdio>

bool TheoraOggReader::open(const String &in_path) {
	file = FileAccess::open(in_path, FileAccess::READ);
	if (file.is_null()) {
		return false;
	}
	ogg_sync_init(&sync);
	return true;
}

void TheoraOggReader::close() {
	ogg_sync_clear(&sync);
	file.unref();
}

bool TheoraOggReader::fill() {
	const long block = 4096;
	char *buffer = ogg_sync_buffer(&sync, block);
	const uint64_t bytes = file->get_buffer((uint8_t *)buffer, block);
	ogg_sync_wrote(&sync, bytes);
	return bytes != 0;
}

bool TheoraOggReader::take_page(ogg_page &r_page) {
	return ogg_sync_pageout(&sync, &r_page) > 0;
}

bool TheoraOggReader::read_page(ogg_page &r_page) {
	while (!take_page(r_page)) {
		if (!fill()) {
			return false;
		}
	}
	return true;
}

void TheoraOggReader::seek(int64_t in_position) {
	file->seek(in_position);
	ogg_sync_reset(&sync);
}

int64_t TheoraOggReader::get_position() const {
	return file->get_position() - sync.fill + sync.returned;
}

void TheoraVideoTrack::take_headers() {
	ogg_packet packet;
	// The format allows more than three header packets but requires three.
	while (headers < 3 && ogg_stream_packetout(&stream, &packet) > 0) {
		if (th_decode_headerin(&info, &comment, &setup, &packet) > 0) {
			headers++;
		}
	}
}

void TheoraVideoTrack::start_decoder() {
	decoder = th_decode_alloc(&info, setup);
	th_setup_free(setup);
	setup = nullptr;
}

void TheoraVideoTrack::set_granule(ogg_int64_t in_granule) {
	th_decode_ctl(decoder, TH_DECCTL_SET_GRANPOS, &in_granule, sizeof(in_granule));
}

TheoraPicture TheoraVideoTrack::decode(ogg_packet &in_packet, double &r_time) {
	if (in_packet.granulepos >= 0) {
		set_granule(in_packet.granulepos);
	}
	ogg_int64_t granule = 0;
	const int result = th_decode_packetin(decoder, &in_packet, &granule);
	if (result != 0 && result != TH_DUPFRAME) {
		return TheoraPicture::NONE;
	}
	r_time = th_granule_time(decoder, granule);
	return result == TH_DUPFRAME ? TheoraPicture::REPEAT : TheoraPicture::NEW;
}

void TheoraVideoTrack::rewind() {
	ogg_stream_reset(&stream);
	ended = false;
}

void TheoraVideoTrack::release() {
	th_decode_free(decoder);
	th_setup_free(setup);
	th_comment_clear(&comment);
	th_info_clear(&info);
	ogg_stream_clear(&stream);
	decoder = nullptr;
	setup = nullptr;
	headers = 0;
	present = false;
	ended = false;
}

void TheoraAudioTrack::take_headers() {
	ogg_packet packet;
	while (headers < 3 && ogg_stream_packetout(&stream, &packet) > 0) {
		if (vorbis_synthesis_headerin(&info, &comment, &packet) == 0) {
			headers++;
		}
	}
}

void TheoraAudioTrack::start_decoder() {
	vorbis_synthesis_init(&dsp, &info);
	vorbis_block_init(&dsp, &block);
	mix_buffer.resize(MIN(info.channels, 8) * 1024);
}

bool TheoraAudioTrack::flush(VideoStreamPlayback::AudioMixCallback in_mix, void *in_userdata) {
	if (pending_end == 0) {
		return true;
	}
	pending_start += in_mix(in_userdata, &mix_buffer[pending_start * info.channels], pending_end - pending_start);
	if (pending_start != pending_end) {
		return false;
	}
	pending_start = 0;
	pending_end = 0;
	return true;
}

bool TheoraAudioTrack::take_samples() {
	float **pcm = nullptr;
	const int ready = vorbis_synthesis_pcmout(&dsp, &pcm);
	if (ready <= 0) {
		return false;
	}
	const int channels = info.channels;
	const int frames = MIN(int(mix_buffer.size()) / channels, ready);
	for (int i = 0; i < frames * channels; i++) {
		mix_buffer[i] = pcm[i % channels][i / channels];
	}
	vorbis_synthesis_read(&dsp, frames);
	pending_end = frames;
	return true;
}

bool TheoraAudioTrack::decode_packet() {
	ogg_packet packet;
	if (ogg_stream_packetout(&stream, &packet) <= 0) {
		return false;
	}
	if (vorbis_synthesis(&block, &packet) == 0) {
		vorbis_synthesis_blockin(&dsp, &block);
	}
	return true;
}

void TheoraAudioTrack::rewind() {
	if (present) {
		ogg_stream_reset(&stream);
		vorbis_synthesis_restart(&dsp);
	}
	ended = false;
	pending_start = 0;
	pending_end = 0;
}

void TheoraAudioTrack::release() {
	vorbis_block_clear(&block);
	vorbis_dsp_clear(&dsp);
	vorbis_comment_clear(&comment);
	vorbis_info_clear(&info);
	ogg_stream_clear(&stream);
	mix_buffer.reset();
	pending_start = 0;
	pending_end = 0;
	headers = 0;
	present = false;
	ended = false;
}

void TheoraMedia::_open_stream(ogg_page &in_page, int &io_tracks_to_skip) {
	ogg_stream_state candidate;
	// A first page need not hold a whole packet.
	ogg_packet packet = {};
	ogg_stream_init(&candidate, ogg_page_serialno(&in_page));
	ogg_stream_pagein(&candidate, &in_page);
	ogg_stream_packetout(&candidate, &packet);

	if (!video.present && th_decode_headerin(&video.info, &video.comment, &video.setup, &packet) >= 0) {
		video.stream = candidate;
		video.headers = 1;
		video.present = true;
		return;
	}
	if (!audio.present && vorbis_synthesis_headerin(&audio.info, &audio.comment, &packet) >= 0) {
		if (io_tracks_to_skip == 0) {
			audio.stream = candidate;
			audio.headers = 1;
			audio.present = true;
			return;
		}
		io_tracks_to_skip--;
		vorbis_info_clear(&audio.info);
		vorbis_comment_clear(&audio.comment);
		vorbis_info_init(&audio.info);
		vorbis_comment_init(&audio.comment);
	}
	ogg_stream_clear(&candidate);
}

// Every stream opens with a first page of its own, before any other page.
void TheoraMedia::_find_streams(int in_audio_track) {
	int tracks_to_skip = in_audio_track;
	ogg_page page;
	while (reader.fill()) {
		while (reader.take_page(page)) {
			if (!ogg_page_bos(&page)) {
				_queue_page(page);
				return;
			}
			_open_stream(page, tracks_to_skip);
		}
	}
}

// A stream takes only the pages that carry its serial number.
static void _theora_queue(ogg_stream_state &io_stream, bool &r_ended, ogg_page &in_page) {
	ogg_stream_pagein(&io_stream, &in_page);
	r_ended = r_ended || io_stream.e_o_s;
}

void TheoraMedia::_queue_page(ogg_page &in_page) {
	_theora_queue(video.stream, video.ended, in_page);
	if (audio.present) {
		_theora_queue(audio.stream, audio.ended, in_page);
	}
}

bool TheoraMedia::_is_missing_headers() const {
	return video.headers < 3 || (audio.present && audio.headers < 3);
}

bool TheoraMedia::read_headers(int in_audio_track) {
	th_info_init(&video.info);
	th_comment_init(&video.comment);
	vorbis_info_init(&audio.info);
	vorbis_comment_init(&audio.comment);

	_find_streams(in_audio_track);
	if (!video.present) {
		return false;
	}

	video.take_headers();
	audio.take_headers();
	while (_is_missing_headers()) {
		ogg_page page;
		if (!reader.read_page(page)) {
			fprintf(stderr, "End of file while searching for codec headers.\n");
			break;
		}
		_queue_page(page);
		video.take_headers();
		audio.take_headers();
	}

	video.present = video.headers == 3;
	if (audio.headers != 3) {
		audio.release();
	} else {
		audio.present = true;
	}
	return video.present;
}

void TheoraMedia::start_decoders() {
	video.start_decoder();
	frame_duration = (double)video.info.fps_denominator / video.info.fps_numerator;
	if (audio.present) {
		audio.start_decoder();
	}
}

double TheoraMedia::_page_time(ogg_page &in_page) {
	const ogg_int64_t granule = ogg_page_granulepos(&in_page);
	const int serial = ogg_page_serialno(&in_page);
	if (audio.present && serial == audio.stream.serialno) {
		return vorbis_granule_time(&audio.dsp, granule);
	}
	if (serial == video.stream.serialno) {
		return th_granule_time(video.decoder, granule);
	}
	return -1;
}

void TheoraMedia::measure() {
	data_offset = reader.get_position();
	data_size = reader.get_length() - data_offset;

	reader.seek(_find_end_point().position);
	length = 0;
	ogg_page page;
	while (reader.read_page(page)) {
		// A page without a whole frame reports -1, and a cut off file ends early.
		length = MAX(length, _page_time(page));
	}
}

bool TheoraMedia::feed_pages() {
	bool fed = false;
	while (!fed) {
		ogg_page page;
		while (reader.take_page(page)) {
			_queue_page(page);
			fed = true;
		}
		if (!fed && !reader.fill()) {
			break;
		}
	}
	return fed;
}

void TheoraMedia::rewind_tracks() {
	video.rewind();
	audio.rewind();
}

void TheoraMedia::release() {
	video.release();
	audio.release();
	reader.close();
}
