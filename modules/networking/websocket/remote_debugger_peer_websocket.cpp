/**************************************************************************/
/*  remote_debugger_peer_websocket.cpp                                    */

#include "remote_debugger_peer_websocket.h"

#include "core/config/project_settings.h"

Error RemoteDebuggerPeerWebSocket::connect_to_host(const String &in_uri) {
	ws_peer = Ref<WebSocketPeer>(WebSocketPeer::create());
	RETURN_VALUE_IF(ws_peer.is_null(), ERR_BUG);

	Vector<String> protocols;
	protocols.push_back("binary"); // Compatibility for emscripten TCP-to-WebSocket.

	ws_peer->set_supported_protocols(protocols);
	ws_peer->set_max_queued_packets(max_queued_messages);
	ws_peer->set_inbound_buffer_size((1 << 23) - 1);
	ws_peer->set_outbound_buffer_size((1 << 23) - 1);

	Error err = ws_peer->connect_to_url(in_uri);
	RETURN_VALUE_IF(err != OK, err);

	ws_peer->poll();
	WebSocketPeer::State ready_state = ws_peer->get_ready_state();
	if (ready_state != WebSocketPeer::STATE_CONNECTING && ready_state != WebSocketPeer::STATE_OPEN) {
		PRINT_ERROR(vformat("Remote Debugger: Unable to connect. State: %s.", ws_peer->get_ready_state()));
		return FAILED;
	}

	return OK;
}

bool RemoteDebuggerPeerWebSocket::is_peer_connected() {
	return ws_peer.is_valid() && (ws_peer->get_ready_state() == WebSocketPeer::STATE_OPEN || ws_peer->get_ready_state() == WebSocketPeer::STATE_CONNECTING);
}

void RemoteDebuggerPeerWebSocket::poll() {
	RETURN_IF(ws_peer.is_null());
	ws_peer->poll();

	while (ws_peer->get_ready_state() == WebSocketPeer::STATE_OPEN && ws_peer->get_available_packet_count() > 0 && in_queue.size() < max_queued_messages) {
		Variant var;
		Error err = ws_peer->get_var(var);
		CONTINUE_IF(err != OK);
		CONTINUE_IF(var.get_type() != Variant::ARRAY);
		in_queue.push_back(var);
	}

	while (ws_peer->get_ready_state() == WebSocketPeer::STATE_OPEN && out_queue.size() > 0) {
		const Array var = out_queue.front()->get();
		Error err = ws_peer->put_var(var);
		BREAK_IF(err != OK); // Peer buffer full?
		out_queue.pop_front();
	}
}

int RemoteDebuggerPeerWebSocket::get_max_message_size() const {
	RETURN_VALUE_IF(ws_peer.is_null(), 0);
	return ws_peer->get_max_packet_size();
}

bool RemoteDebuggerPeerWebSocket::has_message() {
	return in_queue.size() > 0;
}

Array RemoteDebuggerPeerWebSocket::get_message() {
	RETURN_VALUE_IF(in_queue.is_empty(), Array());
	const Array msg = in_queue.front()->get();
	in_queue.pop_front();
	return msg;
}

Error RemoteDebuggerPeerWebSocket::put_message(const Array &in_arr) {
	if (out_queue.size() >= max_queued_messages) {
		return ERR_OUT_OF_MEMORY;
	}
	out_queue.push_back(in_arr);
	return OK;
}

void RemoteDebuggerPeerWebSocket::close() {
	if (ws_peer.is_valid()) {
		ws_peer.unref();
	}
}

bool RemoteDebuggerPeerWebSocket::can_block() const {
#ifdef WEB_ENABLED
	return false;
#else
	return true;
#endif
}

RemoteDebuggerPeerWebSocket::RemoteDebuggerPeerWebSocket(const Ref<WebSocketPeer> &in_peer) {
	max_queued_messages = (int)GET_PROJECT_SETTING("network/limits/debugger/max_queued_messages");
	ws_peer = in_peer;
	if (ws_peer.is_valid()) {
		ws_peer->set_max_queued_packets(max_queued_messages);
		ws_peer->set_inbound_buffer_size((1 << 23) - 1);
		ws_peer->set_outbound_buffer_size((1 << 23) - 1);
	}
}

Ref<RemoteDebuggerPeer> RemoteDebuggerPeerWebSocket::create(const String &in_uri) {
	RETURN_VALUE_IF(!in_uri.begins_with("ws://") && !in_uri.begins_with("wss://"), nullptr);
	Ref<RemoteDebuggerPeerWebSocket> peer;
	peer.instantiate();
	Error err = peer->connect_to_host(in_uri);
	if (err != OK) {
		return nullptr;
	}
	return peer;
}
