/**************************************************************************/
/*  websocket_peer.cpp                                                    */

#include "websocket_peer.h"

#include "core/object/class_registry.h"

WebSocketPeer *(*WebSocketPeer::_create)(bool in_notify_postinitialize) = nullptr;

WebSocketPeer::WebSocketPeer() {
}

WebSocketPeer::~WebSocketPeer() {
}

void WebSocketPeer::register_members() {
	ClassRegistry::bind_method(D_METHOD("connect_to_url", "url", "tls_client_options"), &WebSocketPeer::connect_to_url, DEFVAL(Ref<TLSOptions>()));
	ClassRegistry::bind_method(D_METHOD("accept_stream", "stream"), &WebSocketPeer::accept_stream);
	ClassRegistry::bind_method(D_METHOD("send", "message", "write_mode"), &WebSocketPeer::_send_bind, DEFVAL(WRITE_MODE_BINARY));
	ClassRegistry::bind_method(D_METHOD("send_text", "message"), &WebSocketPeer::send_text);
	ClassRegistry::bind_method(D_METHOD("was_string_packet"), &WebSocketPeer::was_string_packet);
	ClassRegistry::bind_method(D_METHOD("poll"), &WebSocketPeer::poll);
	ClassRegistry::bind_method(D_METHOD("close", "code", "reason"), &WebSocketPeer::close, DEFVAL(1000), DEFVAL(""));
	ClassRegistry::bind_method(D_METHOD("get_connected_host"), &WebSocketPeer::get_connected_host);
	ClassRegistry::bind_method(D_METHOD("get_connected_port"), &WebSocketPeer::get_connected_port);
	ClassRegistry::bind_method(D_METHOD("get_selected_protocol"), &WebSocketPeer::get_selected_protocol);
	ClassRegistry::bind_method(D_METHOD("get_requested_url"), &WebSocketPeer::get_requested_url);
	ClassRegistry::bind_method(D_METHOD("set_no_delay", "enabled"), &WebSocketPeer::set_no_delay);
	ClassRegistry::bind_method(D_METHOD("get_current_outbound_buffered_amount"), &WebSocketPeer::get_current_outbound_buffered_amount);

	ClassRegistry::bind_method(D_METHOD("get_ready_state"), &WebSocketPeer::get_ready_state);
	ClassRegistry::bind_method(D_METHOD("get_close_code"), &WebSocketPeer::get_close_code);
	ClassRegistry::bind_method(D_METHOD("get_close_reason"), &WebSocketPeer::get_close_reason);

	ClassRegistry::bind_method(D_METHOD("get_supported_protocols"), &WebSocketPeer::_get_supported_protocols);
	ClassRegistry::bind_method(D_METHOD("set_supported_protocols", "protocols"), &WebSocketPeer::set_supported_protocols);
	ClassRegistry::bind_method(D_METHOD("get_handshake_headers"), &WebSocketPeer::_get_handshake_headers);
	ClassRegistry::bind_method(D_METHOD("set_handshake_headers", "protocols"), &WebSocketPeer::set_handshake_headers);

	ClassRegistry::bind_method(D_METHOD("get_inbound_buffer_size"), &WebSocketPeer::get_inbound_buffer_size);
	ClassRegistry::bind_method(D_METHOD("set_inbound_buffer_size", "buffer_size"), &WebSocketPeer::set_inbound_buffer_size);
	ClassRegistry::bind_method(D_METHOD("get_outbound_buffer_size"), &WebSocketPeer::get_outbound_buffer_size);
	ClassRegistry::bind_method(D_METHOD("set_outbound_buffer_size", "buffer_size"), &WebSocketPeer::set_outbound_buffer_size);

	ClassRegistry::bind_method(D_METHOD("set_max_queued_packets", "buffer_size"), &WebSocketPeer::set_max_queued_packets);
	ClassRegistry::bind_method(D_METHOD("get_max_queued_packets"), &WebSocketPeer::get_max_queued_packets);

	ClassRegistry::bind_method(D_METHOD("set_heartbeat_interval", "interval"), &WebSocketPeer::set_heartbeat_interval);
	ClassRegistry::bind_method(D_METHOD("get_heartbeat_interval"), &WebSocketPeer::get_heartbeat_interval);

	ADD_PROPERTY(PropertyInfo(Variant::PACKED_STRING_ARRAY, "supported_protocols"), "set_supported_protocols", "get_supported_protocols");
	ADD_PROPERTY(PropertyInfo(Variant::PACKED_STRING_ARRAY, "handshake_headers"), "set_handshake_headers", "get_handshake_headers");

	ADD_PROPERTY(PropertyInfo(Variant::INT, "inbound_buffer_size"), "set_inbound_buffer_size", "get_inbound_buffer_size");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "outbound_buffer_size"), "set_outbound_buffer_size", "get_outbound_buffer_size");

	ADD_PROPERTY(PropertyInfo(Variant::INT, "max_queued_packets"), "set_max_queued_packets", "get_max_queued_packets");

	ADD_PROPERTY(PropertyInfo(Variant::INT, "heartbeat_interval"), "set_heartbeat_interval", "get_heartbeat_interval");

	BIND_ENUM_VALUE(WRITE_MODE_TEXT);
	BIND_ENUM_VALUE(WRITE_MODE_BINARY);

	BIND_ENUM_VALUE(STATE_CONNECTING);
	BIND_ENUM_VALUE(STATE_OPEN);
	BIND_ENUM_VALUE(STATE_CLOSING);
	BIND_ENUM_VALUE(STATE_CLOSED);
}

Error WebSocketPeer::_send_bind(const PackedByteArray &in_message, WriteMode in_mode) {
	return send(in_message.ptr(), in_message.size(), in_mode);
}

Error WebSocketPeer::send_text(const String &in_text) {
	const CharString cs = in_text.utf8();
	return send((const uint8_t *)cs.ptr(), cs.length(), WRITE_MODE_TEXT);
}

void WebSocketPeer::set_supported_protocols(const Vector<String> &in_protocols) {
	// Strip edges from protocols.
	supported_protocols.resize(in_protocols.size());
	for (int i = 0; i < in_protocols.size(); i++) {
		supported_protocols.write[i] = in_protocols[i].strip_edges();
	}
}

const Vector<String> WebSocketPeer::get_supported_protocols() const {
	return supported_protocols;
}

Vector<String> WebSocketPeer::_get_supported_protocols() const {
	Vector<String> out;
	out.append_array(supported_protocols);
	return out;
}

void WebSocketPeer::set_handshake_headers(const Vector<String> &in_headers) {
	handshake_headers = in_headers;
}

const Vector<String> WebSocketPeer::get_handshake_headers() const {
	return handshake_headers;
}

Vector<String> WebSocketPeer::_get_handshake_headers() const {
	Vector<String> out;
	out.append_array(handshake_headers);
	return out;
}

void WebSocketPeer::set_outbound_buffer_size(int in_buffer_size) {
	outbound_buffer_size = in_buffer_size;
}

int WebSocketPeer::get_outbound_buffer_size() const {
	return outbound_buffer_size;
}

void WebSocketPeer::set_inbound_buffer_size(int in_buffer_size) {
	inbound_buffer_size = in_buffer_size;
}

int WebSocketPeer::get_inbound_buffer_size() const {
	return inbound_buffer_size;
}

void WebSocketPeer::set_max_queued_packets(int in_max_queued_packets) {
	max_queued_packets = in_max_queued_packets;
}

int WebSocketPeer::get_max_queued_packets() const {
	return max_queued_packets;
}

double WebSocketPeer::get_heartbeat_interval() const {
	return heartbeat_interval_msec / 1000.0;
}

void WebSocketPeer::set_heartbeat_interval(double in_interval) {
	RETURN_IF(in_interval < 0);
	heartbeat_interval_msec = in_interval * 1000.0;
}
