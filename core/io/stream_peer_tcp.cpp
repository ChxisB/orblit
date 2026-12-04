/**************************************************************************/
/*  stream_peer_tcp.cpp                                                   */

#include "stream_peer_tcp.h"

#include "core/config/project_settings.h"
#include "core/object/class_registry.h"
#include "core/os/os.h"

void StreamPeerTCP::accept_socket(Ref<NetSocket> in_sock, const NetSocket::Address &in_addr_arg) {
	_sock = in_sock;
	_sock->set_blocking_enabled(false);

	timeout = OS::get_singleton()->get_ticks_msec() + (((uint64_t)GET_PROJECT_SETTING("network/limits/tcp/connect_timeout_seconds")) * 1000);
	status = STATUS_CONNECTED;

	peer_address = in_addr_arg;
}

Error StreamPeerTCP::bind(int in_port_arg, const IPAddress &in_host) {
	RETURN_VALUE_IF(_sock.is_null(), ERR_UNAVAILABLE);
	RETURN_VALUE_IF(_sock->is_open(), ERR_ALREADY_IN_USE);
	RETURN_VALUE_IF_MSG(in_port_arg < 0 || in_port_arg > 65535, ERR_INVALID_PARAMETER, "The local port number must be between 0 and 65535 (inclusive).");

	IP::Type ip_type = in_host.is_ipv4() ? IP::TYPE_IPV4 : IP::TYPE_IPV6;
	if (in_host.is_wildcard()) {
		ip_type = IP::TYPE_ANY;
	}
	RETURN_IF_ERROR(_sock->open(NetSocket::Family::INET, NetSocket::TYPE_TCP, ip_type));
	_sock->set_blocking_enabled(false);
	NetSocket::Address addr(in_host, in_port_arg);
	return _sock->bind(addr);
}

Error StreamPeerTCP::connect_to_host(const IPAddress &in_host, int in_port_arg) {
	RETURN_VALUE_IF(_sock.is_null(), ERR_UNAVAILABLE);
	RETURN_VALUE_IF(status != STATUS_NONE, ERR_ALREADY_IN_USE);
	RETURN_VALUE_IF(!in_host.is_valid(), ERR_INVALID_PARAMETER);
	RETURN_VALUE_IF_MSG(in_port_arg < 1 || in_port_arg > 65535, ERR_INVALID_PARAMETER, "The remote port number must be between 1 and 65535 (inclusive).");

	if (!_sock->is_open()) {
		IP::Type ip_type = in_host.is_ipv4() ? IP::TYPE_IPV4 : IP::TYPE_IPV6;
		RETURN_IF_ERROR(_sock->open(NetSocket::Family::INET, NetSocket::TYPE_TCP, ip_type));
		_sock->set_blocking_enabled(false);
	}

	timeout = OS::get_singleton()->get_ticks_msec() + (((uint64_t)GET_PROJECT_SETTING("network/limits/tcp/connect_timeout_seconds")) * 1000);

	NetSocket::Address addr(in_host, in_port_arg);
	Error err = _sock->connect_to_host(addr);

	if (err == OK) {
		status = STATUS_CONNECTED;
	} else if (err == ERR_BUSY) {
		status = STATUS_CONNECTING;
	} else {
		PRINT_ERROR("Connection to remote host failed!");
		disconnect_from_host();
		return FAILED;
	}

	peer_address = addr;

	return OK;
}

void StreamPeerTCP::set_no_delay(bool in_enabled) {
	RETURN_IF(_sock.is_null() || !_sock->is_open());
	_sock->set_tcp_no_delay_enabled(in_enabled);
}

IPAddress StreamPeerTCP::get_connected_host() const {
	return peer_address.ip();
}

int StreamPeerTCP::get_connected_port() const {
	return peer_address.port();
}

int StreamPeerTCP::get_local_port() const {
	NetSocket::Address addr;
	_sock->get_socket_address(&addr);
	return addr.port();
}

Error StreamPeerTCP::_connect(const String &in_address, int in_port_arg) {
	IPAddress ip;
	if (in_address.is_valid_ip_address()) {
		ip = in_address;
	} else {
		ip = IP::get_singleton()->resolve_hostname(in_address);
		if (!ip.is_valid()) {
			return ERR_CANT_RESOLVE;
		}
	}

	return connect_to_host(ip, in_port_arg);
}

void StreamPeerTCP::register_members() {
	ClassRegistry::bind_method(D_METHOD("bind", "port", "host"), &StreamPeerTCP::bind, DEFVAL("*"));
	ClassRegistry::bind_method(D_METHOD("connect_to_host", "host", "port"), &StreamPeerTCP::_connect);
	ClassRegistry::bind_method(D_METHOD("get_connected_host"), &StreamPeerTCP::get_connected_host);
	ClassRegistry::bind_method(D_METHOD("get_connected_port"), &StreamPeerTCP::get_connected_port);
	ClassRegistry::bind_method(D_METHOD("get_local_port"), &StreamPeerTCP::get_local_port);
	ClassRegistry::bind_method(D_METHOD("set_no_delay", "enabled"), &StreamPeerTCP::set_no_delay);
}
