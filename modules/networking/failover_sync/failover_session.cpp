/**************************************************************************/
/*  failover_session.cpp                                                  */

#include "failover_session.h"

// A config out of range would index past the fixed seat arrays, so it stops the program here.
static const FailoverConfig &checked(const FailoverConfig &p_config) {
	CRASH_COND_MSG(FailoverConfig::validate(p_config) != OK, "FailoverSession needs a config that passes FailoverConfig::validate.");
	return p_config;
}

FailoverSession::FailoverSession(const FailoverConfig &p_config, RollbackGame &p_game, RollbackLink &p_link) :
		config(checked(p_config)),
		link(p_link),
		roster(p_config.players),
		previous(p_config.players),
		detector(p_config),
		core(p_config, p_game),
		view(p_config, p_game),
		audit(p_config.players),
		sent_states(p_config.players + p_config.slots),
		received_states(p_config.players + p_config.slots),
		own_inputs(1),
		predicted_hashes(1),
		applied_inputs(p_config.players) {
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

Error FailoverSession::set_start_value(int p_slot, int64_t p_value) {
	if (frames != 0) {
		return ERR_UNAVAILABLE;
	}
	const Error error = core.set_start_value(p_slot, p_value);
	return error == OK ? view.set_start_value(p_slot, p_value) : error;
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

FailoverHeader FailoverSession::make_header(FailoverMessageType p_type) const {
	FailoverHeader header;
	header.type = p_type;
	header.sender = config.local_player;
	header.epoch = roster.get_epoch();
	header.authority = roster.get_host();
	return header;
}

void FailoverSession::send_packet(int p_seat, const FailoverWriter &p_writer) {
	link.send(p_seat, p_writer.get_data(), p_writer.get_size());
}

void FailoverSession::advance(int64_t p_now_ms, int64_t p_input) {
	last_input = p_input;
	frames++;
	if (is_takeover_due(p_now_ms)) {
		take_over(p_now_ms);
	}
	if (get_role() == Role::HOST) {
		advance_host(p_now_ms);
	} else {
		advance_follower(p_now_ms);
	}
}

void FailoverSession::advance_host(int64_t p_now_ms) {
	tidy_roster(p_now_ms);
	step_core();
	sent_states.put(core.get_tick(), core.get_envelope());
	applied_inputs.put(core.get_tick(), core.get_applied());
	confirmed_tick = core.get_tick();
	confirmed_hash = core.get_hash();
	if (is_cut_off(p_now_ms)) {
		return;
	}
	send_states();
	if (frames % (ROSTER_PERIOD_MS / config.tick_ms) == 0) {
		send_roster();
	}
}

void FailoverSession::step_core() {
	// A late copy of an input already held fails, and that is meant: the first one stays.
	core.receive_input(config.local_player, core.get_tick(), last_input);
	core.step();
}

bool FailoverSession::is_cut_off(int64_t p_now_ms) const {
	if (get_role() != Role::HOST) {
		return false;
	}
	int64_t quietest = FailoverDetector::NEVER_HEARD;
	for (int position = 0; position < roster.get_count(); position++) {
		const int seat = roster.get_seat(position);
		if (seat != config.local_player) {
			quietest = MIN(quietest, detector.get_silence(seat, p_now_ms));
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

void FailoverSession::send_state_to(int p_seat) {
	const int64_t base_tick = acked_tick[p_seat];
	const int64_t *base = base_tick < core.get_tick() ? sent_states.find(base_tick) : nullptr;
	FailoverStatePacket packet;
	packet.tick = core.get_tick();
	packet.base_tick = base != nullptr ? base_tick : FailoverWire::NO_TICK;
	packet.your_latest = latest_input[p_seat];
	if (p_seat == roster.get_shadow()) {
		fill_applied(packet);
	}
	FailoverWire::make_delta(base != nullptr ? base : zeros.ptr(), core.get_envelope(), core.get_envelope_size(), packet);
	FailoverWriter writer;
	FailoverWire::write_header(writer, make_header(FailoverMessageType::STATE));
	FailoverWire::write_state(writer, packet);
	send_packet(p_seat, writer);
}

void FailoverSession::fill_applied(FailoverStatePacket &r_packet) const {
	// The ticks must run on without a gap, because the shadow replays them in order.
	const int64_t newest = core.get_tick();
	int64_t first = newest;
	while (newest - first + 1 < FailoverWire::MAX_APPLIED_TICKS && applied_inputs.find(first - 1) != nullptr) {
		first--;
	}
	r_packet.applied_ticks = int(newest - first + 1);
	for (int64_t tick = first; tick <= newest; tick++) {
		const int64_t *values = applied_inputs.find(tick);
		for (int seat = 0; seat < config.players; seat++) {
			r_packet.applied.push_back(values[seat]);
		}
	}
}

void FailoverSession::advance_follower(int64_t p_now_ms) {
	if (synced) {
		const int steps = get_steer_steps();
		for (int i = 0; i < steps; i++) {
			step_view();
		}
	}
	trail(p_now_ms);
	send_input(p_now_ms);
}

void FailoverSession::trail(int64_t p_now_ms) {
	// The host made no state, so the copy runs on by itself with the inputs it holds.
	const bool quiet = detector.get_silence(roster.get_host(), p_now_ms) >= int64_t(TRAIL_TICKS) * config.tick_ms;
	if (synced && is_successor() && quiet) {
		step_core();
	}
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

int FailoverSession::get_silence_ms(int p_seat, int64_t p_now_ms) const {
	// A peer hears itself, so the shadow's own report never says the shadow is gone.
	if (p_seat == config.local_player) {
		return 0;
	}
	if (!roster.has_seat(p_seat)) {
		return FailoverWire::MAX_SILENCE_MS;
	}
	return int(MIN(detector.get_silence(p_seat, p_now_ms), int64_t(FailoverWire::MAX_SILENCE_MS)));
}

bool FailoverSession::is_successor() const {
	const int position = roster.find_position(config.local_player);
	return position == 1 || position == 2;
}

void FailoverSession::send_input(int64_t p_now_ms) {
	FailoverInputPacket packet;
	packet.ack_tick = confirmed_tick;
	packet.host_silence_ms = get_silence_ms(roster.get_host(), p_now_ms);
	packet.shadow_silence_ms = get_silence_ms(roster.get_shadow(), p_now_ms);
	fill_inputs(packet);
	FailoverWriter writer;
	FailoverWire::write_header(writer, make_header(FailoverMessageType::INPUT));
	FailoverWire::write_input(writer, packet);
	for (int position = 0; position < roster.get_count(); position++) {
		if (is_input_recipient(position, p_now_ms)) {
			send_packet(roster.get_seat(position), writer);
		}
	}
}

bool FailoverSession::is_input_recipient(int p_position, int64_t p_now_ms) const {
	if (roster.get_seat(p_position) == config.local_player) {
		return false;
	}
	// The shadow tells every player it is alive, because they vote on that.
	if (p_position <= 1 || get_role() == Role::SHADOW) {
		return true;
	}
	// The standby hears the players early only once the host is quiet.
	return p_position == 2 && detector.get_silence(roster.get_host(), p_now_ms) >= config.report_early_ms;
}

void FailoverSession::fill_inputs(FailoverInputPacket &r_packet) const {
	// Inputs the host already holds are left out, and a lost packet is covered by the next.
	const int64_t newest = view.get_tick() - 1;
	const int64_t first = MAX(MAX(host_latest + 1, newest - FailoverWire::MAX_INPUTS + 1), own_first);
	r_packet.first_tick = first;
	for (int64_t tick = first; tick <= newest; tick++) {
		const int64_t *value = own_inputs.find(tick);
		if (value == nullptr) {
			break;
		}
		r_packet.values.push_back(*value);
	}
}

void FailoverSession::receive(int p_from, const uint8_t *p_data, int p_size, int64_t p_now_ms) {
	FailoverReader reader(p_data, p_size);
	FailoverHeader header;
	if (FailoverWire::read_header(reader, config, header) != OK) {
		counters.bad_packets++;
		return;
	}
	// The link says who sent a packet. The header only says it again.
	if (header.sender != p_from || p_from == config.local_player) {
		counters.forged++;
		return;
	}
	switch (header.type) {
		case FailoverMessageType::INPUT:
			handle_input(header, reader, p_now_ms);
			break;
		case FailoverMessageType::STATE:
			handle_state(header, reader, p_now_ms);
			break;
		case FailoverMessageType::ROSTER:
			handle_roster(header, reader);
			break;
		case FailoverMessageType::HANDOFF:
			handle_handoff(header, reader, p_now_ms);
			break;
	}
}

void FailoverSession::handle_input(const FailoverHeader &p_header, FailoverReader &r_reader, int64_t p_now_ms) {
	FailoverInputPacket packet;
	if (FailoverWire::read_input(r_reader, packet) != OK) {
		counters.bad_packets++;
		return;
	}
	// The host and the successors take every input. A player takes one only to hear the shadow.
	const bool same_authority = p_header.epoch == roster.get_epoch() && p_header.authority == roster.get_host();
	if (!same_authority || !roster.has_seat(p_header.sender)) {
		counters.ignored++;
		return;
	}
	detector.hear(p_header.sender, p_now_ms);
	detector.report(p_header.sender, p_now_ms, packet.host_silence_ms, packet.shadow_silence_ms);
	if (get_role() == Role::HOST) {
		take_ack(p_header.sender, packet.ack_tick);
	}
	if (get_role() == Role::HOST || is_successor()) {
		hold_inputs(p_header.sender, packet);
	}
}

void FailoverSession::take_ack(int p_seat, int64_t p_ack_tick) {
	// An ack for a state the host never made is no ack.
	if (p_ack_tick > acked_tick[p_seat] && sent_states.find(p_ack_tick) != nullptr) {
		acked_tick[p_seat] = p_ack_tick;
	}
}

void FailoverSession::hold_inputs(int p_seat, const FailoverInputPacket &p_packet) {
	for (uint32_t i = 0; i < p_packet.values.size(); i++) {
		const int64_t tick = p_packet.first_tick + int64_t(i);
		// A tick that has run took the seat's last input, so a late input is not held. It still counts as the newest, because it tells the player how late it is.
		if (tick >= core.get_tick() && core.receive_input(p_seat, tick, p_packet.values[i]) == ERR_INVALID_PARAMETER) {
			counters.rejected_inputs++;
			return;
		}
		latest_input[p_seat] = MAX(latest_input[p_seat], tick);
	}
}

void FailoverSession::handle_state(const FailoverHeader &p_header, FailoverReader &r_reader, int64_t p_now_ms) {
	FailoverStatePacket packet;
	if (FailoverWire::read_state(r_reader, config, packet) != OK) {
		counters.bad_packets++;
		return;
	}
	const bool from_authority = p_header.epoch == roster.get_epoch() && p_header.sender == roster.get_host();
	if (!from_authority) {
		if (!is_newer_authority(p_header, p_now_ms)) {
			record_foreign(p_header, p_now_ms);
			return;
		}
		follow(p_header.sender, p_header.epoch);
	}
	if (packet.tick <= confirmed_tick || !rebuild_envelope(packet)) {
		counters.ignored++;
		return;
	}
	adopt_state(packet, p_now_ms);
}

void FailoverSession::adopt_state(const FailoverStatePacket &p_packet, int64_t p_now_ms) {
	// The check only holds when the copy still is the host's previous state. A copy that ran on by itself is no baseline.
	const bool checkable = core.get_tick() == confirmed_tick;
	received_states.put(p_packet.tick, incoming.ptr());
	confirmed_tick = p_packet.tick;
	confirmed_hash = RollbackSession::hash_state(incoming.ptr(), core.get_envelope_size());
	host_latest = p_packet.your_latest;
	detector.hear(roster.get_host(), p_now_ms);
	counters.states_applied++;
	if (checkable) {
		audit.audit(core, p_packet, incoming.ptr());
	}
	core.load_envelope(p_packet.tick, incoming.ptr());
	sync_view(p_packet.tick, incoming.ptr());
}

bool FailoverSession::is_credible_claim(const FailoverHeader &p_header, int64_t p_now_ms) const {
	// A rival for the epoch this peer already follows needs no new silence, because the first claim had it.
	const bool same_epoch = p_header.epoch == roster.get_epoch();
	const bool silent = same_epoch || detector.get_silence(roster.get_host(), p_now_ms) >= config.detect_ms;
	const FailoverRoster &basis = same_epoch ? previous : roster;
	return basis.can_claim(p_header.epoch, p_header.sender, silent);
}

bool FailoverSession::is_newer_authority(const FailoverHeader &p_header, int64_t p_now_ms) const {
	return FailoverRoster::outranks(p_header.epoch, p_header.sender, roster.get_epoch(), roster.get_host()) && is_credible_claim(p_header, p_now_ms);
}

void FailoverSession::record_foreign(const FailoverHeader &p_header, int64_t p_now_ms) {
	const bool older = p_header.epoch < roster.get_epoch();
	if (older || is_credible_claim(p_header, p_now_ms)) {
		counters.ignored++;
	} else {
		counters.forged++;
	}
}

bool FailoverSession::rebuild_envelope(const FailoverStatePacket &p_packet) {
	const int64_t *base = p_packet.base_tick < 0 ? zeros.ptr() : received_states.find(p_packet.base_tick);
	if (base == nullptr) {
		return false;
	}
	for (int i = 0; i < core.get_envelope_size(); i++) {
		incoming[i] = base[i];
	}
	FailoverWire::apply_delta(p_packet, incoming.ptr(), core.get_envelope_size());
	return true;
}

void FailoverSession::sync_view(int64_t p_tick, const int64_t *p_envelope) {
	const int64_t at = view.get_tick();
	if (!synced || at < p_tick) {
		resync_view(p_tick, p_envelope);
		return;
	}
	const int64_t *predicted = predicted_hashes.find(p_tick);
	if (predicted != nullptr && uint64_t(*predicted) == confirmed_hash) {
		return;
	}
	counters.predictions_missed++;
	replay_view(p_tick, p_envelope, MIN(at, p_tick + FailoverConfig::MAX_RESIM));
}

void FailoverSession::replay_view(int64_t p_tick, const int64_t *p_envelope, int64_t p_target) {
	view.load_envelope(p_tick, p_envelope);
	while (view.get_tick() < p_target) {
		step_view();
	}
}

void FailoverSession::resync_view(int64_t p_tick, const int64_t *p_envelope) {
	// shortcut: no clock sync, so the first lead is a guess and the steering finds the real one. Upgrade when a game needs the first second exact.
	predicted_hashes.clear();
	own_first = p_tick;
	synced = true;
	counters.syncs++;
	replay_view(p_tick, p_envelope, p_tick + config.lead_ticks);
}

void FailoverSession::handle_roster(const FailoverHeader &p_header, FailoverReader &r_reader) {
	FailoverRoster parsed(config.players);
	if (FailoverWire::read_roster(r_reader, config, parsed) != OK) {
		counters.bad_packets++;
		return;
	}
	const bool from_authority = p_header.epoch == roster.get_epoch() && p_header.sender == roster.get_host();
	if (!from_authority || parsed.get_epoch() != roster.get_epoch() || parsed.get_host() != p_header.sender) {
		counters.ignored++;
		return;
	}
	roster = parsed;
}

void FailoverSession::send_roster() {
	FailoverWriter writer;
	FailoverWire::write_header(writer, make_header(FailoverMessageType::ROSTER));
	FailoverWire::write_roster(writer, roster);
	for (int position = 0; position < roster.get_count(); position++) {
		const int seat = roster.get_seat(position);
		if (seat != config.local_player) {
			send_packet(seat, writer);
		}
	}
}

void FailoverSession::tidy_roster(int64_t p_now_ms) {
	// A host that hears nobody is more likely cut off than alone, so it keeps every seat.
	if (is_cut_off(p_now_ms)) {
		return;
	}
	for (int position = 1; position < roster.get_count(); position++) {
		const int seat = roster.get_seat(position);
		const int64_t silence = detector.get_silence(seat, p_now_ms);
		// shortcut: a seat that never spoke is never moved or removed, so one that was dead from the start keeps its place. Upgrade when a match can start with a seat missing.
		if (silence == FailoverDetector::NEVER_HEARD) {
			continue;
		}
		const bool drop = silence >= config.player_timeout_ms;
		const bool swap = position == 1 && is_shadow_gone(silence, p_now_ms);
		if (drop || swap) {
			roster = drop ? roster.removed(seat) : roster.demoted(seat);
			send_roster();
			return;
		}
	}
}

bool FailoverSession::is_shadow_gone(int64_t p_silence_ms, int64_t p_now_ms) const {
	// The seat behind the shadow must be heard, or two dead seats would trade places on every frame.
	const bool replaceable = roster.get_count() > 2 && detector.get_silence(roster.get_seat(2), p_now_ms) < config.shadow_swap_ms;
	return replaceable && p_silence_ms >= config.shadow_swap_ms;
}

Error FailoverSession::hand_off() {
	if (get_role() != Role::HOST || roster.get_shadow() < 0 || roster.get_epoch() >= FailoverConfig::MAX_EPOCH) {
		return ERR_UNAVAILABLE;
	}
	const int shadow = roster.get_shadow();
	FailoverWriter writer;
	FailoverWire::write_header(writer, make_header(FailoverMessageType::HANDOFF));
	send_packet(shadow, writer);
	// shortcut: a lost hand-off is not sent again, and the shadow then takes over by silence. Upgrade when a game cannot wait that long.
	follow(shadow, roster.get_epoch() + 1);
	return OK;
}

void FailoverSession::handle_handoff(const FailoverHeader &p_header, FailoverReader &r_reader, int64_t p_now_ms) {
	if (r_reader.finish() != OK) {
		counters.bad_packets++;
		return;
	}
	const bool from_host = p_header.epoch == roster.get_epoch() && p_header.sender == roster.get_host();
	if (!from_host || get_role() != Role::SHADOW || !synced || roster.get_epoch() >= FailoverConfig::MAX_EPOCH) {
		counters.ignored++;
		return;
	}
	take_over(p_now_ms);
}

bool FailoverSession::is_takeover_due(int64_t p_now_ms) const {
	if (!synced || roster.get_epoch() >= FailoverConfig::MAX_EPOCH) {
		return false;
	}
	const int64_t host_ms = detector.get_silence(roster.get_host(), p_now_ms);
	switch (get_role()) {
		case Role::SHADOW:
			// With two seats left there is no player to ask, so the shadow's own silence decides.
			return host_ms >= config.detect_ms && (roster.get_count() <= 2 || detector.count_votes(p_now_ms, config.detect_ms, FailoverDetector::Subject::HOST).has_majority());
		case Role::STANDBY:
			return is_standby_due(host_ms, p_now_ms);
		default:
			return false;
	}
}

bool FailoverSession::is_standby_due(int64_t p_host_silence_ms, int64_t p_now_ms) const {
	const int64_t shadow_ms = detector.get_silence(roster.get_shadow(), p_now_ms);
	// A shadow that went quiet before the host did may be the one that is cut off, so the standby waits longer.
	const int wait = config.standby_slow_ms + (shadow_ms > p_host_silence_ms ? config.standby_extra_ms : 0);
	if (p_host_silence_ms < wait || shadow_ms < wait) {
		return false;
	}
	// With three seats the standby is the only player, so there is nobody to ask and its own silence decides.
	return roster.get_count() <= 3 || detector.count_votes(p_now_ms, wait, FailoverDetector::Subject::HOST_AND_SHADOW).has_majority();
}

void FailoverSession::take_over(int64_t p_now_ms) {
	catch_up(p_now_ms);
	set_authority(config.local_player, roster.get_epoch() + 1);
	// A new host has heard nobody yet, so it keeps sending until a player answers.
	detector = FailoverDetector(config);
	sent_states.clear();
	applied_inputs.clear();
	for (int64_t &tick : acked_tick) {
		tick = -1;
	}
	confirmed_tick = core.get_tick();
	confirmed_hash = core.get_hash();
	counters.takeovers++;
}

void FailoverSession::catch_up(int64_t p_now_ms) {
	// shortcut: the new host starts at the newest state it got plus the time the host was quiet, so a promotion rewinds by the age of that state. Upgrade when a game cannot take the rewind.
	const int64_t quiet_ticks = MIN(detector.get_silence(roster.get_host(), p_now_ms) / config.tick_ms, int64_t(FailoverConfig::MAX_RESIM));
	while (core.get_tick() < confirmed_tick + quiet_ticks) {
		step_core();
	}
}

void FailoverSession::follow(int p_seat, int p_epoch) {
	const bool was_host = get_role() == Role::HOST;
	set_authority(p_seat, p_epoch);
	confirmed_tick = -1;
	host_latest = -1;
	received_states.clear();
	// A host that steps down never ran a view, so it starts one from the new host's state.
	synced = synced && !was_host;
}

void FailoverSession::set_authority(int p_seat, int p_epoch) {
	if (p_epoch == roster.get_epoch()) {
		roster = previous.promoted(p_seat, p_epoch);
		return;
	}
	previous = roster;
	roster = roster.promoted(p_seat, p_epoch);
}
