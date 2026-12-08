/**************************************************************************/
/*  failover_wire.cpp                                                     */

#include "failover_wire.h"

void FailoverWriter::put_u8(uint8_t p_value) {
	bytes.push_back(p_value);
}

void FailoverWriter::put_u16(uint16_t p_value) {
	put_u8(uint8_t(p_value & 0xFF));
	put_u8(uint8_t(p_value >> 8));
}

void FailoverWriter::put_varint(uint64_t p_value) {
	while (p_value >= 0x80) {
		put_u8(uint8_t((p_value & 0x7F) | 0x80));
		p_value >>= 7;
	}
	put_u8(uint8_t(p_value));
}

void FailoverWriter::put_zigzag(int64_t p_value) {
	put_varint((uint64_t(p_value) << 1) ^ uint64_t(p_value >> 63));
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

int64_t FailoverReader::get_bounded(int64_t p_max) {
	const uint64_t value = get_varint();
	if (value > uint64_t(p_max)) {
		failed = true;
		return 0;
	}
	return int64_t(value);
}

Error FailoverReader::finish() const {
	return failed || position != size ? ERR_INVALID_DATA : OK;
}

namespace FailoverWire {

void write_header(FailoverWriter &r_writer, const FailoverHeader &p_header) {
	r_writer.put_u8(MAGIC);
	r_writer.put_u8(uint8_t(p_header.type));
	r_writer.put_u8(uint8_t(p_header.sender));
	r_writer.put_u16(uint16_t(p_header.epoch));
	r_writer.put_u8(uint8_t(p_header.authority));
}

Error read_header(FailoverReader &r_reader, const FailoverConfig &p_config, FailoverHeader &r_header) {
	const uint8_t magic = r_reader.get_u8();
	const uint8_t type = r_reader.get_u8();
	const int sender = r_reader.get_u8();
	const int epoch = r_reader.get_u16();
	const int authority = r_reader.get_u8();
	const bool type_ok = type >= uint8_t(FailoverMessageType::INPUT) && type <= uint8_t(FailoverMessageType::HANDOFF);
	const bool seats_ok = sender < p_config.players && authority < p_config.players;
	if (r_reader.is_failed() || magic != MAGIC || !type_ok || !seats_ok || epoch > FailoverConfig::MAX_EPOCH) {
		return ERR_INVALID_DATA;
	}
	r_header.type = FailoverMessageType(type);
	r_header.sender = sender;
	r_header.epoch = epoch;
	r_header.authority = authority;
	return OK;
}

void write_input(FailoverWriter &r_writer, const FailoverInputPacket &p_packet) {
	r_writer.put_varint(uint64_t(p_packet.ack_tick + 1));
	r_writer.put_varint(uint64_t(CLAMP(p_packet.host_silence_ms, 0, MAX_SILENCE_MS)));
	r_writer.put_varint(uint64_t(CLAMP(p_packet.shadow_silence_ms, 0, MAX_SILENCE_MS)));
	r_writer.put_varint(uint64_t(p_packet.first_tick));
	r_writer.put_varint(p_packet.values.size());
	for (const int64_t value : p_packet.values) {
		r_writer.put_zigzag(value);
	}
}

Error read_input(FailoverReader &r_reader, FailoverInputPacket &r_packet) {
	r_packet.ack_tick = r_reader.get_bounded(MAX_TICK + 1) - 1;
	r_packet.host_silence_ms = int(r_reader.get_bounded(MAX_SILENCE_MS));
	r_packet.shadow_silence_ms = int(r_reader.get_bounded(MAX_SILENCE_MS));
	r_packet.first_tick = r_reader.get_bounded(MAX_TICK);
	const int count = int(r_reader.get_bounded(MAX_INPUTS));
	r_packet.values.clear();
	for (int i = 0; i < count && !r_reader.is_failed(); i++) {
		r_packet.values.push_back(r_reader.get_zigzag());
	}
	return r_reader.finish();
}

void write_state(FailoverWriter &r_writer, const FailoverStatePacket &p_packet) {
	r_writer.put_varint(uint64_t(p_packet.tick));
	r_writer.put_varint(uint64_t(p_packet.base_tick + 1));
	r_writer.put_varint(uint64_t(p_packet.your_latest + 1));
	r_writer.put_varint(uint64_t(p_packet.applied_ticks));
	for (const int64_t value : p_packet.applied) {
		r_writer.put_zigzag(value);
	}
	r_writer.put_varint(p_packet.change_indices.size());
	int64_t previous = -1;
	for (uint32_t i = 0; i < p_packet.change_indices.size(); i++) {
		// The indices rise, so the gap to the one before is enough.
		r_writer.put_varint(uint64_t(p_packet.change_indices[i] - previous - 1));
		r_writer.put_zigzag(p_packet.change_values[i]);
		previous = p_packet.change_indices[i];
	}
}

static void read_applied(FailoverReader &r_reader, int p_players, FailoverStatePacket &r_packet) {
	r_packet.applied_ticks = int(r_reader.get_bounded(MAX_APPLIED_TICKS));
	r_packet.applied.clear();
	for (int i = 0; i < r_packet.applied_ticks * p_players && !r_reader.is_failed(); i++) {
		r_packet.applied.push_back(r_reader.get_zigzag());
	}
}

static void read_changes(FailoverReader &r_reader, int p_length, FailoverStatePacket &r_packet) {
	const int count = int(r_reader.get_bounded(p_length));
	r_packet.change_indices.clear();
	r_packet.change_values.clear();
	int64_t index = -1;
	for (int i = 0; i < count && !r_reader.is_failed(); i++) {
		index += 1 + r_reader.get_bounded(p_length);
		if (index >= p_length) {
			r_reader.fail();
			return;
		}
		r_packet.change_indices.push_back(int32_t(index));
		r_packet.change_values.push_back(r_reader.get_zigzag());
	}
}

Error read_state(FailoverReader &r_reader, const FailoverConfig &p_config, FailoverStatePacket &r_packet) {
	r_packet.tick = r_reader.get_bounded(MAX_TICK);
	r_packet.base_tick = r_reader.get_bounded(MAX_TICK + 1) - 1;
	r_packet.your_latest = r_reader.get_bounded(MAX_TICK + 1) - 1;
	read_applied(r_reader, p_config.players, r_packet);
	read_changes(r_reader, p_config.players + p_config.slots, r_packet);
	// A state cannot be a change against one that comes after it.
	if (r_packet.base_tick >= r_packet.tick) {
		r_reader.fail();
	}
	return r_reader.finish();
}

void write_roster(FailoverWriter &r_writer, const FailoverRoster &p_roster) {
	r_writer.put_varint(uint64_t(p_roster.get_epoch()));
	r_writer.put_varint(uint64_t(p_roster.get_count()));
	for (int i = 0; i < p_roster.get_count(); i++) {
		r_writer.put_u8(p_roster.get_order()[i]);
	}
}

Error read_roster(FailoverReader &r_reader, const FailoverConfig &p_config, FailoverRoster &r_roster) {
	const int epoch = int(r_reader.get_bounded(FailoverConfig::MAX_EPOCH));
	const int count = int(r_reader.get_bounded(FailoverConfig::MAX_PLAYERS));
	uint8_t order[FailoverConfig::MAX_PLAYERS] = {};
	for (int i = 0; i < count; i++) {
		order[i] = r_reader.get_u8();
	}
	if (r_reader.finish() != OK) {
		return ERR_INVALID_DATA;
	}
	return FailoverRoster::parse(epoch, order, count, p_config.players, r_roster) == OK ? OK : ERR_INVALID_DATA;
}

void make_delta(const int64_t *p_baseline, const int64_t *p_current, int p_length, FailoverStatePacket &r_packet) {
	r_packet.change_indices.clear();
	r_packet.change_values.clear();
	for (int i = 0; i < p_length; i++) {
		if (p_baseline[i] != p_current[i]) {
			r_packet.change_indices.push_back(i);
			r_packet.change_values.push_back(p_current[i]);
		}
	}
}

void apply_delta(const FailoverStatePacket &p_packet, int64_t *r_envelope, int p_length) {
	for (uint32_t i = 0; i < p_packet.change_indices.size(); i++) {
		// An index out of range is dropped, not written, so a bad packet cannot reach past the envelope.
		if (p_packet.change_indices[i] >= 0 && p_packet.change_indices[i] < p_length) {
			r_envelope[p_packet.change_indices[i]] = p_packet.change_values[i];
		}
	}
}

} // namespace FailoverWire
