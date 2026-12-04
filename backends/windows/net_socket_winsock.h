/**************************************************************************/
/*  net_socket_winsock.h                                                  */

#pragma once

#ifdef WINDOWS_ENABLED

#include "core/io/net_socket.h"

#include <winsock2.h>
#include <ws2tcpip.h>

class NetSocketWinSock : public NetSocket {
	ORBLIT_SOFTCLASS(NetSocketWinSock, NetSocket);

private:
	SOCKET _sock = INVALID_SOCKET;
	IP::Type _ip_type = IP::TYPE_NONE;
	bool _is_stream = false;

	enum NetError {
		ERR_NET_WOULD_BLOCK,
		ERR_NET_IS_CONNECTED,
		ERR_NET_IN_PROGRESS,
		ERR_NET_ADDRESS_INVALID_OR_UNAVAILABLE,
		ERR_NET_UNAUTHORIZED,
		ERR_NET_BUFFER_TOO_SMALL,
		ERR_NET_OTHER,
	};

	NetError _get_socket_error() const;
	void _set_socket(SOCKET in_sock, IP::Type in_ip_type, bool in_is_stream);
	_FORCE_INLINE_ Error _change_multicast_group(IPAddress in_ip, String in_if_name, bool in_add);

protected:
	static Ref<NetSocket> _create_func();

	bool _can_use_ip(const IPAddress &in_ip, const bool in_for_bind) const;

public:
	static void make_default();
	static void cleanup();
	static void _set_ip_port(struct sockaddr_storage *in_addr_arg, IPAddress *out_ip, uint16_t *out_port);
	static size_t _set_addr_storage(struct sockaddr_storage *in_addr_arg, const IPAddress &in_ip, uint16_t in_port_arg, IP::Type in_ip_type);

	virtual Error open(Family in_family, Type in_sock_type, IP::Type &ip_type) override;
	virtual void close() override;
	virtual Error bind(Address in_addr_arg) override;
	virtual Error listen(int in_max_pending) override;
	virtual Error connect_to_host(Address in_addr_arg) override;
	virtual Error poll(PollType in_type_arg, int timeout) const override;
	virtual Error recv(uint8_t *in_buffer_arg, int in_len_arg, int &out_read) override;
	virtual Error recvfrom(uint8_t *in_buffer_arg, int in_len_arg, int &out_read, IPAddress &out_ip, uint16_t &out_port, bool in_peek = false) override;
	virtual Error send(const uint8_t *in_buffer_arg, int in_len_arg, int &out_sent) override;
	virtual Error sendto(const uint8_t *in_buffer_arg, int in_len_arg, int &out_sent, IPAddress in_ip, uint16_t in_port_arg) override;
	virtual Ref<NetSocket> accept(Address &out_addr_arg) override;

	virtual bool is_open() const override;
	virtual int get_available_bytes() const override;
	virtual Error get_socket_address(Address *out_addr_arg) const override;

	virtual Error set_broadcasting_enabled(bool in_enabled) override;
	virtual void set_blocking_enabled(bool in_enabled) override;
	virtual void set_ipv6_only_enabled(bool in_enabled) override;
	virtual void set_tcp_no_delay_enabled(bool in_enabled) override;
	virtual void set_reuse_address_enabled(bool in_enabled) override;
	virtual Error join_multicast_group(const IPAddress &in_multi_address, const String &in_if_name) override;
	virtual Error leave_multicast_group(const IPAddress &in_multi_address, const String &in_if_name) override;

	NetSocketWinSock();
	~NetSocketWinSock() override;
};

#endif // WINDOWS_ENABLED
