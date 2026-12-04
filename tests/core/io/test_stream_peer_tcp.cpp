/**************************************************************************/
/*  test_stream_peer_tcp.cpp                                              */

#include "tests/test_macros.h"

TEST_FORCE_LINK(test_stream_peer_tcp)

#include "core/io/net_socket.h"
#include "core/io/stream_peer_tcp.h"

namespace TestStreamPeerTCP {

class MockNetSocket : public NetSocket {
	ORBLIT_SOFTCLASS(MockNetSocket, NetSocket);

public:
	static void make_default();
	static void cleanup();

	virtual Error open(Family in_family, Type in_type_arg, IP::Type &ip_type) override;
	virtual void close() override;
	virtual Error bind(Address in_addr_arg) override;
	virtual Error listen(int in_max_pending) override;
	virtual Error connect_to_host(Address in_addr_arg) override;
	virtual Error poll(PollType in_type_arg, int timeout) const override;
	virtual Error recv(uint8_t *in_buffer_arg, int in_len_arg, int &out_read) override;
	virtual Error recvfrom(uint8_t *in_buffer_arg, int in_len_arg, int &out_read, IPAddress &out_ip, uint16_t &out_port, bool in_peek) override;
	virtual Error send(const uint8_t *in_buffer_arg, int in_len_arg, int &out_sent) override;
	virtual Error sendto(const uint8_t *in_buffer_arg, int in_len_arg, int &out_sent, IPAddress in_ip, uint16_t in_port_arg) override;
	virtual Ref<NetSocket> accept(Address &out_addr_arg) override;

	virtual bool is_open() const override;
	virtual int get_available_bytes() const override;
	virtual Error get_socket_address(Address *out_ip) const override;

	virtual Error set_broadcasting_enabled(bool in_enabled) override;
	virtual void set_blocking_enabled(bool in_enabled) override;
	virtual void set_ipv6_only_enabled(bool in_enabled) override;
	virtual void set_tcp_no_delay_enabled(bool in_enabled) override;
	virtual void set_reuse_address_enabled(bool in_enabled) override;
	virtual Error join_multicast_group(const IPAddress &in_multi_address, const String &in_if_name) override;
	virtual Error leave_multicast_group(const IPAddress &in_multi_address, const String &in_if_name) override;

	Address host_addr;
	Address dest_ip;
	bool blocking_enabled = true;

	// Helper methods for testing.
	void _set_available_bytes(int in_available_bytes);
	void _set_send_data(uint8_t *in_sent_data);
	void _set_recv_data(uint8_t *in_recv_data);

	MockNetSocket();
	~MockNetSocket() override;

protected:
	static Ref<NetSocket> _create_func();

private:
	bool _is_open = false;
	int _available_bytes = 0;
	uint8_t *_sent_data = nullptr;
	uint8_t *_recv_data = nullptr;
};

Ref<NetSocket> MockNetSocket::_create_func() {
	return heap_new(MockNetSocket);
}

void MockNetSocket::_set_available_bytes(int in_available_bytes) {
	_available_bytes = in_available_bytes;
}

void MockNetSocket::_set_send_data(uint8_t *in_sent_data) {
	_sent_data = in_sent_data;
}

void MockNetSocket::_set_recv_data(uint8_t *in_recv_data) {
	_recv_data = in_recv_data;
}

void MockNetSocket::make_default() {
	RETURN_IF(_create != nullptr);

	_create = _create_func;
}

void MockNetSocket::cleanup() {
	RETURN_IF_NULL(_create);

	_create = nullptr;
}

Error MockNetSocket::open(Family in_family, Type in_type_arg, IP::Type &ip_type) {
	_is_open = true;
	return OK;
}

void MockNetSocket::close() {
	_is_open = false;
}

Error MockNetSocket::bind(Address in_addr_arg) {
	host_addr = in_addr_arg;
	return OK;
}

Error MockNetSocket::listen(int in_max_pending) {
	return OK;
}

Error MockNetSocket::connect_to_host(Address in_addr_arg) {
	dest_ip = in_addr_arg;
	return OK;
}

Error MockNetSocket::poll(PollType in_type_arg, int timeout) const {
	return OK;
}

Error MockNetSocket::recv(uint8_t *in_buffer_arg, int in_len_arg, int &out_read) {
	// Receives one byte of _recv_data on each invocation.
	in_buffer_arg[0] = _recv_data[0];
	_recv_data += 1;
	out_read = 1;
	return OK;
}

Error MockNetSocket::recvfrom(uint8_t *in_buffer_arg, int in_len_arg, int &out_read, IPAddress &out_ip, uint16_t &out_port, bool in_peek = false) {
	return OK;
}

Error MockNetSocket::send(const uint8_t *in_buffer_arg, int in_len_arg, int &out_sent) {
	// Sends one byte to _sent_data on each invocation.
	_sent_data[0] = in_buffer_arg[0];
	_sent_data += 1;
	out_sent = 1;
	return OK;
}

Error MockNetSocket::sendto(const uint8_t *in_buffer_arg, int in_len_arg, int &out_sent, IPAddress in_ip, uint16_t in_port_arg) {
	return OK;
}

Ref<NetSocket> MockNetSocket::accept(Address &out_ip) {
	return this;
}

bool MockNetSocket::is_open() const {
	return _is_open;
}

int MockNetSocket::get_available_bytes() const {
	return _available_bytes;
}

Error MockNetSocket::get_socket_address(Address *out_ip) const {
	return OK;
}

Error MockNetSocket::set_broadcasting_enabled(bool in_enabled) {
	return OK;
}

void MockNetSocket::set_blocking_enabled(bool in_enabled) {
	blocking_enabled = in_enabled;
}

void MockNetSocket::set_ipv6_only_enabled(bool in_enabled) {}

void MockNetSocket::set_tcp_no_delay_enabled(bool in_enabled) {}

void MockNetSocket::set_reuse_address_enabled(bool in_enabled) {}

Error MockNetSocket::join_multicast_group(const IPAddress &in_multi_address, const String &in_if_name) {
	return OK;
}

Error MockNetSocket::leave_multicast_group(const IPAddress &in_multi_address, const String &in_if_name) {
	return OK;
}

MockNetSocket::MockNetSocket() {}

MockNetSocket::~MockNetSocket() {}

TEST_CASE("[StreamPeerTCP] Basics") {
	Ref<MockNetSocket> ns;
	ns.instantiate();
	Ref<StreamPeerTCP> spt;
	spt.instantiate();
	NetSocket::Address peer_ip = NetSocket::Address(IPAddress("127.0.1.1"), 5678);
	spt->accept_socket(ns, peer_ip);
	REQUIRE(ns->blocking_enabled == false);

	SUBCASE("Invalid port numbers returns an Error") {
		MUTE_ERROR_PRINTING;
		Error negative_ret = spt->bind(-901, IPAddress("127.0.2.1"));
		REQUIRE(negative_ret != OK);

		Error too_high_ret = spt->bind(70000, IPAddress("127.0.3.1"));
		REQUIRE(too_high_ret != OK);
		UNMUTE_ERROR_PRINTING;
	}

	SUBCASE("Invoking bind calls opens and binds NetSocket") {
		int bind_port = 7890;
		IPAddress bind_ip = IPAddress("127.0.4.1");
		Error bind_ret = spt->bind(bind_port, bind_ip);
		REQUIRE(bind_ret == OK);
		REQUIRE(ns->is_open() == true);
		REQUIRE(ns->host_addr.ip() == bind_ip);
		REQUIRE(ns->host_addr.port() == bind_port);
	}

	SUBCASE("Invoking disconnect_from_host closes NetSocket") {
		spt->disconnect_from_host();
		REQUIRE(ns->is_open() == false);
	}
}

TEST_CASE("[StreamPeerTCP] Poll") {
	Ref<MockNetSocket> ns;
	ns.instantiate();
	Ref<StreamPeerTCP> spt;
	spt.instantiate();
	IPAddress peer_ip = IPAddress("127.2.2.2");
	int peer_port = 45878;
	spt->accept_socket(ns, NetSocket::Address(peer_ip, peer_port));
	IPAddress bind_ip = IPAddress("127.0.0.1");
	int bind_port = 9043;
	Error bind_ret = spt->bind(bind_port, bind_ip);
	REQUIRE(bind_ret == OK);
	ns->_set_available_bytes(100);

	SUBCASE("Unconnected status causes connect_to_host") {
		Error poll_ret = spt->poll();
		REQUIRE(poll_ret == OK);
		REQUIRE(spt->get_status() == StreamPeerTCP::STATUS_CONNECTED);
		REQUIRE(ns->is_open() == true);
	}

	SUBCASE("FIN causes disconnect_from_host") {
		// This is the condition for FIN.
		ns->_set_available_bytes(0);
		Error fin_ret = spt->poll();
		REQUIRE(fin_ret == OK);
		REQUIRE(ns->is_open() == false);
	}
}

TEST_CASE("[StreamPeerTCP] Data") {
	Ref<MockNetSocket> ns;
	ns.instantiate();
	Ref<StreamPeerTCP> spt;
	spt.instantiate();
	IPAddress peer_ip = IPAddress("127.5.4.3");
	int peer_port = 8908;
	spt->accept_socket(ns, NetSocket::Address(peer_ip, peer_port));
	IPAddress bind_ip = IPAddress("127.0.0.1");
	int bind_port = 2039;
	Error bind_ret = spt->bind(bind_port, bind_ip);
	REQUIRE(bind_ret == OK);

	SUBCASE("Invoking put_data on an ascii-encoded stream") {
		const String expected = "hello, world";
		Vector<uint8_t> send_data;
		send_data.resize_initialized(expected.length());
		ns->_set_send_data(send_data.ptrw());
		REQUIRE_EQ(spt->put_data(expected.to_ascii_buffer().ptrw(), expected.length()), Error::OK);
		CHECK_EQ(send_data, expected.to_ascii_buffer());
	}

	SUBCASE("Invoking get_data on an ascii-encoded stream") {
		const String expected = "I - too - say hello!";
		Vector<uint8_t> recv_data = expected.to_ascii_buffer();
		ns->_set_recv_data(recv_data.ptrw());
		Vector<uint8_t> in_data;
		in_data.resize(expected.length());
		REQUIRE_EQ(spt->get_data(in_data.ptrw(), expected.length()), Error::OK);
		CHECK_EQ(in_data, expected.to_ascii_buffer());
	}
}

} // namespace TestStreamPeerTCP
