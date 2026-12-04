/**************************************************************************/
/*  theora_media.h                                                        */

#pragma once

#include "core/containers/local_vector.h"
#include "core/io/file_access.h"
#include "scene/resources/video_stream.h"

#include <theora/theoradec.h>
#include <vorbis/codec.h>

// Hands out the pages of an Ogg file in order.
class TheoraOggReader {
	Ref<FileAccess> file;
	ogg_sync_state sync = {};

public:
	[[nodiscard]] bool open(const String &in_path);
	void close();
	[[nodiscard]] bool is_open() const { return file.is_valid(); }

	// Reads the next block of the file. False once nothing is left.
	bool fill();
	// Takes a page that is already in memory.
	bool take_page(ogg_page &r_page);
	// Takes the next page, reading as far as it needs to.
	bool read_page(ogg_page &r_page);

	void seek(int64_t in_position);
	// Where the first byte not yet handed out sits in the file.
	[[nodiscard]] int64_t get_position() const;
	[[nodiscard]] int64_t get_length() const { return file->get_length(); }
};

// How far one track has run from a seek point towards the wanted time.
struct TheoraSkip {
	double until = 0;
	ogg_int64_t from_granule = 0;
	bool started = false;
	double reached = 0;
};

struct TheoraVideoSkip : TheoraSkip {
	uint64_t frame = 0;
	bool keyframe_seen = false;
	bool has_picture = false;
};

enum class TheoraPicture {
	NONE,
	NEW,
	REPEAT,
};

// The Theora stream of a file and its decoder.
struct TheoraVideoTrack {
	ogg_stream_state stream = {};
	th_info info = {};
	th_comment comment = {};
	th_setup_info *setup = nullptr;
	th_dec_ctx *decoder = nullptr;
	int headers = 0;
	bool present = false;
	bool ended = false;

	void take_headers();
	void start_decoder();
	void set_granule(ogg_int64_t in_granule);
	// Decodes one packet. A picture it yields is due at r_time.
	TheoraPicture decode(ogg_packet &in_packet, double &r_time);
	// Decodes queued packets until the skip is reached.
	void skip(TheoraVideoSkip &io_skip);
	void rewind();
	void release();
};

// The chosen Vorbis stream of a file, its decoder and the samples on their
// way to the mixer.
struct TheoraAudioTrack {
	ogg_stream_state stream = {};
	vorbis_info info = {};
	vorbis_comment comment = {};
	vorbis_dsp_state dsp = {};
	vorbis_block block = {};
	int headers = 0;
	bool present = false;
	bool ended = false;

	LocalVector<float> mix_buffer;
	int pending_start = 0;
	int pending_end = 0;

	void take_headers();
	void start_decoder();
	// Offers the waiting samples to the mixer. False while some are left.
	bool flush(VideoStreamPlayback::AudioMixCallback in_mix, void *in_userdata);
	// Moves decoded samples into the mix buffer. False when there are none.
	bool take_samples();
	// Feeds the decoder the next queued packet. False when there is none.
	bool decode_packet();
	// Drops queued audio until the skip is reached.
	void skip(TheoraSkip &io_skip);
	void rewind();
	void release();

private:
	void _discard(ogg_packet &in_packet, TheoraSkip &io_skip);
	void _resume(ogg_packet &in_packet, TheoraSkip &io_skip);
};

// Where to start reading for a seek, and where each track picks up.
struct TheoraSeekPoint {
	int64_t position = 0;
	ogg_int64_t video_granule = 0;
	ogg_int64_t audio_granule = 0;
};

// One open file: its reader and the two tracks taken from it.
class TheoraMedia {
public:
	TheoraOggReader reader;
	TheoraVideoTrack video;
	TheoraAudioTrack audio;
	double frame_duration = 0;
	double length = 0;

	// Reads the codec headers. False when the file has no video stream.
	[[nodiscard]] bool read_headers(int in_audio_track);
	void start_decoders();
	// Finds where the data begins and how long it plays. Seeking needs both.
	void measure();
	// Moves the next pages into the tracks. False at the end of the file.
	bool feed_pages();

	TheoraSeekPoint find_seek_point(double in_time);
	void rewind_tracks();
	// Runs both tracks to the wanted time without showing or mixing anything.
	// True when that decoded a picture, due at r_picture_time.
	bool skip_to(double in_time, const TheoraSeekPoint &in_point, double &r_picture_time);

	void release();

	TheoraMedia() = default;
	TheoraMedia(const TheoraMedia &) = delete;
	TheoraMedia &operator=(const TheoraMedia &) = delete;
	~TheoraMedia() { release(); }

private:
	struct SeekSearch;

	int64_t data_offset = 0;
	int64_t data_size = 0;

	void _find_streams(int in_audio_track);
	void _open_stream(ogg_page &in_page, int &io_tracks_to_skip);
	void _queue_page(ogg_page &in_page);
	[[nodiscard]] bool _is_missing_headers() const;
	double _page_time(ogg_page &in_page);

	SeekSearch _new_search(int64_t in_start) const;
	TheoraSeekPoint _find_end_point();
	TheoraSeekPoint _run(SeekSearch &io_search);
	bool _scan(SeekSearch &io_search);
	void _visit(SeekSearch &io_search, ogg_page &in_page, int64_t in_position);
	TheoraSeekPoint _resume_point(const SeekSearch &in_search) const;
};
