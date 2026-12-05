/**************************************************************************/
/*  network_lobby.cpp                                                     */

#include "network_lobby.h"

#include "core/variant/array.h"

String NetworkLobby::clean_name(const String &p_name) {
	return p_name.strip_escapes().strip_edges().substr(0, MAX_NAME_LENGTH).strip_edges();
}

bool NetworkLobby::can_add_player(int p_id) const {
	return !started && p_id > 0 && !players.has(p_id) && players.size() < MAX_PLAYERS;
}

void NetworkLobby::add_player(int p_id, const String &p_name) {
	if (!can_add_player(p_id)) {
		return;
	}
	Player player;
	player.name = clean_name(p_name);
	if (player.name.is_empty()) {
		player.name = vformat("Player %d", p_id);
	}
	players.insert(p_id, player);
}

void NetworkLobby::remove_player(int p_id) {
	players.erase(p_id);
}

void NetworkLobby::set_ready(int p_id, bool p_ready) {
	HashMap<int, Player>::Iterator it = players.find(p_id);
	if (it && !started) {
		it->value.ready = p_ready;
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

bool NetworkLobby::has_player(int p_id) const {
	return players.has(p_id);
}

NetworkLobby::Player NetworkLobby::get_player(int p_id) const {
	const Player *player = players.getptr(p_id);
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

bool read_player(const Variant &p_row, const NetworkLobby &p_lobby, NetworkLobby::Player &r_player, int &r_id) {
	if (p_row.get_type() != Variant::ARRAY) {
		return false;
	}
	const Array row = p_row;
	if (row.size() != 3 || row[0].get_type() != Variant::INT || row[1].get_type() != Variant::STRING || row[2].get_type() != Variant::BOOL) {
		return false;
	}
	r_id = row[0];
	r_player.name = row[1];
	r_player.ready = row[2];
	return !r_player.name.is_empty() && r_player.name == NetworkLobby::clean_name(r_player.name) && p_lobby.can_add_player(r_id);
}

} //namespace

bool NetworkLobby::from_variant(const Variant &p_value, NetworkLobby &r_lobby) {
	if (p_value.get_type() != Variant::DICTIONARY) {
		return false;
	}
	const Dictionary data = p_value;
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
	r_lobby = lobby;
	return true;
}

Vector<NetworkLobby::Change> NetworkLobby::changes_to(const NetworkLobby &p_next) const {
	Vector<Change> changes;
	for (int id : get_ids()) {
		if (!p_next.has_player(id)) {
			changes.push_back({ CHANGE_LEFT, id });
		}
	}
	for (int id : p_next.get_ids()) {
		if (!has_player(id)) {
			changes.push_back({ CHANGE_JOINED, id });
		}
	}
	for (int id : get_ids()) {
		if (p_next.has_player(id) && players[id].ready != p_next.get_player(id).ready) {
			changes.push_back({ CHANGE_READY, id });
		}
	}
	if (!started && p_next.started) {
		changes.push_back({ CHANGE_STARTED, 0 });
	}
	return changes;
}
