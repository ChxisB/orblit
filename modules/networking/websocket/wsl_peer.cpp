/**************************************************************************/
/*  wsl_peer.cpp                                                          */

#include "wsl_peer.h"

#ifndef WEB_ENABLED

#include "core/object/class_registry.h"
#include "core/os/os.h"

namespace {

// The longest reason a close frame has room for, in bytes.
constexpr int MAX_CLOSE_REASON = 123;

using Headers = HashMap<String, String>;

// Reads the "name: value" lines under the start line. Repeated headers are joined with commas.
bool _parse_headers(const Vector<String> &in_lines, Headers &r_headers, String &r_bad_line) {
	for (int i = 1; i < in_lines.size(); i++) {
		const Vector<String> header = in_lines[i].split(":", true, 1);
		if (header.size() != 2 || header[0].is_empty()) {
			r_bad_line = in_lines[i];
			return false;
		}
		const String name = header[0].to_lower();
		const String value = header[1].strip_edges();
		if (r_headers.has(name)) {
			r_headers[name] += "," + value;
		} else {
			r_headers[name] = value;
		}
	}
	return true;
}

String _header(const Headers &in_headers, const String &in_name) {
	const String *value = in_headers.getptr(in_name);
	return value ? *value : String();
}

// Whether a comma separated header holds the lower case token, in any case.
bool _has_token(const String &in_value, const String &in_token) {
	for (const String &part : in_value.split(",")) {
		if (part.strip_edges().to_lower() == in_token) {
			return true;
		}
	}
	return false;
}

String _bad_header(const String &in_name, const String &in_value) {
	return "Missing or invalid header '" + in_name + "'. Expected value '" + in_value + "'.";
}

// The reason to report when wslay closes a connection over a bad frame.
String _error_reason(int in_code) {
	switch (in_code) {
		case WSLAY_CODE_MESSAGE_TOO_BIG:
			return "Message too big";
		case WSLAY_CODE_PROTOCOL_ERROR:
			return "Protocol error";
		case WSLAY_CODE_ABNORMAL_CLOSURE:
			return "Abnormal closure";
		case WSLAY_CODE_INVALID_FRAME_PAYLOAD_DATA:
			return "Invalid frame payload data";
		default:
			return "Unknown";
	}
}

// Tells wslay why a callback moved no data.
ssize_t _no_transfer(wslay_event_context_ptr ctx, wslay_error in_error) {
	wslay_event_set_error(ctx, in_error);
	return -1;
}

} // namespace

void WSLPeer::initialize() {
	WebSocketPeer::_create = WSLPeer::_create;
}

WebSocketPeer *WSLPeer::_create(bool in_notify_postinitialize) {
	return static_cast<WebSocketPeer *>(ClassRegistry::creator<WSLPeer>(in_notify_postinitialize));
}

void WSLPeer::Resolver::start(const String &in_host, int in_port_arg) {
	stop();

	port = in_port_arg;
	if (in_host.is_valid_ip_address()) {
		ip_candidates.push_back(IPAddress(in_host));
		return;
	}
	resolver_id = IP::get_singleton()->resolve_hostname_queue_item(in_host);
	RETURN_IF(resolver_id == IP::RESOLVER_INVALID_ID);
}

void WSLPeer::Resolver::stop() {
	if (resolver_id != IP::RESOLVER_INVALID_ID) {
		IP::get_singleton()->erase_resolve_item(resolver_id);
		resolver_id = IP::RESOLVER_INVALID_ID;
	}
	ip_candidates.clear();
	port = 0;
}

// Takes the addresses once the lookup is over, whether or not it found any.
void WSLPeer::Resolver::_finish_lookup() {
	const IP::ResolverStatus status = IP::get_singleton()->get_resolve_item_status(resolver_id);
	if (status == IP::RESOLVER_STATUS_WAITING) {
		return;
	}
	if (status == IP::RESOLVER_STATUS_DONE) {
		ip_candidates = IP::get_singleton()->get_resolve_item_addresses(resolver_id);
	}
	IP::get_singleton()->erase_resolve_item(resolver_id);
	resolver_id = IP::RESOLVER_INVALID_ID;
}

void WSLPeer::Resolver::try_next_candidate(const Ref<StreamPeerTCP> &in_tcp) {
	if (resolver_id != IP::RESOLVER_INVALID_ID) {
		_finish_lookup();
		if (resolver_id != IP::RESOLVER_INVALID_ID) {
			return;
		}
	}

	if (in_tcp->get_status() != StreamPeerTCP::STATUS_NONE) {
		in_tcp->poll();
		if (in_tcp->get_status() == StreamPeerTCP::STATUS_CONNECTING) {
			return;
		}
		if (in_tcp->get_status() == StreamPeerTCP::STATUS_CONNECTED) {
			// On Windows, setting TCP_NODELAY may fail if the socket is still connecting.
			in_tcp->set_no_delay(true);
			ip_candidates.clear();
			return;
		}
		in_tcp->disconnect_from_host();
	}

	while (!ip_candidates.is_empty()) {
		if (in_tcp->connect_to_host(ip_candidates.pop_front().to<IPAddress>(), port) == OK) {
			return;
		}
		in_tcp->disconnect_from_host();
	}
}

bool WSLPeer::_check_tls_handshake(const Ref<StreamPeerTLS> &in_tls) {
	const StreamPeerTLS::Status status = in_tls->get_status();
	if (status == StreamPeerTLS::STATUS_HANDSHAKING) {
		return false;
	}
	if (status != StreamPeerTLS::STATUS_CONNECTED) {
		print_verbose(vformat("WebSocket SSL connection error during handshake (StreamPeerTLS status code %d).", status));
		close(-1);
		return false;
	}
	return true;
}

bool WSLPeer::_has_header_terminator() const {
	const int end = handshake_buffer->get_position();
	if (end < 4) {
		return false;
	}
	const Vector<uint8_t> data = handshake_buffer->get_data_array();
	return memcmp(data.ptr() + end - 4, "\r\n\r\n", 4) == 0;
}

// Reads one byte at a time, so that no frame data is taken along with the headers. Returns
// ERR_BUSY until the blank line arrives and ERR_OUT_OF_MEMORY if the buffer fills first.
Error WSLPeer::_read_headers() {
	while (handshake_buffer->get_available_bytes() > 0) {
		uint8_t byte = 0;
		int read = 0;
		const Error err = connection->get_partial_data(&byte, 1, read);
		if (err != OK) {
			print_verbose(vformat("WebSocket error while getting partial data (StreamPeer error code %d).", err));
			return ERR_CONNECTION_ERROR;
		}
		if (read != 1) {
			return ERR_BUSY;
		}
		handshake_buffer->put_u8(byte);
		if (_has_header_terminator()) {
			return OK;
		}
	}
	return ERR_OUT_OF_MEMORY;
}

// The start line and headers just read, without the blank line.
Vector<String> WSLPeer::_handshake_lines() const {
	return String::ascii(Span((const char *)handshake_buffer->get_data_array().ptr(), handshake_buffer->get_position() - 4)).split("\r\n");
}

void WSLPeer::_start_reading_headers() {
	handshake_buffer->clear();
	handshake_buffer->resize(WSL_MAX_HEADER_SIZE);
	handshake_buffer->seek(0);
}

// Adds the user's headers and the blank line, ready to be sent.
void WSLPeer::_store_handshake(String in_message) {
	for (const String &header : handshake_headers) {
		in_message += header + "\r\n";
	}
	in_message += "\r\n";
	const CharString bytes = in_message.utf8();
	handshake_buffer->clear();
	handshake_buffer->put_data((const uint8_t *)bytes.get_data(), bytes.length());
	handshake_buffer->seek(0);
}

// Sends what the stream will take of the handshake. False if the connection failed.
bool WSLPeer::_send_handshake() {
	const int position = handshake_buffer->get_position();
	const Vector<uint8_t> data = handshake_buffer->get_data_array();
	int sent = 0;
	const Error err = connection->put_partial_data(data.ptr() + position, handshake_buffer->get_available_bytes(), sent);
	if (err != OK) {
		print_verbose(vformat("WebSocket error while putting partial data (StreamPeer error code %d).", err));
		close(-1);
		return false;
	}
	handshake_buffer->seek(position + sent);
	return true;
}

// Hands the connection over to wslay once both sides have agreed.
void WSLPeer::_open() {
	if (is_server) {
		wslay_event_context_server_init(&wsl_ctx, &_wsl_callbacks, this);
	} else {
		wslay_event_context_client_init(&wsl_ctx, &_wsl_callbacks, this);
	}
	wslay_event_config_set_no_buffering(wsl_ctx, 1);
	wslay_event_config_set_max_recv_msg_length(wsl_ctx, inbound_buffer_size);
	in_buffer.resize(Math::nearest_shift((uint32_t)inbound_buffer_size), max_queued_packets);
	packet_buffer.resize(inbound_buffer_size);
	ready_state = STATE_OPEN;
}

Error WSLPeer::accept_stream(const Ref<StreamPeer> &in_stream) {
	RETURN_VALUE_IF(in_stream.is_null(), ERR_INVALID_PARAMETER);
	RETURN_VALUE_IF(ready_state != STATE_CLOSED && ready_state != STATE_CLOSING, ERR_ALREADY_IN_USE);

	_clear();

	const Ref<StreamPeerTLS> tls = in_stream;
	tcp = tls.is_valid() ? Ref<StreamPeerTCP>(tls->get_stream()) : Ref<StreamPeerTCP>(in_stream);
	RETURN_VALUE_IF(tcp.is_null(), ERR_INVALID_PARAMETER);

	connection = in_stream;
	use_tls = tls.is_valid();
	is_server = true;
	tcp->set_no_delay(true);
	ready_state = STATE_CONNECTING;
	_start_reading_headers();
	return OK;
}

String WSLPeer::_pick_protocol(const String &in_offered) const {
	for (const String &part : in_offered.split(",")) {
		const String protocol = part.strip_edges();
		if (supported_protocols.has(protocol)) {
			return protocol;
		}
	}
	return String();
}

bool WSLPeer::_parse_client_request() {
	const Vector<String> lines = _handshake_lines();
	RETURN_VALUE_IF_MSG(lines.size() < 4, false, "Not enough response headers, got: " + itos(lines.size()) + ", expected >= 4.");

	const Vector<String> request = lines[0].split(" ", false);
	RETURN_VALUE_IF_MSG(request.size() < 3, false, "Invalid protocol or status code.");
	RETURN_VALUE_IF_MSG(request[0] != "GET" || request[2] != "HTTP/1.1", false, "Invalid method or HTTP version.");

	Headers headers;
	String bad_line;
	RETURN_VALUE_IF_MSG(!_parse_headers(lines, headers, bad_line), false, "Invalid header -> " + bad_line);
	requested_host = _header(headers, "host");
	requested_url = (use_tls ? "wss://" : "ws://") + requested_host + request[1];

	RETURN_VALUE_IF_MSG(_header(headers, "upgrade").to_lower() != "websocket", false, _bad_header("upgrade", "websocket"));
	RETURN_VALUE_IF_MSG(_header(headers, "sec-websocket-version") != "13", false, _bad_header("sec-websocket-version", "13"));
	RETURN_VALUE_IF_MSG(!headers.has("sec-websocket-key"), false, "Missing header 'sec-websocket-key'.");
	RETURN_VALUE_IF_MSG(!headers.has("connection"), false, "Missing header 'connection'.");
	session_key = headers["sec-websocket-key"];

	// The two sides must either agree on a protocol or both do without.
	if (!headers.has("sec-websocket-protocol")) {
		return supported_protocols.is_empty();
	}
	selected_protocol = _pick_protocol(headers["sec-websocket-protocol"]);
	return !selected_protocol.is_empty();
}

void WSLPeer::_queue_response() {
	String response = "HTTP/1.1 101 Switching Protocols\r\n";
	response += "Upgrade: websocket\r\n";
	response += "Connection: Upgrade\r\n";
	response += "Sec-WebSocket-Accept: " + _compute_key_response(session_key) + "\r\n";
	if (!selected_protocol.is_empty()) {
		response += "Sec-WebSocket-Protocol: " + selected_protocol + "\r\n";
	}
	_store_handshake(response);
}

void WSLPeer::_read_client_request() {
	const Error err = _read_headers();
	if (err == ERR_BUSY) {
		return;
	}
	if (err == ERR_OUT_OF_MEMORY) {
		close(-1);
		RETURN_AFTER_ERROR_MSG("WebSocket response headers are too big.");
	}
	if (err != OK || !_parse_client_request()) {
		close(-1);
		return;
	}
	_queue_response();
	pending_request = false;
}

void WSLPeer::_do_server_handshake() {
	if (use_tls) {
		const Ref<StreamPeerTLS> tls = connection;
		RETURN_IF_MSG(tls.is_null(), "Couldn't get StreamPeerTLS for WebSocket handshake.");
		tls->poll();
		if (!_check_tls_handshake(tls)) {
			return;
		}
	}

	if (pending_request) {
		_read_client_request();
	}
	if (pending_request || !_send_handshake()) {
		return;
	}
	if (handshake_buffer->get_available_bytes() == 0) {
		_open();
	}
}

// False while the connection is still being made, or once it has failed.
bool WSLPeer::_connect_tcp() {
	if (resolver.has_more_candidates() || tcp->get_status() == StreamPeerTCP::STATUS_CONNECTING) {
		resolver.try_next_candidate(tcp);
		if (resolver.has_more_candidates()) {
			return false;
		}
	}

	tcp->poll();
	if (tcp->get_status() == StreamPeerTCP::STATUS_CONNECTING) {
		return false;
	}
	if (tcp->get_status() != StreamPeerTCP::STATUS_CONNECTED) {
		close(-1);
		return false;
	}
	return true;
}

// Starts TLS on the first call. False while its handshake is going, or once it has failed.
bool WSLPeer::_connect_tls() {
	Ref<StreamPeerTLS> tls;
	if (connection == tcp) {
		tls = Ref<StreamPeerTLS>(StreamPeerTLS::create());
		RETURN_VALUE_IF(tls.is_null(), false);
		if (tls->connect_to_stream(tcp, requested_host, tls_options) != OK) {
			close(-1);
			return false;
		}
		connection = tls;
	} else {
		tls = connection;
		RETURN_VALUE_IF(tls.is_null(), false);
		tls->poll();
	}
	return _check_tls_handshake(tls);
}

bool WSLPeer::_accept_server_protocol(const HashMap<String, String> &in_headers) {
	const bool offered = in_headers.has("sec-websocket-protocol");
	const String protocol = _header(in_headers, "sec-websocket-protocol");
	if (supported_protocols.is_empty()) {
		RETURN_VALUE_IF_MSG(offered, false, "Received unrequested sub-protocol -> " + protocol);
		return true;
	}
	RETURN_VALUE_IF_MSG(!offered, false, "Requested sub-protocol(s) but received none.");
	selected_protocol = protocol;
	RETURN_VALUE_IF_MSG(!supported_protocols.has(protocol), false, "Received unrequested sub-protocol -> " + protocol);
	return true;
}

bool WSLPeer::_verify_server_response() {
	const Vector<String> lines = _handshake_lines();
	RETURN_VALUE_IF_MSG(lines.size() < 4, false, "Not enough response headers. Got: " + itos(lines.size()) + ", expected >= 4.");

	const Vector<String> status = lines[0].split(" ", false);
	RETURN_VALUE_IF_MSG(status.size() < 2, false, "Invalid protocol or status code. Got '" + lines[0] + "', expected 'HTTP/1.1 101'.");
	RETURN_VALUE_IF_MSG(status[0] != "HTTP/1.1", false, "Invalid protocol. Got: '" + status[0] + "', expected 'HTTP/1.1'.");
	RETURN_VALUE_IF_MSG(status[1] != "101", false, "Invalid status code. Got: '" + status[1] + "', expected '101'.");

	Headers headers;
	String bad_line;
	RETURN_VALUE_IF_MSG(!_parse_headers(lines, headers, bad_line), false, "Invalid header -> " + bad_line + ".");

	RETURN_VALUE_IF_MSG(!_has_token(_header(headers, "connection"), "upgrade"), false, _bad_header("connection", "upgrade"));
	RETURN_VALUE_IF_MSG(_header(headers, "upgrade").to_lower() != "websocket", false, _bad_header("upgrade", "websocket"));
	const String accept = _compute_key_response(session_key);
	RETURN_VALUE_IF_MSG(_header(headers, "sec-websocket-accept") != accept, false, _bad_header("sec-websocket-accept", accept));

	return _accept_server_protocol(headers);
}

void WSLPeer::_send_client_request() {
	if (!_send_handshake() || handshake_buffer->get_available_bytes() > 0) {
		return;
	}
	pending_request = false;
	_start_reading_headers();
}

void WSLPeer::_read_server_response() {
	const Error err = _read_headers();
	if (err == ERR_BUSY) {
		return;
	}
	if (err == ERR_OUT_OF_MEMORY) {
		close(-1);
		RETURN_AFTER_ERROR_MSG("Response headers too big.");
	}
	if (err != OK) {
		close(-1);
		return;
	}
	if (!_verify_server_response()) {
		close(-1);
		RETURN_AFTER_ERROR_MSG("Invalid response headers.");
	}
	_open();
}

void WSLPeer::_do_client_handshake() {
	RETURN_IF(tcp.is_null());

	if (!_connect_tcp() || (use_tls && !_connect_tls())) {
		return;
	}
	if (pending_request) {
		_send_client_request();
	} else {
		_read_server_response();
	}
}

Error WSLPeer::_parse_url(const String &in_url, Url &r_url) {
	String scheme;
	String fragment;
	const Error err = in_url.parse_url(scheme, r_url.host, r_url.port, r_url.path, fragment);
	RETURN_VALUE_IF_MSG(err != OK, err, "Invalid URL: " + in_url);
	if (scheme.is_empty()) {
		scheme = "ws://";
	}
	RETURN_VALUE_IF_MSG(scheme != "ws://" && scheme != "wss://", ERR_INVALID_PARAMETER, vformat("Invalid protocol: \"%s\" (must be either \"ws://\" or \"wss://\").", scheme));

	r_url.secure = scheme == "wss://";
	if (r_url.port == 0) {
		r_url.port = r_url.secure ? 443 : 80;
	}
	if (r_url.path.is_empty()) {
		r_url.path = "/";
	}
	return OK;
}

void WSLPeer::_queue_request(const Url &in_url) {
	session_key = _generate_key();
	// An IPv6 address needs brackets to keep its colons apart from the port.
	String host = in_url.host.contains_char(':') ? "[" + in_url.host + "]" : in_url.host;
	if (in_url.port != (in_url.secure ? 443 : 80)) {
		host += ":" + itos(in_url.port);
	}

	String request = "GET " + in_url.path + " HTTP/1.1\r\n";
	request += "Host: " + host + "\r\n";
	request += "Upgrade: websocket\r\n";
	request += "Connection: Upgrade\r\n";
	request += "Sec-WebSocket-Key: " + session_key + "\r\n";
	request += "Sec-WebSocket-Version: 13\r\n";
	if (!supported_protocols.is_empty()) {
		request += "Sec-WebSocket-Protocol: " + String(",").join(supported_protocols) + "\r\n";
	}
	_store_handshake(request);
}

Error WSLPeer::connect_to_url(const String &in_url, const Ref<TLSOptions> &in_options) {
	RETURN_VALUE_IF(in_url.is_empty(), ERR_INVALID_PARAMETER);
	RETURN_VALUE_IF(in_options.is_valid() && in_options->is_server(), ERR_INVALID_PARAMETER);
	RETURN_VALUE_IF(ready_state != STATE_CLOSED && ready_state != STATE_CLOSING, ERR_ALREADY_IN_USE);

	_clear();

	Url url;
	const Error err = _parse_url(in_url, url);
	if (err != OK) {
		return err;
	}
	RETURN_VALUE_IF_MSG(url.secure && !StreamPeerTLS::is_available(), ERR_UNAVAILABLE, "WSS is not available in this build.");

	use_tls = url.secure;
	requested_url = in_url;
	requested_host = url.host;
	tls_options = in_options.is_valid() ? in_options : TLSOptions::client();

	tcp.instantiate();
	resolver.start(url.host, url.port);
	resolver.try_next_candidate(tcp);
	const StreamPeerTCP::Status status = tcp->get_status();
	if (status != StreamPeerTCP::STATUS_CONNECTING && status != StreamPeerTCP::STATUS_CONNECTED && !resolver.has_more_candidates()) {
		_clear();
		return FAILED;
	}

	connection = tcp;
	ready_state = STATE_CONNECTING;
	_queue_request(url);
	return OK;
}

ssize_t WSLPeer::_wsl_recv_callback(wslay_event_context_ptr ctx, uint8_t *data, size_t len, int flags, void *user_data) {
	WSLPeer *peer = (WSLPeer *)user_data;
	if (peer->connection.is_null()) {
		return _no_transfer(ctx, WSLAY_ERR_CALLBACK_FAILURE);
	}
	// Never read more than the packet buffer can hold. A message takes at least 2 bytes.
	size_t room = MIN(peer->in_buffer.payload_space_left(), peer->in_buffer.packets_space_left() * 2);
	// A message that just fills the buffer still needs its last, empty frame. Taken a byte at a
	// time, so nothing that follows it is read with nowhere to go.
	const bool filled = peer->pending_message.payload_size == (size_t)peer->inbound_buffer_size;
	if (room == 0 && filled && peer->in_buffer.packets_space_left() > 0) {
		room = 1;
	}
	const size_t wanted = MIN(len, room);
	if (wanted == 0) {
		return _no_transfer(ctx, WSLAY_ERR_WOULDBLOCK);
	}
	int read = 0;
	const Error err = peer->connection->get_partial_data(data, wanted, read);
	if (err != OK) {
		print_verbose("Websocket get data error: " + itos(err) + ", read (should be 0!): " + itos(read));
		return _no_transfer(ctx, WSLAY_ERR_CALLBACK_FAILURE);
	}
	return read == 0 ? _no_transfer(ctx, WSLAY_ERR_WOULDBLOCK) : read;
}

void WSLPeer::_wsl_recv_start_callback(wslay_event_context_ptr ctx, const struct wslay_event_on_frame_recv_start_arg *arg, void *user_data) {
	WSLPeer *peer = (WSLPeer *)user_data;
	PendingMessage &pm = peer->pending_message;
	pm.in_data_frame = !wslay_is_ctrl_frame(arg->opcode);
	if (!pm.in_data_frame) {
		return;
	}
	if (arg->opcode != WSLAY_CONTINUATION_FRAME) {
		pm.opcode = arg->opcode;
	}
	// Without buffering wslay only limits each frame, so the whole message is limited here.
	if (pm.payload_size + arg->payload_length > (uint64_t)peer->inbound_buffer_size) {
		pm.clear();
		wslay_event_queue_close(ctx, WSLAY_CODE_MESSAGE_TOO_BIG, nullptr, 0);
		wslay_event_shutdown_read(ctx);
	}
}

void WSLPeer::_wsl_frame_recv_chunk_callback(wslay_event_context_ptr ctx, const struct wslay_event_on_frame_recv_chunk_arg *arg, void *user_data) {
	WSLPeer *peer = (WSLPeer *)user_data;
	PendingMessage &pm = peer->pending_message;
	if (pm.in_data_frame) {
		peer->in_buffer.write_packet(arg->data, arg->data_length, nullptr);
		pm.payload_size += arg->data_length;
	}
}

ssize_t WSLPeer::_wsl_send_callback(wslay_event_context_ptr ctx, const uint8_t *data, size_t len, int flags, void *user_data) {
	WSLPeer *peer = (WSLPeer *)user_data;
	if (peer->connection.is_null()) {
		return _no_transfer(ctx, WSLAY_ERR_CALLBACK_FAILURE);
	}
	int sent = 0;
	if (peer->connection->put_partial_data(data, len, sent) != OK) {
		return _no_transfer(ctx, WSLAY_ERR_CALLBACK_FAILURE);
	}
	return sent == 0 ? _no_transfer(ctx, WSLAY_ERR_WOULDBLOCK) : sent;
}

int WSLPeer::_wsl_genmask_callback(wslay_event_context_ptr ctx, uint8_t *buf, size_t len, void *user_data) {
	const Error err = CryptoCore::generate_random(buf, len);
	RETURN_VALUE_IF(err != OK, WSLAY_ERR_CALLBACK_FAILURE);
	return 0;
}

void WSLPeer::_receive_close(const struct wslay_event_on_msg_recv_arg *in_arg) {
	close_code = in_arg->status_code;
	close_reason.clear();
	if (in_arg->msg_length > 2) { // The first two bytes are the close code.
		close_reason.append_utf8((const char *)in_arg->msg + 2, in_arg->msg_length - 2);
	}
	if (ready_state == STATE_OPEN) {
		ready_state = STATE_CLOSING;
	}
}

// Turns the payload gathered in the buffer into a packet.
void WSLPeer::_finish_message(uint8_t in_opcode) {
	if (pending_message.opcode == 0) {
		return; // It was dropped for being too big.
	}
	RETURN_IF(pending_message.opcode != in_opcode);
	const uint8_t is_string = in_opcode == WSLAY_TEXT_FRAME ? 1 : 0;
	in_buffer.write_packet(nullptr, pending_message.payload_size, &is_string);
	pending_message.clear();
}

void WSLPeer::_wsl_msg_recv_callback(wslay_event_context_ptr ctx, const struct wslay_event_on_msg_recv_arg *arg, void *user_data) {
	WSLPeer *peer = (WSLPeer *)user_data;
	switch (arg->opcode) {
		case WSLAY_CONNECTION_CLOSE:
			peer->_receive_close(arg);
			break;
		case WSLAY_PONG:
			peer->heartbeat_waiting = false;
			break;
		case WSLAY_TEXT_FRAME:
		case WSLAY_BINARY_FRAME:
			peer->_finish_message(arg->opcode);
			break;
	}
}

wslay_event_callbacks WSLPeer::_wsl_callbacks = {
	_wsl_recv_callback,
	_wsl_send_callback,
	_wsl_genmask_callback,
	_wsl_recv_start_callback,
	_wsl_frame_recv_chunk_callback,
	nullptr,
	_wsl_msg_recv_callback
};

String WSLPeer::_generate_key() {
	uint8_t key[16]; // The length the RFC asks for.
	_wsl_genmask_callback(nullptr, key, sizeof(key), nullptr);
	return CryptoCore::b64_encode_str(key, sizeof(key));
}

String WSLPeer::_compute_key_response(const String &in_key) {
	// RFC 6455 has the server append this GUID to the key.
	const Vector<uint8_t> sha = (in_key + "258EAFA5-E914-47DA-95CA-C5AB0DC85B11").sha1_buffer();
	return CryptoCore::b64_encode_str(sha.ptr(), sha.size());
}

// Sends a ping when one is due. False if the last one went unanswered or this one cannot be sent.
bool WSLPeer::_keep_alive() {
	const uint64_t ticks = OS::get_singleton()->get_ticks_msec();
	if (heartbeat_interval_msec == 0 || ready_state != STATE_OPEN || ticks - last_heartbeat <= heartbeat_interval_msec) {
		return true;
	}
	if (heartbeat_waiting) {
		return false;
	}
	heartbeat_waiting = true;
	const struct wslay_event_msg ping = { WSLAY_PING, nullptr, 0 };
	const int err = wslay_event_queue_msg(wsl_ctx, &ping);
	if (err != 0) {
		print_verbose("Websocket (wslay) failed to send ping: " + itos(err));
		return false;
	}
	last_heartbeat = ticks;
	return true;
}

// Drops the connection once no answer to our close frame can still be coming.
void WSLPeer::_finish_closing() {
	if (!wslay_event_get_close_received(wsl_ctx)) {
		if (wslay_event_get_read_enabled(wsl_ctx)) {
			return;
		}
		// A bad frame stopped wslay reading, so the other side's answer will never be seen.
		close_code = wslay_event_get_status_code_sent(wsl_ctx);
		close_reason = _error_reason(close_code);
	}
	close(-1);
}

void WSLPeer::_exchange_frames() {
	RETURN_IF_NULL(wsl_ctx);
	if (!_keep_alive()) {
		close(-1);
		return;
	}
	int err = 0;
	if ((err = wslay_event_recv(wsl_ctx)) != 0 || (err = wslay_event_send(wsl_ctx)) != 0) {
		print_verbose("Websocket (wslay) poll error: " + itos(err));
		close(-1);
		return;
	}
	if (wslay_event_get_close_sent(wsl_ctx)) {
		_finish_closing();
	}
}

void WSLPeer::poll() {
	if (ready_state == STATE_CONNECTING) {
		if (is_server) {
			_do_server_handshake();
		} else {
			_do_client_handshake();
		}
	}

	if (ready_state == STATE_OPEN || ready_state == STATE_CLOSING) {
		_exchange_frames();
	}
}

Error WSLPeer::_send(const uint8_t *in_buffer_arg, int in_buffer_size, wslay_opcode in_opcode) {
	RETURN_VALUE_IF(ready_state != STATE_OPEN, FAILED);
	RETURN_VALUE_IF(wslay_event_get_queued_msg_count(wsl_ctx) >= (uint32_t)max_queued_packets, ERR_OUT_OF_MEMORY);
	RETURN_VALUE_IF(outbound_buffer_size > 0 && (wslay_event_get_queued_msg_length(wsl_ctx) + in_buffer_size > (uint32_t)outbound_buffer_size), ERR_OUT_OF_MEMORY);

	const struct wslay_event_msg msg = { (uint8_t)in_opcode, in_buffer_arg, (size_t)in_buffer_size };
	if (wslay_event_queue_msg(wsl_ctx, &msg) != 0 || wslay_event_send(wsl_ctx) != 0) {
		close(-1);
		return FAILED;
	}
	return OK;
}

Error WSLPeer::send(const uint8_t *in_buffer_arg, int in_buffer_size, WriteMode in_mode) {
	wslay_opcode opcode = in_mode == WRITE_MODE_TEXT ? WSLAY_TEXT_FRAME : WSLAY_BINARY_FRAME;
	return _send(in_buffer_arg, in_buffer_size, opcode);
}

Error WSLPeer::put_packet(const uint8_t *in_buffer_arg, int in_buffer_size) {
	return _send(in_buffer_arg, in_buffer_size, WSLAY_BINARY_FRAME);
}

Error WSLPeer::get_packet(const uint8_t **out_buffer_arg, int &out_buffer_size) {
	out_buffer_size = 0;

	RETURN_VALUE_IF(ready_state != STATE_OPEN, FAILED);

	if (in_buffer.packets_left() == 0) {
		return ERR_UNAVAILABLE;
	}

	int read = 0;
	uint8_t *rw = packet_buffer.ptrw();
	in_buffer.read_packet(rw, packet_buffer.size(), &was_string, read);

	*out_buffer_arg = rw;
	out_buffer_size = read;

	return OK;
}

int WSLPeer::get_available_packet_count() const {
	if (ready_state != STATE_OPEN) {
		return 0;
	}

	return in_buffer.packets_left();
}

int WSLPeer::get_current_outbound_buffered_amount() const {
	if (ready_state != STATE_OPEN) {
		return 0;
	}

	return wslay_event_get_queued_msg_length(wsl_ctx);
}

// A reason too long for a close frame is cut between characters, or nothing would be sent.
void WSLPeer::_send_close(int in_code, const String &in_reason) {
	String reason = in_reason.left(MAX_CLOSE_REASON);
	CharString bytes = reason.utf8();
	while (bytes.length() > MAX_CLOSE_REASON) {
		reason = reason.left(-1);
		bytes = reason.utf8();
	}
	wslay_event_queue_close(wsl_ctx, in_code, (const uint8_t *)bytes.ptr(), bytes.length());
	wslay_event_send(wsl_ctx);
}

// Frees everything tied to the connection. What was learned about it stays readable.
void WSLPeer::_disconnect() {
	if (wsl_ctx) {
		wslay_event_context_free(wsl_ctx);
		wsl_ctx = nullptr;
	}
	resolver.stop();
	connection.unref();
	if (tcp.is_valid()) {
		tcp->disconnect_from_host();
		tcp.unref();
	}
	heartbeat_waiting = false;
	pending_message.clear();
	in_buffer.clear();
	packet_buffer.clear();
}

void WSLPeer::close(int in_code_arg, const String &in_reason) {
	if (in_code_arg < 0) {
		// Force immediate close.
		ready_state = STATE_CLOSED;
	}

	if (ready_state == STATE_OPEN && !wslay_event_get_close_sent(wsl_ctx)) {
		_send_close(in_code_arg, in_reason);
		ready_state = STATE_CLOSING;
	} else if (ready_state == STATE_CONNECTING || ready_state == STATE_CLOSED) {
		ready_state = STATE_CLOSED;
		_disconnect();
	}
}

IPAddress WSLPeer::get_connected_host() const {
	RETURN_VALUE_IF(tcp.is_null(), IPAddress());
	return tcp->get_connected_host();
}

uint16_t WSLPeer::get_connected_port() const {
	RETURN_VALUE_IF(tcp.is_null(), 0);
	return tcp->get_connected_port();
}

String WSLPeer::get_selected_protocol() const {
	return selected_protocol;
}

String WSLPeer::get_requested_url() const {
	return requested_url;
}

void WSLPeer::set_no_delay(bool in_enabled) {
	RETURN_IF(tcp.is_null());
	tcp->set_no_delay(in_enabled);
}

// Forgets the last connection, ready for a new one.
void WSLPeer::_clear() {
	ready_state = STATE_CLOSED;
	is_server = false;
	_disconnect();

	requested_url.clear();
	requested_host.clear();
	pending_request = true;
	handshake_buffer->clear();
	selected_protocol.clear();
	session_key.clear();

	was_string = 0;
	close_code = -1;
	close_reason.clear();
}

WSLPeer::WSLPeer() {
	handshake_buffer.instantiate();
}

WSLPeer::~WSLPeer() {
	close(-1);
}

#endif // WEB_ENABLED
