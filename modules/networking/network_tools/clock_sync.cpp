/**************************************************************************/
/*  clock_sync.cpp                                                        */

#include "clock_sync.h"

#include "core/io/marshalls.h"

int ClockMessage::write(uint8_t *r_buffer) const {
	r_buffer[0] = MAGIC;
	r_buffer[1] = kind;
	encode_uint64(sent, r_buffer + 2);
	if (kind == PING) {
		return PING_SIZE;
	}
	encode_uint64(server, r_buffer + 10);
	return PONG_SIZE;
}

bool ClockMessage::read(const uint8_t *p_data, int p_size, ClockMessage &r_message) {
	if (p_size < PING_SIZE || p_data[0] != MAGIC) {
		return false;
	}
	const uint8_t kind = p_data[1];
	if ((kind != PING || p_size != PING_SIZE) && (kind != PONG || p_size != PONG_SIZE)) {
		return false;
	}
	r_message.kind = kind;
	r_message.sent = decode_uint64(p_data + 2);
	r_message.server = kind == PONG ? decode_uint64(p_data + 10) : 0;
	return true;
}

const ClockEstimator::Sample *ClockEstimator::find_best() const {
	const Sample *best = nullptr;
	for (int i = 0; i < count; i++) {
		if (!best || samples[i].rtt < best->rtt) {
			best = &samples[i];
		}
	}
	return best;
}

void ClockEstimator::add_sample(uint64_t p_sent, uint64_t p_received, uint64_t p_server) {
	if (p_received < p_sent) {
		return;
	}
	const int64_t rtt = int64_t(p_received - p_sent);
	// The server read its clock about halfway through the trip.
	samples[next].rtt = rtt;
	samples[next].offset = int64_t(p_server) + rtt / 2 - int64_t(p_received);
	next = (next + 1) % SAMPLES;
	count = MIN(count + 1, SAMPLES);
}

void ClockEstimator::clear() {
	count = 0;
	next = 0;
}

int64_t ClockEstimator::get_rtt() const {
	const Sample *best = find_best();
	return best ? best->rtt : 0;
}

int64_t ClockEstimator::get_offset() const {
	const Sample *best = find_best();
	return best ? best->offset : 0;
}
