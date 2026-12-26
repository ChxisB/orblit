/**************************************************************************/
/*  photon_multiplayer_peer.cpp                                           */

#include "photon_multiplayer_peer.h"

#include "photon_library.h"

#include "core/config/project_settings.h"
#include "core/object/class_registry.h"

namespace {
// A packet's event code is this plus its transfer mode.
constexpr uint8_t EVENT_PACKET = 1;
// Photon has no call to remove a player, so the host asks the player to leave.
constexpr uint8_t EVENT_DROP = 4;
// Photon publishes no limit and asks for packets below 10 KB. This only stops a mistake.
constexpr int MAX_PACKET_SIZE = 1 << 16;
constexpr int MAX_CHANNEL = 255;
constexpr int MAX_SEATS = 255;
} // namespace

void PhotonMultiplayerPeer::register_members() {
	ClassRegistry::bind_method(D_METHOD("create_room", "room", "max_clients"), &PhotonMultiplayerPeer::create_room, DEFVAL(32));
	ClassRegistry::bind_method(D_METHOD("join_room", "room"), &PhotonMultiplayerPeer::join_room);
}

Error PhotonMultiplayerPeer::open(const String &in_room) {
	RETURN_VALUE_IF_MSG(client.has_value(), ERR_ALREADY_IN_USE, "The peer is already in a room. Close it first.");
	RETURN_VALUE_IF_MSG(in_room.is_empty(), ERR_INVALID_PARAMETER, "A Photon room needs a name.");
	const String app_id = String(GET_PROJECT_SETTING("network/photon/app_id")).strip_edges();
	RETURN_VALUE_IF_MSG(app_id.is_empty(), ERR_UNCONFIGURED, "Photon needs an App ID. Create one in the dashboard at photonengine.com and set \"network/photon/app_id\" in the Project Settings.");
	const Error error = PhotonLibrary::load();
	if (error != OK) {
		return error;
	}
	const String app_version = GET_PROJECT_SETTING("network/photon/app_version");
	client.emplace(PhotonLibrary::get_calls(), app_id, app_version);
	client->connect();
	room = in_room;
	status = CONNECTION_CONNECTING;
	return OK;
}

Error PhotonMultiplayerPeer::create_room(const String &in_room, int in_max_clients) {
	RETURN_VALUE_IF_MSG(in_max_clients < 1, ERR_INVALID_PARAMETER, "A room needs a place for at least one client.");
	const Error error = open(in_room);
	if (error != OK) {
		return error;
	}
	hosting = true;
	unique_id = TARGET_PEER_SERVER;
	// The host takes a seat too. Photon counts to 255, and no seats means no limit.
	seats = in_max_clients < MAX_SEATS ? in_max_clients + 1 : 0;
	return OK;
}

Error PhotonMultiplayerPeer::join_room(const String &in_room) {
	return open(in_room);
}

void PhotonMultiplayerPeer::close() {
	client.reset();
	status = CONNECTION_DISCONNECTED;
	room_lost = false;
	hosting = false;
	room = String();
	seats = 0;
	unique_id = 0;
	target_peer = 0;
	peers.clear();
	gone.clear();
	departed.clear();
	events.clear();
	packets.clear();
	current_packet = Packet();
	MultiplayerPeer::set_refuse_new_connections(false);
}

void PhotonMultiplayerPeer::poll() {
	// Every signal below can close this peer, open it again or give up the last reference to it.
	const Ref<PhotonMultiplayerPeer> alive(this);
	while (!departed.is_empty()) {
		const int player = departed.front()->get();
		departed.pop_front();
		emit_signal(CACHED_NAME("peer_disconnected"), player);
	}
	if (!client.has_value()) {
		return;
	}
	if (room_lost) {
		end_room();
		return;
	}
	client->service(events);
	while (!room_lost && !events.is_empty()) {
		const PhotonEvent event = events.front()->get();
		events.pop_front();
		handle(event);
	}
	// Packets that came before the end can be read until the next poll.
	if (room_lost && packets.is_empty()) {
		end_room();
	}
}

void PhotonMultiplayerPeer::handle(const PhotonEvent &in_event) {
	if (in_event.type <= PHOTON_JOIN_ROOM_RESULT && in_event.failed) {
		PRINT_WARNING(vformat("Photon could not open the room \"%s\": %s", room, in_event.get_text()));
		close();
		return;
	}
	switch (in_event.type) {
		case PHOTON_CONNECT_RESULT:
			ask_for_room();
			break;
		case PHOTON_CREATE_ROOM_RESULT:
		case PHOTON_JOIN_ROOM_RESULT:
		case PHOTON_ROOM_JOINED:
			enter_room();
			break;
		case PHOTON_PLAYER_JOINED:
			add_player(in_event.player);
			break;
		case PHOTON_PLAYER_LEFT:
			remove_player(in_event.player);
			break;
		case PHOTON_EVENT:
			receive(in_event);
			break;
		case PHOTON_DISCONNECTED:
			room_lost = true;
			break;
		case PHOTON_ERROR:
		case PHOTON_WARNING:
			PRINT_WARNING(vformat("Photon: %s", in_event.get_text()));
			break;
		default:
			break;
	}
}

void PhotonMultiplayerPeer::ask_for_room() {
	if (hosting) {
		client->create_room(room, seats);
	} else {
		client->join_room(room);
	}
}

// Photon says twice that the player is in the room, and does not promise which comes first.
void PhotonMultiplayerPeer::enter_room() {
	if (status == CONNECTION_CONNECTED) {
		return;
	}
	// Whoever opens a room is player 1 in it. A room can outlive its host for a moment, and then another player leads it.
	const int player = client->get_player_number();
	const bool host_is_here = client->get_master_number() == TARGET_PEER_SERVER && hosting == (player == TARGET_PEER_SERVER);
	if (!host_is_here) {
		PRINT_WARNING(vformat("The host is not in the Photon room \"%s\".", room));
		close();
		return;
	}
	status = CONNECTION_CONNECTED;
	if (hosting) {
		if (is_refusing_new_connections()) {
			client->set_room_open(false);
		}
		announce_early_players();
		return;
	}
	unique_id = player;
	peers.insert(TARGET_PEER_SERVER);
	emit_signal(CACHED_NAME("peer_connected"), int(TARGET_PEER_SERVER));
}

// Players can come in before the host hears that its room is open, and it cannot send to them until then.
void PhotonMultiplayerPeer::announce_early_players() {
	const HashSet<int> early(peers);
	for (const int player : early) {
		// The one before can have made the host drop this one.
		if (peers.has(player)) {
			emit_signal(CACHED_NAME("peer_connected"), player);
		}
	}
}

void PhotonMultiplayerPeer::add_player(int in_player) {
	if (!hosting || in_player == unique_id || peers.has(in_player) || gone.has(in_player)) {
		return;
	}
	if (is_refusing_new_connections()) {
		drop(in_player);
		return;
	}
	peers.insert(in_player);
	if (status == CONNECTION_CONNECTED) {
		emit_signal(CACHED_NAME("peer_connected"), in_player);
	}
}

void PhotonMultiplayerPeer::remove_player(int in_player) {
	if (!hosting) {
		room_lost = in_player == TARGET_PEER_SERVER;
		return;
	}
	gone.insert(in_player);
	if (peers.erase(in_player) && status == CONNECTION_CONNECTED) {
		emit_signal(CACHED_NAME("peer_disconnected"), in_player);
	}
}

void PhotonMultiplayerPeer::end_room() {
	const bool knew_host = !hosting && status == CONNECTION_CONNECTED;
	close();
	if (knew_host) {
		emit_signal(CACHED_NAME("peer_disconnected"), int(TARGET_PEER_SERVER));
	}
}

bool PhotonMultiplayerPeer::knows_sender(int in_player) const {
	return hosting ? peers.has(in_player) : in_player == TARGET_PEER_SERVER;
}

void PhotonMultiplayerPeer::receive(const PhotonEvent &in_event) {
	// Channels are not in step with each other, so a player's first packet can come before the news that they joined.
	add_player(in_event.player);
	if (!client.has_value() || !knows_sender(in_event.player)) {
		return;
	}
	if (in_event.code == EVENT_DROP) {
		room_lost = !hosting;
		return;
	}
	if (in_event.code < EVENT_PACKET || in_event.code > EVENT_PACKET + TRANSFER_MODE_RELIABLE) {
		return;
	}
	RETURN_IF_MSG(in_event.lost, vformat("Photon lost a packet from peer %d, because it is too large. Send less at once.", in_event.player));
	packets.push_back({ in_event.player, TransferMode(in_event.code - EVENT_PACKET), in_event.data });
}

void PhotonMultiplayerPeer::drop(int in_player) {
	const uint8_t nothing = 0;
	gone.insert(in_player);
	const bool sent = client->send({ EVENT_DROP, 0, true, &nothing, 1 }, { in_player });
	RETURN_IF_MSG(!sent, vformat("Photon could not ask player %d to leave.", in_player));
}

void PhotonMultiplayerPeer::disconnect_peer(int in_peer, bool in_force) {
	RETURN_IF(!client.has_value() || !peers.has(in_peer));
	if (!hosting) {
		close();
		return;
	}
	drop(in_peer);
	peers.erase(in_peer);
	// The caller may be walking its own list of peers, so the signal waits for the next poll.
	if (!in_force) {
		departed.push_back(in_peer);
	}
}

void PhotonMultiplayerPeer::set_refuse_new_connections(bool in_enable) {
	MultiplayerPeer::set_refuse_new_connections(in_enable);
	if (hosting && status == CONNECTION_CONNECTED) {
		client->set_room_open(!in_enable);
	}
}

int PhotonMultiplayerPeer::get_packet_peer() const {
	RETURN_VALUE_IF(packets.is_empty(), 0);
	return packets.front()->get().source;
}

MultiplayerPeer::TransferMode PhotonMultiplayerPeer::get_packet_mode() const {
	RETURN_VALUE_IF(packets.is_empty(), TRANSFER_MODE_RELIABLE);
	return packets.front()->get().mode;
}

int PhotonMultiplayerPeer::get_max_packet_size() const {
	return MAX_PACKET_SIZE;
}

Error PhotonMultiplayerPeer::get_packet(const uint8_t **out_buffer_arg, int &out_buffer_size) {
	out_buffer_size = 0;
	RETURN_VALUE_IF(packets.is_empty(), ERR_UNAVAILABLE);
	// The caller reads the data until the next call, so it has to stay here.
	current_packet = packets.front()->get();
	packets.pop_front();
	*out_buffer_arg = current_packet.data.ptr();
	out_buffer_size = int(current_packet.data.size());
	return OK;
}

Error PhotonMultiplayerPeer::put_packet(const uint8_t *in_buffer_arg, int in_buffer_size) {
	RETURN_VALUE_IF_MSG(status != CONNECTION_CONNECTED, ERR_UNCONFIGURED, "The peer is not in a Photon room.");
	RETURN_VALUE_IF_MSG(in_buffer_size < 1 || in_buffer_size > MAX_PACKET_SIZE, ERR_INVALID_PARAMETER, vformat("A packet holds 1 to %d bytes.", MAX_PACKET_SIZE));
	const int channel = get_transfer_channel();
	RETURN_VALUE_IF_MSG(channel < 0 || channel > MAX_CHANNEL, ERR_INVALID_PARAMETER, vformat("Photon has channels 0 to %d.", MAX_CHANNEL));
	RETURN_VALUE_IF_MSG(target_peer > 0 && !peers.has(target_peer), ERR_INVALID_PARAMETER, vformat("Invalid target peer: %d", target_peer));

	LocalVector<int32_t> players;
	for (const int peer : peers) {
		const bool wanted = target_peer > 0 ? peer == target_peer : peer != -target_peer;
		if (wanted) {
			players.push_back(peer);
		}
	}
	const TransferMode mode = get_transfer_mode();
	const PhotonMessage message = { uint8_t(EVENT_PACKET + mode), uint8_t(channel), mode == TRANSFER_MODE_RELIABLE, in_buffer_arg, in_buffer_size };
	RETURN_VALUE_IF_MSG(!client->send(message, players), ERR_CONNECTION_ERROR, "Photon did not take the packet.");
	return OK;
}
