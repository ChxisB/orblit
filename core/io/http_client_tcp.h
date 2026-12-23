/**************************************************************************/
/*  http_client_tcp.h                                                     */

#pragma once

#include "core/crypto/crypto.h"
#include "core/io/http_client.h"
#include "core/io/ip.h"

class StreamPeerTCP;

class HTTPClientTCP final : public HTTPClient {
	ORBLIT_SOFTCLASS(HTTPClientTCP, HTTPClient);

private:
	// What the response head said about its body, and how much is still to come.
	struct Body {
		bool chunked = false;
		bool until_eof = false; // No length given, so the server ends it by closing.
		int64_t size = -1;
		int64_t left = 0;
		Vector<uint8_t> chunk; // The length line, data or trailer line being read.
		int chunk_left = 0;
		bool in_trailer = false;
	};

	Status status = STATUS_DISCONNECTED;
	IP::ResolverID resolving = IP::RESOLVER_INVALID_ID;
	Array ip_candidates;
	int conn_port = -1; // Server to make requests to.
	String conn_host;
	int server_port = -1; // Server to connect to, which might be a proxy.
	String server_host;
	int http_proxy_port = -1; // Proxy server for http requests.
	String http_proxy_host;
	int https_proxy_port = -1; // Proxy server for https requests.
	String https_proxy_host;
	bool blocking = false;
	bool handshaking = false;
	bool head_request = false;
	Ref<TLSOptions> tls_options;

	Ref<StreamPeerBuffer> request_buffer;
	Ref<StreamPeerTCP> tcp_connection;
	Ref<StreamPeer> connection;
	Ref<HTTPClientTCP> proxy_client; // Negotiates with the proxy server.

	Vector<uint8_t> response_str; // The response head as it arrives.
	int response_num = 0;
	Vector<String> response_headers;
	Body body;
	// 64 KiB by default, which favors download speed over memory use.
	int read_chunk_size = 65536;

	void _apply_url_scheme();
	void _choose_server();
	Error _start_connecting();
	Error _connect_to_next_candidate(Error in_if_none_left);

	Error _poll_resolving();
	Error _poll_connecting();
	Error _poll_proxy_tunnel();
	Error _poll_tls_handshake();
	Error _fail_handshake();
	Error _poll_connected();
	Error _poll_requesting();
	Error _fail_connection();

	String _compose_head(Method in_method, const String &in_url, const Vector<String> &in_headers, int in_body_size) const;
	Error _send_request();
	void _parse_response_head();

	Error _read_chunked(PackedByteArray &out_data);
	bool _take_length_byte();
	bool _take_trailer_byte();
	Error _read_chunk_data(PackedByteArray &out_data);
	Error _read_plain(PackedByteArray &out_data);
	Error _get_http_data(uint8_t *in_buffer_arg, int in_bytes_arg, int &out_received);

public:
	static HTTPClient *_create_func(bool in_notify_postinitialize);

	Error request(Method in_method, const String &in_url, const Vector<String> &in_headers, const uint8_t *in_body, int in_body_size) override;

	Error connect_to_host(const String &in_host, int in_port_arg = -1, Ref<TLSOptions> in_tls_options = Ref<TLSOptions>()) override;
	void set_connection(const Ref<StreamPeer> &in_connection) override;
	Ref<StreamPeer> get_connection() const override;
	void close() override;
	Status get_status() const override;
	bool has_response() const override;
	bool is_response_chunked() const override;
	int get_response_code() const override;
	Error get_response_headers(List<String> *out_response) override;
	int64_t get_response_body_length() const override;
	PackedByteArray read_response_body_chunk() override;
	void set_blocking_mode(bool in_enable) override;
	bool is_blocking_mode_enabled() const override;
	void set_read_chunk_size(int in_size_arg) override;
	int get_read_chunk_size() const override;
	Error poll() override;
	void set_http_proxy(const String &in_host, int in_port_arg) override;
	void set_https_proxy(const String &in_host, int in_port_arg) override;
	HTTPClientTCP();
};
