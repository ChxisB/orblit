/**************************************************************************/
/*  net_socket_unix.h                                                     */

#pragma once

#if defined(UNIX_ENABLED) && !defined(UNIX_SOCKET_UNAVAILABLE)

#include "core/io/net_socket.h"

#include <sys/socket.h>
#include <sys/un.h>

class NetSocketUnix : public NetSocket {
	ORBLIT_SOFTCLASS(NetSocketUnix, NetSocket);

private:
	int _sock = -1;
	Family _family = Family::NONE;
	IP::Type _ip_type = IP::TYPE_NONE;
	bool _is_stream = false;
	CharString _unix_path;
	// If this is Family::UNIX,
	bool _unlink_on_close = false;
	// True once a connect has been left to finish, so that later ones are retries.
	bool _connect_started = false;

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
	void _set_socket(int in_sock, IP::Type in_ip_type, bool in_is_stream);
	_FORCE_INLINE_ Error _change_multicast_group(IPAddress in_ip, String in_if_name, bool in_add);
	_FORCE_INLINE_ void _set_close_exec_enabled(bool in_enabled);

protected:
	static Ref<NetSocket> _create_func();

	bool _can_use_ip(const IPAddress &in_ip, const bool in_for_bind) const;
	bool _can_use_path(const CharString &in_path) const;

	Error _inet_open(Type in_sock_type, IP::Type &out_ip_type);
	Error _inet_bind(IPAddress in_addr_arg, uint16_t in_port_arg);
	Error _inet_connect_to_host(IPAddress in_addr_arg, uint16_t in_port_arg);
	Error _inet_get_socket_address(IPAddress *out_ip, uint16_t *out_port) const;
	Ref<NetSocket> _inet_accept(IPAddress &out_ip, uint16_t &out_port);

	static socklen_t _unix_set_sockaddr(struct sockaddr_un *in_addr_arg, const CharString &in_path);
	Error _unix_open();
	Error _unix_bind(const CharString &in_path);
	Error _unix_connect_to_host(const CharString &in_path);
	Ref<NetSocket> _unix_accept();

public:
	static void make_default();
	static void cleanup();
	static void _set_ip_port(struct sockaddr_storage *in_addr_arg, IPAddress *out_ip, uint16_t *out_port);
	static size_t _set_addr_storage(struct sockaddr_storage *in_addr_arg, const IPAddress &in_ip, uint16_t in_port_arg, IP::Type in_ip_type);

	virtual Error open(Family in_family, Type in_sock_type, IP::Type &out_ip_type) override;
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

	NetSocketUnix();
	~NetSocketUnix() override;
};

#endif // UNIX_ENABLED && !UNIX_SOCKET_UNAVAILABLE
