/**************************************************************************/
/*  photon_client.h                                                       */

#pragma once

#include "photon_calls.h"

#include "core/containers/list.h"
#include "core/containers/local_vector.h"
#include "core/string/ustring.h"
#include "core/variant/variant.h"

struct PhotonEvent {
	int32_t type = 0;
	int player = 0;
	uint32_t code = 0;
	bool failed = false;
	// The data was too large for Photon to hand over.
	bool lost = false;
	PackedByteArray data;

	[[nodiscard]] String get_text() const { return String::utf8(reinterpret_cast<const char *>(data.ptr()), data.size()); }
};

struct PhotonMessage {
	uint8_t code = 0;
	uint8_t channel = 0;
	bool reliable = true;
	const uint8_t *data = nullptr;
	int32_t size = 0;
};

// One Photon client and its event queue.
class PhotonClient final {
	PhotonCalls calls;
	PhotonHandle queue = nullptr;
	PhotonHandle client = nullptr;

public:
	// Runs Photon once and adds copies of what happened, so a caller may use the client while it reads them.
	void service(List<PhotonEvent> &out_events_arg);

	void connect();
	// No seats means no limit.
	void create_room(const String &in_room, uint8_t in_seats);
	void join_room(const String &in_room);
	void set_room_open(bool in_open);
	[[nodiscard]] int get_player_number() const { return calls.local_player_number(client); }
	[[nodiscard]] int get_master_number() const { return calls.room_master_number(client); }
	// False when Photon did not take the message.
	[[nodiscard]] bool send(const PhotonMessage &in_message, const LocalVector<int32_t> &in_players);

	PhotonClient(const PhotonCalls &in_calls, const String &in_app_id, const String &in_app_version);
	// It owns the two handles, so there is one of it and it leaves the room when it goes.
	PhotonClient(const PhotonClient &) = delete;
	PhotonClient &operator=(const PhotonClient &) = delete;
	PhotonClient(PhotonClient &&) = delete;
	PhotonClient &operator=(PhotonClient &&) = delete;
	~PhotonClient();
};
