/**************************************************************************/
/*  emws_peer.h                                                           */

#pragma once

#ifdef WEB_ENABLED

#include "packet_buffer.h"
#include "websocket_peer.h"

#include "core/containers/ring_buffer.h"
#include "core/io/packet_peer.h"

#include <emscripten.h>

extern "C" {
typedef void (*WSOnOpen)(void *in_ref, char *in_protocol);
typedef void (*WSOnMessage)(void *in_ref, const uint8_t *in_buf_arg, int in_buf_len_arg, int in_is_string);
typedef void (*WSOnClose)(void *in_ref, int in_code_arg, const char *in_reason, int in_is_clean);
typedef void (*WSOnError)(void *in_ref);

extern int orblit_js_websocket_create(void *in_ref, const char *in_url, const char *in_proto, WSOnOpen in_on_open, WSOnMessage in_on_message, WSOnError in_on_error, WSOnClose in_on_close);
extern int orblit_js_websocket_send(int in_id_arg, const uint8_t *in_buf_arg, int in_buf_len_arg, int in_raw);
extern int orblit_js_websocket_buffered_amount(int in_id_arg);
extern void orblit_js_websocket_close(int in_id_arg, int in_code_arg, const char *in_reason);
extern void orblit_js_websocket_destroy(int in_id_arg);
}

class EMWSPeer : public WebSocketPeer {
private:
	int peer_sock = -1;

	State ready_state = STATE_CLOSED;
	Vector<uint8_t> packet_buffer;
	PacketBuffer<uint8_t> in_buffer;
	uint8_t was_string = 0;
	int close_code = -1;
	String close_reason;
	String selected_protocol;
	String requested_url;

	static WebSocketPeer *_create(bool in_notify_postinitialize);
	static void _esws_on_connect(void *obj, char *proto);
	static void _esws_on_message(void *obj, const uint8_t *in_data_arg, int in_data_size, int in_is_string);
	static void _esws_on_error(void *obj);
	static void _esws_on_close(void *obj, int code, const char *reason, int was_clean);

	void _clear();
	Error _send(const uint8_t *in_buffer_arg, int in_buffer_size, bool in_binary);

public:
	static void initialize() { WebSocketPeer::_create = EMWSPeer::_create; }

	// PacketPeer
	virtual int get_available_packet_count() const override;
	virtual Error get_packet(const uint8_t **out_buffer_arg, int &out_buffer_size) override;
	virtual Error put_packet(const uint8_t *in_buffer_arg, int in_buffer_size) override;
	virtual int get_max_packet_size() const override { return packet_buffer.size(); }

	// WebSocketPeer
	virtual Error send(const uint8_t *in_buffer_arg, int in_buffer_size, WriteMode in_mode) override;
	virtual Error connect_to_url(const String &in_url, const Ref<TLSOptions> &in_tls_client_options) override;
	virtual Error accept_stream(const Ref<StreamPeer> &in_stream) override;
	virtual void close(int in_code_arg = 1000, const String &in_reason = "") override;
	virtual void poll() override;

	virtual State get_ready_state() const override;
	virtual int get_close_code() const override;
	virtual String get_close_reason() const override;
	virtual int get_current_outbound_buffered_amount() const override;

	virtual IPAddress get_connected_host() const override;
	virtual uint16_t get_connected_port() const override;
	virtual String get_selected_protocol() const override;
	virtual String get_requested_url() const override;

	virtual bool was_string_packet() const override;
	virtual void set_no_delay(bool in_enabled) override;

	EMWSPeer();
	~EMWSPeer();
};

#endif // WEB_ENABLED
