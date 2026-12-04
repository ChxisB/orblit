/**************************************************************************/
/*  http_client.cpp                                                       */

#include "http_client.h"

#include "core/object/class_registry.h"

const char *HTTPClient::_methods[METHOD_MAX] = {
	"GET",
	"HEAD",
	"POST",
	"PUT",
	"DELETE",
	"OPTIONS",
	"TRACE",
	"CONNECT",
	"PATCH"
};

HTTPClient *HTTPClient::create(bool in_notify_postinitialize) {
	if (_create) {
		return _create(in_notify_postinitialize);
	}
	return nullptr;
}

void HTTPClient::set_http_proxy(const String &in_host, int in_port_arg) {
	PRINT_WARNING("HTTP proxy feature is not available");
}

void HTTPClient::set_https_proxy(const String &in_host, int in_port_arg) {
	PRINT_WARNING("HTTPS proxy feature is not available");
}

Error HTTPClient::_request_raw(Method in_method, const String &in_url, const Vector<String> &in_headers, const Vector<uint8_t> &in_body) {
	int size = in_body.size();
	return request(in_method, in_url, in_headers, size > 0 ? in_body.ptr() : nullptr, size);
}

Error HTTPClient::_request(Method in_method, const String &in_url, const Vector<String> &in_headers, const String &in_body) {
	CharString body_utf8 = in_body.utf8();
	int size = body_utf8.length();
	return request(in_method, in_url, in_headers, size > 0 ? (const uint8_t *)body_utf8.get_data() : nullptr, size);
}

String HTTPClient::query_string_from_dict(const Dictionary &in_dict_arg) {
	String query = "";
	for (const KeyValue<Variant, Variant> &kv : in_dict_arg) {
		String encoded_key = String(kv.key).uri_encode();
		const Variant &value = kv.value;
		switch (value.get_type()) {
			case Variant::ARRAY: {
				// Repeat the key with every values
				Array values = value;
				for (int j = 0; j < values.size(); ++j) {
					query += "&" + encoded_key + "=" + String(values[j]).uri_encode();
				}
				break;
			}
			case Variant::NIL: {
				// Add the key with no value
				query += "&" + encoded_key;
				break;
			}
			default: {
				// Add the key-value pair
				query += "&" + encoded_key + "=" + String(value).uri_encode();
			}
		}
	}
	return query.substr(1);
}

Error HTTPClient::verify_headers(const Vector<String> &in_headers) {
	for (int i = 0; i < in_headers.size(); i++) {
		String sanitized = in_headers[i].strip_edges();
		RETURN_VALUE_IF_MSG(sanitized.is_empty(), ERR_INVALID_PARAMETER, vformat("Invalid HTTP header at index %d: empty.", i));
		RETURN_VALUE_IF_MSG(sanitized.find_char(':') < 1, ERR_INVALID_PARAMETER,
				vformat("Invalid HTTP header at index %d: String must contain header-value pair, delimited by ':', but was: '%s'.", i, in_headers[i]));
	}

	return OK;
}

Dictionary HTTPClient::_get_response_headers_as_dictionary() {
	List<String> rh;
	get_response_headers(&rh);
	Dictionary ret;
	for (const String &s : rh) {
		int sp = s.find_char(':');
		if (sp == -1) {
			continue;
		}
		String key = s.substr(0, sp).strip_edges();
		String value = s.substr(sp + 1).strip_edges();
		ret[key] = value;
	}

	return ret;
}

PackedStringArray HTTPClient::_get_response_headers() {
	List<String> rh;
	get_response_headers(&rh);
	PackedStringArray ret;
	ret.resize(rh.size());
	int idx = 0;
	for (const String &E : rh) {
		ret.set(idx++, E);
	}

	return ret;
}

void HTTPClient::register_members() {
	ClassRegistry::bind_method(D_METHOD("connect_to_host", "host", "port", "tls_options"), &HTTPClient::connect_to_host, DEFVAL(-1), DEFVAL(Ref<TLSOptions>()));
	ClassRegistry::bind_method(D_METHOD("set_connection", "connection"), &HTTPClient::set_connection);
	ClassRegistry::bind_method(D_METHOD("get_connection"), &HTTPClient::get_connection);
	ClassRegistry::bind_method(D_METHOD("request_raw", "method", "url", "headers", "body"), &HTTPClient::_request_raw);
	ClassRegistry::bind_method(D_METHOD("request", "method", "url", "headers", "body"), &HTTPClient::_request, DEFVAL(String()));
	ClassRegistry::bind_method(D_METHOD("close"), &HTTPClient::close);

	ClassRegistry::bind_method(D_METHOD("has_response"), &HTTPClient::has_response);
	ClassRegistry::bind_method(D_METHOD("is_response_chunked"), &HTTPClient::is_response_chunked);
	ClassRegistry::bind_method(D_METHOD("get_response_code"), &HTTPClient::get_response_code);
	ClassRegistry::bind_method(D_METHOD("get_response_headers"), &HTTPClient::_get_response_headers);
	ClassRegistry::bind_method(D_METHOD("get_response_headers_as_dictionary"), &HTTPClient::_get_response_headers_as_dictionary);
	ClassRegistry::bind_method(D_METHOD("get_response_body_length"), &HTTPClient::get_response_body_length);
	ClassRegistry::bind_method(D_METHOD("read_response_body_chunk"), &HTTPClient::read_response_body_chunk);
	ClassRegistry::bind_method(D_METHOD("set_read_chunk_size", "bytes"), &HTTPClient::set_read_chunk_size);
	ClassRegistry::bind_method(D_METHOD("get_read_chunk_size"), &HTTPClient::get_read_chunk_size);

	ClassRegistry::bind_method(D_METHOD("set_blocking_mode", "enabled"), &HTTPClient::set_blocking_mode);
	ClassRegistry::bind_method(D_METHOD("is_blocking_mode_enabled"), &HTTPClient::is_blocking_mode_enabled);

	ClassRegistry::bind_method(D_METHOD("get_status"), &HTTPClient::get_status);
	ClassRegistry::bind_method(D_METHOD("poll"), &HTTPClient::poll);

	ClassRegistry::bind_method(D_METHOD("set_http_proxy", "host", "port"), &HTTPClient::set_http_proxy);
	ClassRegistry::bind_method(D_METHOD("set_https_proxy", "host", "port"), &HTTPClient::set_https_proxy);

	ClassRegistry::bind_method(D_METHOD("query_string_from_dict", "fields"), &HTTPClient::query_string_from_dict);

	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "blocking_mode_enabled"), "set_blocking_mode", "is_blocking_mode_enabled");
	ADD_PROPERTY(PropertyInfo(Variant::OBJECT, "connection", PROPERTY_HINT_RESOURCE_TYPE, StreamPeer::get_static_class_name(), PROPERTY_USAGE_NONE), "set_connection", "get_connection");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "read_chunk_size", PROPERTY_HINT_RANGE, "256,16777216"), "set_read_chunk_size", "get_read_chunk_size");

	BIND_ENUM_VALUE(METHOD_GET);
	BIND_ENUM_VALUE(METHOD_HEAD);
	BIND_ENUM_VALUE(METHOD_POST);
	BIND_ENUM_VALUE(METHOD_PUT);
	BIND_ENUM_VALUE(METHOD_DELETE);
	BIND_ENUM_VALUE(METHOD_OPTIONS);
	BIND_ENUM_VALUE(METHOD_TRACE);
	BIND_ENUM_VALUE(METHOD_CONNECT);
	BIND_ENUM_VALUE(METHOD_PATCH);
	BIND_ENUM_VALUE(METHOD_MAX);

	BIND_ENUM_VALUE(STATUS_DISCONNECTED);
	BIND_ENUM_VALUE(STATUS_RESOLVING); // Resolving hostname (if hostname was passed in)
	BIND_ENUM_VALUE(STATUS_CANT_RESOLVE);
	BIND_ENUM_VALUE(STATUS_CONNECTING); // Connecting to IP
	BIND_ENUM_VALUE(STATUS_CANT_CONNECT);
	BIND_ENUM_VALUE(STATUS_CONNECTED); // Connected, now accepting requests
	BIND_ENUM_VALUE(STATUS_REQUESTING); // Request in progress
	BIND_ENUM_VALUE(STATUS_BODY); // Request resulted in body which must be read
	BIND_ENUM_VALUE(STATUS_CONNECTION_ERROR);
	BIND_ENUM_VALUE(STATUS_TLS_HANDSHAKE_ERROR);

	BIND_ENUM_VALUE(RESPONSE_CONTINUE);
	BIND_ENUM_VALUE(RESPONSE_SWITCHING_PROTOCOLS);
	BIND_ENUM_VALUE(RESPONSE_PROCESSING);

	// 2xx successful
	BIND_ENUM_VALUE(RESPONSE_OK);
	BIND_ENUM_VALUE(RESPONSE_CREATED);
	BIND_ENUM_VALUE(RESPONSE_ACCEPTED);
	BIND_ENUM_VALUE(RESPONSE_NON_AUTHORITATIVE_INFORMATION);
	BIND_ENUM_VALUE(RESPONSE_NO_CONTENT);
	BIND_ENUM_VALUE(RESPONSE_RESET_CONTENT);
	BIND_ENUM_VALUE(RESPONSE_PARTIAL_CONTENT);
	BIND_ENUM_VALUE(RESPONSE_MULTI_STATUS);
	BIND_ENUM_VALUE(RESPONSE_ALREADY_REPORTED);
	BIND_ENUM_VALUE(RESPONSE_IM_USED);

	// 3xx redirection
	BIND_ENUM_VALUE(RESPONSE_MULTIPLE_CHOICES);
	BIND_ENUM_VALUE(RESPONSE_MOVED_PERMANENTLY);
	BIND_ENUM_VALUE(RESPONSE_FOUND);
	BIND_ENUM_VALUE(RESPONSE_SEE_OTHER);
	BIND_ENUM_VALUE(RESPONSE_NOT_MODIFIED);
	BIND_ENUM_VALUE(RESPONSE_TEMPORARY_REDIRECT);
	BIND_ENUM_VALUE(RESPONSE_PERMANENT_REDIRECT);

	// 4xx client error
	BIND_ENUM_VALUE(RESPONSE_BAD_REQUEST);
	BIND_ENUM_VALUE(RESPONSE_UNAUTHORIZED);
	BIND_ENUM_VALUE(RESPONSE_PAYMENT_REQUIRED);
	BIND_ENUM_VALUE(RESPONSE_FORBIDDEN);
	BIND_ENUM_VALUE(RESPONSE_NOT_FOUND);
	BIND_ENUM_VALUE(RESPONSE_METHOD_NOT_ALLOWED);
	BIND_ENUM_VALUE(RESPONSE_NOT_ACCEPTABLE);
	BIND_ENUM_VALUE(RESPONSE_PROXY_AUTHENTICATION_REQUIRED);
	BIND_ENUM_VALUE(RESPONSE_REQUEST_TIMEOUT);
	BIND_ENUM_VALUE(RESPONSE_CONFLICT);
	BIND_ENUM_VALUE(RESPONSE_GONE);
	BIND_ENUM_VALUE(RESPONSE_LENGTH_REQUIRED);
	BIND_ENUM_VALUE(RESPONSE_PRECONDITION_FAILED);
	BIND_ENUM_VALUE(RESPONSE_REQUEST_ENTITY_TOO_LARGE);
	BIND_ENUM_VALUE(RESPONSE_REQUEST_URI_TOO_LONG);
	BIND_ENUM_VALUE(RESPONSE_UNSUPPORTED_MEDIA_TYPE);
	BIND_ENUM_VALUE(RESPONSE_REQUESTED_RANGE_NOT_SATISFIABLE);
	BIND_ENUM_VALUE(RESPONSE_EXPECTATION_FAILED);
	BIND_ENUM_VALUE(RESPONSE_IM_A_TEAPOT);
	BIND_ENUM_VALUE(RESPONSE_MISDIRECTED_REQUEST);
	BIND_ENUM_VALUE(RESPONSE_UNPROCESSABLE_ENTITY);
	BIND_ENUM_VALUE(RESPONSE_LOCKED);
	BIND_ENUM_VALUE(RESPONSE_FAILED_DEPENDENCY);
	BIND_ENUM_VALUE(RESPONSE_UPGRADE_REQUIRED);
	BIND_ENUM_VALUE(RESPONSE_PRECONDITION_REQUIRED);
	BIND_ENUM_VALUE(RESPONSE_TOO_MANY_REQUESTS);
	BIND_ENUM_VALUE(RESPONSE_REQUEST_HEADER_FIELDS_TOO_LARGE);
	BIND_ENUM_VALUE(RESPONSE_UNAVAILABLE_FOR_LEGAL_REASONS);

	// 5xx server error
	BIND_ENUM_VALUE(RESPONSE_INTERNAL_SERVER_ERROR);
	BIND_ENUM_VALUE(RESPONSE_NOT_IMPLEMENTED);
	BIND_ENUM_VALUE(RESPONSE_BAD_GATEWAY);
	BIND_ENUM_VALUE(RESPONSE_SERVICE_UNAVAILABLE);
	BIND_ENUM_VALUE(RESPONSE_GATEWAY_TIMEOUT);
	BIND_ENUM_VALUE(RESPONSE_HTTP_VERSION_NOT_SUPPORTED);
	BIND_ENUM_VALUE(RESPONSE_VARIANT_ALSO_NEGOTIATES);
	BIND_ENUM_VALUE(RESPONSE_INSUFFICIENT_STORAGE);
	BIND_ENUM_VALUE(RESPONSE_LOOP_DETECTED);
	BIND_ENUM_VALUE(RESPONSE_NOT_EXTENDED);
	BIND_ENUM_VALUE(RESPONSE_NETWORK_AUTH_REQUIRED);
}
