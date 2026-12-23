/**************************************************************************/
/*  test_websocket_peer.h                                                 */

#pragma once

#include "../websocket_peer.h"

#include "core/crypto/crypto_core.h"
#include "core/io/stream_peer_tcp.h"
#include "core/io/tcp_server.h"
#include "core/os/os.h"
#include "tests/test_macros.h"

#ifndef WEB_ENABLED

namespace TestWebSocketPeer {

// A WebSocket peer with a plain socket at the other end, so a test can send it any bytes.
struct Wire {
	Ref<TCPServer> server;
	Ref<StreamPeerTCP> raw;
	Ref<WebSocketPeer> peer;
	PackedByteArray received;

	Wire() {
		server.instantiate();
		REQUIRE(server->listen(0, IPAddress("127.0.0.1")) == OK);
		peer = Ref<WebSocketPeer>(WebSocketPeer::create());
	}

	template <typename T>
	bool wait_for(T in_done) {
		for (int i = 0; i < 4000; i++) {
			peer->poll();
			if (raw.is_valid()) {
				raw->poll();
			}
			if (in_done()) {
				return true;
			}
			OS::get_singleton()->delay_usec(500);
		}
		return false;
	}

	bool wait_for_state(WebSocketPeer::State in_state) {
		return wait_for([&]() { return peer->get_ready_state() == in_state; });
	}

	String received_text() const {
		return String::utf8((const char *)received.ptr(), received.size());
	}

	// Keeps what the socket is sent until there is enough of it.
	template <typename T>
	bool read_until(T in_enough) {
		return wait_for([&]() {
			const int available = raw->get_available_bytes();
			if (available > 0) {
				const int at = received.size();
				received.resize(at + available);
				raw->get_data(received.ptrw() + at, available);
			}
			return in_enough();
		});
	}

	bool read_headers() {
		return read_until([&]() { return received_text().ends_with("\r\n\r\n"); });
	}

	void send(const PackedByteArray &in_bytes) {
		raw->put_data(in_bytes.ptr(), in_bytes.size());
	}

	// The socket dials and the peer serves it.
	void serve() {
		raw.instantiate();
		REQUIRE(raw->connect_to_host(IPAddress("127.0.0.1"), server->get_local_port()) == OK);
		REQUIRE(wait_for([&]() { return server->is_connection_available(); }));
		REQUIRE(peer->accept_stream(server->take_connection()) == OK);
		REQUIRE(wait_for([&]() { return raw->get_status() == StreamPeerTCP::STATUS_CONNECTED; }));
	}

	void open() {
		serve();
		send(String("GET / HTTP/1.1\r\nHost: a\r\nUpgrade: websocket\r\nConnection: Upgrade\r\nSec-WebSocket-Key: k\r\nSec-WebSocket-Version: 13\r\n\r\n").to_utf8_buffer());
		REQUIRE(wait_for_state(WebSocketPeer::STATE_OPEN));
		REQUIRE(read_headers());
		received.clear();
	}

	String take_packet() {
		REQUIRE(wait_for([&]() { return peer->get_available_packet_count() > 0; }));
		const uint8_t *data = nullptr;
		int size = 0;
		REQUIRE(peer->get_packet(&data, size) == OK);
		return String::utf8((const char *)data, size);
	}
};

// A frame as a client sends it. The mask is zero, which leaves the payload as it is.
inline PackedByteArray frame(uint8_t in_first, const String &in_payload) {
	const PackedByteArray payload = in_payload.to_utf8_buffer();
	PackedByteArray bytes;
	bytes.push_back(in_first);
	if (payload.size() < 126) {
		bytes.push_back(0x80 | payload.size());
	} else {
		bytes.push_back(0x80 | 126);
		bytes.push_back(payload.size() >> 8);
		bytes.push_back(payload.size() & 0xff);
	}
	for (int i = 0; i < 4; i++) {
		bytes.push_back(0);
	}
	bytes.append_array(payload);
	return bytes;
}

TEST_CASE("[WebSocket] A server refuses a request line with no version") {
	Wire wire;
	wire.serve();

	MUTE_ERROR_PRINTING;
	wire.send(String("GET /\r\nHost: a\r\nUpgrade: websocket\r\nConnection: Upgrade\r\n\r\n").to_utf8_buffer());
	CHECK(wire.wait_for_state(WebSocketPeer::STATE_CLOSED));
	UNMUTE_ERROR_PRINTING;
}

TEST_CASE("[WebSocket] A ping between the frames of a message stays out of it") {
	Wire wire;
	wire.open();

	wire.send(frame(0x01, "he"));
	wire.send(frame(0x89, "PING"));
	wire.send(frame(0x80, "llo"));

	CHECK(wire.take_packet() == "hello");
}

TEST_CASE("[WebSocket] A message that fills the inbound buffer can end with an empty frame") {
	Wire wire;
	wire.peer->set_inbound_buffer_size(127);
	wire.open();

	wire.send(frame(0x01, String("a").repeat(127)));
	wire.send(frame(0x80, ""));

	CHECK(wire.take_packet() == String("a").repeat(127));
}

TEST_CASE("[WebSocket] A message too big across its frames closes the connection") {
	Wire wire;
	wire.peer->set_inbound_buffer_size(100);
	wire.open();

	wire.send(frame(0x02, String("a").repeat(90)));
	wire.send(frame(0x00, String("a").repeat(90)));

	CHECK(wire.wait_for_state(WebSocketPeer::STATE_CLOSED));
	CHECK(wire.peer->get_close_code() == 1009);
}

TEST_CASE("[WebSocket] A close reason too long for its frame is cut between characters") {
	Wire wire;
	wire.open();

	wire.peer->close(1000, String::chr(0xe9).repeat(100));

	REQUIRE(wire.read_until([&]() { return wire.received.size() >= 4; }));
	CHECK(wire.received[0] == 0x88);
	// The close code and 61 characters of two bytes each.
	CHECK(wire.received[1] == 124);
}

TEST_CASE("[WebSocket] A client accepts a list of connection tokens and an empty header") {
	Wire wire;
	REQUIRE(wire.peer->connect_to_url("ws://127.0.0.1:" + itos(wire.server->get_local_port())) == OK);
	REQUIRE(wire.wait_for([&]() { return wire.server->is_connection_available(); }));
	wire.raw = wire.server->take_connection();
	REQUIRE(wire.read_headers());

	const String key = wire.received_text().get_slice("Sec-WebSocket-Key: ", 1).get_slice("\r\n", 0);
	const Vector<uint8_t> sha = (key + "258EAFA5-E914-47DA-95CA-C5AB0DC85B11").sha1_buffer();
	const String response = "HTTP/1.1 101 Switching Protocols\r\nConnection: keep-alive, Upgrade\r\nUpgrade: websocket\r\nX-Empty:\r\nSec-WebSocket-Accept: " + CryptoCore::b64_encode_str(sha.ptr(), sha.size()) + "\r\n\r\n";
	wire.send(response.to_utf8_buffer());

	CHECK(wire.wait_for_state(WebSocketPeer::STATE_OPEN));
}

} // namespace TestWebSocketPeer

#endif // WEB_ENABLED
