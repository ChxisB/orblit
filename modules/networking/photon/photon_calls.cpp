/**************************************************************************/
/*  photon_calls.cpp                                                      */

#include "photon_calls.h"

#include <type_traits>

PhotonCalls PhotonCalls::resolve(const PhotonSymbolSource &in_source) {
	PhotonCalls calls;
	bool complete = true;
	const auto take = [&in_source, &complete](auto &out_call, const char *in_name_arg) {
		out_call = reinterpret_cast<std::remove_reference_t<decltype(out_call)>>(in_source.find(in_name_arg));
		complete = complete && out_call != nullptr;
	};
	take(calls.queue_create, "realtime_event_queue_create");
	take(calls.queue_poll, "realtime_event_queue_poll");
	take(calls.queue_blob, "realtime_event_queue_blob");
	take(calls.queue_flush, "realtime_event_queue_flush");
	take(calls.queue_destroy, "realtime_event_queue_destroy");
	take(calls.create, "realtime_create");
	take(calls.destroy, "realtime_destroy");
	take(calls.service, "realtime_service");
	take(calls.connect, "realtime_connect");
	take(calls.disconnect, "realtime_disconnect");
	take(calls.create_room, "realtime_create_room");
	take(calls.join_room, "realtime_join_room");
	take(calls.leave_room, "realtime_leave_room");
	take(calls.local_player_number, "realtime_local_player_number");
	take(calls.room_master_number, "realtime_room_master_client_id");
	take(calls.room_set_open, "realtime_room_set_open");
	take(calls.send_event, "realtime_send_event");
	return complete ? calls : PhotonCalls();
}
