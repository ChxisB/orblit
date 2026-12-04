/**************************************************************************/
/*  wsl_peer.h                                                            */

#pragma once

#ifndef WEB_ENABLED

#include "packet_buffer.h"
#include "websocket_peer.h"

#include "core/crypto/crypto_core.h"
#include "core/io/stream_peer_tcp.h"
#include "core/io/stream_peer_tls.h"

#include <wslay/wslay.h>

#define WSL_MAX_HEADER_SIZE 4096

// The WebSocket protocol over a TCP or TLS stream, framed by wslay.
class WSLPeer final : public WebSocketPeer {
private:
	static WebSocketPeer *_create(bool in_notify_postinitialize);

	// wslay callbacks.
	static ssize_t _wsl_recv_callback(wslay_event_context_ptr ctx, uint8_t *data, size_t len, int flags, void *user_data);
	static void _wsl_recv_start_callback(wslay_event_context_ptr ctx, const struct wslay_event_on_frame_recv_start_arg *arg, void *user_data);
	static void _wsl_frame_recv_chunk_callback(wslay_event_context_ptr ctx, const struct wslay_event_on_frame_recv_chunk_arg *arg, void *user_data);
	static ssize_t _wsl_send_callback(wslay_event_context_ptr ctx, const uint8_t *data, size_t len, int flags, void *user_data);
	static int _wsl_genmask_callback(wslay_event_context_ptr ctx, uint8_t *buf, size_t len, void *user_data);
	static void _wsl_msg_recv_callback(wslay_event_context_ptr ctx, const struct wslay_event_on_msg_recv_arg *arg, void *user_data);

	static wslay_event_callbacks _wsl_callbacks;

	static String _compute_key_response(const String &in_key);
	static String _generate_key();

	// Looks up the addresses of a host and connects to them in turn.
	class Resolver {
		Array ip_candidates;
		IP::ResolverID resolver_id = IP::RESOLVER_INVALID_ID;
		int port = 0;

		void _finish_lookup();

	public:
		[[nodiscard]] bool has_more_candidates() const {
			return !ip_candidates.is_empty() || resolver_id != IP::RESOLVER_INVALID_ID;
		}

		void try_next_candidate(const Ref<StreamPeerTCP> &in_tcp);
		void start(const String &in_host, int in_port_arg);
		void stop();
	};

	// The data message being received, which may arrive in several frames.
	struct PendingMessage {
		size_t payload_size = 0;
		uint8_t opcode = 0; // Zero between messages.
		bool in_data_frame = false; // Control frames can arrive between the frames of a message.

		void clear() { *this = PendingMessage(); }
	};

	// The parts of a ws or wss URL.
	struct Url {
		String host;
		String path;
		int port = 0;
		bool secure = false;
	};

	static Error _parse_url(const String &in_url, Url &r_url);

	Resolver resolver;

	// WebSocket connection state.
	WebSocketPeer::State ready_state = WebSocketPeer::STATE_CLOSED;
	bool is_server = false;
	Ref<StreamPeerTCP> tcp;
	Ref<StreamPeer> connection;
	wslay_event_context_ptr wsl_ctx = nullptr;

	String requested_url;
	String requested_host;
	bool pending_request = true;
	Ref<StreamPeerBuffer> handshake_buffer;
	String selected_protocol;
	String session_key;

	int close_code = -1;
	String close_reason;
	uint8_t was_string = 0;
	uint64_t last_heartbeat = 0;
	bool heartbeat_waiting = false;
	PendingMessage pending_message;

	// WebSocket configuration.
	bool use_tls = true;
	Ref<TLSOptions> tls_options;

	// Packet buffers.
	Vector<uint8_t> packet_buffer;
	// Our packet info is just a boolean (is_string), using uint8_t for it.
	PacketBuffer<uint8_t> in_buffer;

	// Handshake, both sides.
	bool _check_tls_handshake(const Ref<StreamPeerTLS> &in_tls);
	[[nodiscard]] Error _read_headers();
	[[nodiscard]] bool _has_header_terminator() const;
	[[nodiscard]] Vector<String> _handshake_lines() const;
	void _start_reading_headers();
	void _store_handshake(String in_message);
	[[nodiscard]] bool _send_handshake();
	void _open();

	// Server handshake.
	void _do_server_handshake();
	void _read_client_request();
	bool _parse_client_request();
	[[nodiscard]] String _pick_protocol(const String &in_offered) const;
	void _queue_response();

	// Client handshake.
	void _do_client_handshake();
	bool _connect_tcp();
	bool _connect_tls();
	void _queue_request(const Url &in_url);
	void _send_client_request();
	void _read_server_response();
	bool _verify_server_response();
	bool _accept_server_protocol(const HashMap<String, String> &in_headers);

	// Open connection.
	void _exchange_frames();
	bool _keep_alive();
	void _finish_closing();
	void _send_close(int in_code, const String &in_reason);
	void _receive_close(const struct wslay_event_on_msg_recv_arg *in_arg);
	void _finish_message(uint8_t in_opcode);
	Error _send(const uint8_t *in_buffer_arg, int in_buffer_size, wslay_opcode in_opcode);

	void _disconnect();
	void _clear();

public:
	static void initialize();

	// PacketPeer
	virtual int get_available_packet_count() const override;
	virtual Error get_packet(const uint8_t **out_buffer_arg, int &out_buffer_size) override;
	virtual Error put_packet(const uint8_t *in_buffer_arg, int in_buffer_size) override;
	virtual int get_max_packet_size() const override { return packet_buffer.size(); }

	// WebSocketPeer
	virtual Error send(const uint8_t *in_buffer_arg, int in_buffer_size, WriteMode in_mode) override;
	virtual Error connect_to_url(const String &in_url, const Ref<TLSOptions> &in_options = Ref<TLSOptions>()) override;
	virtual Error accept_stream(const Ref<StreamPeer> &in_stream) override;
	virtual void close(int in_code_arg = 1000, const String &in_reason = "") override;
	virtual void poll() override;

	virtual State get_ready_state() const override { return ready_state; }
	virtual int get_close_code() const override { return close_code; }
	virtual String get_close_reason() const override { return close_reason; }
	virtual int get_current_outbound_buffered_amount() const override;

	virtual IPAddress get_connected_host() const override;
	virtual uint16_t get_connected_port() const override;
	virtual String get_selected_protocol() const override;
	virtual String get_requested_url() const override;

	virtual bool was_string_packet() const override { return was_string; }
	virtual void set_no_delay(bool in_enabled) override;

	WSLPeer();
	~WSLPeer() override;
};

#endif // WEB_ENABLED
