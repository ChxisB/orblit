/**************************************************************************/
/*  failover_session.cpp                                                  */

#include "failover_session.h"

FailoverSession::FailoverSession(const FailoverConfig &in_config, RollbackGame &in_game, RollbackLink &in_link) :
		config(in_config),
		link(in_link),
		roster(in_config.players),
		detector(in_config),
		core(in_config, in_game),
		view(in_config, in_game),
		sent_states(in_config.players + in_config.slots),
		received_states(in_config.players + in_config.slots),
		own_inputs(1),
		predicted_hashes(1) {
	zeros.resize(core.get_envelope_size());
	incoming.resize(core.get_envelope_size());
	for (int64_t &value : zeros) {
		value = 0;
	}
	for (int seat = 0; seat < FailoverConfig::MAX_PLAYERS; seat++) {
		acked_tick[seat] = -1;
		latest_input[seat] = -1;
	}
}

Error FailoverSession::set_start_value(int in_slot, int64_t in_value) {
	if (frames != 0) {
		return ERR_UNAVAILABLE;
	}
	const Error error = core.set_start_value(in_slot, in_value);
	return error == OK ? view.set_start_value(in_slot, in_value) : error;
}

FailoverSession::Role FailoverSession::get_role() const {
	switch (roster.find_position(config.local_player)) {
		case 0:
			return Role::HOST;
		case 1:
			return Role::SHADOW;
		case 2:
			return Role::STANDBY;
		default:
			return Role::PLAYER;
	}
}

int64_t FailoverSession::get_tick() const {
	return get_role() == Role::HOST ? core.get_tick() : view.get_tick();
}

const int64_t *FailoverSession::get_state() const {
	return get_role() == Role::HOST ? core.get_state() : view.get_state();
}

uint64_t FailoverSession::get_hash() const {
	return get_role() == Role::HOST ? core.get_hash() : view.get_hash();
}

FailoverHeader FailoverSession::make_header(FailoverMessageType in_type_arg) const {
	FailoverHeader header;
	header.type = in_type_arg;
	header.sender = config.local_player;
	header.epoch = roster.get_epoch();
	header.authority = roster.get_host();
	return header;
}

void FailoverSession::send_packet(int in_seat, const FailoverWriter &in_writer) {
	link.send(in_seat, in_writer.get_data(), in_writer.get_size());
}

void FailoverSession::advance(int64_t in_now_ms, int64_t in_input) {
	last_input = in_input;
	frames++;
	if (get_role() == Role::HOST) {
		advance_host(in_now_ms);
	} else {
		advance_follower(in_now_ms);
	}
}

void FailoverSession::advance_host(int64_t in_now_ms) {
	// A late copy of an input already held fails, and that is meant: the first one stays.
	core.receive_input(config.local_player, core.get_tick(), last_input);
	core.step();
	sent_states.put(core.get_tick(), core.get_envelope());
	confirmed_tick = core.get_tick();
	confirmed_hash = core.get_hash();
	if (!is_cut_off(in_now_ms)) {
		send_states();
	}
}

bool FailoverSession::is_cut_off(int64_t in_now_ms) const {
	int64_t quietest = FailoverDetector::NEVER_HEARD;
	for (int position = 0; position < roster.get_count(); position++) {
		const int seat = roster.get_seat(position);
		if (seat != config.local_player) {
			quietest = MIN(quietest, detector.get_silence(seat, in_now_ms));
		}
	}
	// A host that has heard nobody yet keeps sending, so a player can find it.
	const bool armed = quietest < FailoverDetector::NEVER_HEARD;
	return armed && quietest >= config.detect_ms - config.cutoff_margin_ms;
}

void FailoverSession::send_states() {
	for (int position = 0; position < roster.get_count(); position++) {
		const int seat = roster.get_seat(position);
		if (seat != config.local_player) {
			send_state_to(seat);
		}
	}
}

void FailoverSession::send_state_to(int in_seat) {
	const int64_t base_tick = acked_tick[in_seat];
	const int64_t *base = base_tick < core.get_tick() ? sent_states.find(base_tick) : nullptr;
	FailoverStatePacket packet;
	packet.tick = core.get_tick();
	packet.base_tick = base != nullptr ? base_tick : FailoverWire::NO_TICK;
	packet.your_latest = latest_input[in_seat];
	FailoverWire::make_delta(base != nullptr ? base : zeros.ptr(), core.get_envelope(), core.get_envelope_size(), packet);
	FailoverWriter writer;
	FailoverWire::write_header(writer, make_header(FailoverMessageType::STATE));
	FailoverWire::write_state(writer, packet);
	send_packet(in_seat, writer);
}

void FailoverSession::advance_follower(int64_t in_now_ms) {
	if (synced) {
		const int steps = get_steer_steps();
		for (int i = 0; i < steps; i++) {
			step_view();
		}
	}
	send_input(in_now_ms);
}

int FailoverSession::get_steer_steps() const {
	if (host_latest < 0 || frames % STEER_PERIOD != 0) {
		return 1;
	}
	// How many ticks before the host needs them it holds this player's inputs.
	const int64_t slack = host_latest - confirmed_tick;
	if (slack < config.slack_ticks) {
		return 2;
	}
	return slack > config.slack_ticks + SLACK_BAND ? 0 : 1;
}

void FailoverSession::step_view() {
	const int64_t tick = view.get_tick();
	if (own_inputs.find(tick) == nullptr) {
		own_inputs.put(tick, &last_input);
		view.receive_input(config.local_player, tick, last_input);
	}
	view.step();
	const int64_t hash = int64_t(view.get_hash());
	predicted_hashes.put(view.get_tick(), &hash);
}

int FailoverSession::get_silence_ms(int in_seat, int64_t in_now_ms) const {
	if (!roster.has_seat(in_seat)) {
		return FailoverWire::MAX_SILENCE_MS;
	}
	return int(MIN(detector.get_silence(in_seat, in_now_ms), int64_t(FailoverWire::MAX_SILENCE_MS)));
}

void FailoverSession::send_input(int64_t in_now_ms) {
	FailoverInputPacket packet;
	packet.ack_tick = confirmed_tick;
	packet.host_silence_ms = get_silence_ms(roster.get_host(), in_now_ms);
	packet.shadow_silence_ms = get_silence_ms(roster.get_shadow(), in_now_ms);
	fill_inputs(packet);
	FailoverWriter writer;
	FailoverWire::write_header(writer, make_header(FailoverMessageType::INPUT));
	FailoverWire::write_input(writer, packet);
	send_packet(roster.get_host(), writer);
}

void FailoverSession::fill_inputs(FailoverInputPacket &out_packet) const {
	// Inputs the host already holds are left out, and a lost packet is covered by the next.
	const int64_t newest = view.get_tick() - 1;
	const int64_t first = MAX(MAX(host_latest + 1, newest - FailoverWire::MAX_INPUTS + 1), own_first);
	out_packet.first_tick = first;
	for (int64_t tick = first; tick <= newest; tick++) {
		const int64_t *value = own_inputs.find(tick);
		if (value == nullptr) {
			break;
		}
		out_packet.values.push_back(*value);
	}
}

void FailoverSession::receive(int in_from, const uint8_t *in_data_arg, int in_size_arg, int64_t in_now_ms) {
	FailoverReader reader(in_data_arg, in_size_arg);
	FailoverHeader header;
	if (FailoverWire::read_header(reader, config, header) != OK) {
		counters.bad_packets++;
		return;
	}
	// The link says who sent a packet. The header only says it again.
	if (header.sender != in_from || in_from == config.local_player) {
		counters.forged++;
		return;
	}
	if (header.type == FailoverMessageType::INPUT) {
		handle_input(header, reader, in_now_ms);
	} else if (header.type == FailoverMessageType::STATE) {
		handle_state(header, reader, in_now_ms);
	} else {
		counters.ignored++;
	}
}

void FailoverSession::handle_input(const FailoverHeader &in_header, FailoverReader &out_reader, int64_t in_now_ms) {
	FailoverInputPacket packet;
	if (FailoverWire::read_input(out_reader, packet) != OK) {
		counters.bad_packets++;
		return;
	}
	const bool for_me = get_role() == Role::HOST && in_header.epoch == roster.get_epoch() && in_header.authority == config.local_player;
	if (!for_me || !roster.has_seat(in_header.sender)) {
		counters.ignored++;
		return;
	}
	detector.hear(in_header.sender, in_now_ms);
	take_ack(in_header.sender, packet.ack_tick);
	hold_inputs(in_header.sender, packet);
}

void FailoverSession::take_ack(int in_seat, int64_t in_ack_tick) {
	// An ack for a state the host never made is no ack.
	if (in_ack_tick > acked_tick[in_seat] && sent_states.find(in_ack_tick) != nullptr) {
		acked_tick[in_seat] = in_ack_tick;
	}
}

void FailoverSession::hold_inputs(int in_seat, const FailoverInputPacket &in_packet) {
	for (uint32_t i = 0; i < in_packet.values.size(); i++) {
		const int64_t tick = in_packet.first_tick + int64_t(i);
		// A tick that has run took the seat's last input, so a late input is not held. It still counts as the newest, because it tells the player how late it is.
		if (tick >= core.get_tick() && core.receive_input(in_seat, tick, in_packet.values[i]) == ERR_INVALID_PARAMETER) {
			counters.rejected_inputs++;
			return;
		}
		latest_input[in_seat] = MAX(latest_input[in_seat], tick);
	}
}

void FailoverSession::handle_state(const FailoverHeader &in_header, FailoverReader &out_reader, int64_t in_now_ms) {
	FailoverStatePacket packet;
	if (FailoverWire::read_state(out_reader, config, packet) != OK) {
		counters.bad_packets++;
		return;
	}
	const bool from_authority = in_header.epoch == roster.get_epoch() && in_header.sender == roster.get_host();
	if (get_role() == Role::HOST || !from_authority) {
		count_foreign(in_header, in_now_ms);
		return;
	}
	if (packet.tick <= confirmed_tick || !rebuild_envelope(packet)) {
		counters.ignored++;
		return;
	}
	received_states.put(packet.tick, incoming.ptr());
	confirmed_tick = packet.tick;
	confirmed_hash = RollbackSession::hash_state(incoming.ptr(), core.get_envelope_size());
	host_latest = packet.your_latest;
	detector.hear(roster.get_host(), in_now_ms);
	counters.states_applied++;
	sync_view(packet.tick, incoming.ptr());
}

void FailoverSession::count_foreign(const FailoverHeader &in_header, int64_t in_now_ms) {
	const bool older = in_header.epoch < roster.get_epoch();
	const bool silent = detector.get_silence(roster.get_host(), in_now_ms) >= config.detect_ms;
	if (older || roster.can_claim(in_header.epoch, in_header.sender, silent)) {
		counters.ignored++;
	} else {
		counters.forged++;
	}
}

bool FailoverSession::rebuild_envelope(const FailoverStatePacket &in_packet) {
	const int64_t *base = in_packet.base_tick < 0 ? zeros.ptr() : received_states.find(in_packet.base_tick);
	if (base == nullptr) {
		return false;
	}
	for (int i = 0; i < core.get_envelope_size(); i++) {
		incoming[i] = base[i];
	}
	FailoverWire::apply_delta(in_packet, incoming.ptr(), core.get_envelope_size());
	return true;
}

void FailoverSession::sync_view(int64_t in_tick, const int64_t *in_envelope) {
	const int64_t at = view.get_tick();
	if (!synced || at < in_tick) {
		resync_view(in_tick, in_envelope);
		return;
	}
	const int64_t *predicted = predicted_hashes.find(in_tick);
	if (predicted != nullptr && uint64_t(*predicted) == confirmed_hash) {
		return;
	}
	counters.predictions_missed++;
	replay_view(in_tick, in_envelope, MIN(at, in_tick + FailoverConfig::MAX_RESIM));
}

void FailoverSession::replay_view(int64_t in_tick, const int64_t *in_envelope, int64_t in_target) {
	view.load_envelope(in_tick, in_envelope);
	while (view.get_tick() < in_target) {
		step_view();
	}
}

void FailoverSession::resync_view(int64_t in_tick, const int64_t *in_envelope) {
	// shortcut: no clock sync, so the first lead is a guess and the steering finds the real one. Upgrade when a game needs the first second exact.
	predicted_hashes.clear();
	own_first = in_tick;
	synced = true;
	counters.syncs++;
	replay_view(in_tick, in_envelope, in_tick + config.lead_ticks);
}
