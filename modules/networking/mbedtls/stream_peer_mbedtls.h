/**************************************************************************/
/*  stream_peer_mbedtls.h                                                 */

#pragma once

#include "tls_context_mbedtls.h"

#include "core/io/stream_peer_tls.h"

class StreamPeerMbedTLS : public StreamPeerTLS {
private:
	Status status = STATUS_DISCONNECTED;
	String hostname;

	Ref<StreamPeer> base;

	static StreamPeerTLS *_create_func(bool in_notify_postinitialize);

	static int bio_recv(void *ctx, unsigned char *buf, size_t len);
	static int bio_send(void *ctx, const unsigned char *buf, size_t len);
	void _cleanup();

protected:
	Ref<TLSContextMbedTLS> tls_ctx;

	Error _do_handshake();

public:
	virtual void poll();
	virtual Error accept_stream(Ref<StreamPeer> in_base, Ref<TLSOptions> in_options);
	virtual Error connect_to_stream(Ref<StreamPeer> in_base, const String &in_common_name, Ref<TLSOptions> in_options);
	virtual Status get_status() const;
	virtual Ref<StreamPeer> get_stream() const;

	virtual void disconnect_from_stream();

	virtual Error put_data(const uint8_t *in_data_arg, int in_bytes_arg);
	virtual Error put_partial_data(const uint8_t *in_data_arg, int in_bytes_arg, int &out_sent);

	virtual Error get_data(uint8_t *in_buffer_arg, int in_bytes_arg);
	virtual Error get_partial_data(uint8_t *in_buffer_arg, int in_bytes_arg, int &out_received);

	virtual int get_available_bytes() const;

	static void initialize_tls();
	static void finalize_tls();

	StreamPeerMbedTLS();
	~StreamPeerMbedTLS();
};
