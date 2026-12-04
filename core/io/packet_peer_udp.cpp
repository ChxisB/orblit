/**************************************************************************/
/*  packet_peer_udp.cpp                                                   */

#include "packet_peer_udp.h"

#include "core/io/ip.h"
#include "core/io/udp_server.h"
#include "core/object/class_registry.h"

void PacketPeerUDP::set_blocking_mode(bool in_enable) {
	blocking = in_enable;
}

void PacketPeerUDP::set_broadcast_enabled(bool in_enabled) {
	RETURN_IF(udp_server);
	broadcast = in_enabled;
	if (_sock.is_valid() && _sock->is_open()) {
		_sock->set_broadcasting_enabled(in_enabled);
	}
}

Error PacketPeerUDP::join_multicast_group(IPAddress in_multi_address, const String &in_if_name) {
	RETURN_VALUE_IF(udp_server, ERR_LOCKED);
	RETURN_VALUE_IF(_sock.is_null(), ERR_UNAVAILABLE);
	RETURN_VALUE_IF(!in_multi_address.is_valid(), ERR_INVALID_PARAMETER);

	if (!_sock->is_open()) {
		IP::Type ip_type = in_multi_address.is_ipv4() ? IP::TYPE_IPV4 : IP::TYPE_IPV6;
		Error err = _sock->open(NetSocket::Family::INET, NetSocket::TYPE_UDP, ip_type);
		RETURN_VALUE_IF(err != OK, err);
		_sock->set_blocking_enabled(false);
		_sock->set_broadcasting_enabled(broadcast);
	}
	return _sock->join_multicast_group(in_multi_address, in_if_name);
}

Error PacketPeerUDP::leave_multicast_group(IPAddress in_multi_address, const String &in_if_name) {
	RETURN_VALUE_IF(udp_server, ERR_LOCKED);
	RETURN_VALUE_IF(_sock.is_null(), ERR_UNAVAILABLE);
	RETURN_VALUE_IF(!_sock->is_open(), ERR_UNCONFIGURED);
	return _sock->leave_multicast_group(in_multi_address, in_if_name);
}

String PacketPeerUDP::_get_packet_ip() const {
	return String(get_packet_address());
}

Error PacketPeerUDP::_set_dest_address(const String &in_address, int in_port_arg) {
	IPAddress ip;
	if (in_address.is_valid_ip_address()) {
		ip = in_address;
	} else {
		ip = IP::get_singleton()->resolve_hostname(in_address);
		if (!ip.is_valid()) {
			return ERR_CANT_RESOLVE;
		}
	}

	set_dest_address(ip, in_port_arg);
	return OK;
}

int PacketPeerUDP::get_available_packet_count() const {
	// TODO we should deprecate this, and expose poll instead!
	Error err = const_cast<PacketPeerUDP *>(this)->_poll();
	if (err != OK) {
		return -1;
	}

	return queue_count;
}

Error PacketPeerUDP::get_packet(const uint8_t **out_buffer_arg, int &out_buffer_size) {
	RETURN_IF_ERROR(_poll());
	if (queue_count == 0) {
		return ERR_UNAVAILABLE;
	}

	/* Bogus GCC warning here:
	 * In member function 'int RingBuffer<T>::read(T*, int, bool) [with T = unsigned char]',
	 *     inlined from 'virtual Error PacketPeerUDP::get_packet(const uint8_t**, int&)' at core/io/packet_peer_udp.cpp:112:9,
	 *     inlined from 'virtual Error PacketPeerUDP::get_packet(const uint8_t**, int&)' at core/io/packet_peer_udp.cpp:99:7:
	 * Error: ./core/ring_buffer.h:68:46: error: writing 1 byte into a region of size 0 [-Werror=stringop-overflow=]
	 *   68 |                                 in_buf_arg[dst++] = read[pos + i];
	 *      |                                 ~~~~~~~~~~~~~^~~~~~~
	 */
	ORBLIT_GCC_WARNING_PUSH
	ORBLIT_GCC_PRAGMA(GCC diagnostic warning "-Wstringop-overflow=0") // Can't "ignore" this for some reason.

	uint32_t size = 0;
	uint8_t ipv6[16] = {};
	rb.read(ipv6, 16, true);
	packet_ip.set_ipv6(ipv6);
	rb.read((uint8_t *)&packet_port, 4, true);
	rb.read((uint8_t *)&size, 4, true);
	rb.read(packet_buffer, size, true);
	--queue_count;
	*out_buffer_arg = packet_buffer;
	out_buffer_size = size;

	ORBLIT_GCC_WARNING_POP

	return OK;
}

Error PacketPeerUDP::put_packet(const uint8_t *in_buffer_arg, int in_buffer_size) {
	RETURN_VALUE_IF(_sock.is_null(), ERR_UNAVAILABLE);
	RETURN_VALUE_IF(!peer_addr.is_valid(), ERR_UNCONFIGURED);

	Error err;
	int sent = -1;

	if (!_sock->is_open()) {
		IP::Type ip_type = peer_addr.is_ipv4() ? IP::TYPE_IPV4 : IP::TYPE_IPV6;
		err = _sock->open(NetSocket::Family::INET, NetSocket::TYPE_UDP, ip_type);
		RETURN_VALUE_IF(err != OK, err);
		_sock->set_blocking_enabled(false);
		_sock->set_broadcasting_enabled(broadcast);
	}

	do {
		if (connected && !udp_server) {
			err = _sock->send(in_buffer_arg, in_buffer_size, sent);
		} else {
			err = _sock->sendto(in_buffer_arg, in_buffer_size, sent, peer_addr, peer_port);
		}
		if (err != OK) {
			if (err != ERR_BUSY) {
				return FAILED;
			} else if (!blocking) {
				return ERR_BUSY;
			}
			// Keep trying to send full packet
			continue;
		}
		return OK;

	} while (sent != in_buffer_size);

	return OK;
}

int PacketPeerUDP::get_max_packet_size() const {
	return 512; // uhm maybe not
}

Error PacketPeerUDP::bind(int in_port_arg, const IPAddress &in_bind_address, int in_recv_buffer_size) {
	RETURN_VALUE_IF(_sock.is_null(), ERR_UNAVAILABLE);
	RETURN_VALUE_IF(_sock->is_open(), ERR_ALREADY_IN_USE);
	RETURN_VALUE_IF(!in_bind_address.is_valid() && !in_bind_address.is_wildcard(), ERR_INVALID_PARAMETER);
	RETURN_VALUE_IF_MSG(in_port_arg < 0 || in_port_arg > 65535, ERR_INVALID_PARAMETER, "The local port number must be between 0 and 65535 (inclusive).");

	Error err;
	IP::Type ip_type = IP::TYPE_ANY;

	if (in_bind_address.is_valid()) {
		ip_type = in_bind_address.is_ipv4() ? IP::TYPE_IPV4 : IP::TYPE_IPV6;
	}

	err = _sock->open(NetSocket::Family::INET, NetSocket::TYPE_UDP, ip_type);

	if (err != OK) {
		return ERR_CANT_CREATE;
	}

	_sock->set_blocking_enabled(false);
	_sock->set_broadcasting_enabled(broadcast);
	NetSocket::Address addr(in_bind_address, in_port_arg);
	err = _sock->bind(addr);

	if (err != OK) {
		_sock->close();
		return err;
	}
	rb.resize(Math::nearest_shift((uint32_t)in_recv_buffer_size));
	return OK;
}

Error PacketPeerUDP::connect_shared_socket(Ref<NetSocket> in_sock, IPAddress in_ip, uint16_t in_port_arg, UDPServer *in_server) {
	udp_server = in_server;
	connected = true;
	_sock = in_sock;
	peer_addr = in_ip;
	peer_port = in_port_arg;
	packet_ip = peer_addr;
	packet_port = peer_port;
	return OK;
}

void PacketPeerUDP::disconnect_shared_socket() {
	udp_server = nullptr;
	_sock = Ref<NetSocket>(NetSocket::create());
	close();
}

Error PacketPeerUDP::connect_to_host(const IPAddress &in_host, int in_port_arg) {
	RETURN_VALUE_IF(udp_server, ERR_LOCKED);
	RETURN_VALUE_IF(_sock.is_null(), ERR_UNAVAILABLE);
	RETURN_VALUE_IF(!in_host.is_valid(), ERR_INVALID_PARAMETER);
	RETURN_VALUE_IF_MSG(in_port_arg < 1 || in_port_arg > 65535, ERR_INVALID_PARAMETER, "The remote port number must be between 1 and 65535 (inclusive).");

	Error err;

	if (!_sock->is_open()) {
		IP::Type ip_type = in_host.is_ipv4() ? IP::TYPE_IPV4 : IP::TYPE_IPV6;
		err = _sock->open(NetSocket::Family::INET, NetSocket::TYPE_UDP, ip_type);
		RETURN_VALUE_IF(err != OK, ERR_CANT_OPEN);
		_sock->set_blocking_enabled(false);
	}

	NetSocket::Address addr(in_host, in_port_arg);
	err = _sock->connect_to_host(addr);

	// I see no reason why we should get ERR_BUSY (wouldblock/eagain) here.
	// This is UDP, so connect is only used to tell the OS to which socket
	// it should deliver packets when multiple are bound on the same address/port.
	if (err != OK) {
		close();
		RETURN_VALUE_AFTER_ERROR_MSG(FAILED, "Unable to connect");
	}

	connected = true;

	peer_addr = in_host;
	peer_port = in_port_arg;

	// Flush any packet we might still have in queue.
	rb.clear();
	return OK;
}

bool PacketPeerUDP::is_socket_connected() const {
	return connected;
}

void PacketPeerUDP::close() {
	if (udp_server) {
		udp_server->remove_peer(peer_addr, peer_port);
		udp_server = nullptr;
		_sock = Ref<NetSocket>(NetSocket::create());
	} else if (_sock.is_valid()) {
		_sock->close();
	}
	rb.resize(16);
	queue_count = 0;
	connected = false;
}

Error PacketPeerUDP::wait() {
	RETURN_VALUE_IF(_sock.is_null(), ERR_UNAVAILABLE);
	return _sock->poll(NetSocket::POLL_TYPE_IN, -1);
}

Error PacketPeerUDP::_poll() {
	RETURN_VALUE_IF(_sock.is_null(), ERR_UNAVAILABLE);

	if (!_sock->is_open()) {
		return FAILED;
	}
	if (udp_server) {
		return OK; // Handled by UDPServer.
	}

	Error err;
	int read;
	IPAddress ip;
	uint16_t port;

	while (true) {
		if (connected) {
			err = _sock->recv(recv_buffer, sizeof(recv_buffer), read);
			ip = peer_addr;
			port = peer_port;
		} else {
			err = _sock->recvfrom(recv_buffer, sizeof(recv_buffer), read, ip, port);
		}

		if (err != OK) {
			if (err == ERR_BUSY) {
				break;
			}
			return FAILED;
		}

		err = store_packet(ip, port, recv_buffer, read);
#ifdef TOOLS_ENABLED
		if (err != OK) {
			PRINT_WARNING("Buffer full, dropping packets!");
		}
#endif
	}

	return OK;
}

Error PacketPeerUDP::store_packet(IPAddress in_ip, uint32_t in_port_arg, uint8_t *in_buf_arg, int in_buf_size_arg) {
	if (rb.space_left() < in_buf_size_arg + 24) {
		return ERR_OUT_OF_MEMORY;
	}
	rb.write(in_ip.get_ipv6(), 16);
	rb.write((uint8_t *)&in_port_arg, 4);
	rb.write((uint8_t *)&in_buf_size_arg, 4);
	rb.write(in_buf_arg, in_buf_size_arg);
	++queue_count;
	return OK;
}

bool PacketPeerUDP::is_bound() const {
	return _sock.is_valid() && _sock->is_open();
}

IPAddress PacketPeerUDP::get_packet_address() const {
	return packet_ip;
}

int PacketPeerUDP::get_packet_port() const {
	return packet_port;
}

int PacketPeerUDP::get_local_port() const {
	NetSocket::Address addr;
	_sock->get_socket_address(&addr);
	return addr.port();
}

void PacketPeerUDP::set_dest_address(const IPAddress &in_address, int in_port_arg) {
	RETURN_IF_MSG(connected, "Destination address cannot be set for connected sockets");
	peer_addr = in_address;
	peer_port = in_port_arg;
}

void PacketPeerUDP::register_members() {
	ClassRegistry::bind_method(D_METHOD("bind", "port", "bind_address", "recv_buf_size"), &PacketPeerUDP::bind, DEFVAL("*"), DEFVAL(65536));
	ClassRegistry::bind_method(D_METHOD("close"), &PacketPeerUDP::close);
	ClassRegistry::bind_method(D_METHOD("wait"), &PacketPeerUDP::wait);
	ClassRegistry::bind_method(D_METHOD("is_bound"), &PacketPeerUDP::is_bound);
	ClassRegistry::bind_method(D_METHOD("connect_to_host", "host", "port"), &PacketPeerUDP::connect_to_host);
	ClassRegistry::bind_method(D_METHOD("is_socket_connected"), &PacketPeerUDP::is_socket_connected);
	ClassRegistry::bind_method(D_METHOD("get_packet_ip"), &PacketPeerUDP::_get_packet_ip);
	ClassRegistry::bind_method(D_METHOD("get_packet_port"), &PacketPeerUDP::get_packet_port);
	ClassRegistry::bind_method(D_METHOD("get_local_port"), &PacketPeerUDP::get_local_port);
	ClassRegistry::bind_method(D_METHOD("set_dest_address", "host", "port"), &PacketPeerUDP::_set_dest_address);
	ClassRegistry::bind_method(D_METHOD("set_broadcast_enabled", "enabled"), &PacketPeerUDP::set_broadcast_enabled);
	ClassRegistry::bind_method(D_METHOD("join_multicast_group", "multicast_address", "interface_name"), &PacketPeerUDP::join_multicast_group);
	ClassRegistry::bind_method(D_METHOD("leave_multicast_group", "multicast_address", "interface_name"), &PacketPeerUDP::leave_multicast_group);
}

PacketPeerUDP::PacketPeerUDP() :
		_sock(Ref<NetSocket>(NetSocket::create())) {
	rb.resize(16);
}

PacketPeerUDP::~PacketPeerUDP() {
	close();
}
