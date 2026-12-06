/**************************************************************************/
/*  network_lobby.cpp                                                     */

#include "network_lobby.h"

#include "core/variant/array.h"

String NetworkLobby::clean_name(const String &in_name_arg) {
	return in_name_arg.strip_escapes().strip_edges().substr(0, MAX_NAME_LENGTH).strip_edges();
}

bool NetworkLobby::can_add_player(int in_id_arg) const {
	return !started && in_id_arg > 0 && !players.has(in_id_arg) && players.size() < MAX_PLAYERS;
}

void NetworkLobby::add_player(int in_id_arg, const String &in_name_arg) {
	if (!can_add_player(in_id_arg)) {
		return;
	}
	Player player;
	player.name = clean_name(in_name_arg);
	if (player.name.is_empty()) {
		player.name = vformat("Player %d", in_id_arg);
	}
	players.insert(in_id_arg, player);
}

void NetworkLobby::remove_player(int in_id_arg) {
	players.erase(in_id_arg);
}

void NetworkLobby::set_ready(int in_id_arg, bool in_ready) {
	HashMap<int, Player>::Iterator it = players.find(in_id_arg);
	if (it && !started) {
		it->value.ready = in_ready;
	}
}

bool NetworkLobby::can_start() const {
	if (started || players.is_empty()) {
		return false;
	}
	for (const KeyValue<int, Player> &entry : players) {
		if (!entry.value.ready) {
			return false;
		}
	}
	return true;
}

void NetworkLobby::start() {
	if (can_start()) {
		started = true;
	}
}

bool NetworkLobby::has_player(int in_id_arg) const {
	return players.has(in_id_arg);
}

NetworkLobby::Player NetworkLobby::get_player(int in_id_arg) const {
	const Player *player = players.getptr(in_id_arg);
	return player ? *player : Player();
}

int NetworkLobby::get_player_count() const {
	return players.size();
}

Vector<int> NetworkLobby::get_ids() const {
	Vector<int> ids;
	for (const KeyValue<int, Player> &entry : players) {
		ids.push_back(entry.key);
	}
	ids.sort();
	return ids;
}

bool NetworkLobby::is_started() const {
	return started;
}

Variant NetworkLobby::to_variant() const {
	Array list;
	for (int id : get_ids()) {
		const Player &player = players[id];
		Array row;
		row.push_back(id);
		row.push_back(player.name);
		row.push_back(player.ready);
		list.push_back(row);
	}
	Dictionary result;
	result["players"] = list;
	result["started"] = started;
	return result;
}

namespace {

bool read_player(const Variant &in_row_arg, const NetworkLobby &in_lobby, NetworkLobby::Player &out_player, int &out_id) {
	if (in_row_arg.get_type() != Variant::ARRAY) {
		return false;
	}
	const Array row = in_row_arg;
	if (row.size() != 3 || row[0].get_type() != Variant::INT || row[1].get_type() != Variant::STRING || row[2].get_type() != Variant::BOOL) {
		return false;
	}
	out_id = row[0];
	out_player.name = row[1];
	out_player.ready = row[2];
	return !out_player.name.is_empty() && out_player.name == NetworkLobby::clean_name(out_player.name) && in_lobby.can_add_player(out_id);
}

} //namespace

bool NetworkLobby::from_variant(const Variant &in_value, NetworkLobby &out_lobby) {
	if (in_value.get_type() != Variant::DICTIONARY) {
		return false;
	}
	const Dictionary data = in_value;
	if (!data.has("players") || !data.has("started") || data["players"].get_type() != Variant::ARRAY || data["started"].get_type() != Variant::BOOL) {
		return false;
	}
	const Array list = data["players"];
	if (list.size() > MAX_PLAYERS) {
		return false;
	}
	NetworkLobby lobby;
	for (const Variant &row : list) {
		int id = 0;
		Player player;
		if (!read_player(row, lobby, player, id)) {
			return false;
		}
		lobby.players.insert(id, player);
	}
	lobby.started = data["started"];
	out_lobby = lobby;
	return true;
}

Vector<NetworkLobby::Change> NetworkLobby::changes_to(const NetworkLobby &in_next) const {
	Vector<Change> changes;
	for (int id : get_ids()) {
		if (!in_next.has_player(id)) {
			changes.push_back({ CHANGE_LEFT, id });
		}
	}
	for (int id : in_next.get_ids()) {
		if (!has_player(id)) {
			changes.push_back({ CHANGE_JOINED, id });
		}
	}
	for (int id : get_ids()) {
		if (in_next.has_player(id) && players[id].ready != in_next.get_player(id).ready) {
			changes.push_back({ CHANGE_READY, id });
		}
	}
	if (!started && in_next.started) {
		changes.push_back({ CHANGE_STARTED, 0 });
	}
	return changes;
}
