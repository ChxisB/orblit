/**************************************************************************/
/*  animation_compression.cpp                                             */
/**************************************************************************/

#include "core/io/marshalls.h"
#include "scene/resources/animation.h"

// Compressed animation tracks.
//
// A compressed animation keeps its position, rotation, scale and blend shape
// tracks as a list of pages. Each page covers a span of time and holds all
// compressed tracks for that span, so one lookup touches a small block of
// memory. Times are whole frames. A key at frame f of a page sits at
// page.time_offset + f / fps seconds.
//
// Page layout, for T compressed tracks:
//   T track headers of 12 bytes. Each has three uint32 values: the offset of
//   the track's time packets, the number of time packets and the offset of
//   the track's run data.
//   Then, for every track, its time packets followed by its run data.
//
// A time packet is two uint16 values. The first is the frame of the first
// key of a run. The second holds the run's offset in 4 byte units in the low
// 12 bits and the number of keys minus one in the top 4 bits.
//
// A run holds up to 16 keys. The first key is stored whole, as one uint16 per
// component: x, y and z for positions, rotations and scales, one value for a
// blend shape. A run with more than one key then has a uint16 width field.
// Bits 4c to 4c+3 give the width of the value deltas of component c, where
// zero means the component never changes. Bits 12 to 15 give the width of the
// frame deltas minus one. The other keys follow as a packed bit stream,
// least significant bit first. Each key stores its frame delta, then for
// every component with a width above zero a sign bit above the magnitude.
// A negative delta d is stored as -d - 1. Deltas wrap around at 16 bits.
// Runs start at a multiple of 4 bytes.
//
// Values are unsigned 16 bit fractions of 65535. A position or scale is
// bounds.position + fraction * bounds.size. A rotation stores its axis in
// octahedral form in x and y and its angle as a fraction of a full turn in z.
// A blend shape maps 0 to 65535 onto -BLEND_SHAPE_RANGE to +BLEND_SHAPE_RANGE.

namespace animation_compression {

constexpr uint32_t TRACK_HEADER_BYTES = 12;
constexpr uint32_t TIME_PACKET_BYTES = 4;
constexpr uint32_t MAX_FRAMES_PER_PAGE = 65536;
constexpr uint32_t MAX_RUN_KEYS = 16;
// Short runs are never split, because the widths of a few keys say little.
constexpr uint32_t MIN_KEYS_BEFORE_SPLIT = 5;
// A time packet addresses run data with 12 bits of 4 byte units.
constexpr uint32_t MAX_RUN_DATA_BYTES = 16384;
constexpr int BLEND_SHAPE_RANGE = 8;
constexpr uint32_t NO_FRAME = 0xFFFFFFFF;

// Converts the frame numbers of one page to seconds.
struct PageClock {
	double page_start;
	double seconds_per_frame;

	double at(uint32_t in_frame) const { return double(in_frame) * seconds_per_frame + page_start; }
};

// Reads a bit stream, least significant bit first.
class BitReader {
	const uint8_t *next_byte;
	uint32_t buffer = 0;
	uint32_t bits_left = 0;

public:
	explicit BitReader(const uint8_t *in_start) :
			next_byte(in_start) {}

	uint32_t read(uint32_t in_bits) {
		uint32_t value = 0;
		uint32_t filled = 0;
		while (in_bits > 0) {
			if (bits_left == 0) {
				bits_left = 8;
				buffer = *next_byte++;
			}
			const uint32_t taken = MIN(bits_left, in_bits);
			value |= (buffer & ((1 << taken) - 1)) << filled;
			buffer >>= taken;
			bits_left -= taken;
			in_bits -= taken;
			filled += taken;
		}
		return value;
	}
};

// One track inside one page: its time packets and its run data.
class TrackView {
	const uint8_t *time_packets;
	const uint8_t *run_data;
	uint32_t packets;

	uint32_t packet_word(uint32_t in_packet) const { return decode_uint16(time_packets + in_packet * TIME_PACKET_BYTES + 2); }

public:
	TrackView(const uint8_t *in_page, uint32_t in_track) {
		const uint8_t *header = in_page + in_track * TRACK_HEADER_BYTES;
		time_packets = in_page + decode_uint32(header);
		packets = decode_uint32(header + 4);
		run_data = in_page + decode_uint32(header + 8);
	}

	uint32_t packet_count() const { return packets; }
	uint32_t packet_frame(uint32_t in_packet) const { return decode_uint16(time_packets + in_packet * TIME_PACKET_BYTES); }
	uint32_t run_key_count(uint32_t in_packet) const { return (packet_word(in_packet) >> 12) + 1; }
	const uint8_t *run(uint32_t in_packet) const { return run_data + (packet_word(in_packet) & 0xFFF) * 4; }
};

// Walks the keys of one run from its first key onwards.
template <uint32_t N>
class RunDecoder {
	BitReader reader;
	uint32_t value_bits[N] = {};
	uint32_t frame_bits = 0;

	int32_t read_delta(uint32_t in_bits) {
		const uint32_t raw = reader.read(in_bits + 1);
		const int32_t magnitude = int32_t(raw & ((1u << in_bits) - 1));
		const bool negative = (raw >> in_bits) & 1;
		return negative ? -magnitude - 1 : magnitude;
	}

public:
	// Frame and values of the key the decoder is on.
	uint32_t frame;
	uint16_t values[N];

	RunDecoder(const uint8_t *in_run, uint32_t in_first_frame, uint32_t in_key_count) :
			reader(in_run + 2 * N + 2), frame(in_first_frame) {
		for (uint32_t i = 0; i < N; i++) {
			values[i] = decode_uint16(in_run + 2 * i);
		}
		if (in_key_count > 1) {
			const uint16_t widths = decode_uint16(in_run + 2 * N);
			for (uint32_t i = 0; i < N; i++) {
				value_bits[i] = (widths >> (4 * i)) & 0xF;
			}
			frame_bits = (widths >> 12) + 1;
		}
	}

	void step_frame() { frame += reader.read(frame_bits); }

	void read_values() {
		for (uint32_t i = 0; i < N; i++) {
			if (value_bits[i] != 0) {
				values[i] = uint16_t(values[i] + read_delta(value_bits[i]));
			}
		}
	}

	void skip_values() {
		for (uint32_t i = 0; i < N; i++) {
			if (value_bits[i] != 0) {
				reader.read(value_bits[i] + 1);
			}
		}
	}

	void next_key() {
		step_frame();
		read_values();
	}
};

// The keys on both sides of a lookup time inside one run, or the last key of
// the run and the first key of the following run.
template <uint32_t N>
struct KeySpan {
	uint16_t current[N];
	uint16_t next[N];
	double current_time;
	double next_time;
	// Keys of the run that lie before the current key.
	uint32_t keys_passed;
};

template <uint32_t N>
void copy_values(const uint16_t *in_from, uint16_t *out_to) {
	for (uint32_t i = 0; i < N; i++) {
		out_to[i] = in_from[i];
	}
}

template <uint32_t N>
KeySpan<N> bracket_keys(const TrackView &in_view, uint32_t in_packet, const PageClock &in_clock, double in_time) {
	const uint32_t key_count = in_view.run_key_count(in_packet);
	RunDecoder<N> run(in_view.run(in_packet), in_view.packet_frame(in_packet), key_count);

	KeySpan<N> span;
	copy_values<N>(run.values, span.current);
	copy_values<N>(run.values, span.next);
	span.current_time = in_clock.at(run.frame);
	span.next_time = span.current_time;
	span.keys_passed = 0;
	if (in_time <= span.current_time) {
		return span;
	}

	for (uint32_t key = 1; key < key_count; key++) {
		run.next_key();
		span.next_time = in_clock.at(run.frame);
		copy_values<N>(run.values, span.next);
		if (in_time < span.next_time) {
			return span;
		}
		span.current_time = span.next_time;
		copy_values<N>(span.next, span.current);
		span.keys_passed++;
	}

	// Past the last key of this run, so mix towards the first key of the next.
	if (in_time > span.next_time && in_packet + 1 < in_view.packet_count()) {
		const uint8_t *next_run = in_view.run(in_packet + 1);
		for (uint32_t i = 0; i < N; i++) {
			span.next[i] = decode_uint16(next_run + 2 * i);
		}
		span.next_time = in_clock.at(in_view.packet_frame(in_packet + 1));
	}
	return span;
}

// The last time packet that starts at or before a time, and how many keys the
// packets before it hold.
struct PacketHit {
	uint32_t packet = 0;
	uint32_t keys_before = 0;
};

PacketHit find_packet(const TrackView &in_view, const PageClock &in_clock, double in_time) {
	PacketHit hit;
	for (uint32_t i = 1; i < in_view.packet_count(); i++) {
		if (in_clock.at(in_view.packet_frame(i)) > in_time) {
			break;
		}
		hit.keys_before += in_view.run_key_count(i - 1);
		hit.packet = i;
	}
	return hit;
}

// Collects the indices of keys whose time lies in [from, to).
class KeyRangeCollector {
	double from;
	double to;
	uint32_t key_index = 0;
	LocalVector<int> *out;

public:
	KeyRangeCollector(double in_from, double in_to, LocalVector<int> *out_indices) :
			from(in_from), to(in_to), out(out_indices) {}

	// Returns false once a key at or beyond the end of the range is seen.
	bool visit(uint32_t in_frame, const PageClock &in_clock) {
		const double time = in_clock.at(in_frame);
		if (time >= to) {
			return false;
		}
		if (time >= from) {
			out->push_back(key_index);
		}
		key_index++;
		return true;
	}
};

template <uint32_t N>
bool collect_run_keys(const TrackView &in_view, uint32_t in_packet, const PageClock &in_clock, KeyRangeCollector &io_collector) {
	const uint32_t key_count = in_view.run_key_count(in_packet);
	RunDecoder<N> run(in_view.run(in_packet), in_view.packet_frame(in_packet), key_count);
	if (!io_collector.visit(run.frame, in_clock)) {
		return false;
	}
	for (uint32_t key = 1; key < key_count; key++) {
		run.step_frame();
		if (!io_collector.visit(run.frame, in_clock)) {
			return false;
		}
		run.skip_values();
	}
	return true;
}

// How a lookup time relates to the two keys around it.
struct KeyBlend {
	enum Pick {
		CURRENT,
		NEXT,
		MIXED,
	};
	Pick pick;
	// Share of the next key in a mix.
	double weight;

	static KeyBlend between(double in_current_time, double in_next_time, double in_time) {
		if (in_current_time >= in_time || in_current_time == in_next_time) {
			return { CURRENT, 0.0 };
		}
		if (in_time >= in_next_time) {
			return { NEXT, 1.0 };
		}
		return { MIXED, (in_time - in_current_time) / (in_next_time - in_current_time) };
	}
};

// Quantizing: stored values are unsigned 16 bit fractions.

int32_t to_unorm16(real_t in_fraction) {
	return CLAMP(int32_t(in_fraction * 65535.0), 0, 65535);
}

Vector3i quantize_vector(const Vector3 &in_value, const AABB &in_bounds) {
	const Vector3 fraction = (in_value - in_bounds.position) / in_bounds.size;
	return Vector3i(to_unorm16(fraction.x), to_unorm16(fraction.y), to_unorm16(fraction.z));
}

Vector3i quantize_rotation(const Quaternion &in_rotation) {
	const Vector3 axis = in_rotation.get_axis();
	float angle = in_rotation.get_angle();
	angle = Math::fposmod(double(angle), double(Math::PI * 2.0));
	const Vector2 oct = axis.octahedron_encode();
	const Vector3 packed(oct.x, oct.y, angle / (Math::PI * 2.0));
	return Vector3i(to_unorm16(packed.x), to_unorm16(packed.y), to_unorm16(packed.z));
}

Vector3i quantize_blend_shape(float in_blend) {
	const float fraction = (in_blend / float(BLEND_SHAPE_RANGE)) * 0.5 + 0.5;
	return Vector3i(to_unorm16(fraction), 0, 0);
}

// A track of the source animation that goes into the compressed form.
struct SourceTrack {
	uint32_t index = 0;
	Animation::TrackType type = Animation::TYPE_POSITION_3D;
	int32_t key_count = 0;
	// Range of a position or scale track. Unused for other types.
	AABB bounds;

	uint32_t components() const { return type == Animation::TYPE_BLEND_SHAPE ? 1 : 3; }
	bool is_vector() const { return type == Animation::TYPE_POSITION_3D || type == Animation::TYPE_SCALE_3D; }
};

// A key of a position or scale track, read as stored or interpolated at a time.
Vector3 read_vector(const Animation &in_animation, const SourceTrack &in_source, int32_t in_key, float in_time) {
	Vector3 value;
	const bool position = in_source.type == Animation::TYPE_POSITION_3D;
	if (in_key >= 0) {
		position ? in_animation.position_track_get_key(in_source.index, in_key, &value) : in_animation.scale_track_get_key(in_source.index, in_key, &value);
	} else {
		position ? in_animation.try_position_track_interpolate(in_source.index, in_time, &value) : in_animation.try_scale_track_interpolate(in_source.index, in_time, &value);
	}
	return value;
}

// The quantized key of a track. A negative key index samples the track at
// the given time instead of reading a stored key. The sample time is a float,
// as it has always been for the keys that start and end a page.
Vector3i sample_key(const Animation &in_animation, const SourceTrack &in_source, int32_t in_key, float in_time) {
	switch (in_source.type) {
		case Animation::TYPE_POSITION_3D:
		case Animation::TYPE_SCALE_3D: {
			return quantize_vector(read_vector(in_animation, in_source, in_key, in_time), in_source.bounds);
		}
		case Animation::TYPE_ROTATION_3D: {
			Quaternion rotation;
			if (in_key >= 0) {
				in_animation.rotation_track_get_key(in_source.index, in_key, &rotation);
			} else {
				in_animation.try_rotation_track_interpolate(in_source.index, in_time, &rotation);
			}
			return quantize_rotation(rotation);
		}
		case Animation::TYPE_BLEND_SHAPE: {
			float blend;
			if (in_key >= 0) {
				in_animation.blend_shape_track_get_key(in_source.index, in_key, &blend);
			} else {
				in_animation.try_blend_shape_track_interpolate(in_source.index, in_time, &blend);
			}
			return quantize_blend_shape(blend);
		}
		default: {
			RETURN_VALUE_AFTER_ERROR(Vector3i());
		}
	}
}

// The smallest box around every key of a position or scale track. No side is
// flat, because quantizing divides by the size.
AABB bound_keys(const Animation &in_animation, const SourceTrack &in_source) {
	AABB box;
	for (int32_t key = 0; key < in_source.key_count; key++) {
		const Vector3 value = read_vector(in_animation, in_source, key, 0.0f);
		if (key == 0) {
			box.position = value;
		} else {
			box.expand_to(value);
		}
	}
	for (int i = 0; i < 3; i++) {
		if (box.size[i] < CMP_EPSILON) {
			box.size[i] = CMP_EPSILON;
		}
	}
	return box;
}

LocalVector<SourceTrack> collect_sources(const Animation &in_animation) {
	LocalVector<SourceTrack> sources;
	for (int i = 0; i < in_animation.get_track_count(); i++) {
		SourceTrack source;
		source.index = i;
		source.type = in_animation.track_get_type(i);
		source.key_count = in_animation.track_get_key_count(i);
		const bool compressible = source.is_vector() || source.type == Animation::TYPE_ROTATION_3D || source.type == Animation::TYPE_BLEND_SHAPE;
		if (!compressible || source.key_count == 0) {
			continue;
		}
		if (source.is_vector()) {
			source.bounds = bound_keys(in_animation, source);
		}
		sources.push_back(source);
	}
	return sources;
}

// Run encoding.

// A key waiting to be written into a run.
struct PendingKey {
	uint32_t frame = 0;
	int32_t values[3] = { 0, 0, 0 };
};

// Where a run starts, and how many keys it holds.
struct TimePacket {
	uint32_t frame;
	uint32_t offset;
	uint32_t key_count;
};

// The delta widths a run needs. Every field is as wide as its widest delta.
struct RunShape {
	// The width field stores one less than the width, so keys that share a frame
	// still take one bit.
	uint32_t frame_bits = 1;
	uint32_t value_bits[3] = { 0, 0, 0 };
};

uint32_t round_up(uint32_t in_value, uint32_t in_multiple) {
	return (in_value + in_multiple - 1) / in_multiple * in_multiple;
}

// The difference of two 16 bit values, going the short way round the circle.
int32_t wrapped_delta(int32_t in_from, int32_t in_to) {
	const int32_t delta = in_to - in_from;
	if (delta > 32767) {
		return delta - 65536;
	}
	if (delta < -32768) {
		return delta + 65536;
	}
	return delta;
}

// Bits for the magnitude of a delta. A negative delta d is stored as -d - 1,
// so -1 stores a zero magnitude and still needs one bit.
uint32_t delta_bits(int32_t in_delta) {
	if (in_delta == 0) {
		return 0;
	}
	if (in_delta < 0) {
		in_delta = Math::abs(in_delta) - 1;
		if (in_delta == 0) {
			return 1;
		}
	}
	return Math::nearest_shift(uint32_t(in_delta));
}

uint32_t encode_delta(int32_t in_delta, uint32_t in_bits) {
	return in_delta < 0 ? uint32_t(Math::abs(in_delta) - 1) | (1u << in_bits) : uint32_t(in_delta);
}

// The shape of the steps from key `in_first` to key `in_last` of a run.
RunShape measure_run(const LocalVector<PendingKey> &in_keys, uint32_t in_first, uint32_t in_last, uint32_t in_components) {
	RunShape shape;
	for (uint32_t i = in_first + 1; i <= in_last; i++) {
		const int32_t frame_delta = in_keys[i].frame - in_keys[i - 1].frame;
		shape.frame_bits = MAX(shape.frame_bits, Math::nearest_shift(uint32_t(frame_delta)));
		for (uint32_t j = 0; j < in_components; j++) {
			const uint32_t bits = delta_bits(wrapped_delta(in_keys[i - 1].values[j], in_keys[i].values[j]));
			shape.value_bits[j] = MAX(shape.value_bits[j], bits);
		}
	}
	return shape;
}

// A rough cost of one key of a run, as the mean of its field widths in
// powers of two. Comparing it before and after a key joins a run shows
// whether that key makes the whole run much wider.
float relative_width(const RunShape &in_shape, uint32_t in_components) {
	float total = float(1 << in_shape.frame_bits);
	for (uint32_t i = 0; i < in_components; i++) {
		total += float(1 << in_shape.value_bits[i]);
	}
	return total / float(1 + in_components);
}

// Writes bits, least significant bit first.
class BitWriter {
	LocalVector<uint8_t> &out;
	uint32_t buffer = 0;
	uint32_t used = 0;

public:
	explicit BitWriter(LocalVector<uint8_t> &out_bytes) :
			out(out_bytes) {}

	void write(uint32_t in_value, uint32_t in_bits) {
		buffer |= in_value << used;
		used += in_bits;
		while (used >= 8) {
			out.push_back(buffer & 0xFF);
			buffer >>= 8;
			used -= 8;
		}
	}

	// Writes the last partial byte.
	void finish() {
		if (used != 0) {
			out.push_back(uint8_t(buffer));
		}
	}
};

// Encodes the keys of one compressed track for the page being built. Keys
// collect in an open run. A run is written out when it is full, when a key
// would make it much wider, or when the page ends.
class TrackEncoder {
	SourceTrack track;
	float split_tolerance;

	LocalVector<uint8_t> bytes;
	LocalVector<PendingKey> open_keys;
	LocalVector<TimePacket> packets;

	// State at the last frame known to fit in the page.
	uint32_t checkpoint_open_keys = 0;
	uint32_t checkpoint_next_key = 0;
	uint32_t checkpoint_packets = 0;
	uint32_t checkpoint_last_key_count = 0;

	bool new_key_widens_run() const {
		const uint32_t last = open_keys.size() - 1;
		const float before = relative_width(measure_run(open_keys, 0, last - 1, track.components()), track.components());
		const float with_key = relative_width(measure_run(open_keys, last - 1, last, track.components()), track.components());
		const float ratio = before < with_key ? with_key / before : before / with_key;
		return ratio > split_tolerance;
	}

	// Adds a key to the open run. Returns true when the key starts a new run.
	bool push_key(uint32_t in_frame, const Vector3i &in_values) {
		if (open_keys.size() == MAX_RUN_KEYS) {
			flush_run();
		}
		PendingKey key;
		key.frame = in_frame;
		for (int i = 0; i < 3; i++) {
			key.values[i] = in_values[i];
		}
		open_keys.push_back(key);

		if (open_keys.size() >= MIN_KEYS_BEFORE_SPLIT && new_key_widens_run()) {
			open_keys.resize(open_keys.size() - 1);
			flush_run();
			open_keys.push_back(key);
		}
		return open_keys.size() == 1;
	}

	// The first key whole, then the width field when the run has more keys.
	void write_run_header(const RunShape &in_shape) {
		uint8_t header[8] = {};
		uint32_t header_bytes = 0;
		for (uint32_t i = 0; i < track.components(); i++) {
			encode_uint16(uint16_t(open_keys[0].values[i]), &header[header_bytes]);
			header_bytes += 2;
		}
		if (open_keys.size() > 1) {
			uint16_t widths = uint16_t((in_shape.frame_bits - 1) << 12);
			for (uint32_t i = 0; i < track.components(); i++) {
				widths = uint16_t(widths | (in_shape.value_bits[i] << (4 * i)));
			}
			encode_uint16(widths, &header[header_bytes]);
			header_bytes += 2;
		}
		header_bytes = round_up(header_bytes, 4);
		for (uint32_t i = 0; i < header_bytes; i++) {
			bytes.push_back(header[i]);
		}
	}

	void write_run_deltas(const RunShape &in_shape) {
		BitWriter bits(bytes);
		for (uint32_t i = 1; i < open_keys.size(); i++) {
			bits.write(open_keys[i].frame - open_keys[i - 1].frame, in_shape.frame_bits);
			for (uint32_t j = 0; j < track.components(); j++) {
				if (in_shape.value_bits[j] == 0) {
					continue;
				}
				const int32_t delta = wrapped_delta(open_keys[i - 1].values[j], open_keys[i].values[j]);
				bits.write(encode_delta(delta, in_shape.value_bits[j]), in_shape.value_bits[j] + 1);
			}
		}
		bits.finish();
		while (bytes.size() % 4 != 0) {
			bytes.push_back(0);
		}
	}

	// A run can only be flushed once, so a checkpoint taken before it no longer
	// describes any open keys.
	void flush_run() {
		if (open_keys.is_empty()) {
			return;
		}
		const RunShape shape = measure_run(open_keys, 0, open_keys.size() - 1, track.components());
		write_run_header(shape);
		if (open_keys.size() > 1) {
			write_run_deltas(shape);
		}
		open_keys.clear();
		checkpoint_open_keys = 0;
	}

public:
	// Position in the source track of the next key to write.
	int32_t next_key = 0;
	// True for a track at the start of a page, which must begin with a key at
	// the first frame of the page.
	bool needs_start_key = false;

	TrackEncoder(const SourceTrack &in_track, float in_split_tolerance) :
			track(in_track), split_tolerance(in_split_tolerance) {}

	const SourceTrack &source() const { return track; }
	bool is_exhausted() const { return next_key == track.key_count; }

	// Adds a key and records which run holds it.
	void add_key(uint32_t in_frame, const Vector3i &in_values) {
		if (push_key(in_frame, in_values)) {
			packets.push_back({ in_frame, bytes.size(), 1 });
		} else {
			// A key that joins a run means a run, and so a packet, exists.
			packets[packets.size() - 1].key_count++;
		}
	}

	// Size of the open run once it is written.
	uint32_t open_run_bytes() const {
		if (open_keys.is_empty()) {
			return 0;
		}
		if (open_keys.size() == 1) {
			return track.components() == 1 ? 4 : 8;
		}
		const uint32_t steps = open_keys.size() - 1;
		const RunShape shape = measure_run(open_keys, 0, steps, track.components());
		uint32_t bits = 16 + shape.frame_bits * steps;
		for (uint32_t i = 0; i < track.components(); i++) {
			const uint32_t width = shape.value_bits[i] > 0 ? shape.value_bits[i] + 1 : 0;
			bits += 16 + width * steps;
		}
		return round_up(round_up(bits, 8) / 8, 4);
	}

	uint32_t data_bytes() const { return bytes.size() + open_run_bytes(); }
	uint32_t packet_bytes() const { return packets.size() * TIME_PACKET_BYTES; }
	uint32_t page_bytes() const { return TRACK_HEADER_BYTES + packet_bytes() + bytes.size(); }

	// True when the track has no key at or after the given page frame.
	bool lacks_key_at_end(uint32_t in_frame) const {
		return open_keys.is_empty() || open_keys[open_keys.size() - 1].frame < in_frame;
	}

	void save_checkpoint() {
		checkpoint_open_keys = open_keys.size();
		checkpoint_next_key = next_key;
		checkpoint_packets = packets.size();
		checkpoint_last_key_count = packets.is_empty() ? 0 : packets[packets.size() - 1].key_count;
	}

	// Drops everything added since the checkpoint. The last kept packet counted
	// the dropped keys too, and a decoder reads as many keys as it counts.
	void restore_checkpoint() {
		open_keys.resize(checkpoint_open_keys);
		next_key = checkpoint_next_key;
		packets.resize(checkpoint_packets);
		if (!packets.is_empty()) {
			packets[packets.size() - 1].key_count = checkpoint_last_key_count;
		}
	}

	void finish_run() { flush_run(); }

	// Writes this track into a page and moves the write offset past it.
	void write_to_page(uint8_t *out_page, uint32_t in_track_slot, uint32_t &io_offset) const {
		uint8_t *header = out_page + in_track_slot * TRACK_HEADER_BYTES;
		encode_uint32(io_offset, header);
		for (const TimePacket &packet : packets) {
			encode_uint16(uint16_t(packet.frame), out_page + io_offset);
			const uint16_t run_word = uint16_t(uint16_t(packet.offset / 4) | ((packet.key_count - 1) << 12));
			encode_uint16(run_word, out_page + io_offset + 2);
			io_offset += TIME_PACKET_BYTES;
		}
		encode_uint32(packets.size(), header + 4);
		encode_uint32(io_offset, header + 8);
		memcpy(out_page + io_offset, bytes.ptr(), bytes.size());
		io_offset += bytes.size();
	}

	void start_next_page() {
		bytes.clear();
		open_keys.clear();
		packets.clear();
		needs_start_key = true;
	}
};

struct Settings {
	uint32_t page_bytes;
	uint32_t fps;
	float split_tolerance;
};

struct EncodedPage {
	Vector<uint8_t> data;
	double time_offset;
};

struct Result {
	LocalVector<EncodedPage> pages;
	LocalVector<SourceTrack> tracks;
};

// The next key to write across all tracks.
struct NextKey {
	uint32_t frame = NO_FRAME;
	int32_t track = -1;
	// A key sampled at the first frame of the page instead of a stored key.
	bool is_start = false;
	// The earliest key too far from the page start to share its page.
	uint32_t first_unreachable = NO_FRAME;
	bool is_before_page = false;
};

// Builds pages by taking keys in time order from every track. After each frame
// it checks that the page still fits. When it does not, it goes back to the last
// frame that did fit and closes the page there.
class PageBuilder {
	enum class Step {
		WORKING,
		FINISHED,
		FAILED,
	};

	const Animation &animation;
	Settings settings;
	double seconds_per_frame;
	LocalVector<TrackEncoder> encoders;
	LocalVector<EncodedPage> pages;
	// Bytes every page needs however few keys it holds.
	uint32_t fixed_bytes = 0;
	uint32_t current_frame = 0;
	uint32_t base_frame = 0;
	bool has_checkpoint = false;

	uint32_t key_frame(const TrackEncoder &in_encoder) const {
		const double time = animation.track_get_key_time(in_encoder.source().index, in_encoder.next_key);
		return Math::fast_ftoi(float(time / seconds_per_frame));
	}

	NextKey start_key(uint32_t in_track, NextKey in_best) const {
		in_best.frame = base_frame;
		in_best.track = in_track;
		in_best.is_start = true;
		return in_best;
	}

	// The key with the lowest frame, taking the first track on a tie. A track
	// that begins a page without a key on the first frame asks for a start key.
	NextKey find_next_key() const {
		NextKey best;
		for (uint32_t i = 0; i < encoders.size(); i++) {
			const TrackEncoder &encoder = encoders[i];
			if (encoder.is_exhausted()) {
				if (encoder.needs_start_key) {
					return start_key(i, best);
				}
				continue;
			}
			const uint32_t frame = key_frame(encoder);
			if (encoder.needs_start_key && frame > base_frame) {
				return start_key(i, best);
			}
			if (frame < base_frame) {
				best.is_before_page = true;
				return best;
			}
			if (frame - base_frame >= MAX_FRAMES_PER_PAGE) {
				best.first_unreachable = MIN(best.first_unreachable, frame);
			} else if (frame < best.frame) {
				best.frame = frame;
				best.track = i;
			}
		}
		return best;
	}

	// Whether everything written so far fits in one page.
	bool page_fits() const {
		uint32_t total = fixed_bytes;
		for (const TrackEncoder &encoder : encoders) {
			if (encoder.data_bytes() > MAX_RUN_DATA_BYTES) {
				return false;
			}
			total += encoder.data_bytes() + encoder.packet_bytes();
		}
		return total <= settings.page_bytes;
	}

	void save_checkpoints() {
		for (TrackEncoder &encoder : encoders) {
			encoder.save_checkpoint();
		}
		has_checkpoint = true;
	}

	void restore_checkpoints() {
		for (TrackEncoder &encoder : encoders) {
			encoder.restore_checkpoint();
		}
	}

	void add_next_key(const NextKey &in_next) {
		TrackEncoder &encoder = encoders[in_next.track];
		Vector3i values;
		if (in_next.is_start) {
			encoder.needs_start_key = false;
			values = sample_key(animation, encoder.source(), -1, float(base_frame * seconds_per_frame));
		} else {
			values = sample_key(animation, encoder.source(), encoder.next_key, 0.0f);
			encoder.next_key++;
		}
		encoder.add_key(in_next.frame - base_frame, values);
	}

	// Gives every track a key on the last frame of the page, so a lookup near
	// the end of the page can still interpolate inside it.
	void add_closing_keys() {
		const uint32_t closing_frame = current_frame - base_frame;
		for (TrackEncoder &encoder : encoders) {
			if (encoder.lacks_key_at_end(closing_frame)) {
				const Vector3i values = sample_key(animation, encoder.source(), -1, float(current_frame * seconds_per_frame));
				encoder.add_key(closing_frame, values);
			}
			encoder.finish_run();
		}
	}

	EncodedPage assemble_page() const {
		uint32_t size = 0;
		for (const TrackEncoder &encoder : encoders) {
			size += encoder.page_bytes();
		}
		EncodedPage page;
		page.data.resize(size);
		uint8_t *out = page.data.ptrw();
		uint32_t offset = encoders.size() * TRACK_HEADER_BYTES;
		for (uint32_t i = 0; i < encoders.size(); i++) {
			encoders[i].write_to_page(out, i, offset);
		}
		page.time_offset = base_frame * seconds_per_frame;
		return page;
	}

	// Closes the page at the current frame and starts the next one there.
	Step end_page(bool in_rolled_back, uint32_t in_first_unreachable) {
		add_closing_keys();
		pages.push_back(assemble_page());
		for (TrackEncoder &encoder : encoders) {
			encoder.start_next_page();
		}
		has_checkpoint = false;

		if (!in_rolled_back && in_first_unreachable == NO_FRAME) {
			return Step::FINISHED;
		}
		if (current_frame == base_frame) {
			PRINT_ERROR("Cannot compress, because two keys are too far apart for this frame rate.");
			return Step::FAILED;
		}
		base_frame = current_frame;
		return Step::WORKING;
	}

	Step step() {
		const NextKey next = find_next_key();
		if (next.is_before_page) {
			PRINT_ERROR("Cannot compress, because the keys of a track are not in time order.");
			return Step::FAILED;
		}
		if (next.is_start || next.frame <= current_frame) {
			add_next_key(next);
			return Step::WORKING;
		}

		// The frame moved on, so the frame before it is complete.
		if (!page_fits()) {
			if (!has_checkpoint) {
				PRINT_ERROR("Cannot compress with the given page size");
				return Step::FAILED;
			}
			restore_checkpoints();
			return end_page(true, next.first_unreachable);
		}
		save_checkpoints();
		if (next.frame == NO_FRAME) {
			return end_page(false, next.first_unreachable);
		}
		current_frame = next.frame;
		add_next_key(next);
		return Step::WORKING;
	}

public:
	PageBuilder(const Animation &in_animation, const Settings &in_settings, const LocalVector<SourceTrack> &in_tracks) :
			animation(in_animation), settings(in_settings), seconds_per_frame(1.0 / double(in_settings.fps)) {
		for (const SourceTrack &track : in_tracks) {
			encoders.push_back(TrackEncoder(track, in_settings.split_tolerance));
			// A header, a time packet for the closing key and the closing key itself
			// at its widest.
			fixed_bytes += TRACK_HEADER_BYTES + TIME_PACKET_BYTES + (track.components() == 1 ? 4 : 8);
		}
	}

	const LocalVector<EncodedPage> &built_pages() const { return pages; }

	// Returns false when the animation cannot be compressed with these settings.
	bool build() {
		RETURN_VALUE_IF_MSG(settings.page_bytes < fixed_bytes, false, "Cannot compress with the given page size");
		Step state;
		do {
			state = step();
		} while (state == Step::WORKING);
		return state == Step::FINISHED;
	}
};

// Encodes the position, rotation, scale and blend shape tracks that have keys.
// Returns false, with the result untouched, when there is nothing to encode or
// the settings cannot hold the keys.
bool encode(const Animation &in_animation, const Settings &in_settings, Result &out_result) {
	const LocalVector<SourceTrack> tracks = collect_sources(in_animation);
	if (tracks.is_empty()) {
		return false;
	}
	PageBuilder builder(in_animation, in_settings, tracks);
	if (!builder.build()) {
		return false;
	}
	out_result.pages = builder.built_pages();
	out_result.tracks = tracks;
	return true;
}

} // namespace animation_compression

using namespace animation_compression;

const Animation::Compression::Page *Animation::Compression::page_at(double in_time) const {
	const Page *found = nullptr;
	for (const Page &page : pages) {
		if (page.time_offset > in_time) {
			break;
		}
		found = &page;
	}
	return found;
}

void Animation::compress(uint32_t in_page_size, uint32_t in_fps, float in_split_tolerance) {
	RETURN_IF_MSG(compression.enabled, "This animation is already compressed");

	const Settings settings = { in_page_size, in_fps, float(CLAMP(in_split_tolerance, 1.1, 8.0)) };
	Result result;
	if (!encode(*this, settings, result)) {
		return;
	}

	compression.pages.resize(result.pages.size());
	for (uint32_t i = 0; i < result.pages.size(); i++) {
		compression.pages[i].data = result.pages[i].data;
		compression.pages[i].time_offset = result.pages[i].time_offset;
	}
	compression.bounds.resize(result.tracks.size());
	for (uint32_t i = 0; i < result.tracks.size(); i++) {
		compression.bounds[i] = result.tracks[i].bounds;
	}
	compression.fps = in_fps;
	compression.enabled = true;

	for (uint32_t i = 0; i < result.tracks.size(); i++) {
		attach_compressed_track(result.tracks[i].index, i);
	}
}

void Animation::attach_compressed_track(uint32_t in_track, uint32_t in_compressed_index) {
	Track *track = tracks[in_track];
	track->interpolation = INTERPOLATION_LINEAR; // Only linear interpolation is stored.
	switch (track->type) {
		case TYPE_POSITION_3D: {
			PositionTrack *position = static_cast<PositionTrack *>(track);
			position->keys.clear();
			position->compressed_track = in_compressed_index;
		} break;
		case TYPE_ROTATION_3D: {
			RotationTrack *rotation = static_cast<RotationTrack *>(track);
			rotation->keys.clear();
			rotation->compressed_track = in_compressed_index;
		} break;
		case TYPE_SCALE_3D: {
			ScaleTrack *scale = static_cast<ScaleTrack *>(track);
			scale->keys.clear();
			scale->compressed_track = in_compressed_index;
		} break;
		case TYPE_BLEND_SHAPE: {
			BlendShapeTrack *blend_shape = static_cast<BlendShapeTrack *>(track);
			blend_shape->keys.clear();
			blend_shape->compressed_track = in_compressed_index;
		} break;
		default: {
		}
	}
}

Quaternion Animation::decode_rotation(const Vector3i &in_value) const {
	const Vector3 axis = Vector3::octahedron_decode(Vector2(float(in_value.x) / 65535.0, float(in_value.y) / 65535.0));
	const float angle = (float(in_value.z) / 65535.0) * 2.0 * Math::PI;
	return Quaternion(axis, angle);
}

Vector3 Animation::decode_vector(uint32_t in_compressed_track, const Vector3i &in_value) const {
	const Vector3 fraction(float(in_value.x) / 65535.0, float(in_value.y) / 65535.0, float(in_value.z) / 65535.0);
	return compression.bounds[in_compressed_track].position + fraction * compression.bounds[in_compressed_track].size;
}

float Animation::decode_blend_shape(const Vector3i &in_value) const {
	const float fraction = float(in_value.x) / 65535.0;
	return (fraction * 2.0 - 1.0) * float(BLEND_SHAPE_RANGE);
}

template <uint32_t COMPONENTS>
bool Animation::compressed_keys_around(uint32_t in_track, double in_time, CompressedKeyPair &out_keys) const {
	RETURN_VALUE_IF(!compression.enabled, false);
	RETURN_VALUE_IF_BAD_UNSIGNED_INDEX(in_track, compression.bounds.size(), false);
	in_time = CLAMP(in_time, 0, length);

	const Compression::Page *page = compression.page_at(in_time);
	RETURN_VALUE_IF(page == nullptr, false);

	const PageClock clock = { page->time_offset, 1.0 / double(compression.fps) };
	const TrackView view(page->data.ptr(), in_track);
	RETURN_VALUE_IF(view.packet_count() == 0, false);

	const PacketHit hit = find_packet(view, clock, in_time);
	const KeySpan<COMPONENTS> span = bracket_keys<COMPONENTS>(view, hit.packet, clock, in_time);
	for (uint32_t i = 0; i < COMPONENTS; i++) {
		out_keys.current[i] = span.current[i];
		out_keys.next[i] = span.next[i];
	}
	out_keys.current_time = span.current_time;
	out_keys.next_time = span.next_time;
	out_keys.current_index = hit.keys_before + span.keys_passed;
	return true;
}

template <uint32_t COMPONENTS>
bool Animation::compressed_key_at(uint32_t in_track, int in_index, Vector3i &out_values, double &out_time) const {
	RETURN_VALUE_IF(!compression.enabled, false);
	RETURN_VALUE_IF_BAD_UNSIGNED_INDEX(in_track, compression.bounds.size(), false);

	uint32_t remaining = in_index;
	for (const Compression::Page &page : compression.pages) {
		const TrackView view(page.data.ptr(), in_track);
		for (uint32_t packet = 0; packet < view.packet_count(); packet++) {
			const uint32_t key_count = view.run_key_count(packet);
			if (remaining >= key_count) {
				remaining -= key_count;
				continue;
			}
			RunDecoder<COMPONENTS> run(view.run(packet), view.packet_frame(packet), key_count);
			for (uint32_t key = 0; key < remaining; key++) {
				run.next_key();
			}
			for (uint32_t i = 0; i < COMPONENTS; i++) {
				out_values[i] = run.values[i];
			}
			// The frame is a 16 bit number inside a page.
			out_time = page.time_offset + double(uint16_t(run.frame)) / double(compression.fps);
			return true;
		}
	}
	return false;
}

template <uint32_t COMPONENTS>
double Animation::compressed_key_time(uint32_t in_track, int in_index) const {
	Vector3i values;
	double time = 0.0;
	RETURN_VALUE_IF(!compressed_key_at<COMPONENTS>(in_track, in_index, values, time), 0.0);
	return time;
}

// The count each packet of a page declares.
static int count_page_keys(const TrackView &in_view) {
	int key_count = 0;
	for (uint32_t packet = 0; packet < in_view.packet_count(); packet++) {
		key_count += in_view.run_key_count(packet);
	}
	return key_count;
}

template <uint32_t COMPONENTS>
int Animation::compressed_find_key(uint32_t in_track, double in_time, FindMode in_find_mode) const {
	CompressedKeyPair keys;
	RETURN_VALUE_IF(!compressed_keys_around<COMPONENTS>(in_track, in_time, keys), -1);
	const bool approx_miss = in_find_mode == FIND_MODE_APPROX && !Math::is_equal_approx(keys.current_time, in_time);
	const bool exact_miss = in_find_mode == FIND_MODE_EXACT && keys.current_time != in_time;
	if (approx_miss || exact_miss) {
		return -1;
	}
	// The pair counts from the start of its page, so add the keys of the pages before it.
	const Compression::Page *page = compression.page_at(CLAMP(in_time, 0, length));
	int index = keys.current_index;
	for (const Compression::Page *earlier = compression.pages.ptr(); earlier != page; earlier++) {
		index += count_page_keys(TrackView(earlier->data.ptr(), in_track));
	}
	return index;
}

template <uint32_t COMPONENTS>
void Animation::compressed_key_indices_in_range(uint32_t in_track, double in_time, double in_delta, LocalVector<int> *out_indices) const {
	RETURN_IF(!compression.enabled);
	RETURN_IF_BAD_UNSIGNED_INDEX(in_track, compression.bounds.size());

	const double range_end = in_time + in_delta;
	const double seconds_per_frame = 1.0 / double(compression.fps);
	KeyRangeCollector collector(in_time, range_end, out_indices);
	for (const Compression::Page &page : compression.pages) {
		if (page.time_offset >= range_end) {
			return;
		}
		const PageClock clock = { page.time_offset, seconds_per_frame };
		const TrackView view(page.data.ptr(), in_track);
		for (uint32_t packet = 0; packet < view.packet_count(); packet++) {
			if (!collect_run_keys<COMPONENTS>(view, packet, clock, collector)) {
				return;
			}
		}
	}
}

// The count each packet declares. Pages made after a rollback can declare
// more keys than they hold.
int Animation::compressed_key_count(uint32_t in_track) const {
	RETURN_VALUE_IF(!compression.enabled, -1);
	RETURN_VALUE_IF_BAD_UNSIGNED_INDEX(in_track, compression.bounds.size(), -1);

	int key_count = 0;
	for (const Compression::Page &page : compression.pages) {
		key_count += count_page_keys(TrackView(page.data.ptr(), in_track));
	}
	return key_count;
}

bool Animation::interpolate_compressed_rotation(uint32_t in_track, double in_time, Quaternion &out_rotation) const {
	CompressedKeyPair keys;
	if (!compressed_keys_around<3>(in_track, in_time, keys)) {
		return false;
	}
	const KeyBlend blend = KeyBlend::between(keys.current_time, keys.next_time, in_time);
	if (blend.pick == KeyBlend::CURRENT) {
		out_rotation = decode_rotation(keys.current);
	} else if (blend.pick == KeyBlend::NEXT) {
		out_rotation = decode_rotation(keys.next);
	} else {
		out_rotation = decode_rotation(keys.current).slerp(decode_rotation(keys.next), blend.weight);
	}
	return true;
}

bool Animation::interpolate_compressed_vector(uint32_t in_track, double in_time, Vector3 &out_vector) const {
	CompressedKeyPair keys;
	if (!compressed_keys_around<3>(in_track, in_time, keys)) {
		return false;
	}
	const KeyBlend blend = KeyBlend::between(keys.current_time, keys.next_time, in_time);
	if (blend.pick == KeyBlend::CURRENT) {
		out_vector = decode_vector(in_track, keys.current);
	} else if (blend.pick == KeyBlend::NEXT) {
		out_vector = decode_vector(in_track, keys.next);
	} else {
		out_vector = decode_vector(in_track, keys.current).lerp(decode_vector(in_track, keys.next), blend.weight);
	}
	return true;
}

bool Animation::interpolate_compressed_blend_shape(uint32_t in_track, double in_time, float &out_blend_shape) const {
	CompressedKeyPair keys;
	if (!compressed_keys_around<1>(in_track, in_time, keys)) {
		return false;
	}
	const KeyBlend blend = KeyBlend::between(keys.current_time, keys.next_time, in_time);
	if (blend.pick == KeyBlend::CURRENT) {
		out_blend_shape = decode_blend_shape(keys.current);
	} else if (blend.pick == KeyBlend::NEXT) {
		out_blend_shape = decode_blend_shape(keys.next);
	} else {
		out_blend_shape = Math::lerp(decode_blend_shape(keys.current), decode_blend_shape(keys.next), float(blend.weight));
	}
	return true;
}

template bool Animation::compressed_key_at<1>(uint32_t, int, Vector3i &, double &) const;
template bool Animation::compressed_key_at<3>(uint32_t, int, Vector3i &, double &) const;
template double Animation::compressed_key_time<1>(uint32_t, int) const;
template double Animation::compressed_key_time<3>(uint32_t, int) const;
template int Animation::compressed_find_key<1>(uint32_t, double, FindMode) const;
template int Animation::compressed_find_key<3>(uint32_t, double, FindMode) const;
template void Animation::compressed_key_indices_in_range<1>(uint32_t, double, double, LocalVector<int> *) const;
template void Animation::compressed_key_indices_in_range<3>(uint32_t, double, double, LocalVector<int> *) const;
