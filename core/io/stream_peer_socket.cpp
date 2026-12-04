/**************************************************************************/
/*  stream_peer_socket.cpp                                                */

#include "stream_peer_socket.h"

#include "core/object/class_registry.h"
#include "core/os/os.h"

Error StreamPeerSocket::poll() {
	if (status == STATUS_CONNECTED) {
		Error err;
		err = _sock->poll(NetSocket::POLL_TYPE_IN, 0);
		if (err == OK) {
			// FIN received
			if (_sock->get_available_bytes() == 0) {
				disconnect_from_host();
				return OK;
			}
		}
		// Also poll write
		err = _sock->poll(NetSocket::POLL_TYPE_IN_OUT, 0);
		if (err != OK && err != ERR_BUSY) {
			// Got an error
			disconnect_from_host();
			status = STATUS_ERROR;
			return err;
		}
		return OK;
	} else if (status != STATUS_CONNECTING) {
		return OK;
	}

	Error err = _sock->connect_to_host(peer_address);

	if (err == OK) {
		status = STATUS_CONNECTED;
		return OK;
	} else if (err == ERR_BUSY) {
		// Check for connect timeout
		if (OS::get_singleton()->get_ticks_msec() > timeout) {
			disconnect_from_host();
			status = STATUS_ERROR;
			return ERR_CONNECTION_ERROR;
		}
		// Still trying to connect
		return OK;
	}

	disconnect_from_host();
	status = STATUS_ERROR;
	return ERR_CONNECTION_ERROR;
}

Error StreamPeerSocket::write(const uint8_t *in_data_arg, int in_bytes_arg, int &out_sent, bool in_block_arg) {
	RETURN_VALUE_IF(_sock.is_null(), ERR_UNAVAILABLE);

	if (status != STATUS_CONNECTED) {
		return FAILED;
	}

	Error err;
	int data_to_send = in_bytes_arg;
	const uint8_t *offset = in_data_arg;
	int total_sent = 0;

	while (data_to_send) {
		int sent_amount = 0;
		err = _sock->send(offset, data_to_send, sent_amount);

		if (err != OK) {
			if (err != ERR_BUSY) {
				disconnect_from_host();
				return FAILED;
			}

			if (!in_block_arg) {
				out_sent = total_sent;
				return OK;
			}

			// Block and wait for the socket to accept more data
			err = _sock->poll(NetSocket::POLL_TYPE_OUT, -1);
			if (err != OK) {
				disconnect_from_host();
				return FAILED;
			}
		} else {
			data_to_send -= sent_amount;
			offset += sent_amount;
			total_sent += sent_amount;
		}
	}

	out_sent = total_sent;

	return OK;
}

Error StreamPeerSocket::read(uint8_t *in_buffer_arg, int in_bytes_arg, int &out_received, bool in_block_arg) {
	if (status != STATUS_CONNECTED) {
		return FAILED;
	}

	Error err;
	int to_read = in_bytes_arg;
	int total_read = 0;
	out_received = 0;

	while (to_read) {
		int read = 0;
		err = _sock->recv(in_buffer_arg + total_read, to_read, read);

		if (err != OK) {
			if (err != ERR_BUSY) {
				disconnect_from_host();
				return FAILED;
			}

			if (!in_block_arg) {
				out_received = total_read;
				return OK;
			}

			err = _sock->poll(NetSocket::POLL_TYPE_IN, -1);

			if (err != OK) {
				disconnect_from_host();
				return FAILED;
			}

		} else if (read == 0) {
			disconnect_from_host();
			out_received = total_read;
			return ERR_FILE_EOF;

		} else {
			to_read -= read;
			total_read += read;

			if (!in_block_arg) {
				out_received = total_read;
				return OK;
			}
		}
	}

	out_received = total_read;

	return OK;
}

StreamPeerSocket::Status StreamPeerSocket::get_status() const {
	return status;
}

void StreamPeerSocket::disconnect_from_host() {
	if (_sock.is_valid() && _sock->is_open()) {
		_sock->close();
	}

	timeout = 0;
	status = STATUS_NONE;
	peer_address = NetSocket::Address();
}

Error StreamPeerSocket::wait(NetSocket::PollType in_type_arg, int in_timeout) {
	RETURN_VALUE_IF(_sock.is_null() || !_sock->is_open(), ERR_UNAVAILABLE);
	return _sock->poll(in_type_arg, in_timeout);
}

Error StreamPeerSocket::put_data(const uint8_t *in_data_arg, int in_bytes_arg) {
	int total;
	return write(in_data_arg, in_bytes_arg, total, true);
}

Error StreamPeerSocket::put_partial_data(const uint8_t *in_data_arg, int in_bytes_arg, int &out_sent) {
	return write(in_data_arg, in_bytes_arg, out_sent, false);
}

Error StreamPeerSocket::get_data(uint8_t *in_buffer_arg, int in_bytes_arg) {
	int total;
	return read(in_buffer_arg, in_bytes_arg, total, true);
}

Error StreamPeerSocket::get_partial_data(uint8_t *in_buffer_arg, int in_bytes_arg, int &out_received) {
	return read(in_buffer_arg, in_bytes_arg, out_received, false);
}

int StreamPeerSocket::get_available_bytes() const {
	RETURN_VALUE_IF(_sock.is_null(), -1);
	return _sock->get_available_bytes();
}

void StreamPeerSocket::register_members() {
	ClassRegistry::bind_method(D_METHOD("poll"), &StreamPeerSocket::poll);
	ClassRegistry::bind_method(D_METHOD("get_status"), &StreamPeerSocket::get_status);
	ClassRegistry::bind_method(D_METHOD("disconnect_from_host"), &StreamPeerSocket::disconnect_from_host);

	BIND_ENUM_VALUE(STATUS_NONE);
	BIND_ENUM_VALUE(STATUS_CONNECTING);
	BIND_ENUM_VALUE(STATUS_CONNECTED);
	BIND_ENUM_VALUE(STATUS_ERROR);
}

StreamPeerSocket::StreamPeerSocket() :
		_sock(NetSocket::create()) {
}

StreamPeerSocket::~StreamPeerSocket() {
	disconnect_from_host();
}
