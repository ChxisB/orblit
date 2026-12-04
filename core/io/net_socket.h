/**************************************************************************/
/*  net_socket.h                                                          */

#pragma once

#include "core/io/ip.h"
#include "core/object/ref_counted.h"

class NetSocket : public RefCounted {
	ORBLIT_SOFTCLASS(NetSocket, RefCounted);

protected:
	static Ref<NetSocket> (*_create)();

public:
	static Ref<NetSocket> create();

	enum PollType : int32_t {
		POLL_TYPE_IN,
		POLL_TYPE_OUT,
		POLL_TYPE_IN_OUT
	};

	enum Type : int32_t {
		TYPE_NONE,
		TYPE_TCP,
		TYPE_UDP,
	};

	enum class Family {
		NONE,
		INET,
		UNIX,
	};

	class Address {
		Family _family = Family::NONE;
		CharString _path;
		IPAddress _ip;
		uint16_t _port = 0;

	public:
		_FORCE_INLINE_ Family get_family() const { return _family; }
		_FORCE_INLINE_ bool is_inet() const { return _family == Family::INET; }
		_FORCE_INLINE_ bool is_unix() const { return _family == Family::UNIX; }
		_FORCE_INLINE_ bool is_valid() const { return is_inet() || is_unix(); }

		_FORCE_INLINE_ const IPAddress &ip() const { return _ip; }
		_FORCE_INLINE_ const uint16_t &port() const { return _port; }

		_FORCE_INLINE_ const CharString &get_path() const { return _path; }

		Address() {}

		Address(const IPAddress &in_addr_arg, uint16_t in_port_arg) :
				_family(Family::INET) {
			_ip = in_addr_arg;
			_port = in_port_arg;
		}

		Address(const String &in_path) :
				_family(Family::UNIX), _path(in_path.utf8()) {
		}

		Address(const CharString &in_path) :
				_family(Family::UNIX), _path(in_path) {
		}
	};

	virtual Error open(Family in_family, Type in_type_arg, IP::Type &out_ip_type) = 0;
	virtual void close() = 0;
	virtual Error bind(Address in_addr_arg) = 0;
	virtual Error listen(int in_max_pending) = 0;
	virtual Error connect_to_host(Address in_addr_arg) = 0;
	virtual Error poll(PollType in_type_arg, int in_timeout) const = 0;
	virtual Error recv(uint8_t *in_buffer_arg, int in_len_arg, int &out_read) = 0;
	virtual Error recvfrom(uint8_t *in_buffer_arg, int in_len_arg, int &out_read, IPAddress &out_ip, uint16_t &out_port, bool in_peek = false) = 0;
	virtual Error send(const uint8_t *in_buffer_arg, int in_len_arg, int &out_sent) = 0;
	virtual Error sendto(const uint8_t *in_buffer_arg, int in_len_arg, int &out_sent, IPAddress in_ip, uint16_t in_port_arg) = 0;
	virtual Ref<NetSocket> accept(Address &out_addr_arg) = 0;

	virtual bool is_open() const = 0;
	virtual int get_available_bytes() const = 0;
	virtual Error get_socket_address(Address *out_addr_arg) const = 0;

	virtual Error set_broadcasting_enabled(bool in_enabled) = 0; // Returns OK if the socket option has been set successfully.
	virtual void set_blocking_enabled(bool in_enabled) = 0;
	virtual void set_ipv6_only_enabled(bool in_enabled) = 0;
	virtual void set_tcp_no_delay_enabled(bool in_enabled) = 0;
	virtual void set_reuse_address_enabled(bool in_enabled) = 0;
	virtual Error join_multicast_group(const IPAddress &in_multi_address, const String &in_if_name) = 0;
	virtual Error leave_multicast_group(const IPAddress &in_multi_address, const String &in_if_name) = 0;

	virtual ~NetSocket() {}
};
