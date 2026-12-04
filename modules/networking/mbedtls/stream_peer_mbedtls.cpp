/**************************************************************************/
/*  stream_peer_mbedtls.cpp                                               */

#include "stream_peer_mbedtls.h"

#include "core/io/stream_peer_tcp.h"
#include "core/object/class_registry.h"

int StreamPeerMbedTLS::bio_send(void *ctx, const unsigned char *buf, size_t len) {
	if (buf == nullptr || len == 0) {
		return 0;
	}

	StreamPeerMbedTLS *sp = static_cast<StreamPeerMbedTLS *>(ctx);

	RETURN_VALUE_IF_NULL(sp, 0);

	int sent;
	Error err = sp->base->put_partial_data((const uint8_t *)buf, len, sent);
	if (err != OK) {
		return MBEDTLS_ERR_SSL_INTERNAL_ERROR;
	}
	if (sent == 0) {
		return MBEDTLS_ERR_SSL_WANT_WRITE;
	}
	return sent;
}

int StreamPeerMbedTLS::bio_recv(void *ctx, unsigned char *buf, size_t len) {
	if (buf == nullptr || len == 0) {
		return 0;
	}

	StreamPeerMbedTLS *sp = static_cast<StreamPeerMbedTLS *>(ctx);

	RETURN_VALUE_IF_NULL(sp, 0);

	int got;
	Error err = sp->base->get_partial_data((uint8_t *)buf, len, got);
	if (err != OK) {
		return MBEDTLS_ERR_SSL_INTERNAL_ERROR;
	}
	if (got == 0) {
		return MBEDTLS_ERR_SSL_WANT_READ;
	}
	return got;
}

void StreamPeerMbedTLS::_cleanup() {
	tls_ctx->clear();
	base = Ref<StreamPeer>();
	status = STATUS_DISCONNECTED;
}

Error StreamPeerMbedTLS::_do_handshake() {
	int ret = mbedtls_ssl_handshake(tls_ctx->get_context());
	if (ret == MBEDTLS_ERR_SSL_WANT_READ || ret == MBEDTLS_ERR_SSL_WANT_WRITE) {
		// Handshake is still in progress, will retry via poll later.
		return OK;
	} else if (ret == MBEDTLS_ERR_SSL_RECEIVED_NEW_SESSION_TICKET) {
		return OK; // Re-connection cookies are not currently supported, ignore them.
	} else if (ret != 0) {
		// An error occurred.
		PRINT_ERROR("TLS handshake error: " + itos(ret));
		TLSContextMbedTLS::print_mbedtls_error(ret);
		disconnect_from_stream();
		status = STATUS_ERROR;
		return FAILED;
	}

	status = STATUS_CONNECTED;
	return OK;
}

Error StreamPeerMbedTLS::connect_to_stream(Ref<StreamPeer> in_base, const String &in_common_name, Ref<TLSOptions> in_options) {
	RETURN_VALUE_IF(in_base.is_null(), ERR_INVALID_PARAMETER);

	Error err = tls_ctx->init_client(MBEDTLS_SSL_TRANSPORT_STREAM, in_common_name, in_options.is_valid() ? in_options : TLSOptions::client());
	RETURN_VALUE_IF(err != OK, err);

	base = in_base;
	mbedtls_ssl_set_bio(tls_ctx->get_context(), this, bio_send, bio_recv, nullptr);

	status = STATUS_HANDSHAKING;

	if (_do_handshake() != OK) {
		status = STATUS_ERROR_HOSTNAME_MISMATCH;
		return FAILED;
	}

	return OK;
}

Error StreamPeerMbedTLS::accept_stream(Ref<StreamPeer> in_base, Ref<TLSOptions> in_options) {
	RETURN_VALUE_IF(in_base.is_null(), ERR_INVALID_PARAMETER);
	RETURN_VALUE_IF(in_options.is_null() || !in_options->is_server(), ERR_INVALID_PARAMETER);

	Error err = tls_ctx->init_server(MBEDTLS_SSL_TRANSPORT_STREAM, in_options);
	RETURN_VALUE_IF(err != OK, err);

	base = in_base;

	mbedtls_ssl_set_bio(tls_ctx->get_context(), this, bio_send, bio_recv, nullptr);

	status = STATUS_HANDSHAKING;

	if (_do_handshake() != OK) {
		return FAILED;
	}

	status = STATUS_CONNECTED;
	return OK;
}

Error StreamPeerMbedTLS::put_data(const uint8_t *in_data_arg, int in_bytes_arg) {
	RETURN_VALUE_IF(status != STATUS_CONNECTED, ERR_UNCONFIGURED);

	Error err;
	int sent = 0;

	while (in_bytes_arg > 0) {
		err = put_partial_data(in_data_arg, in_bytes_arg, sent);

		if (err != OK) {
			return err;
		}

		in_data_arg += sent;
		in_bytes_arg -= sent;
	}

	return OK;
}

Error StreamPeerMbedTLS::put_partial_data(const uint8_t *in_data_arg, int in_bytes_arg, int &out_sent) {
	RETURN_VALUE_IF(status != STATUS_CONNECTED, ERR_UNCONFIGURED);

	out_sent = 0;

	if (in_bytes_arg == 0) {
		return OK;
	}

	do {
		int ret = mbedtls_ssl_write(tls_ctx->get_context(), &in_data_arg[out_sent], in_bytes_arg - out_sent);
		if (ret == MBEDTLS_ERR_SSL_WANT_READ || ret == MBEDTLS_ERR_SSL_WANT_WRITE) {
			// Non blocking IO.
			break;
		} else if (ret == MBEDTLS_ERR_SSL_PEER_CLOSE_NOTIFY) {
			// Clean close
			disconnect_from_stream();
			return ERR_FILE_EOF;
		} else if (ret <= 0) {
			TLSContextMbedTLS::print_mbedtls_error(ret);
			disconnect_from_stream();
			return ERR_CONNECTION_ERROR;
		}
		out_sent += ret;

	} while (out_sent < in_bytes_arg);

	return OK;
}

Error StreamPeerMbedTLS::get_data(uint8_t *in_buffer_arg, int in_bytes_arg) {
	RETURN_VALUE_IF(status != STATUS_CONNECTED, ERR_UNCONFIGURED);

	Error err;

	int got = 0;
	while (in_bytes_arg > 0) {
		err = get_partial_data(in_buffer_arg, in_bytes_arg, got);

		if (err != OK) {
			return err;
		}

		in_buffer_arg += got;
		in_bytes_arg -= got;
	}

	return OK;
}

Error StreamPeerMbedTLS::get_partial_data(uint8_t *in_buffer_arg, int in_bytes_arg, int &out_received) {
	RETURN_VALUE_IF(status != STATUS_CONNECTED, ERR_UNCONFIGURED);

	out_received = 0;

	do {
		int ret = mbedtls_ssl_read(tls_ctx->get_context(), &in_buffer_arg[out_received], in_bytes_arg - out_received);
		if (ret == MBEDTLS_ERR_SSL_WANT_READ || ret == MBEDTLS_ERR_SSL_WANT_WRITE) {
			// Non blocking IO.
			break;
		} else if (ret == MBEDTLS_ERR_SSL_PEER_CLOSE_NOTIFY) {
			// Clean close
			disconnect_from_stream();
			return ERR_FILE_EOF;
		} else if (ret == MBEDTLS_ERR_SSL_RECEIVED_NEW_SESSION_TICKET) {
			continue; // Re-connection cookies are not currently supported, ignore them.
		} else if (ret <= 0) {
			TLSContextMbedTLS::print_mbedtls_error(ret);
			disconnect_from_stream();
			return ERR_CONNECTION_ERROR;
		}

		out_received += ret;

	} while (out_received < in_bytes_arg);

	return OK;
}

void StreamPeerMbedTLS::poll() {
	RETURN_IF(status != STATUS_CONNECTED && status != STATUS_HANDSHAKING);
	RETURN_IF(base.is_null());

	if (status == STATUS_HANDSHAKING) {
		_do_handshake();
		return;
	}

	// We could pass nullptr as second parameter, but some behavior sanitizers don't seem to like that.
	// Passing a 1 byte buffer to workaround it.
	uint8_t byte;
	int ret = mbedtls_ssl_read(tls_ctx->get_context(), &byte, 0);

	if (ret == MBEDTLS_ERR_SSL_WANT_READ || ret == MBEDTLS_ERR_SSL_WANT_WRITE) {
		// Nothing to read/write (non blocking IO)
	} else if (ret == MBEDTLS_ERR_SSL_RECEIVED_NEW_SESSION_TICKET) {
		// Re-connection cookies are not currently supported, ignore them.
	} else if (ret == MBEDTLS_ERR_SSL_PEER_CLOSE_NOTIFY) {
		// Clean close (disconnect)
		disconnect_from_stream();
		return;
	} else if (ret < 0) {
		TLSContextMbedTLS::print_mbedtls_error(ret);
		disconnect_from_stream();
		return;
	}

	Ref<StreamPeerTCP> tcp = base;
	if (tcp.is_valid() && tcp->get_status() != StreamPeerTCP::STATUS_CONNECTED) {
		disconnect_from_stream();
		return;
	}
}

int StreamPeerMbedTLS::get_available_bytes() const {
	RETURN_VALUE_IF(status != STATUS_CONNECTED, 0);

	return mbedtls_ssl_get_bytes_avail(tls_ctx->get_context());
}

StreamPeerMbedTLS::StreamPeerMbedTLS() {
	tls_ctx.instantiate();
}

StreamPeerMbedTLS::~StreamPeerMbedTLS() {
	disconnect_from_stream();
}

void StreamPeerMbedTLS::disconnect_from_stream() {
	if (status != STATUS_CONNECTED && status != STATUS_HANDSHAKING) {
		return;
	}

	Ref<StreamPeerTCP> tcp = base;
	if (tcp.is_valid() && tcp->get_status() == StreamPeerTCP::STATUS_CONNECTED) {
		// We are still connected on the socket, try to send close notify.
		mbedtls_ssl_close_notify(tls_ctx->get_context());
	}

	_cleanup();
}

StreamPeerMbedTLS::Status StreamPeerMbedTLS::get_status() const {
	return status;
}

Ref<StreamPeer> StreamPeerMbedTLS::get_stream() const {
	return base;
}

StreamPeerTLS *StreamPeerMbedTLS::_create_func(bool in_notify_postinitialize) {
	return static_cast<StreamPeerTLS *>(ClassRegistry::creator<StreamPeerMbedTLS>(in_notify_postinitialize));
}

void StreamPeerMbedTLS::initialize_tls() {
	_create = _create_func;
}

void StreamPeerMbedTLS::finalize_tls() {
	_create = nullptr;
}
