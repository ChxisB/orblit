/**************************************************************************/
/*  http_client_web.cpp                                                   */

#include "http_client_web.h"

#include "core/object/class_registry.h"

#ifdef DEBUG_ENABLED
#include "core/config/engine.h"
#endif

void HTTPClientWeb::_parse_headers(int in_len_arg, const char **in_headers, void *in_ref) {
	HTTPClientWeb *client = static_cast<HTTPClientWeb *>(in_ref);
	for (int i = 0; i < in_len_arg; i++) {
		client->response_headers.push_back(String::utf8(in_headers[i]));
	}
}

Error HTTPClientWeb::connect_to_host(const String &in_host, int in_port_arg, Ref<TLSOptions> in_tls_options) {
	RETURN_VALUE_IF(in_tls_options.is_valid() && in_tls_options->is_server(), ERR_INVALID_PARAMETER);

	close();

	port = in_port_arg;
	use_tls = in_tls_options.is_valid();

	host = in_host;

	String host_lower = host.to_lower();
	if (host_lower.begins_with("http://")) {
		host = host.substr(7);
		use_tls = false;
	} else if (host_lower.begins_with("https://")) {
		use_tls = true;
		host = host.substr(8);
	}

	RETURN_VALUE_IF(host.length() < HOST_MIN_LEN, ERR_INVALID_PARAMETER);

	if (port < 0) {
		if (use_tls) {
			port = PORT_HTTPS;
		} else {
			port = PORT_HTTP;
		}
	}

	status = host.is_valid_ip_address() ? STATUS_CONNECTING : STATUS_RESOLVING;

	return OK;
}

void HTTPClientWeb::set_connection(const Ref<StreamPeer> &in_connection) {
	RETURN_AFTER_ERROR_MSG("Accessing an HTTPClientWeb's StreamPeer is not supported for the Web platform.");
}

Ref<StreamPeer> HTTPClientWeb::get_connection() const {
	RETURN_VALUE_AFTER_ERROR_MSG(Ref<RefCounted>(), "Accessing an HTTPClientWeb's StreamPeer is not supported for the Web platform.");
}

Error HTTPClientWeb::request(Method in_method, const String &in_url, const Vector<String> &in_headers, const uint8_t *in_body, int in_body_len) {
	RETURN_VALUE_IF_BAD_INDEX(in_method, METHOD_MAX, ERR_INVALID_PARAMETER);
	RETURN_VALUE_IF_MSG(in_method == METHOD_TRACE || in_method == METHOD_CONNECT, ERR_UNAVAILABLE, "HTTP methods TRACE and CONNECT are not supported for the Web platform.");
	RETURN_VALUE_IF(status != STATUS_CONNECTED, ERR_INVALID_PARAMETER);
	RETURN_VALUE_IF(host.is_empty(), ERR_UNCONFIGURED);
	RETURN_VALUE_IF(port < 0, ERR_UNCONFIGURED);
	RETURN_VALUE_IF(!in_url.begins_with("/"), ERR_INVALID_PARAMETER);

	RETURN_IF_ERROR(verify_headers(in_headers));

	String url = (use_tls ? "https://" : "http://") + host + ":" + itos(port) + in_url;
	Vector<CharString> keeper;
	Vector<const char *> c_strings;
	for (int i = 0; i < in_headers.size(); i++) {
		keeper.push_back(in_headers[i].utf8());
		c_strings.push_back(keeper[i].get_data());
	}
	if (js_id) {
		orblit_js_fetch_free(js_id);
	}
	js_id = orblit_js_fetch_create(_methods[in_method], url.utf8().get_data(), c_strings.ptrw(), c_strings.size(), in_body, in_body_len);
	status = STATUS_REQUESTING;
	return OK;
}

void HTTPClientWeb::close() {
	host = "";
	port = -1;
	use_tls = false;
	status = STATUS_DISCONNECTED;
	polled_response_code = 0;
	response_headers.resize(0);
	response_buffer.resize(0);
	if (js_id) {
		orblit_js_fetch_free(js_id);
		js_id = 0;
	}
}

HTTPClientWeb::Status HTTPClientWeb::get_status() const {
	return status;
}

bool HTTPClientWeb::has_response() const {
	return response_headers.size() > 0;
}

bool HTTPClientWeb::is_response_chunked() const {
	return orblit_js_fetch_is_chunked(js_id);
}

int HTTPClientWeb::get_response_code() const {
	return polled_response_code;
}

Error HTTPClientWeb::get_response_headers(List<String> *out_response) {
	if (!response_headers.size()) {
		return ERR_INVALID_PARAMETER;
	}
	for (int i = 0; i < response_headers.size(); i++) {
		out_response->push_back(response_headers[i]);
	}
	response_headers.clear();
	return OK;
}

int64_t HTTPClientWeb::get_response_body_length() const {
	// Body length cannot be consistently retrieved from the web.
	// Reading the "content-length" value will return a meaningless value when the response is compressed,
	// as reading will return uncompressed chunks in any case, resulting in a mismatch between the detected
	// body size and the actual size returned by repeatedly calling read_response_body_chunk.
	// Additionally, while "content-length" is considered a safe CORS header, "content-encoding" is not,
	// so using the "content-encoding" to decide if "content-length" is meaningful is not an option either.
	// We simply must accept the fact that browsers are awful when it comes to networking APIs.
	// See GH-47597, and GH-79327.
	return -1;
}

PackedByteArray HTTPClientWeb::read_response_body_chunk() {
	RETURN_VALUE_IF(status != STATUS_BODY, PackedByteArray());

	if (response_buffer.size() != read_limit) {
		response_buffer.resize(read_limit);
	}
	int read = orblit_js_fetch_read_chunk(js_id, response_buffer.ptrw(), read_limit);

	// Check if the stream is over.
	orblit_js_fetch_state_t state = orblit_js_fetch_state_get(js_id);
	if (state == ORBLIT_JS_FETCH_STATE_DONE) {
		status = STATUS_DISCONNECTED;
	} else if (state != ORBLIT_JS_FETCH_STATE_BODY) {
		status = STATUS_CONNECTION_ERROR;
	}

	PackedByteArray chunk;
	if (!read) {
		return chunk;
	}
	chunk.resize(read);
	memcpy(chunk.ptrw(), response_buffer.ptr(), read);
	return chunk;
}

void HTTPClientWeb::set_blocking_mode(bool in_enable) {
	RETURN_IF_MSG(in_enable, "HTTPClientWeb blocking mode is not supported for the Web platform.");
}

bool HTTPClientWeb::is_blocking_mode_enabled() const {
	return false;
}

void HTTPClientWeb::set_read_chunk_size(int in_size_arg) {
	read_limit = in_size_arg;
}

int HTTPClientWeb::get_read_chunk_size() const {
	return read_limit;
}

Error HTTPClientWeb::poll() {
	switch (status) {
		case STATUS_DISCONNECTED:
			return ERR_UNCONFIGURED;

		case STATUS_RESOLVING:
			status = STATUS_CONNECTING;
			return OK;

		case STATUS_CONNECTING:
			status = STATUS_CONNECTED;
			return OK;

		case STATUS_CONNECTED:
			return OK;

		case STATUS_BODY: {
			orblit_js_fetch_state_t state = orblit_js_fetch_state_get(js_id);
			if (state == ORBLIT_JS_FETCH_STATE_DONE) {
				status = STATUS_DISCONNECTED;
			} else if (state != ORBLIT_JS_FETCH_STATE_BODY) {
				status = STATUS_CONNECTION_ERROR;
				return ERR_CONNECTION_ERROR;
			}
			return OK;
		}

		case STATUS_CONNECTION_ERROR:
			return ERR_CONNECTION_ERROR;

		case STATUS_REQUESTING: {
#ifdef DEBUG_ENABLED
			// forcing synchronous requests is not possible on the web
			if (last_polling_frame == Engine::get_singleton()->get_process_frames()) {
				PRINT_WARNING("HTTPClientWeb polled multiple times in one frame, "
							  "but request cannot progress more than once per "
							  "frame on the Web platform.");
			}
			last_polling_frame = Engine::get_singleton()->get_process_frames();
#endif

			polled_response_code = orblit_js_fetch_http_status_get(js_id);
			orblit_js_fetch_state_t js_state = orblit_js_fetch_state_get(js_id);
			if (js_state == ORBLIT_JS_FETCH_STATE_REQUESTING) {
				return OK;
			} else if (js_state == ORBLIT_JS_FETCH_STATE_ERROR) {
				// Fetch is in error state.
				status = STATUS_CONNECTION_ERROR;
				return ERR_CONNECTION_ERROR;
			}
			if (orblit_js_fetch_read_headers(js_id, &_parse_headers, this)) {
				// Failed to parse headers.
				status = STATUS_CONNECTION_ERROR;
				return ERR_CONNECTION_ERROR;
			}
			status = STATUS_BODY;
			break;
		}

		default:
			RETURN_VALUE_AFTER_ERROR(ERR_BUG);
	}
	return OK;
}

HTTPClient *HTTPClientWeb::_create_func(bool in_notify_postinitialize) {
	return static_cast<HTTPClient *>(ClassRegistry::creator<HTTPClientWeb>(in_notify_postinitialize));
}

HTTPClient *(*HTTPClient::_create)(bool in_notify_postinitialize) = HTTPClientWeb::_create_func;

HTTPClientWeb::HTTPClientWeb() {
}

HTTPClientWeb::~HTTPClientWeb() {
	close();
}
