/**************************************************************************/
/*  dtls_server_mbedtls.cpp                                               */

#include "dtls_server_mbedtls.h"

#include "packet_peer_mbed_dtls.h"

#include "core/object/class_registry.h"

Error DTLSServerMbedTLS::setup(Ref<TLSOptions> in_options) {
	RETURN_VALUE_IF(in_options.is_null() || !in_options->is_server(), ERR_INVALID_PARAMETER);
	RETURN_VALUE_IF(cookies->setup() != OK, ERR_ALREADY_IN_USE);
	tls_options = in_options;
	return OK;
}

void DTLSServerMbedTLS::stop() {
	cookies->clear();
}

Ref<PacketPeerDTLS> DTLSServerMbedTLS::take_connection(Ref<PacketPeerUDP> in_udp_peer) {
	Ref<PacketPeerMbedDTLS> out;

	RETURN_VALUE_IF(tls_options.is_null(), out);
	RETURN_VALUE_IF(in_udp_peer.is_null(), out);

	out.instantiate();
	out->accept_peer(in_udp_peer, tls_options, cookies);
	return out;
}

DTLSServer *DTLSServerMbedTLS::_create_func(bool in_notify_postinitialize) {
	return static_cast<DTLSServer *>(ClassRegistry::creator<DTLSServerMbedTLS>(in_notify_postinitialize));
}

void DTLSServerMbedTLS::initialize() {
	_create = _create_func;
	available = true;
}

void DTLSServerMbedTLS::finalize() {
	_create = nullptr;
	available = false;
}

DTLSServerMbedTLS::DTLSServerMbedTLS() {
	cookies.instantiate();
}

DTLSServerMbedTLS::~DTLSServerMbedTLS() {
	stop();
}
