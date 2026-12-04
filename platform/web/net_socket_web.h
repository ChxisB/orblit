/**************************************************************************/
/*  net_socket_web.h                                                      */

#pragma once

#include "core/io/net_socket.h"

#include <sys/socket.h>

class NetSocketWeb : public NetSocket {
	ORBLIT_SOFTCLASS(NetSocketWeb, NetSocket);

protected:
	static Ref<NetSocket> _create_func() {
		return heap_new(NetSocketWeb);
	}

public:
	static void make_default() {
		_create = _create_func;
	}

	virtual Error open(Family in_family, Type in_sock_type, IP::Type &ip_type) override { return ERR_UNAVAILABLE; }
	virtual void close() override {}
	virtual Error bind(Address in_addr_arg) override { return ERR_UNAVAILABLE; }
	virtual Error listen(int in_max_pending) override { return ERR_UNAVAILABLE; }
	virtual Error connect_to_host(Address in_addr_arg) override { return ERR_UNAVAILABLE; }
	virtual Error poll(PollType in_type_arg, int timeout) const override { return ERR_UNAVAILABLE; }
	virtual Error recv(uint8_t *in_buffer_arg, int in_len_arg, int &out_read) override { return ERR_UNAVAILABLE; }
	virtual Error recvfrom(uint8_t *in_buffer_arg, int in_len_arg, int &out_read, IPAddress &out_ip, uint16_t &out_port, bool in_peek = false) override { return ERR_UNAVAILABLE; }
	virtual Error send(const uint8_t *in_buffer_arg, int in_len_arg, int &out_sent) override { return ERR_UNAVAILABLE; }
	virtual Error sendto(const uint8_t *in_buffer_arg, int in_len_arg, int &out_sent, IPAddress in_ip, uint16_t in_port_arg) override { return ERR_UNAVAILABLE; }
	virtual Ref<NetSocket> accept(Address &out_addr_arg) override { return Ref<NetSocket>(); }

	virtual bool is_open() const override { return false; }
	virtual int get_available_bytes() const override { return -1; }
	virtual Error get_socket_address(Address *out_addr_arg) const override { return ERR_UNAVAILABLE; }

	virtual Error set_broadcasting_enabled(bool in_enabled) override { return ERR_UNAVAILABLE; }
	virtual void set_blocking_enabled(bool in_enabled) override {}
	virtual void set_ipv6_only_enabled(bool in_enabled) override {}
	virtual void set_tcp_no_delay_enabled(bool in_enabled) override {}
	virtual void set_reuse_address_enabled(bool in_enabled) override {}
	virtual Error join_multicast_group(const IPAddress &in_multi_address, const String &in_if_name) override { return ERR_UNAVAILABLE; }
	virtual Error leave_multicast_group(const IPAddress &in_multi_address, const String &in_if_name) override { return ERR_UNAVAILABLE; }
};
