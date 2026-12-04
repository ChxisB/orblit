/**************************************************************************/
/*  emws_peer.cpp                                                         */

#include "emws_peer.h"

#ifdef WEB_ENABLED

#include "core/io/ip.h"
#include "core/object/class_registry.h"

WebSocketPeer *EMWSPeer::_create(bool in_notify_postinitialize) {
	return static_cast<WebSocketPeer *>(ClassRegistry::creator<EMWSPeer>(in_notify_postinitialize));
}

void EMWSPeer::_esws_on_connect(void *in_obj, char *in_proto) {
	EMWSPeer *peer = static_cast<EMWSPeer *>(in_obj);
	peer->ready_state = STATE_OPEN;
	peer->selected_protocol.clear();
	peer->selected_protocol.append_utf8(in_proto);
}

void EMWSPeer::_esws_on_message(void *in_obj, const uint8_t *in_data_arg, int in_data_size, int in_is_string) {
	EMWSPeer *peer = static_cast<EMWSPeer *>(in_obj);
	uint8_t is_string = in_is_string ? 1 : 0;
	peer->in_buffer.write_packet(in_data_arg, in_data_size, &is_string);
}

void EMWSPeer::_esws_on_error(void *in_obj) {
	EMWSPeer *peer = static_cast<EMWSPeer *>(in_obj);
	peer->ready_state = STATE_CLOSED;
}

void EMWSPeer::_esws_on_close(void *in_obj, int in_code_arg, const char *in_reason, int in_was_clean) {
	EMWSPeer *peer = static_cast<EMWSPeer *>(in_obj);
	peer->close_code = in_code_arg;
	peer->close_reason.clear();
	peer->close_reason.append_utf8(in_reason);
	peer->ready_state = STATE_CLOSED;
}

Error EMWSPeer::connect_to_url(const String &in_url, const Ref<TLSOptions> &in_tls_options) {
	RETURN_VALUE_IF(in_url.is_empty(), ERR_INVALID_PARAMETER);
	RETURN_VALUE_IF(in_tls_options.is_valid() && in_tls_options->is_server(), ERR_INVALID_PARAMETER);
	RETURN_VALUE_IF(ready_state != STATE_CLOSED && ready_state != STATE_CLOSING, ERR_ALREADY_IN_USE);

	_clear();

	String host;
	String path;
	String scheme;
	String fragment;
	int port = 0;
	Error err = in_url.parse_url(scheme, host, port, path, fragment);
	RETURN_VALUE_IF_MSG(err != OK, err, "Invalid URL: " + in_url);

	if (scheme.is_empty()) {
		scheme = "ws://";
	}
	RETURN_VALUE_IF_MSG(scheme != "ws://" && scheme != "wss://", ERR_INVALID_PARAMETER, vformat("Invalid protocol: \"%s\" (must be either \"ws://\" or \"wss://\").", scheme));

	String proto_string;
	for (int i = 0; i < supported_protocols.size(); i++) {
		if (i != 0) {
			proto_string += ",";
		}
		proto_string += supported_protocols[i];
	}

	if (handshake_headers.size()) {
		PRINT_WARNING_ONCE("Custom headers are not supported in Web platform.");
	}

	requested_url = scheme + host;

	if (port && ((scheme == "ws://" && port != 80) || (scheme == "wss://" && port != 443))) {
		requested_url += ":" + String::num_int64(port);
	}

	if (!path.is_empty()) {
		requested_url += path;
	}

	peer_sock = orblit_js_websocket_create(this, requested_url.utf8().get_data(), proto_string.utf8().get_data(), &_esws_on_connect, &_esws_on_message, &_esws_on_error, &_esws_on_close);
	if (peer_sock == -1) {
		return FAILED;
	}
	in_buffer.resize(Math::nearest_shift((uint32_t)inbound_buffer_size), max_queued_packets);
	packet_buffer.resize(inbound_buffer_size);
	ready_state = STATE_CONNECTING;
	return OK;
}

Error EMWSPeer::accept_stream(const Ref<StreamPeer> &in_stream) {
	PRINT_WARNING_ONCE("Acting as WebSocket server is not supported in Web platforms.");
	return ERR_UNAVAILABLE;
}

Error EMWSPeer::_send(const uint8_t *in_buffer_arg, int in_buffer_size, bool in_binary) {
	RETURN_VALUE_IF(outbound_buffer_size > 0 && (get_current_outbound_buffered_amount() + in_buffer_size >= outbound_buffer_size), ERR_OUT_OF_MEMORY);

	if (orblit_js_websocket_send(peer_sock, in_buffer_arg, in_buffer_size, in_binary ? 1 : 0) != 0) {
		return FAILED;
	}
	return OK;
}

Error EMWSPeer::send(const uint8_t *in_buffer_arg, int in_buffer_size, WriteMode in_mode) {
	return _send(in_buffer_arg, in_buffer_size, in_mode == WRITE_MODE_BINARY);
}

Error EMWSPeer::put_packet(const uint8_t *in_buffer_arg, int in_buffer_size) {
	return _send(in_buffer_arg, in_buffer_size, true);
}

Error EMWSPeer::get_packet(const uint8_t **out_buffer_arg, int &out_buffer_size) {
	if (in_buffer.packets_left() == 0) {
		return ERR_UNAVAILABLE;
	}

	int read = 0;
	Error err = in_buffer.read_packet(packet_buffer.ptrw(), packet_buffer.size(), &was_string, read);
	RETURN_VALUE_IF(err != OK, err);

	*out_buffer_arg = packet_buffer.ptr();
	out_buffer_size = read;

	return OK;
}

int EMWSPeer::get_available_packet_count() const {
	return in_buffer.packets_left();
}

int EMWSPeer::get_current_outbound_buffered_amount() const {
	if (peer_sock != -1) {
		return orblit_js_websocket_buffered_amount(peer_sock);
	}
	return 0;
}

bool EMWSPeer::was_string_packet() const {
	return was_string;
}

void EMWSPeer::_clear() {
	if (peer_sock != -1) {
		orblit_js_websocket_destroy(peer_sock);
		peer_sock = -1;
	}
	ready_state = STATE_CLOSED;
	was_string = 0;
	close_code = -1;
	close_reason.clear();
	selected_protocol.clear();
	requested_url.clear();
	in_buffer.clear();
	packet_buffer.clear();
}

void EMWSPeer::close(int in_code_arg, const String &in_reason) {
	if (in_code_arg < 0) {
		if (peer_sock != -1) {
			orblit_js_websocket_destroy(peer_sock);
			peer_sock = -1;
		}
		ready_state = STATE_CLOSED;
	}
	if (ready_state == STATE_CONNECTING || ready_state == STATE_OPEN) {
		ready_state = STATE_CLOSING;
		if (peer_sock != -1) {
			orblit_js_websocket_close(peer_sock, in_code_arg, in_reason.utf8().get_data());
		} else {
			ready_state = STATE_CLOSED;
		}
	}
	in_buffer.clear();
	packet_buffer.clear();
}

void EMWSPeer::poll() {
	// Automatically polled by the navigator.
}

WebSocketPeer::State EMWSPeer::get_ready_state() const {
	return ready_state;
}

int EMWSPeer::get_close_code() const {
	return close_code;
}

String EMWSPeer::get_close_reason() const {
	return close_reason;
}

String EMWSPeer::get_selected_protocol() const {
	return selected_protocol;
}

String EMWSPeer::get_requested_url() const {
	return requested_url;
}

IPAddress EMWSPeer::get_connected_host() const {
	RETURN_VALUE_AFTER_ERROR_MSG(IPAddress(), "Not supported in Web export.");
}

uint16_t EMWSPeer::get_connected_port() const {
	RETURN_VALUE_AFTER_ERROR_MSG(0, "Not supported in Web export.");
}

void EMWSPeer::set_no_delay(bool in_enabled) {
	RETURN_AFTER_ERROR_MSG("'set_no_delay' is not supported in Web export.");
}

EMWSPeer::EMWSPeer() {
}

EMWSPeer::~EMWSPeer() {
	_clear();
}

#endif // WEB_ENABLED
