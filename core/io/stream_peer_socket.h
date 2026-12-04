/**************************************************************************/
/*  stream_peer_socket.h                                                  */

#pragma once

#include "core/io/net_socket.h"
#include "core/io/stream_peer.h"

class StreamPeerSocket : public StreamPeer {
	ORBLIT_CLASS(StreamPeerSocket, StreamPeer);

public:
	enum Status {
		STATUS_NONE,
		STATUS_CONNECTING,
		STATUS_CONNECTED,
		STATUS_ERROR,
	};

protected:
	Ref<NetSocket> _sock;
	uint64_t timeout = 0;
	Status status = STATUS_NONE;
	NetSocket::Address peer_address;

	Error write(const uint8_t *in_data_arg, int in_bytes_arg, int &out_sent, bool in_block_arg);
	Error read(uint8_t *in_buffer_arg, int in_bytes_arg, int &out_received, bool in_block_arg);

	static void register_members();

public:
	virtual void accept_socket(Ref<NetSocket> in_sock, const NetSocket::Address &in_addr_arg) = 0;

	void disconnect_from_host();

	int get_available_bytes() const override;
	Status get_status() const;

	// Poll socket updating its state.
	Error poll();

	// Wait or check for writable, readable.
	Error wait(NetSocket::PollType in_type_arg, int in_timeout = 0);

	// Read/Write from StreamPeer
	Error put_data(const uint8_t *in_data_arg, int in_bytes_arg) override;
	Error put_partial_data(const uint8_t *in_data_arg, int in_bytes_arg, int &out_sent) override;
	Error get_data(uint8_t *in_buffer_arg, int in_bytes_arg) override;
	Error get_partial_data(uint8_t *in_buffer_arg, int in_bytes_arg, int &out_received) override;

	StreamPeerSocket();
	virtual ~StreamPeerSocket();
};

DECLARE_VARIANT_ENUM(StreamPeerSocket::Status);
