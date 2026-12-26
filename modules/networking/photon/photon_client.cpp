/**************************************************************************/
/*  photon_client.cpp                                                     */

#include "photon_client.h"

namespace {
constexpr int32_t BATCH = 64;
constexpr int32_t NO_AUTHENTICATION = 255;

PhotonEvent copy_event(const PhotonRawEvent &in_raw, const uint8_t *in_blob, int32_t in_blob_size) {
	PhotonEvent event;
	event.type = in_raw.type;
	event.player = int(in_raw.origin);
	event.code = in_raw.counter;
	event.failed = in_raw.mode != 0;
	event.lost = in_raw.blob_offset < 0;
	const bool readable = !event.lost && in_blob != nullptr && in_raw.blob_length > 0 && in_raw.blob_length <= in_blob_size - in_raw.blob_offset;
	if (readable) {
		event.data.resize(in_raw.blob_length);
		memcpy(event.data.ptrw(), in_blob + in_raw.blob_offset, in_raw.blob_length);
	}
	return event;
}
} // namespace

void PhotonClient::service(List<PhotonEvent> &out_events_arg) {
	calls.service(client);
	PhotonRawEvent batch[BATCH];
	int32_t count = calls.queue_poll(queue, batch, BATCH);
	while (count > 0) {
		int32_t blob_size = 0;
		const uint8_t *blob = calls.queue_blob(queue, &blob_size);
		for (int32_t i = 0; i < count; i++) {
			out_events_arg.push_back(copy_event(batch[i], blob, blob_size));
		}
		count = calls.queue_poll(queue, batch, BATCH);
	}
	calls.queue_flush(queue);
}

void PhotonClient::connect() {
	calls.connect(client, nullptr, nullptr, NO_AUTHENTICATION, nullptr, nullptr);
}

void PhotonClient::create_room(const String &in_room, uint8_t in_seats) {
	// The room is open but not listed, and it goes when the last player leaves.
	calls.create_room(client, in_room.utf8().get_data(), in_seats, 0, 1, 0, 0, nullptr, nullptr, 0);
}

void PhotonClient::join_room(const String &in_room) {
	calls.join_room(client, in_room.utf8().get_data(), 0);
}

void PhotonClient::set_room_open(bool in_open) {
	calls.room_set_open(client, in_open ? 1 : 0);
}

bool PhotonClient::send(const PhotonMessage &in_message, const LocalVector<int32_t> &in_players) {
	// Photon reads an empty list as everybody.
	if (in_players.is_empty()) {
		return true;
	}
	return calls.send_event(client, in_message.code, in_message.data, in_message.size, in_message.reliable ? 1 : 0, in_message.channel, 0, in_players.ptr(), int32_t(in_players.size()), 0, 0, 0) != 0;
}

PhotonClient::PhotonClient(const PhotonCalls &in_calls, const String &in_app_id, const String &in_app_version) :
		calls(in_calls),
		queue(calls.queue_create()),
		client(calls.create(in_app_id.utf8().get_data(), in_app_version.utf8().get_data(), queue)) {
}

PhotonClient::~PhotonClient() {
	// Leaving first delivers what was sent last. A disconnect alone drops it.
	calls.leave_room(client, 0);
	calls.service(client);
	calls.disconnect(client);
	calls.service(client);
	calls.destroy(client);
	calls.queue_destroy(queue);
}
