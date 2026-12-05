/**************************************************************************/
/*  network_condition.cpp                                                 */

#include "network_condition.h"

Error NetworkConditionConfig::validate(const NetworkConditionConfig &p_config) {
	const bool latency_ok = p_config.latency_ms >= 0 && p_config.latency_ms <= MAX_LATENCY_MS;
	const bool jitter_ok = p_config.jitter_ms >= 0 && p_config.jitter_ms <= MAX_JITTER_MS;
	const bool loss_ok = p_config.loss_percent >= 0 && p_config.loss_percent <= 100;
	return latency_ok && jitter_ok && loss_ok ? OK : ERR_INVALID_PARAMETER;
}

NetworkCondition::NetworkCondition(uint64_t p_seed) :
		random(p_seed) {
	held.reserve(64);
}

uint64_t NetworkCondition::pick_due(uint64_t p_now, int p_from, MultiplayerPeer::TransferMode p_mode) {
	uint64_t due = p_now + uint64_t(config.latency_ms) * 1000;
	if (config.jitter_ms > 0) {
		due += random.rand() % (uint64_t(config.jitter_ms) * 1000 + 1);
	}
	if (p_mode == MultiplayerPeer::TRANSFER_MODE_UNRELIABLE) {
		return due;
	}
	uint64_t &latest = ordered_due[p_from];
	due = MAX(due, latest);
	latest = due;
	return due;
}

void NetworkCondition::submit(uint64_t p_now, const Packet &p_packet) {
	if (p_packet.mode != MultiplayerPeer::TRANSFER_MODE_RELIABLE && random.randf() * 100.0f < config.loss_percent) {
		dropped_count++;
		return;
	}
	if (int(held.size()) >= MAX_HELD) {
		overflow_count++;
		return;
	}
	// The bytes are shared with the caller's copy until one of them is written.
	Packet packet = p_packet;
	packet.due = pick_due(p_now, packet.from, packet.mode);
	uint32_t at = held.size();
	while (at > 0 && held[at - 1].due > packet.due) {
		at--;
	}
	held.insert(at, packet);
}

const NetworkCondition::Packet *NetworkCondition::peek(uint64_t p_now) const {
	return !held.is_empty() && held[0].due <= p_now ? &held[0] : nullptr;
}

void NetworkCondition::pop() {
	if (!held.is_empty()) {
		held.remove_at(0);
	}
}

void NetworkCondition::clear() {
	held.clear();
	ordered_due.clear();
}

int NetworkCondition::get_due_count(uint64_t p_now) const {
	int count = 0;
	while (count < int(held.size()) && held[count].due <= p_now) {
		count++;
	}
	return count;
}
