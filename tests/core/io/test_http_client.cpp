/**************************************************************************/
/*  test_http_client.cpp                                                  */

#include "tests/test_macros.h"

TEST_FORCE_LINK(test_http_client)

#include "core/io/http_client.h"
#include "core/io/stream_peer_tcp.h"
#include "core/io/tcp_server.h"
#include "core/os/os.h"

#include "modules/modules_enabled.gen.h" // For mbedtls.

namespace TestHTTPClient {

TEST_CASE("[HTTPClient] Instantiation") {
	Ref<HTTPClient> client = HTTPClient::create();
	CHECK_MESSAGE(client.is_valid(), "A HTTP Client created should not be a null pointer");
}

TEST_CASE("[HTTPClient] query_string_from_dict") {
	Ref<HTTPClient> client = HTTPClient::create();
	Dictionary empty_dict;
	String empty_query = client->query_string_from_dict(empty_dict);
	CHECK_MESSAGE(empty_query.is_empty(), "A empty dictionary should return a empty string");

	Dictionary dict1;
	dict1["key"] = "value";
	String single_key = client->query_string_from_dict(dict1);
	CHECK_MESSAGE(single_key == "key=value", "The query should return key=value for every string in the dictionary");

	// Check Dictionary with multiple values of different types.
	Dictionary dict2;
	dict2["key1"] = "value";
	dict2["key2"] = 123;
	Array values = { 1, 2, 3 };
	dict2["key3"] = values;
	dict2["key4"] = Variant();
	String multiple_keys = client->query_string_from_dict(dict2);
	CHECK_MESSAGE(multiple_keys == "key1=value&key2=123&key3=1&key3=2&key3=3&key4",
			"The query should return key=value for every string in the dictionary. Pairs should be separated by &, arrays should be have a query for every element, and variants should have empty values");
}

TEST_CASE("[HTTPClient] verify_headers") {
	Ref<HTTPClient> client = HTTPClient::create();
	Vector<String> headers = { "Accept: text/html", "Content-Type: application/json", "Authorization: Bearer abc123" };

	Error err = client->verify_headers(headers);
	CHECK_MESSAGE(err == OK, "Expected OK for valid headers");

	MUTE_ERROR_PRINTING;
	Vector<String> empty_header = { "" };
	err = client->verify_headers(empty_header);
	CHECK_MESSAGE(err == ERR_INVALID_PARAMETER, "Expected ERR_INVALID_PARAMETER for empty header");

	Vector<String> invalid_header = { "InvalidHeader", "Header: " };
	err = client->verify_headers(invalid_header);
	CHECK_MESSAGE(err == ERR_INVALID_PARAMETER, "Expected ERR_INVALID_PARAMETER for header with no colon");

	Vector<String> invalid_header_b = { ":", "Header: " };
	err = client->verify_headers(invalid_header_b);
	CHECK_MESSAGE(err == ERR_INVALID_PARAMETER, "Expected ERR_INVALID_PARAMETER for header with colon in first position");
	UNMUTE_ERROR_PRINTING;
}

#ifndef WEB_ENABLED
// Sends a request, answers it with the given bytes and returns the body read.
static String exchange(const Ref<HTTPClient> &in_client, const Ref<StreamPeerTCP> &in_server_side, HTTPClient::Method in_method, const String &in_response) {
	REQUIRE(in_client->request(in_method, "/", Vector<String>(), nullptr, 0) == OK);
	const CharString bytes = in_response.utf8();
	REQUIRE(in_server_side->put_data((const uint8_t *)bytes.get_data(), bytes.length()) == OK);

	PackedByteArray body;
	for (int i = 0; i < 1000; i++) {
		if (in_client->get_status() == HTTPClient::STATUS_REQUESTING) {
			in_client->poll();
		} else if (in_client->get_status() == HTTPClient::STATUS_BODY) {
			body.append_array(in_client->read_response_body_chunk());
		} else {
			break;
		}
		OS::get_singleton()->delay_usec(1000);
	}
	return String::utf8((const char *)body.ptr(), body.size());
}

TEST_CASE("[HTTPClient] Responses over loopback") {
	Ref<TCPServer> server;
	server.instantiate();
	REQUIRE(server->listen(0, IPAddress("127.0.0.1")) == OK);
	Ref<HTTPClient> client = HTTPClient::create();
	REQUIRE(client->connect_to_host("127.0.0.1", server->get_local_port()) == OK);
	for (int i = 0; i < 1000 && (client->get_status() != HTTPClient::STATUS_CONNECTED || !server->is_connection_available()); i++) {
		client->poll();
		OS::get_singleton()->delay_usec(1000);
	}
	const Ref<StreamPeerTCP> server_side = server->take_connection();
	REQUIRE(server_side.is_valid());

	// The coding name may be capitalized and a chunk may carry an extension.
	CHECK(exchange(client, server_side, HTTPClient::METHOD_GET, "HTTP/1.1 200 OK\r\nTransfer-Encoding: Chunked\r\n\r\n5;a=b\r\nhello\r\n0\r\n\r\n") == "hello");
	CHECK(client->get_status() == HTTPClient::STATUS_CONNECTED);

	// Neither of these has a body, whatever the head announces.
	CHECK(exchange(client, server_side, HTTPClient::METHOD_HEAD, "HTTP/1.1 200 OK\r\nTransfer-Encoding: chunked\r\n\r\n").is_empty());
	CHECK(client->get_status() == HTTPClient::STATUS_CONNECTED);
	CHECK(exchange(client, server_side, HTTPClient::METHOD_GET, "HTTP/1.1 304 Not Modified\r\nContent-Length: 5\r\n\r\n").is_empty());
	CHECK(client->get_status() == HTTPClient::STATUS_CONNECTED);

	// A supplied connection is checked, not the client's unused socket.
	Ref<HTTPClient> borrower = HTTPClient::create();
	borrower->set_connection(server_side);
	CHECK(borrower->poll() == OK);
}
#endif // WEB_ENABLED

#if defined(MODULE_MBEDTLS_ENABLED) || defined(WEB_ENABLED)
TEST_CASE("[HTTPClient] connect_to_host") {
	Ref<HTTPClient> client = HTTPClient::create();
	String host = "https://www.example.com";
	int port = 443;
	Ref<TLSOptions> tls_options;

	// Connect to host.
	Error err = client->connect_to_host(host, port, tls_options);
	CHECK_MESSAGE(err == OK, "Expected OK for successful connection");
}
#endif // defined(MODULE_MBEDTLS_ENABLED) || defined(WEB_ENABLED)

} // namespace TestHTTPClient
