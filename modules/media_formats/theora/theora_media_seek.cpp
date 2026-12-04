/**************************************************************************/
/*  theora_media_seek.cpp                                                 */

#include "theora_media.h"

// Backtracking by less than this is not worth a second pass.
static constexpr int64_t THEORA_BACKTRACK_BYTES = 512 * 1024;

struct TheoraMedia::SeekSearch {
	// Looks for one stream's last granule position before a target.
	struct Track {
		int serial = 0;
		ogg_int64_t target = 0;
		ogg_int64_t granule = -1;
		// Reading from here yields that granule position.
		int64_t position = 0;
		int64_t previous_page = 0;
		bool done = false;

		// True when the first page seen is already past the target.
		bool visit(ogg_int64_t in_granule, int64_t in_position) {
			bool too_late = false;
			if (in_granule >= target) {
				done = true;
				too_late = granule < 0;
			} else {
				position = previous_page;
				granule = in_granule;
			}
			previous_page = in_position;
			return too_late;
		}
	};

	// The video stream, then the audio stream when there is one.
	Track tracks[2];
	int track_count = 1;
	int64_t start = 0;
	double target_time = 0;
	double backtrack_time = 0;

	[[nodiscard]] bool is_done() const {
		return tracks[0].done && (track_count == 1 || tracks[1].done);
	}
};

TheoraMedia::SeekSearch TheoraMedia::_new_search(int64_t in_start) const {
	SeekSearch search;
	search.start = in_start;
	search.tracks[0].serial = video.stream.serialno;
	search.tracks[1].serial = audio.stream.serialno;
	search.tracks[0].position = in_start;
	search.tracks[1].position = in_start;
	search.track_count = audio.present ? 2 : 1;
	return search;
}

TheoraSeekPoint TheoraMedia::_find_end_point() {
	SeekSearch search = _new_search(MAX(data_size - THEORA_BACKTRACK_BYTES, data_offset));
	search.tracks[0].target = INT64_MAX;
	search.tracks[1].target = INT64_MAX;
	return _run(search);
}

// Decoding has to start at the keyframe before the time. Only the longest
// gap between keyframes is known, and the mean bitrate gives a first guess
// at its place. Bisecting would still need long linear scans.
TheoraSeekPoint TheoraMedia::find_seek_point(double in_time) {
	const int shift = video.info.keyframe_granule_shift;
	const int64_t frame = (int64_t)(in_time / frame_duration);
	const int64_t video_target = MAX(1LL, frame - (1LL << shift)) << shift;
	const int64_t start = MAX(((video_target >> shift) - 1) * frame_duration * data_size / length, data_offset);

	SeekSearch search = _new_search(start);
	search.tracks[0].target = video_target;
	search.target_time = th_granule_time(video.decoder, video_target);
	if (audio.present) {
		const int64_t audio_target = frame * frame_duration * audio.info.rate;
		search.tracks[1].target = audio_target;
		search.target_time = MIN(search.target_time, vorbis_granule_time(&audio.dsp, audio_target));
	}
	return _run(search);
}

void TheoraMedia::_visit(SeekSearch &io_search, ogg_page &in_page, int64_t in_position) {
	const ogg_int64_t granule = ogg_page_granulepos(&in_page);
	if (granule < 0) {
		return;
	}
	const int serial = ogg_page_serialno(&in_page);
	for (int i = 0; i < io_search.track_count; i++) {
		SeekSearch::Track &track = io_search.tracks[i];
		if (!track.done && track.serial == serial && track.visit(granule, in_position)) {
			// The extra second helps to catch the start of the page.
			io_search.backtrack_time = MAX(io_search.backtrack_time, 1 + _page_time(in_page) - io_search.target_time);
		}
	}
}

// One pass forward from the search's start. False when the file ends first.
bool TheoraMedia::_scan(SeekSearch &io_search) {
	io_search.start = MAX(io_search.start, data_offset);
	io_search.backtrack_time = 0;
	for (SeekSearch::Track &track : io_search.tracks) {
		track.previous_page = io_search.start;
	}
	reader.seek(io_search.start);

	while (!io_search.is_done()) {
		const int64_t position = reader.get_position();
		ogg_page page;
		if (!reader.read_page(page)) {
			return false;
		}
		_visit(io_search, page, position);
	}
	return true;
}

TheoraSeekPoint TheoraMedia::_run(SeekSearch &io_search) {
	while (!io_search.is_done()) {
		if (!_scan(io_search)) {
			// A pass over the whole stream has nothing more to find.
			if (io_search.start <= data_offset) {
				break;
			}
			io_search.start -= THEORA_BACKTRACK_BYTES;
		}
		if (io_search.backtrack_time > 0) {
			if (io_search.start <= data_offset) {
				break;
			}
			io_search.start -= (int64_t)MAX(io_search.backtrack_time * data_size / length, THEORA_BACKTRACK_BYTES);
		}
		// A stream that has a granule position needs no second look.
		for (SeekSearch::Track &track : io_search.tracks) {
			track.done = track.granule != -1;
		}
	}
	return _resume_point(io_search);
}

TheoraSeekPoint TheoraMedia::_resume_point(const SeekSearch &in_search) const {
	const SeekSearch::Track &picture = in_search.tracks[0];
	const SeekSearch::Track &sound = in_search.tracks[1];
	const ogg_int64_t first_keyframe = 1LL << video.info.keyframe_granule_shift;

	TheoraSeekPoint point;
	const bool has_keyframe = picture.granule >= first_keyframe;
	point.position = has_keyframe ? picture.position : data_offset;
	point.video_granule = has_keyframe ? picture.granule : first_keyframe;
	if (audio.present) {
		const bool found = sound.granule != -1;
		point.audio_granule = found ? sound.granule : 0;
		point.position = MIN(point.position, found ? sound.position : data_offset);
	}
	return point;
}

void TheoraAudioTrack::_discard(ogg_packet &in_packet, TheoraSkip &io_skip) {
	if (vorbis_synthesis(&block, &in_packet) != 0) {
		return;
	}
	vorbis_synthesis_blockin(&dsp, &block);
	float **pcm = nullptr;
	const int wanted = ceil((io_skip.until - io_skip.reached) * info.rate);
	const int taken = MIN(wanted, vorbis_synthesis_pcmout(&dsp, &pcm));
	vorbis_synthesis_read(&dsp, taken);
	io_skip.reached += (double)taken / info.rate;
}

// Picks up the decoder's state from a packet without producing samples.
void TheoraAudioTrack::_resume(ogg_packet &in_packet, TheoraSkip &io_skip) {
	io_skip.reached = vorbis_granule_time(&dsp, in_packet.granulepos);
	if (vorbis_synthesis_trackonly(&block, &in_packet) == 0) {
		vorbis_synthesis_blockin(&dsp, &block);
	}
	io_skip.started = true;
}

void TheoraAudioTrack::skip(TheoraSkip &io_skip) {
	ogg_packet packet;
	while (io_skip.reached < io_skip.until && ogg_stream_packetout(&stream, &packet) > 0) {
		if (io_skip.started) {
			_discard(packet, io_skip);
		} else if (packet.granulepos >= io_skip.from_granule) {
			_resume(packet, io_skip);
		}
	}
}

void TheoraVideoTrack::skip(TheoraVideoSkip &io_skip) {
	ogg_packet packet;
	while (io_skip.reached <= io_skip.until && ogg_stream_packetout(&stream, &packet) > 0) {
		if (!io_skip.started && packet.granulepos >= io_skip.from_granule) {
			if (packet.granulepos > 0) {
				io_skip.frame = th_granule_frame(decoder, packet.granulepos);
			}
			io_skip.started = true;
		}
		if (!io_skip.started) {
			continue;
		}
		// Decoding has to begin on a keyframe. Frames before it are counted.
		if (!io_skip.keyframe_seen) {
			if (th_packet_iskeyframe(&packet) <= 0) {
				io_skip.frame++;
				continue;
			}
			io_skip.keyframe_seen = true;
			set_granule((io_skip.frame + 1) << info.keyframe_granule_shift);
		}
		if (decode(packet, io_skip.reached) != TheoraPicture::NONE) {
			io_skip.has_picture = true;
		}
	}
}

bool TheoraMedia::skip_to(double in_time, const TheoraSeekPoint &in_point, double &r_picture_time) {
	TheoraSkip sound;
	sound.until = in_time;
	sound.from_granule = in_point.audio_granule;
	sound.started = in_point.audio_granule == 0;

	TheoraVideoSkip picture;
	picture.until = in_time;
	picture.from_granule = in_point.video_granule;
	picture.started = in_point.video_granule == (1LL << video.info.keyframe_granule_shift);

	while ((audio.present && sound.reached < in_time) || picture.reached <= in_time) {
		if (!feed_pages()) {
			break;
		}
		if (audio.present) {
			audio.skip(sound);
		}
		video.skip(picture);
	}
	r_picture_time = picture.reached;
	return picture.has_picture;
}
