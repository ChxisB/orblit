/**************************************************************************/
/*  test_failover_wire.h                                                  */

#pragma once

#include "../failover_wire.h"

#include "tests/test_macros.h"

namespace TestFailoverWire {

FailoverConfig small_config() {
	FailoverConfig config;
	config.players = 3;
	config.slots = 5;
	return config;
}

FailoverHeader make_header(FailoverMessageType in_type_arg) {
	FailoverHeader header;
	header.type = in_type_arg;
	header.sender = 2;
	header.epoch = 41;
	header.authority = 1;
	return header;
}

// Every packet cut short must be refused, whichever field the cut falls in.
template <typename T>
void check_every_cut(const FailoverWriter &in_writer, T in_read) {
	for (int length = 0; length < in_writer.get_size(); length++) {
		FailoverReader reader(in_writer.get_data(), length);
		CHECK_MESSAGE(in_read(reader) != OK, "cut at ", length);
	}
	FailoverReader whole(in_writer.get_data(), in_writer.get_size());
	CHECK(in_read(whole) == OK);
}

TEST_CASE("[Failover][Wire] A varint and a zigzag round trip at their edges") {
	const uint64_t unsigned_values[] = { 0, 1, 127, 128, 300, 16384, 0xFFFFFFFFULL, UINT64_MAX };
	const int64_t signed_values[] = { 0, 1, -1, 63, -64, 64, INT64_MAX, INT64_MIN };
	FailoverWriter writer;
	for (const uint64_t value : unsigned_values) {
		writer.put_varint(value);
	}
	for (const int64_t value : signed_values) {
		writer.put_zigzag(value);
	}
	FailoverReader reader(writer.get_data(), writer.get_size());
	for (const uint64_t value : unsigned_values) {
		CHECK(reader.get_varint() == value);
	}
	for (const int64_t value : signed_values) {
		CHECK(reader.get_zigzag() == value);
	}
	CHECK(reader.finish() == OK);
}

TEST_CASE("[Failover][Wire] A small value takes one byte") {
	FailoverWriter writer;
	writer.put_varint(127);
	writer.put_zigzag(-60);
	CHECK(writer.get_size() == 2);
}

TEST_CASE("[Failover][Wire] A read past the end fails and stays failed") {
	const uint8_t bytes[] = { 0x80 };
	FailoverReader reader(bytes, 1);
	CHECK(reader.get_varint() == 0);
	CHECK(reader.is_failed());
	CHECK(reader.get_u8() == 0);
	CHECK(reader.finish() == ERR_INVALID_DATA);
}

TEST_CASE("[Failover][Wire] A varint that is too long is refused") {
	uint8_t eleven[11];
	memset(eleven, 0xFF, sizeof(eleven));
	FailoverReader long_reader(eleven, 11);
	long_reader.get_varint();
	CHECK(long_reader.is_failed());

	uint8_t overflow[10];
	memset(overflow, 0xFF, sizeof(overflow));
	overflow[9] = 0x02;
	FailoverReader overflow_reader(overflow, 10);
	overflow_reader.get_varint();
	CHECK(overflow_reader.is_failed());
}

TEST_CASE("[Failover][Wire] A bounded read refuses a value over its limit") {
	FailoverWriter writer;
	writer.put_varint(10);
	writer.put_varint(11);
	FailoverReader reader(writer.get_data(), writer.get_size());
	CHECK(reader.get_bounded(10) == 10);
	CHECK_FALSE(reader.is_failed());
	CHECK(reader.get_bounded(10) == 0);
	CHECK(reader.is_failed());
}

TEST_CASE("[Failover][Wire] A packet with a byte left over is refused") {
	FailoverWriter writer;
	writer.put_u8(1);
	writer.put_u8(2);
	FailoverReader reader(writer.get_data(), writer.get_size());
	reader.get_u8();
	CHECK(reader.finish() == ERR_INVALID_DATA);
}

TEST_CASE("[Failover][Wire] A null packet reads as empty") {
	FailoverReader reader(nullptr, 9);
	reader.get_u8();
	CHECK(reader.is_failed());
}

TEST_CASE("[Failover][Wire] A header round trips and every cut is refused") {
	const FailoverConfig config = small_config();
	FailoverWriter writer;
	FailoverWire::write_header(writer, make_header(FailoverMessageType::STATE));
	check_every_cut(writer, [&](FailoverReader &out_reader) {
		FailoverHeader header;
		return FailoverWire::read_header(out_reader, config, header);
	});
	FailoverReader reader(writer.get_data(), writer.get_size());
	FailoverHeader header;
	REQUIRE(FailoverWire::read_header(reader, config, header) == OK);
	CHECK(header.type == FailoverMessageType::STATE);
	CHECK(header.sender == 2);
	CHECK(header.epoch == 41);
	CHECK(header.authority == 1);
}

TEST_CASE("[Failover][Wire] A header with a bad field is refused") {
	const FailoverConfig config = small_config();
	FailoverHeader header = make_header(FailoverMessageType::INPUT);
	FailoverHeader out;

	const auto read_with = [&](const FailoverHeader &in_header) {
		FailoverWriter writer;
		FailoverWire::write_header(writer, in_header);
		FailoverReader reader(writer.get_data(), writer.get_size());
		return FailoverWire::read_header(reader, config, out);
	};
	CHECK(read_with(header) == OK);
	header.sender = config.players;
	CHECK(read_with(header) == ERR_INVALID_DATA);
	header = make_header(FailoverMessageType::INPUT);
	header.authority = config.players;
	CHECK(read_with(header) == ERR_INVALID_DATA);
	header = make_header(FailoverMessageType::INPUT);
	header.epoch = FailoverConfig::MAX_EPOCH + 1;
	CHECK(read_with(header) == ERR_INVALID_DATA);
	header = make_header(FailoverMessageType(0));
	CHECK(read_with(header) == ERR_INVALID_DATA);
	header = make_header(FailoverMessageType(5));
	CHECK(read_with(header) == ERR_INVALID_DATA);

	const uint8_t bad_magic[] = { 0x00, 1, 0, 0, 0, 0 };
	FailoverReader reader(bad_magic, 6);
	CHECK(FailoverWire::read_header(reader, config, out) == ERR_INVALID_DATA);
}

FailoverInputPacket make_input() {
	FailoverInputPacket packet;
	packet.ack_tick = 90;
	packet.host_silence_ms = 120;
	packet.shadow_silence_ms = 15;
	packet.first_tick = 100;
	packet.values.push_back(7);
	packet.values.push_back(-3);
	packet.values.push_back(0);
	return packet;
}

TEST_CASE("[Failover][Wire] An input packet round trips and every cut is refused") {
	FailoverWriter writer;
	FailoverWire::write_input(writer, make_input());
	check_every_cut(writer, [](FailoverReader &out_reader) {
		FailoverInputPacket packet;
		return FailoverWire::read_input(out_reader, packet);
	});
	FailoverReader reader(writer.get_data(), writer.get_size());
	FailoverInputPacket packet;
	REQUIRE(FailoverWire::read_input(reader, packet) == OK);
	CHECK(packet.ack_tick == 90);
	CHECK(packet.host_silence_ms == 120);
	CHECK(packet.shadow_silence_ms == 15);
	CHECK(packet.first_tick == 100);
	REQUIRE(packet.values.size() == 3);
	CHECK(packet.values[0] == 7);
	CHECK(packet.values[1] == -3);
	CHECK(packet.values[2] == 0);
}

TEST_CASE("[Failover][Wire] An input packet with no state held and no values round trips") {
	FailoverInputPacket empty;
	FailoverWriter writer;
	FailoverWire::write_input(writer, empty);
	FailoverReader reader(writer.get_data(), writer.get_size());
	FailoverInputPacket packet;
	packet.ack_tick = 5;
	REQUIRE(FailoverWire::read_input(reader, packet) == OK);
	CHECK(packet.ack_tick == -1);
	CHECK(packet.values.size() == 0);
}

TEST_CASE("[Failover][Wire] An input packet over the limit is refused") {
	FailoverInputPacket packet = make_input();
	for (int i = 0; i < FailoverWire::MAX_INPUTS; i++) {
		packet.values.push_back(i);
	}
	FailoverWriter writer;
	FailoverWire::write_input(writer, packet);
	FailoverReader reader(writer.get_data(), writer.get_size());
	FailoverInputPacket out;
	CHECK(FailoverWire::read_input(reader, out) == ERR_INVALID_DATA);
}

TEST_CASE("[Failover][Wire] A silence over the limit is clamped on write and refused on read") {
	FailoverInputPacket packet = make_input();
	packet.host_silence_ms = FailoverWire::MAX_SILENCE_MS * 4;
	packet.shadow_silence_ms = -5;
	FailoverWriter writer;
	FailoverWire::write_input(writer, packet);
	FailoverReader reader(writer.get_data(), writer.get_size());
	FailoverInputPacket out;
	REQUIRE(FailoverWire::read_input(reader, out) == OK);
	CHECK(out.host_silence_ms == FailoverWire::MAX_SILENCE_MS);
	CHECK(out.shadow_silence_ms == 0);

	FailoverWriter raw;
	raw.put_varint(0);
	raw.put_varint(FailoverWire::MAX_SILENCE_MS + 1);
	raw.put_varint(0);
	raw.put_varint(0);
	raw.put_varint(0);
	FailoverReader raw_reader(raw.get_data(), raw.get_size());
	CHECK(FailoverWire::read_input(raw_reader, out) == ERR_INVALID_DATA);
}

FailoverStatePacket make_state(const FailoverConfig &in_config) {
	FailoverStatePacket packet;
	packet.tick = 500;
	packet.base_tick = 497;
	packet.your_latest = 503;
	packet.applied_ticks = 2;
	for (int i = 0; i < packet.applied_ticks * in_config.players; i++) {
		packet.applied.push_back(i - 2);
	}
	packet.change_indices.push_back(0);
	packet.change_values.push_back(11);
	packet.change_indices.push_back(4);
	packet.change_values.push_back(-12);
	packet.change_indices.push_back(7);
	packet.change_values.push_back(INT64_MIN);
	return packet;
}

TEST_CASE("[Failover][Wire] A state packet round trips and every cut is refused") {
	const FailoverConfig config = small_config();
	FailoverWriter writer;
	FailoverWire::write_state(writer, make_state(config));
	check_every_cut(writer, [&](FailoverReader &out_reader) {
		FailoverStatePacket packet;
		return FailoverWire::read_state(out_reader, config, packet);
	});
	FailoverReader reader(writer.get_data(), writer.get_size());
	FailoverStatePacket packet;
	REQUIRE(FailoverWire::read_state(reader, config, packet) == OK);
	CHECK(packet.tick == 500);
	CHECK(packet.base_tick == 497);
	CHECK(packet.your_latest == 503);
	CHECK(packet.applied_ticks == 2);
	REQUIRE(packet.applied.size() == 6);
	CHECK(packet.applied[5] == 3);
	REQUIRE(packet.change_indices.size() == 3);
	CHECK(packet.change_indices[1] == 4);
	CHECK(packet.change_values[1] == -12);
	CHECK(packet.change_indices[2] == 7);
	CHECK(packet.change_values[2] == INT64_MIN);
}

TEST_CASE("[Failover][Wire] A full state has no baseline and no latest input") {
	const FailoverConfig config = small_config();
	FailoverStatePacket full;
	full.tick = 0;
	FailoverWriter writer;
	FailoverWire::write_state(writer, full);
	FailoverReader reader(writer.get_data(), writer.get_size());
	FailoverStatePacket packet;
	REQUIRE(FailoverWire::read_state(reader, config, packet) == OK);
	CHECK(packet.base_tick == -1);
	CHECK(packet.your_latest == -1);
	CHECK(packet.applied_ticks == 0);
}

TEST_CASE("[Failover][Wire] A state with a bad field is refused") {
	const FailoverConfig config = small_config();
	FailoverStatePacket out;
	const auto read_with = [&](const FailoverStatePacket &in_packet) {
		FailoverWriter writer;
		FailoverWire::write_state(writer, in_packet);
		FailoverReader reader(writer.get_data(), writer.get_size());
		return FailoverWire::read_state(reader, config, out);
	};

	FailoverStatePacket packet = make_state(config);
	CHECK(read_with(packet) == OK);
	packet.change_indices[2] = config.players + config.slots;
	CHECK(read_with(packet) == ERR_INVALID_DATA);

	packet = make_state(config);
	packet.base_tick = packet.tick;
	CHECK(read_with(packet) == ERR_INVALID_DATA);

	packet = make_state(config);
	packet.applied_ticks = FailoverWire::MAX_APPLIED_TICKS + 1;
	packet.applied.clear();
	for (int i = 0; i < packet.applied_ticks * config.players; i++) {
		packet.applied.push_back(0);
	}
	CHECK(read_with(packet) == ERR_INVALID_DATA);

	packet = make_state(config);
	for (int i = 0; i < config.players + config.slots; i++) {
		packet.change_indices.push_back(i);
		packet.change_values.push_back(i);
	}
	CHECK(read_with(packet) == ERR_INVALID_DATA);
}

TEST_CASE("[Failover][Wire] A change count over the envelope is refused before it is read") {
	const FailoverConfig config = small_config();
	FailoverWriter writer;
	writer.put_varint(10);
	writer.put_varint(0);
	writer.put_varint(0);
	writer.put_varint(0);
	writer.put_varint(config.players + config.slots + 1);
	FailoverReader reader(writer.get_data(), writer.get_size());
	FailoverStatePacket packet;
	CHECK(FailoverWire::read_state(reader, config, packet) == ERR_INVALID_DATA);
}

TEST_CASE("[Failover][Wire] A delta applied to its baseline gives the current envelope") {
	const int64_t baseline[] = { 1, 2, 3, 4, 5, 6, 7, 8 };
	const int64_t current[] = { 1, 9, 3, 4, 0, 6, 7, -8 };
	FailoverStatePacket packet;
	FailoverWire::make_delta(baseline, current, 8, packet);
	REQUIRE(packet.change_indices.size() == 3);
	int64_t rebuilt[8];
	memcpy(rebuilt, baseline, sizeof(rebuilt));
	FailoverWire::apply_delta(packet, rebuilt, 8);
	CHECK(memcmp(rebuilt, current, sizeof(rebuilt)) == 0);
}

TEST_CASE("[Failover][Wire] A delta against zero is the full state") {
	const int64_t zero[8] = {};
	const int64_t current[] = { 0, 9, 0, 4, 0, 0, 7, -8 };
	FailoverStatePacket packet;
	FailoverWire::make_delta(zero, current, 8, packet);
	CHECK(packet.change_indices.size() == 4);
	int64_t rebuilt[8] = {};
	FailoverWire::apply_delta(packet, rebuilt, 8);
	CHECK(memcmp(rebuilt, current, sizeof(rebuilt)) == 0);
}

TEST_CASE("[Failover][Wire] An unchanged envelope makes an empty delta") {
	const int64_t state[] = { 3, 3, 3 };
	FailoverStatePacket packet;
	packet.change_indices.push_back(1);
	packet.change_values.push_back(1);
	FailoverWire::make_delta(state, state, 3, packet);
	CHECK(packet.change_indices.size() == 0);
	CHECK(packet.change_values.size() == 0);
}

TEST_CASE("[Failover][Wire] A delta never writes past the envelope") {
	FailoverStatePacket packet;
	packet.change_indices.push_back(2);
	packet.change_values.push_back(5);
	packet.change_indices.push_back(3);
	packet.change_values.push_back(6);
	packet.change_indices.push_back(-1);
	packet.change_values.push_back(7);
	int64_t guarded[4] = { 0, 0, 0, 99 };
	FailoverWire::apply_delta(packet, guarded, 3);
	CHECK(guarded[2] == 5);
	CHECK(guarded[3] == 99);
}

TEST_CASE("[Failover][Wire] A roster round trips and every cut is refused") {
	const FailoverConfig config = small_config();
	const FailoverRoster sent = FailoverRoster(3).promoted(2, 5);
	FailoverWriter writer;
	FailoverWire::write_roster(writer, sent);
	check_every_cut(writer, [&](FailoverReader &out_reader) {
		FailoverRoster roster(3);
		return FailoverWire::read_roster(out_reader, config, roster);
	});
	FailoverReader reader(writer.get_data(), writer.get_size());
	FailoverRoster roster(3);
	REQUIRE(FailoverWire::read_roster(reader, config, roster) == OK);
	CHECK(roster.get_epoch() == 5);
	CHECK(memcmp(roster.get_order(), sent.get_order(), 3) == 0);
}

TEST_CASE("[Failover][Wire] A roster that lists a seat twice is refused") {
	const FailoverConfig config = small_config();
	FailoverWriter writer;
	writer.put_varint(1);
	writer.put_varint(3);
	writer.put_u8(1);
	writer.put_u8(1);
	writer.put_u8(2);
	FailoverReader reader(writer.get_data(), writer.get_size());
	FailoverRoster roster(3);
	CHECK(FailoverWire::read_roster(reader, config, roster) == ERR_INVALID_DATA);
	CHECK(roster.get_epoch() == 0);
}

TEST_CASE("[Failover][Wire] Garbage never crashes a reader") {
	const FailoverConfig config = small_config();
	uint32_t seed = 12345;
	uint8_t bytes[96];
	for (int round = 0; round < 2000; round++) {
		const int length = int(seed % 97);
		for (int i = 0; i < length; i++) {
			seed = seed * 1664525u + 1013904223u;
			bytes[i] = uint8_t(seed >> 24);
		}
		FailoverReader a(bytes, length);
		FailoverHeader header;
		FailoverWire::read_header(a, config, header);
		FailoverReader b(bytes, length);
		FailoverInputPacket input;
		FailoverWire::read_input(b, input);
		FailoverReader c(bytes, length);
		FailoverStatePacket state;
		FailoverWire::read_state(c, config, state);
		FailoverReader d(bytes, length);
		FailoverRoster roster(3);
		FailoverWire::read_roster(d, config, roster);
		seed = seed * 1664525u + 1013904223u;
	}
	CHECK(true);
}

} // namespace TestFailoverWire
