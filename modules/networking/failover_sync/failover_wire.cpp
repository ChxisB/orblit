/**************************************************************************/
/*  failover_wire.cpp                                                     */

#include "failover_wire.h"

void FailoverWriter::put_u8(uint8_t in_value) {
	bytes.push_back(in_value);
}

void FailoverWriter::put_u16(uint16_t in_value) {
	put_u8(uint8_t(in_value & 0xFF));
	put_u8(uint8_t(in_value >> 8));
}

void FailoverWriter::put_varint(uint64_t in_value) {
	while (in_value >= 0x80) {
		put_u8(uint8_t((in_value & 0x7F) | 0x80));
		in_value >>= 7;
	}
	put_u8(uint8_t(in_value));
}

void FailoverWriter::put_zigzag(int64_t in_value) {
	put_varint((uint64_t(in_value) << 1) ^ uint64_t(in_value >> 63));
}

uint8_t FailoverReader::get_u8() {
	if (failed || position >= size) {
		failed = true;
		return 0;
	}
	return data[position++];
}

uint16_t FailoverReader::get_u16() {
	const uint16_t low = get_u8();
	const uint16_t high = get_u8();
	return uint16_t(low | (high << 8));
}

uint64_t FailoverReader::get_varint() {
	uint64_t value = 0;
	// The tenth byte holds one bit, so it must be 0 or 1. Every longer
	// encoding is refused there, and the loop never reaches an eleventh byte.
	for (int shift = 0;; shift += 7) {
		const uint8_t byte = get_u8();
		if (failed || (shift == 63 && byte > 1)) {
			failed = true;
			return 0;
		}
		value |= uint64_t(byte & 0x7F) << shift;
		if ((byte & 0x80) == 0) {
			return value;
		}
	}
}

int64_t FailoverReader::get_zigzag() {
	const uint64_t value = get_varint();
	return int64_t(value >> 1) ^ -int64_t(value & 1);
}

int64_t FailoverReader::get_bounded(int64_t in_max) {
	const uint64_t value = get_varint();
	if (value > uint64_t(in_max)) {
		failed = true;
		return 0;
	}
	return int64_t(value);
}

Error FailoverReader::finish() const {
	return failed || position != size ? ERR_INVALID_DATA : OK;
}

namespace FailoverWire {

void write_header(FailoverWriter &out_writer, const FailoverHeader &in_header) {
	out_writer.put_u8(MAGIC);
	out_writer.put_u8(uint8_t(in_header.type));
	out_writer.put_u8(uint8_t(in_header.sender));
	out_writer.put_u16(uint16_t(in_header.epoch));
	out_writer.put_u8(uint8_t(in_header.authority));
}

Error read_header(FailoverReader &out_reader, const FailoverConfig &in_config, FailoverHeader &out_header_arg) {
	const uint8_t magic = out_reader.get_u8();
	const uint8_t type = out_reader.get_u8();
	const int sender = out_reader.get_u8();
	const int epoch = out_reader.get_u16();
	const int authority = out_reader.get_u8();
	const bool type_ok = type >= uint8_t(FailoverMessageType::INPUT) && type <= uint8_t(FailoverMessageType::HANDOFF);
	const bool seats_ok = sender < in_config.players && authority < in_config.players;
	if (out_reader.is_failed() || magic != MAGIC || !type_ok || !seats_ok || epoch > FailoverConfig::MAX_EPOCH) {
		return ERR_INVALID_DATA;
	}
	out_header_arg.type = FailoverMessageType(type);
	out_header_arg.sender = sender;
	out_header_arg.epoch = epoch;
	out_header_arg.authority = authority;
	return OK;
}

void write_input(FailoverWriter &out_writer, const FailoverInputPacket &in_packet) {
	out_writer.put_varint(uint64_t(in_packet.ack_tick + 1));
	out_writer.put_varint(uint64_t(CLAMP(in_packet.host_silence_ms, 0, MAX_SILENCE_MS)));
	out_writer.put_varint(uint64_t(CLAMP(in_packet.shadow_silence_ms, 0, MAX_SILENCE_MS)));
	out_writer.put_varint(uint64_t(in_packet.first_tick));
	out_writer.put_varint(in_packet.values.size());
	for (const int64_t value : in_packet.values) {
		out_writer.put_zigzag(value);
	}
}

Error read_input(FailoverReader &out_reader, FailoverInputPacket &out_packet) {
	out_packet.ack_tick = out_reader.get_bounded(MAX_TICK + 1) - 1;
	out_packet.host_silence_ms = int(out_reader.get_bounded(MAX_SILENCE_MS));
	out_packet.shadow_silence_ms = int(out_reader.get_bounded(MAX_SILENCE_MS));
	out_packet.first_tick = out_reader.get_bounded(MAX_TICK);
	const int count = int(out_reader.get_bounded(MAX_INPUTS));
	out_packet.values.clear();
	for (int i = 0; i < count && !out_reader.is_failed(); i++) {
		out_packet.values.push_back(out_reader.get_zigzag());
	}
	return out_reader.finish();
}

void write_state(FailoverWriter &out_writer, const FailoverStatePacket &in_packet) {
	out_writer.put_varint(uint64_t(in_packet.tick));
	out_writer.put_varint(uint64_t(in_packet.base_tick + 1));
	out_writer.put_varint(uint64_t(in_packet.your_latest + 1));
	out_writer.put_varint(uint64_t(in_packet.applied_ticks));
	for (const int64_t value : in_packet.applied) {
		out_writer.put_zigzag(value);
	}
	out_writer.put_varint(in_packet.change_indices.size());
	int64_t previous = -1;
	for (uint32_t i = 0; i < in_packet.change_indices.size(); i++) {
		// The indices rise, so the gap to the one before is enough.
		out_writer.put_varint(uint64_t(in_packet.change_indices[i] - previous - 1));
		out_writer.put_zigzag(in_packet.change_values[i]);
		previous = in_packet.change_indices[i];
	}
}

static void read_applied(FailoverReader &out_reader, int in_players, FailoverStatePacket &out_packet) {
	out_packet.applied_ticks = int(out_reader.get_bounded(MAX_APPLIED_TICKS));
	out_packet.applied.clear();
	for (int i = 0; i < out_packet.applied_ticks * in_players && !out_reader.is_failed(); i++) {
		out_packet.applied.push_back(out_reader.get_zigzag());
	}
}

static void read_changes(FailoverReader &out_reader, int in_length_arg, FailoverStatePacket &out_packet) {
	const int count = int(out_reader.get_bounded(in_length_arg));
	out_packet.change_indices.clear();
	out_packet.change_values.clear();
	int64_t index = -1;
	for (int i = 0; i < count && !out_reader.is_failed(); i++) {
		index += 1 + out_reader.get_bounded(in_length_arg);
		if (index >= in_length_arg) {
			out_reader.fail();
			return;
		}
		out_packet.change_indices.push_back(int32_t(index));
		out_packet.change_values.push_back(out_reader.get_zigzag());
	}
}

Error read_state(FailoverReader &out_reader, const FailoverConfig &in_config, FailoverStatePacket &out_packet) {
	out_packet.tick = out_reader.get_bounded(MAX_TICK);
	out_packet.base_tick = out_reader.get_bounded(MAX_TICK + 1) - 1;
	out_packet.your_latest = out_reader.get_bounded(MAX_TICK + 1) - 1;
	read_applied(out_reader, in_config.players, out_packet);
	read_changes(out_reader, in_config.players + in_config.slots, out_packet);
	// A state cannot be a change against one that comes after it.
	if (out_packet.base_tick >= out_packet.tick) {
		out_reader.fail();
	}
	return out_reader.finish();
}

void write_roster(FailoverWriter &out_writer, const FailoverRoster &in_roster) {
	out_writer.put_varint(uint64_t(in_roster.get_epoch()));
	out_writer.put_varint(uint64_t(in_roster.get_count()));
	for (int i = 0; i < in_roster.get_count(); i++) {
		out_writer.put_u8(in_roster.get_order()[i]);
	}
}

Error read_roster(FailoverReader &out_reader, const FailoverConfig &in_config, FailoverRoster &out_roster) {
	const int epoch = int(out_reader.get_bounded(FailoverConfig::MAX_EPOCH));
	const int count = int(out_reader.get_bounded(FailoverConfig::MAX_PLAYERS));
	uint8_t order[FailoverConfig::MAX_PLAYERS] = {};
	for (int i = 0; i < count; i++) {
		order[i] = out_reader.get_u8();
	}
	if (out_reader.finish() != OK) {
		return ERR_INVALID_DATA;
	}
	return FailoverRoster::parse(epoch, order, count, in_config.players, out_roster) == OK ? OK : ERR_INVALID_DATA;
}

void make_delta(const int64_t *in_baseline, const int64_t *in_current, int in_length_arg, FailoverStatePacket &out_packet) {
	out_packet.change_indices.clear();
	out_packet.change_values.clear();
	for (int i = 0; i < in_length_arg; i++) {
		if (in_baseline[i] != in_current[i]) {
			out_packet.change_indices.push_back(i);
			out_packet.change_values.push_back(in_current[i]);
		}
	}
}

void apply_delta(const FailoverStatePacket &in_packet, int64_t *out_envelope, int in_length_arg) {
	for (uint32_t i = 0; i < in_packet.change_indices.size(); i++) {
		// An index out of range is dropped, not written, so a bad packet cannot reach past the envelope.
		if (in_packet.change_indices[i] >= 0 && in_packet.change_indices[i] < in_length_arg) {
			out_envelope[in_packet.change_indices[i]] = in_packet.change_values[i];
		}
	}
}

} // namespace FailoverWire
