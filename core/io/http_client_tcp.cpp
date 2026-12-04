/**************************************************************************/
/*  http_client_tcp.cpp                                                   */

#ifndef WEB_ENABLED

#include "http_client_tcp.h"

#include "core/io/stream_peer_tcp.h"
#include "core/io/stream_peer_tls.h"
#include "core/object/class_registry.h"
#include "core/os/os.h"
#include "core/version.h"

static constexpr int MAX_CHUNK_LENGTH_LINE = 32;
static constexpr int MAX_CHUNK_SIZE = 1 << 24;

HTTPClient *HTTPClientTCP::_create_func(bool in_notify_postinitialize) {
	return static_cast<HTTPClient *>(ClassRegistry::creator<HTTPClientTCP>(in_notify_postinitialize));
}

void HTTPClientTCP::_apply_url_scheme() {
	const String host_lower = conn_host.to_lower();
	if (host_lower.begins_with("http://")) {
		conn_host = conn_host.substr(7);
		tls_options.unref();
	} else if (host_lower.begins_with("https://")) {
		if (tls_options.is_null()) {
			tls_options = TLSOptions::client();
		}
		conn_host = conn_host.substr(8);
	}
}

// A configured proxy is connected to in place of the host itself.
void HTTPClientTCP::_choose_server() {
	server_host = conn_host;
	server_port = conn_port;
	if (tls_options.is_valid() && https_proxy_port != -1) {
		proxy_client.instantiate(); // Negotiates the tunnel once connected.
		server_host = https_proxy_host;
		server_port = https_proxy_port;
	} else if (tls_options.is_null() && http_proxy_port != -1) {
		server_host = http_proxy_host;
		server_port = http_proxy_port;
	}
}

Error HTTPClientTCP::_start_connecting() {
	if (server_host.is_valid_ip_address()) {
		const Error err = tcp_connection->connect_to_host(IPAddress(server_host), server_port);
		status = err ? STATUS_CANT_CONNECT : STATUS_CONNECTING;
		return err;
	}
	resolving = IP::get_singleton()->resolve_hostname_queue_item(server_host);
	if (resolving == IP::RESOLVER_INVALID_ID) {
		status = STATUS_CANT_RESOLVE;
		return ERR_CANT_RESOLVE;
	}
	status = STATUS_RESOLVING;
	return OK;
}

Error HTTPClientTCP::connect_to_host(const String &in_host, int in_port_arg, Ref<TLSOptions> in_options) {
	close();

	conn_port = in_port_arg;
	conn_host = in_host;
	tls_options = in_options;
	_apply_url_scheme();

	RETURN_VALUE_IF(tls_options.is_valid() && tls_options->is_server(), ERR_INVALID_PARAMETER);
	RETURN_VALUE_IF_MSG(tls_options.is_valid() && !StreamPeerTLS::is_available(), ERR_UNAVAILABLE, "HTTPS is not available in this build.");
	RETURN_VALUE_IF(conn_host.length() < HOST_MIN_LEN, ERR_INVALID_PARAMETER);

	if (conn_port < 0) {
		conn_port = tls_options.is_valid() ? PORT_HTTPS : PORT_HTTP;
	}

	connection = tcp_connection;
	_choose_server();
	return _start_connecting();
}

void HTTPClientTCP::set_connection(const Ref<StreamPeer> &in_connection) {
	RETURN_IF_MSG(in_connection.is_null(), "Connection is not a reference to a valid StreamPeer object.");

	if (tls_options.is_valid()) {
		RETURN_IF_NULL_MSG(Object::cast_to<StreamPeerTLS>(in_connection.ptr()),
				"Connection is not a reference to a valid StreamPeerTLS object.");
	}

	if (connection == in_connection) {
		return;
	}

	close();
	connection = in_connection;
	status = STATUS_CONNECTED;
}

Ref<StreamPeer> HTTPClientTCP::get_connection() const {
	return connection;
}

static bool _check_request_url(HTTPClientTCP::Method in_method, const String &in_url) {
	switch (in_method) {
		case HTTPClientTCP::METHOD_CONNECT: {
			// Authority in host:port format, as in RFC7231.
			int pos = in_url.find_char(':');
			return 0 < pos && pos < in_url.length() - 1;
		}
		case HTTPClientTCP::METHOD_OPTIONS: {
			if (in_url == "*") {
				return true;
			}
			[[fallthrough]];
		}
		default:
			// Absolute path or absolute URL.
			return in_url.begins_with("/") || in_url.begins_with("http://") || in_url.begins_with("https://");
	}
}

static bool _has_header(const Vector<String> &in_headers, const char *in_name) {
	for (const String &header : in_headers) {
		if (header.findn(in_name) == 0) {
			return true;
		}
	}
	return false;
}

String HTTPClientTCP::_compose_head(Method in_method, const String &in_url, const Vector<String> &in_headers, int in_body_size) const {
	const bool by_proxy = tls_options.is_null() && http_proxy_port != -1;
	const String uri = by_proxy ? vformat("http://%s:%d%s", conn_host, conn_port, in_url) : in_url;

	String head = String(_methods[in_method]) + " " + uri + " HTTP/1.1\r\n";
	for (const String &header : in_headers) {
		head += header + "\r\n";
	}
	if (!_has_header(in_headers, "Host:")) {
		const int standard_port = tls_options.is_valid() ? PORT_HTTPS : PORT_HTTP;
		head += "Host: " + conn_host + (conn_port == standard_port ? String() : ":" + itos(conn_port)) + "\r\n";
	}
	if (in_body_size > 0 && !_has_header(in_headers, "Content-Length:")) {
		head += "Content-Length: " + itos(in_body_size) + "\r\n";
	}
	if (!_has_header(in_headers, "User-Agent:")) {
		head += "User-Agent: OrblitEngine/" + String(ORBLIT_VERSION_FULL_BUILD) + " (" + OS::get_singleton()->get_name() + ")\r\n";
	}
	if (!_has_header(in_headers, "Accept:")) {
		head += "Accept: */*\r\n";
	}
	return head + "\r\n";
}

Error HTTPClientTCP::request(Method in_method, const String &in_url, const Vector<String> &in_headers, const uint8_t *in_body, int in_body_size) {
	RETURN_VALUE_IF_BAD_INDEX(in_method, METHOD_MAX, ERR_INVALID_PARAMETER);
	RETURN_VALUE_IF(!_check_request_url(in_method, in_url), ERR_INVALID_PARAMETER);
	RETURN_VALUE_IF(status != STATUS_CONNECTED, ERR_INVALID_PARAMETER);
	RETURN_VALUE_IF(connection.is_null(), ERR_INVALID_DATA);

	RETURN_IF_ERROR(verify_headers(in_headers));

	const CharString head = _compose_head(in_method, in_url, in_headers, in_body_size).utf8();
	request_buffer->clear();
	request_buffer->put_data((const uint8_t *)head.get_data(), head.length());
	if (in_body_size > 0) {
		request_buffer->put_data(in_body, in_body_size);
	}
	request_buffer->seek(0);

	status = STATUS_REQUESTING;
	head_request = in_method == METHOD_HEAD;

	return OK;
}

bool HTTPClientTCP::has_response() const {
	return !response_headers.is_empty();
}

bool HTTPClientTCP::is_response_chunked() const {
	return body.chunked;
}

int HTTPClientTCP::get_response_code() const {
	return response_num;
}

Error HTTPClientTCP::get_response_headers(List<String> *out_response) {
	if (response_headers.is_empty()) {
		return ERR_INVALID_PARAMETER;
	}

	for (const String &header : response_headers) {
		out_response->push_back(header);
	}

	response_headers.clear();

	return OK;
}

void HTTPClientTCP::close() {
	if (tcp_connection->get_status() != StreamPeerTCP::STATUS_NONE) {
		tcp_connection->disconnect_from_host();
	}

	connection.unref();
	proxy_client.unref();
	status = STATUS_DISCONNECTED;
	head_request = false;
	if (resolving != IP::RESOLVER_INVALID_ID) {
		IP::get_singleton()->erase_resolve_item(resolving);
		resolving = IP::RESOLVER_INVALID_ID;
	}

	ip_candidates.clear();
	response_headers.clear();
	response_str.clear();
	request_buffer->clear();
	body = Body();
	response_num = 0;
	handshaking = false;
}

// Tries the resolved addresses in turn until one accepts a connection attempt.
Error HTTPClientTCP::_connect_to_next_candidate(Error in_if_none_left) {
	Error err = in_if_none_left;
	while (err != OK && !ip_candidates.is_empty()) {
		tcp_connection->disconnect_from_host();
		err = tcp_connection->connect_to_host(ip_candidates.pop_front().to<IPAddress>(), server_port);
	}
	return err;
}

Error HTTPClientTCP::_poll_resolving() {
	RETURN_VALUE_IF(resolving == IP::RESOLVER_INVALID_ID, ERR_BUG);

	const IP::ResolverStatus resolver_status = IP::get_singleton()->get_resolve_item_status(resolving);
	if (resolver_status == IP::RESOLVER_STATUS_WAITING) {
		return OK;
	}
	const bool resolved = resolver_status == IP::RESOLVER_STATUS_DONE;
	if (resolved) {
		ip_candidates = IP::get_singleton()->get_resolve_item_addresses(resolving);
	}
	IP::get_singleton()->erase_resolve_item(resolving);
	resolving = IP::RESOLVER_INVALID_ID;
	if (!resolved) {
		close();
		status = STATUS_CANT_RESOLVE;
		return ERR_CANT_RESOLVE;
	}

	// A resolved name has at least one address.
	const Error err = _connect_to_next_candidate(ERR_BUG);
	status = err ? STATUS_CANT_CONNECT : STATUS_CONNECTING;
	return err;
}

Error HTTPClientTCP::_poll_connecting() {
	switch (tcp_connection->get_status()) {
		case StreamPeerTCP::STATUS_CONNECTING:
			return OK;
		case StreamPeerTCP::STATUS_CONNECTED:
			break;
		default: {
			const Error err = _connect_to_next_candidate(ERR_CANT_CONNECT);
			if (err != OK) {
				close();
				status = STATUS_CANT_CONNECT;
			}
			return err;
		}
	}
	if (tls_options.is_null()) {
		ip_candidates.clear();
		status = STATUS_CONNECTED;
		return OK;
	}
	return proxy_client.is_valid() ? _poll_proxy_tunnel() : _poll_tls_handshake();
}

// Asks the proxy to open a tunnel to the host, before TLS starts inside it.
Error HTTPClientTCP::_poll_proxy_tunnel() {
	Error err = proxy_client->poll();
	if (err == ERR_UNCONFIGURED) {
		const String target = vformat("%s:%d", conn_host, conn_port);
		proxy_client->set_connection(tcp_connection);
		// The proxy client has no host of its own to name.
		err = proxy_client->request(METHOD_CONNECT, target, { "Host: " + target }, nullptr, 0);
	}
	if (err != OK) {
		status = STATUS_CANT_CONNECT;
		return err;
	}

	switch (proxy_client->get_status()) {
		case STATUS_REQUESTING:
			return OK;
		case STATUS_BODY:
			proxy_client->read_response_body_chunk();
			return OK;
		case STATUS_CONNECTED:
			if (proxy_client->get_response_code() != RESPONSE_OK) {
				status = STATUS_CANT_CONNECT;
				return ERR_CANT_CONNECT;
			}
			proxy_client.unref();
			return OK;
		case STATUS_DISCONNECTED:
		case STATUS_RESOLVING:
		case STATUS_CONNECTING:
			status = STATUS_CANT_CONNECT;
			RETURN_VALUE_AFTER_ERROR(ERR_BUG);
		default:
			status = STATUS_CANT_CONNECT;
			return ERR_CANT_CONNECT;
	}
}

Error HTTPClientTCP::_fail_handshake() {
	close();
	status = STATUS_TLS_HANDSHAKE_ERROR;
	return ERR_CANT_CONNECT;
}

Error HTTPClientTCP::_poll_tls_handshake() {
	Ref<StreamPeerTLS> tls;
	if (!handshaking) {
		tls = Ref<StreamPeerTLS>(StreamPeerTLS::create());
		if (tls->connect_to_stream(tcp_connection, conn_host, tls_options) != OK) {
			return _fail_handshake();
		}
		connection = tls;
		handshaking = true;
	} else {
		tls = static_cast<Ref<StreamPeerTLS>>(connection);
		if (tls.is_null()) {
			return _fail_handshake();
		}
		tls->poll();
	}

	if (tls->get_status() == StreamPeerTLS::STATUS_CONNECTED) {
		handshaking = false;
		ip_candidates.clear();
		status = STATUS_CONNECTED;
	} else if (tls->get_status() != StreamPeerTLS::STATUS_HANDSHAKING) {
		return _fail_handshake();
	}
	return OK;
}

// Finds out whether the server is still there. The stream in use is checked
// because set_connection() may have supplied one other than our own.
Error HTTPClientTCP::_poll_connected() {
	bool alive = true;
	if (tls_options.is_valid()) {
		Ref<StreamPeerTLS> tls = connection;
		tls->poll();
		alive = tls->get_status() == StreamPeerTLS::STATUS_CONNECTED;
	} else if (Ref<StreamPeerTCP> tcp = connection; tcp.is_valid()) {
		tcp->poll();
		alive = tcp->get_status() == StreamPeerTCP::STATUS_CONNECTED;
	}
	if (!alive) {
		status = STATUS_CONNECTION_ERROR;
		return ERR_CONNECTION_ERROR;
	}
	return OK;
}

Error HTTPClientTCP::_fail_connection() {
	close();
	status = STATUS_CONNECTION_ERROR;
	return ERR_CONNECTION_ERROR;
}

// Writes what the stream will take of the request that is still waiting.
Error HTTPClientTCP::_send_request() {
	const int available = request_buffer->get_available_bytes();
	const int position = request_buffer->get_position();
	const Vector<uint8_t> data = request_buffer->get_data_array();
	int written = available;
	const Error err = blocking
			? connection->put_data(data.ptr() + position, available)
			: connection->put_partial_data(data.ptr() + position, available, written);
	if (err != OK) {
		return err;
	}
	request_buffer->seek(position + written);
	if (written == available) {
		request_buffer->clear();
	}
	return OK;
}

// Bare line feeds are accepted too, for servers that send them.
static bool _is_head_complete(const Vector<uint8_t> &in_head) {
	const int size = in_head.size();
	if (size >= 2 && in_head[size - 2] == '\n' && in_head[size - 1] == '\n') {
		return true;
	}
	return size >= 4 && in_head[size - 4] == '\r' && in_head[size - 3] == '\n' && in_head[size - 2] == '\r' && in_head[size - 1] == '\n';
}

void HTTPClientTCP::_parse_response_head() {
	response_str.push_back(0);
	const Vector<String> lines = String::utf8((const char *)response_str.ptr(), response_str.size()).split("\n");
	response_str.clear();
	response_headers.clear();
	response_num = RESPONSE_OK;
	body = Body();
	// HTTP 1.1 keeps the connection open unless the server says otherwise.
	bool keep_alive = true;

	for (int i = 0; i < lines.size(); i++) {
		const String line = lines[i].strip_edges();
		if (line.is_empty()) {
			continue;
		}
		const String lower = line.to_lower();
		const String value = lower.substr(lower.find_char(':') + 1).strip_edges();
		if (lower.begins_with("content-length:")) {
			body.size = value.to_int();
			body.left = body.size;
		} else if (lower.begins_with("transfer-encoding:")) {
			body.chunked = body.chunked || value == "chunked";
		} else if (lower.begins_with("connection: close")) {
			keep_alive = false;
		}

		if (i == 0 && lines[i].begins_with("HTTP")) {
			response_num = lines[i].get_slicec(' ', 1).to_int();
		} else {
			response_headers.push_back(line);
		}
	}

	// These carry no body, whatever their headers announce.
	const bool empty_status = response_num == RESPONSE_NO_CONTENT || response_num == RESPONSE_NOT_MODIFIED;
	if (head_request || (empty_status && (body.chunked || body.size > 0))) {
		body = Body();
		body.size = 0;
	}

	body.until_eof = body.size == -1 && !body.chunked && !keep_alive;
	status = body.size != -1 || body.chunked || body.until_eof ? STATUS_BODY : STATUS_CONNECTED;
}

Error HTTPClientTCP::_poll_requesting() {
	if (request_buffer->get_available_bytes() > 0) {
		if (_send_request() != OK) {
			return _fail_connection();
		}
		if (request_buffer->get_available_bytes() > 0) {
			return OK;
		}
	}
	while (true) {
		uint8_t byte;
		int received = 0;
		if (_get_http_data(&byte, 1, received) != OK) {
			return _fail_connection();
		}
		if (received == 0) {
			return OK; // The rest of the head has not arrived.
		}
		response_str.push_back(byte);
		if (_is_head_complete(response_str)) {
			_parse_response_head();
			return OK;
		}
	}
}

Error HTTPClientTCP::poll() {
	if (tcp_connection.is_valid()) {
		tcp_connection->poll();
	}
	switch (status) {
		case STATUS_RESOLVING:
			return _poll_resolving();
		case STATUS_CONNECTING:
			return _poll_connecting();
		case STATUS_BODY:
		case STATUS_CONNECTED:
			return _poll_connected();
		case STATUS_REQUESTING:
			return _poll_requesting();
		case STATUS_DISCONNECTED:
			return ERR_UNCONFIGURED;
		case STATUS_CONNECTION_ERROR:
		case STATUS_TLS_HANDSHAKE_ERROR:
			return ERR_CONNECTION_ERROR;
		case STATUS_CANT_CONNECT:
			return ERR_CANT_CONNECT;
		case STATUS_CANT_RESOLVE:
			return ERR_CANT_RESOLVE;
	}
	return OK;
}

int64_t HTTPClientTCP::get_response_body_length() const {
	return body.size;
}

static bool _ends_with_crlf(const Vector<uint8_t> &in_bytes) {
	const int size = in_bytes.size();
	return size >= 2 && in_bytes[size - 2] == '\r' && in_bytes[size - 1] == '\n';
}

// Reads the hex length from a chunk's first line, ignoring any extension.
// Returns -1 if the line is not usable.
static int _parse_chunk_length(const Vector<uint8_t> &in_line) {
	int length = 0;
	for (int i = 0; i < in_line.size() - 2; i++) {
		const char c = in_line[i];
		if (c == ';' && i > 0) {
			break;
		}
		if (!is_hex_digit(c)) {
			PRINT_ERROR("HTTP Chunk len not in hex!!");
			return -1;
		}
		length = (length << 4) | (is_digit(c) ? c - '0' : (c | 0x20) - 'a' + 10);
		if (length > MAX_CHUNK_SIZE) {
			PRINT_ERROR("HTTP Chunk too big!! >16mb");
			return -1;
		}
	}
	return length;
}

// Returns whether to keep reading.
bool HTTPClientTCP::_take_length_byte() {
	if (body.chunk.size() > MAX_CHUNK_LENGTH_LINE) {
		PRINT_ERROR("HTTP Invalid chunk hex len");
		status = STATUS_CONNECTION_ERROR;
		return false;
	}
	if (body.chunk.size() <= 2 || !_ends_with_crlf(body.chunk)) {
		return true;
	}
	const int length = _parse_chunk_length(body.chunk);
	if (length < 0) {
		status = STATUS_CONNECTION_ERROR;
		return false;
	}
	if (length == 0) {
		body.in_trailer = true;
		body.chunk.clear();
		return false;
	}
	body.chunk_left = length + 2; // The data is followed by CRLF.
	body.chunk.resize(body.chunk_left);
	return true;
}

// Trailer lines are read to keep the connection usable, then dropped. A blank
// one ends the response. Returns whether to keep reading.
bool HTTPClientTCP::_take_trailer_byte() {
	if (!_ends_with_crlf(body.chunk)) {
		return true;
	}
	const bool blank = body.chunk.size() == 2;
	body.chunk.clear();
	if (blank) {
		body.in_trailer = false;
		status = STATUS_CONNECTED;
	}
	return !blank;
}

Error HTTPClientTCP::_read_chunk_data(PackedByteArray &out_data) {
	int received = 0;
	const Error err = _get_http_data(&body.chunk.write[body.chunk.size() - body.chunk_left], body.chunk_left, received);
	body.chunk_left -= received;
	if (body.chunk_left > 0) {
		return err;
	}
	if (!_ends_with_crlf(body.chunk)) {
		PRINT_ERROR("HTTP Invalid chunk terminator (not \\r\\n)");
		status = STATUS_CONNECTION_ERROR;
		return err;
	}
	out_data.resize(body.chunk.size() - 2);
	memcpy(out_data.ptrw(), body.chunk.ptr(), out_data.size());
	body.chunk.clear();
	return err;
}

// Stops after one chunk of data, or when the stream has nothing more for now.
Error HTTPClientTCP::_read_chunked(PackedByteArray &out_data) {
	Error err = OK;
	bool more = true;
	while (more) {
		if (!body.in_trailer && body.chunk_left > 0) {
			return _read_chunk_data(out_data);
		}
		uint8_t byte;
		int received = 0;
		err = _get_http_data(&byte, 1, received);
		if (received == 0) {
			break;
		}
		body.chunk.push_back(byte);
		more = body.in_trailer ? _take_trailer_byte() : _take_length_byte();
	}
	return err;
}

Error HTTPClientTCP::_read_plain(PackedByteArray &out_data) {
	int to_read = body.until_eof ? read_chunk_size : MIN(body.left, read_chunk_size);
	out_data.resize(to_read);
	uint8_t *write = out_data.ptrw();
	int offset = 0;
	Error err = OK;
	while (to_read > 0 && err == OK) {
		int received = 0;
		err = _get_http_data(write + offset, to_read, received);
		if (received <= 0) {
			break;
		}
		offset += received;
		to_read -= received;
		if (!body.until_eof) {
			body.left -= received;
		}
	}
	out_data.resize(offset);
	return err;
}

PackedByteArray HTTPClientTCP::read_response_body_chunk() {
	RETURN_VALUE_IF(status != STATUS_BODY, PackedByteArray());

	PackedByteArray data;
	const Error err = body.chunked ? _read_chunked(data) : _read_plain(data);
	if (err != OK) {
		close();
		status = err == ERR_FILE_EOF ? STATUS_DISCONNECTED : STATUS_CONNECTION_ERROR;
	} else if (body.left == 0 && !body.chunked && !body.until_eof) {
		status = STATUS_CONNECTED;
	}
	return data;
}

HTTPClientTCP::Status HTTPClientTCP::get_status() const {
	return status;
}

void HTTPClientTCP::set_blocking_mode(bool in_enable) {
	blocking = in_enable;
}

bool HTTPClientTCP::is_blocking_mode_enabled() const {
	return blocking;
}

Error HTTPClientTCP::_get_http_data(uint8_t *in_buffer_arg, int in_bytes_arg, int &out_received) {
	if (!blocking) {
		return connection->get_partial_data(in_buffer_arg, in_bytes_arg, out_received);
	}
	// get_data() would not say how many bytes arrived before the stream ended.
	out_received = 0;
	Error err = ERR_FILE_EOF;
	for (int left = in_bytes_arg; left > 0;) {
		int read = 0;
		err = connection->get_partial_data(in_buffer_arg + out_received, left, read);
		if (err != OK && err != ERR_FILE_EOF) {
			return err;
		}
		out_received += read;
		if (err == ERR_FILE_EOF) {
			return err;
		}
		left -= read;
	}
	return err;
}

void HTTPClientTCP::set_read_chunk_size(int in_size_arg) {
	RETURN_IF(in_size_arg < 256 || in_size_arg > (1 << 24));
	read_chunk_size = in_size_arg;
}

int HTTPClientTCP::get_read_chunk_size() const {
	return read_chunk_size;
}

void HTTPClientTCP::set_http_proxy(const String &in_host, int in_port_arg) {
	if (in_host.is_empty() || in_port_arg == -1) {
		http_proxy_host = "";
		http_proxy_port = -1;
	} else {
		http_proxy_host = in_host;
		http_proxy_port = in_port_arg;
	}
}

void HTTPClientTCP::set_https_proxy(const String &in_host, int in_port_arg) {
	if (in_host.is_empty() || in_port_arg == -1) {
		https_proxy_host = "";
		https_proxy_port = -1;
	} else {
		https_proxy_host = in_host;
		https_proxy_port = in_port_arg;
	}
}

HTTPClientTCP::HTTPClientTCP() {
	tcp_connection.instantiate();
	request_buffer.instantiate();
}

HTTPClient *(*HTTPClient::_create)(bool in_notify_postinitialize) = HTTPClientTCP::_create_func;

#endif // WEB_ENABLED
