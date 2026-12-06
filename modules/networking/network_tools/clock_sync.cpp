/**************************************************************************/
/*  clock_sync.cpp                                                        */

#include "clock_sync.h"

#include "core/io/marshalls.h"

int ClockMessage::write(uint8_t *out_buffer_arg) const {
	out_buffer_arg[0] = MAGIC;
	out_buffer_arg[1] = kind;
	encode_uint64(sent, out_buffer_arg + 2);
	if (kind == PING) {
		return PING_SIZE;
	}
	encode_uint64(server, out_buffer_arg + 10);
	return PONG_SIZE;
}

bool ClockMessage::read(const uint8_t *in_data_arg, int in_size_arg, ClockMessage &out_message) {
	if (in_size_arg < PING_SIZE || in_data_arg[0] != MAGIC) {
		return false;
	}
	const uint8_t kind = in_data_arg[1];
	if ((kind != PING || in_size_arg != PING_SIZE) && (kind != PONG || in_size_arg != PONG_SIZE)) {
		return false;
	}
	out_message.kind = kind;
	out_message.sent = decode_uint64(in_data_arg + 2);
	out_message.server = kind == PONG ? decode_uint64(in_data_arg + 10) : 0;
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

void ClockEstimator::add_sample(uint64_t in_sent, uint64_t in_received, uint64_t in_server) {
	if (in_received < in_sent) {
		return;
	}
	const int64_t rtt = int64_t(in_received - in_sent);
	// The server read its clock about halfway through the trip.
	samples[next].rtt = rtt;
	samples[next].offset = int64_t(in_server) + rtt / 2 - int64_t(in_received);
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
