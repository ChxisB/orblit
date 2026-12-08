/**************************************************************************/
/*  failover_wire.h                                                       */

#pragma once

#include "failover_roster.h"

#include "core/containers/local_vector.h"

// Builds a packet. Integers are written as varints, so small values take one byte.
class FailoverWriter final {
	LocalVector<uint8_t> bytes;

public:
	void put_u8(uint8_t in_value);
	void put_u16(uint16_t in_value);
	void put_varint(uint64_t in_value);
	// A signed value, with small magnitudes kept short.
	void put_zigzag(int64_t in_value);

	const uint8_t *get_data() const { return bytes.ptr(); }
	int get_size() const { return int(bytes.size()); }
};

// Reads a packet it does not trust. A read past the end, or a value over its
// limit, sets a flag that stays set and makes every later read give 0. A
// message reads all its fields and checks the flag once with `finish`.
class FailoverReader final {
	const uint8_t *data;
	int size;
	int position = 0;
	bool failed = false;

public:
	FailoverReader(const uint8_t *in_data_arg, int in_size_arg) :
			data(in_data_arg), size(in_data_arg == nullptr ? 0 : MAX(0, in_size_arg)) {}

	uint8_t get_u8();
	uint16_t get_u16();
	uint64_t get_varint();
	int64_t get_zigzag();
	// A varint that must not exceed `in_max`.
	int64_t get_bounded(int64_t in_max);

	void fail() { failed = true; }
	bool is_failed() const { return failed; }
	// OK when every read worked and no byte is left over.
	Error finish() const;
};

enum class FailoverMessageType : uint8_t {
	INPUT = 1,
	STATE = 2,
	ROSTER = 3,
	HANDOFF = 4,
};

// The start of every packet. The sender is checked against the link by the
// session, because a header can say anything.
struct FailoverHeader {
	FailoverMessageType type = FailoverMessageType::INPUT;
	int sender = 0;
	int epoch = 0;
	// The seat the sender takes to be the host.
	int authority = 0;
};

// What a player tells its authority: its inputs, the newest state it holds
// and how long it has heard nothing from the host and the shadow.
struct FailoverInputPacket {
	int64_t ack_tick = -1;
	int host_silence_ms = 0;
	int shadow_silence_ms = 0;
	// The values are for consecutive ticks from here, so a lost packet is covered by the next.
	int64_t first_tick = 0;
	LocalVector<int64_t> values;
};

// What the host tells a player: the envelope at `tick`, as the changes against
// the state at `base_tick`.
struct FailoverStatePacket {
	int64_t tick = 0;
	// The state the changes are against. -1 means all zero, which makes it a full state.
	int64_t base_tick = -1;
	// The newest input tick the host holds from the receiver, or -1.
	int64_t your_latest = -1;
	// For the shadow only. The inputs the host applied in the last `applied_ticks` ticks.
	// Each tick has one value per seat.
	int applied_ticks = 0;
	LocalVector<int64_t> applied;
	LocalVector<int32_t> change_indices;
	LocalVector<int64_t> change_values;
};

namespace FailoverWire {

constexpr uint8_t MAGIC = 0xFA;
constexpr int64_t NO_TICK = -1;
// Most inputs one packet carries. Past this, the sender is too far ahead.
constexpr int MAX_INPUTS = 32;
constexpr int MAX_APPLIED_TICKS = 8;
constexpr int64_t MAX_TICK = int64_t(1) << 48;
constexpr int MAX_SILENCE_MS = 600000;

void write_header(FailoverWriter &out_writer, const FailoverHeader &in_header);
// Reads and checks a header against the config. Reads no body.
Error read_header(FailoverReader &out_reader, const FailoverConfig &in_config, FailoverHeader &out_header_arg);

void write_input(FailoverWriter &out_writer, const FailoverInputPacket &in_packet);
// Each `read_` of a body reads to the end of the packet. On an error the
// result is unspecified.
Error read_input(FailoverReader &out_reader, FailoverInputPacket &out_packet);

void write_state(FailoverWriter &out_writer, const FailoverStatePacket &in_packet);
Error read_state(FailoverReader &out_reader, const FailoverConfig &in_config, FailoverStatePacket &out_packet);

void write_roster(FailoverWriter &out_writer, const FailoverRoster &in_roster);
Error read_roster(FailoverReader &out_reader, const FailoverConfig &in_config, FailoverRoster &out_roster);

// Fills the changes of `in_packet` so that applying them to `in_baseline` gives `in_current`.
void make_delta(const int64_t *in_baseline, const int64_t *in_current, int in_length_arg, FailoverStatePacket &out_packet);
// Applies the changes of `in_packet` to an envelope of `in_length_arg` values.
void apply_delta(const FailoverStatePacket &in_packet, int64_t *out_envelope, int in_length_arg);

} // namespace FailoverWire
