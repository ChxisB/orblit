/**************************************************************************/
/*  fake_photon.h                                                         */

#pragma once

#include "../photon_calls.h"
#include "../photon_library.h"

#include "core/config/project_settings.h"
#include "core/containers/list.h"
#include "core/containers/rb_map.h"
#include "core/string/ustring.h"
#include "core/variant/array.h"
#include "tests/test_macros.h"

namespace TestPhoton {

// The arguments of a signal that came once. `Array({ inner })` reads as a copy of `inner`.
inline Array once(const Variant &in_argument) {
	Array arguments;
	arguments.push_back(in_argument);
	Array calls;
	calls.push_back(arguments);
	return calls;
}

struct FakeEvent {
	PhotonRawEvent raw;
	PackedByteArray data;
};

struct FakeQueue {
	List<FakeEvent> events;
	PackedByteArray blob;
};

struct FakeRequest {
	PhotonEventType result = PHOTON_CONNECT_RESULT;
	String room;
	int seats = 0;
};

struct FakeClient {
	FakeQueue *queue = nullptr;
	String app_id;
	String room;
	int number = -1;
	List<FakeRequest> requests;
	// What the last request led to. It is told one service later, so an event from another player can come first.
	List<FakeEvent> results;
};

struct FakeRoom {
	int seats = 0;
	int last_number = 0;
	bool open = true;
	RBMap<int, FakeClient *> players;
};

// A Photon that lives in memory. It speaks through the same calls as the real library.
class FakePhoton final {
	String old_app_id;

	static inline FakePhoton *here = nullptr;

	static FakeClient *as_client(PhotonHandle in_handle) { return static_cast<FakeClient *>(in_handle); }
	static FakeQueue *as_queue(PhotonHandle in_handle) { return static_cast<FakeQueue *>(in_handle); }

	static FakeEvent make_event(int32_t in_type, int in_player = 0, const PackedByteArray &in_data = PackedByteArray()) {
		FakeEvent event;
		event.raw.type = in_type;
		event.raw.origin = uint32_t(in_player);
		event.data = in_data;
		return event;
	}

	static PhotonHandle queue_create() {
		here->live_handles++;
		return heap_new(FakeQueue);
	}

	static int32_t queue_poll(PhotonHandle in_queue, PhotonRawEvent *out_events_arg, int32_t in_max) {
		FakeQueue *queue = as_queue(in_queue);
		int32_t count = 0;
		while (count < in_max && !queue->events.is_empty()) {
			FakeEvent event = queue->events.front()->get();
			queue->events.pop_front();
			event.raw.blob_offset = here->losing_data && event.raw.type == PHOTON_EVENT ? -1 : int32_t(queue->blob.size());
			event.raw.blob_length = event.raw.blob_offset < 0 ? 0 : int32_t(event.data.size());
			if (event.raw.blob_length > 0) {
				queue->blob.append_array(event.data);
			}
			out_events_arg[count++] = event.raw;
		}
		return count;
	}

	static const uint8_t *queue_blob(PhotonHandle in_queue, int32_t *out_length_arg) {
		*out_length_arg = int32_t(as_queue(in_queue)->blob.size());
		return as_queue(in_queue)->blob.ptr();
	}

	static void queue_flush(PhotonHandle in_queue) { as_queue(in_queue)->blob.clear(); }

	static void queue_destroy(PhotonHandle in_queue) {
		here->live_handles--;
		heap_delete(as_queue(in_queue));
	}

	static PhotonHandle create(const char *in_app_id, const char *in_version, PhotonHandle in_queue) {
		here->live_handles++;
		FakeClient *client = heap_new(FakeClient);
		client->queue = as_queue(in_queue);
		client->app_id = in_app_id;
		here->version = in_version;
		return client;
	}

	static void destroy(PhotonHandle in_client) {
		leave_room(in_client, 0);
		here->live_handles--;
		heap_delete(as_client(in_client));
	}

	static void service(PhotonHandle in_client) {
		FakeClient *client = as_client(in_client);
		for (const FakeEvent &event : client->results) {
			client->queue->events.push_back(event);
		}
		client->results.clear();
		for (const FakeRequest &request : client->requests) {
			const String problem = request.result == PHOTON_CONNECT_RESULT ? here->connect_problem : enter(client, request);
			FakeEvent result = make_event(request.result, 0, problem.to_utf8_buffer());
			result.raw.mode = problem.is_empty() ? 0 : 1;
			client->results.push_back(result);
		}
		client->requests.clear();
	}

	// Puts the client in the room it asked for, or says why not.
	static String enter(FakeClient *in_client, const FakeRequest &in_request) {
		const bool creating = in_request.result == PHOTON_CREATE_ROOM_RESULT;
		if (creating == here->rooms.has(in_request.room)) {
			return creating ? "the name is taken" : "there is no such room";
		}
		FakeRoom &room = here->rooms[in_request.room];
		if (creating) {
			room.seats = in_request.seats;
		}
		if (!room.open || (room.seats > 0 && room.players.size() >= room.seats)) {
			return "the room is closed or full";
		}
		in_client->number = ++room.last_number;
		in_client->room = in_request.room;
		for (const KeyValue<int, FakeClient *> &player : room.players) {
			player.value->queue->events.push_back(make_event(PHOTON_PLAYER_JOINED, in_client->number));
		}
		room.players.insert(in_client->number, in_client);
		in_client->results.push_back(make_event(PHOTON_ROOM_JOINED));
		in_client->results.push_back(make_event(PHOTON_PLAYER_JOINED, in_client->number));
		return String();
	}

	static void connect(PhotonHandle in_client, const char *, const char *, int32_t, const char *, const char *) {
		as_client(in_client)->requests.push_back(FakeRequest());
	}

	static void disconnect(PhotonHandle in_client) { leave_room(in_client, 0); }

	static void create_room(PhotonHandle in_client, const char *in_room, uint8_t in_seats, int32_t, int32_t, int32_t, int32_t, const char *, const uint8_t *, int32_t) {
		as_client(in_client)->requests.push_back({ PHOTON_CREATE_ROOM_RESULT, String::utf8(in_room), in_seats });
	}

	static void join_room(PhotonHandle in_client, const char *in_room, int32_t) {
		as_client(in_client)->requests.push_back({ PHOTON_JOIN_ROOM_RESULT, String::utf8(in_room), 0 });
	}

	static void leave_room(PhotonHandle in_client, int32_t) {
		FakeClient *client = as_client(in_client);
		if (client->number < 0) {
			return;
		}
		FakeRoom &room = here->rooms[client->room];
		room.players.erase(client->number);
		for (const KeyValue<int, FakeClient *> &player : room.players) {
			player.value->queue->events.push_back(make_event(PHOTON_PLAYER_LEFT, client->number));
		}
		if (room.players.is_empty()) {
			here->rooms.erase(client->room);
		}
		client->number = -1;
	}

	static int32_t local_player_number(PhotonHandle in_client) { return as_client(in_client)->number; }

	static int32_t room_master_number(PhotonHandle in_client) {
		const FakeClient *client = as_client(in_client);
		return client->number < 0 ? -1 : here->rooms[client->room].players.front()->key();
	}

	static int32_t room_set_open(PhotonHandle in_client, int32_t in_open) {
		here->rooms[as_client(in_client)->room].open = in_open != 0;
		return 1;
	}

	static int32_t send_event(PhotonHandle in_client, uint8_t in_code, const uint8_t *in_data, int32_t in_size, int32_t in_reliable, uint8_t in_channel, int32_t, const int32_t *in_players, int32_t in_player_count, uint8_t, int32_t, int32_t) {
		const FakeClient *client = as_client(in_client);
		here->sent++;
		here->last_reliable = in_reliable != 0;
		here->last_channel = in_channel;
		PackedByteArray data;
		data.resize(in_size);
		memcpy(data.ptrw(), in_data, in_size);
		FakeEvent event = make_event(PHOTON_EVENT, client->number, data);
		event.raw.counter = in_code;
		const FakeRoom &room = here->rooms[client->room];
		for (int32_t i = 0; i < in_player_count; i++) {
			if (room.players.has(in_players[i])) {
				room.players[in_players[i]]->queue->events.push_back(event);
			}
		}
		return here->refusing_data ? 0 : 1;
	}

public:
	RBMap<String, FakeRoom> rooms;
	int live_handles = 0;
	int sent = 0;
	bool last_reliable = false;
	int last_channel = -1;
	String version;
	String connect_problem;
	bool losing_data = false;
	bool refusing_data = false;

	static PhotonCalls get_calls() {
		PhotonCalls calls;
		calls.queue_create = queue_create;
		calls.queue_poll = queue_poll;
		calls.queue_blob = queue_blob;
		calls.queue_flush = queue_flush;
		calls.queue_destroy = queue_destroy;
		calls.create = create;
		calls.destroy = destroy;
		calls.service = service;
		calls.connect = connect;
		calls.disconnect = disconnect;
		calls.create_room = create_room;
		calls.join_room = join_room;
		calls.leave_room = leave_room;
		calls.local_player_number = local_player_number;
		calls.room_master_number = room_master_number;
		calls.room_set_open = room_set_open;
		calls.send_event = send_event;
		return calls;
	}

	// Cuts everybody off, as when the network goes.
	void cut_off() {
		for (const KeyValue<String, FakeRoom> &room : rooms) {
			for (const KeyValue<int, FakeClient *> &player : room.value.players) {
				player.value->queue->events.push_back(make_event(PHOTON_DISCONNECTED));
			}
		}
	}

	// Loses the news of who joined, which is what a host sees when a packet overtakes it.
	void forget_joins() {
		for (const KeyValue<String, FakeRoom> &room : rooms) {
			for (const KeyValue<int, FakeClient *> &player : room.value.players) {
				List<FakeEvent> &waiting = player.value->queue->events;
				for (List<FakeEvent>::Element *event = waiting.front(); event != nullptr;) {
					List<FakeEvent>::Element *next = event->next();
					if (event->get().raw.type == PHOTON_PLAYER_JOINED) {
						waiting.erase(event);
					}
					event = next;
				}
			}
		}
	}

	FakePhoton() {
		here = this;
		old_app_id = GET_PROJECT_SETTING("network/photon/app_id");
		ProjectSettings::get_singleton()->set_setting("network/photon/app_id", "test-app");
		PhotonLibrary::replace_calls(get_calls());
	}

	~FakePhoton() {
		CHECK_EQ(live_handles, 0);
		PhotonLibrary::replace_calls(PhotonCalls());
		ProjectSettings::get_singleton()->set_setting("network/photon/app_id", old_app_id);
		here = nullptr;
	}
};

} // namespace TestPhoton
