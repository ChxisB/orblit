/**************************************************************************/
/*  stream_peer_tcp.h                                                     */

#pragma once

#include "core/io/ip_address.h"
#include "core/io/stream_peer_socket.h"

class StreamPeerTCP : public StreamPeerSocket {
	ORBLIT_CLASS(StreamPeerTCP, StreamPeerSocket);

protected:
	Error _connect(const String &in_address, int in_port_arg);

	static void register_members();

public:
	void accept_socket(Ref<NetSocket> in_sock, const NetSocket::Address &in_addr_arg) override;

	Error bind(int in_port_arg, const IPAddress &in_host);
	Error connect_to_host(const IPAddress &in_host, int in_port_arg);
	IPAddress get_connected_host() const;
	int get_connected_port() const;
	int get_local_port() const;

	void set_no_delay(bool in_enabled);
};
