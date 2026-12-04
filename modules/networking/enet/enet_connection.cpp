/**************************************************************************/
/*  enet_connection.cpp                                                   */

#include "enet_connection.h"

#include "enet_packet_peer.h"

#include "core/io/compression.h"
#include "core/io/ip.h"
#include "core/object/class_registry.h"
#include "core/variant/typed_array.h"

void ENetConnection::broadcast(enet_uint8 in_channel, ENetPacket *in_packet) {
	RETURN_IF_NULL_MSG(host, "The ENetConnection instance isn't currently active.");
	RETURN_IF_MSG(in_channel >= host->channelLimit, vformat("Unable to send packet on channel %d, max channels: %d", in_channel, (int)host->channelLimit));
	enet_host_broadcast(host, in_channel, in_packet);
}

Error ENetConnection::create_host_bound(const IPAddress &in_bind_address, int in_port_arg, int in_max_peers, int in_max_channels, int in_in_bandwidth, int in_out_bandwidth) {
	RETURN_VALUE_IF_MSG(!in_bind_address.is_valid() && !in_bind_address.is_wildcard(), ERR_INVALID_PARAMETER, "Invalid bind IP.");
	RETURN_VALUE_IF_MSG(in_port_arg < 0 || in_port_arg > 65535, ERR_INVALID_PARAMETER, "The local port number must be between 0 and 65535 (inclusive).");

	ENetAddress address;
	memset(&address, 0, sizeof(address));
	address.port = in_port_arg;
#ifdef ORBLIT_ENET
	if (in_bind_address.is_wildcard()) {
		address.wildcard = 1;
	} else {
		enet_address_set_ip(&address, in_bind_address.get_ipv6(), 16);
	}
#else
	if (in_bind_address.is_wildcard()) {
		address.host = 0;
	} else {
		RETURN_VALUE_IF(!in_bind_address.is_ipv4(), ERR_INVALID_PARAMETER);
		address.host = *(uint32_t *)in_bind_address.get_ipv4();
	}
#endif
	return _create(&address, in_max_peers, in_max_channels, in_in_bandwidth, in_out_bandwidth);
}

Error ENetConnection::create_host(int in_max_peers, int in_max_channels, int in_in_bandwidth, int in_out_bandwidth) {
	return _create(nullptr, in_max_peers, in_max_channels, in_in_bandwidth, in_out_bandwidth);
}

void ENetConnection::destroy() {
	RETURN_IF_NULL_MSG(host, "Host already destroyed.");
	for (const Ref<ENetPacketPeer> &peer : peers) {
		peer->_on_disconnect();
	}
	peers.clear();
	enet_host_destroy(host);
	host = nullptr;
}

Ref<ENetPacketPeer> ENetConnection::connect_to_host(const String &in_address, int in_port_arg, int in_channels_arg, int in_data_arg) {
	Ref<ENetPacketPeer> out;
	RETURN_VALUE_IF_NULL_MSG(host, out, "The ENetConnection instance isn't currently active.");
	RETURN_VALUE_IF_MSG(peers.size(), out, "The ENetConnection is already connected to a peer.");
	RETURN_VALUE_IF_MSG(in_port_arg < 1 || in_port_arg > 65535, out, "The remote port number must be between 1 and 65535 (inclusive).");

	IPAddress ip;
	if (in_address.is_valid_ip_address()) {
		ip = in_address;
	} else {
#ifdef ORBLIT_ENET
		ip = IP::get_singleton()->resolve_hostname(in_address);
#else
		ip = IP::get_singleton()->resolve_hostname(in_address, IP::TYPE_IPV4);
#endif
		RETURN_VALUE_IF_MSG(!ip.is_valid(), out, "Couldn't resolve the server IP address or domain name.");
	}

	ENetAddress address;
#ifdef ORBLIT_ENET
	enet_address_set_ip(&address, ip.get_ipv6(), 16);
#else
	RETURN_VALUE_IF_MSG(!ip.is_ipv4(), out, "Connecting to an IPv6 server isn't supported when using vanilla ENet. Recompile Orblit with the bundled ENet library.");
	address.host = *(uint32_t *)ip.get_ipv4();
#endif
	address.port = in_port_arg;

	// Initiate connection, allocating enough channels
	ENetPeer *peer = enet_host_connect(host, &address, in_channels_arg > 0 ? in_channels_arg : ENET_PROTOCOL_MAXIMUM_CHANNEL_COUNT, in_data_arg);

	if (peer == nullptr) {
		return nullptr;
	}
	out.instantiate(peer);
	peers.push_back(out);
	return out;
}

ENetConnection::EventType ENetConnection::_parse_event(const ENetEvent &in_event, Event &out_event) {
	switch (in_event.type) {
		case ENET_EVENT_TYPE_CONNECT: {
			if (in_event.peer->data == nullptr) {
				Ref<ENetPacketPeer> pp = heap_new(ENetPacketPeer(in_event.peer));
				peers.push_back(pp);
			}
			out_event.peer = Ref<ENetPacketPeer>((ENetPacketPeer *)in_event.peer->data);
			out_event.data = in_event.data;
			return EVENT_CONNECT;
		} break;
		case ENET_EVENT_TYPE_DISCONNECT: {
			// A peer disconnected.
			if (in_event.peer->data != nullptr) {
				Ref<ENetPacketPeer> pp = Ref<ENetPacketPeer>((ENetPacketPeer *)in_event.peer->data);
				pp->_on_disconnect();
				peers.erase(pp);
				out_event.peer = pp;
				out_event.data = in_event.data;
				return EVENT_DISCONNECT;
			}
			return EVENT_ERROR;
		} break;
		case ENET_EVENT_TYPE_RECEIVE: {
			// Packet received.
			if (in_event.peer->data != nullptr) {
				Ref<ENetPacketPeer> pp = Ref<ENetPacketPeer>((ENetPacketPeer *)in_event.peer->data);
				out_event.peer = Ref<ENetPacketPeer>((ENetPacketPeer *)in_event.peer->data);
				out_event.channel_id = in_event.channelID;
				out_event.packet = in_event.packet;
				return EVENT_RECEIVE;
			}
			return EVENT_ERROR;
		} break;
		case ENET_EVENT_TYPE_NONE:
			return EVENT_NONE;
		default:
			return EVENT_NONE;
	}
}

ENetConnection::EventType ENetConnection::service(int in_timeout, Event &out_event) {
	RETURN_VALUE_IF_NULL_MSG(host, EVENT_ERROR, "The ENetConnection instance isn't currently active.");
	RETURN_VALUE_IF(out_event.peer.is_valid(), EVENT_ERROR);

	// Drop peers that have already been disconnected.
	// NOTE: Forcibly disconnected peers (i.e. peers disconnected via
	// enet_peer_disconnect*) do not trigger DISCONNECTED events.
	List<Ref<ENetPacketPeer>>::Element *E = peers.front();
	while (E) {
		if (!E->get()->is_active()) {
			peers.erase(E->get());
		}
		E = E->next();
	}

	ENetEvent event;
	int ret = enet_host_service(host, &event, in_timeout);

	if (ret < 0) {
		return EVENT_ERROR;
	} else if (ret == 0) {
		return EVENT_NONE;
	}
	return _parse_event(event, out_event);
}

int ENetConnection::check_events(EventType &out_type_arg, Event &out_event) {
	RETURN_VALUE_IF_NULL_MSG(host, -1, "The ENetConnection instance isn't currently active.");
	ENetEvent event;
	int ret = enet_host_check_events(host, &event);
	if (ret < 0) {
		out_type_arg = EVENT_ERROR;
		return ret;
	}
	out_type_arg = _parse_event(event, out_event);
	return ret;
}

void ENetConnection::flush() {
	RETURN_IF_NULL_MSG(host, "The ENetConnection instance isn't currently active.");
	enet_host_flush(host);
}

void ENetConnection::bandwidth_limit(int in_in_bandwidth, int in_out_bandwidth) {
	RETURN_IF_NULL_MSG(host, "The ENetConnection instance isn't currently active.");
	enet_host_bandwidth_limit(host, in_in_bandwidth, in_out_bandwidth);
}

void ENetConnection::channel_limit(int in_max_channels) {
	RETURN_IF_NULL_MSG(host, "The ENetConnection instance isn't currently active.");
	enet_host_channel_limit(host, in_max_channels);
}

void ENetConnection::bandwidth_throttle() {
	RETURN_IF_NULL_MSG(host, "The ENetConnection instance isn't currently active.");
	enet_host_bandwidth_throttle(host);
}

void ENetConnection::compress(CompressionMode in_mode) {
	RETURN_IF_NULL_MSG(host, "The ENetConnection instance isn't currently active.");
	Compressor::setup(host, in_mode);
}

double ENetConnection::pop_statistic(HostStatistic in_stat) {
	RETURN_VALUE_IF_NULL_MSG(host, 0, "The ENetConnection instance isn't currently active.");
	uint32_t *ptr = nullptr;
	switch (in_stat) {
		case HOST_TOTAL_SENT_DATA:
			ptr = &(host->totalSentData);
			break;
		case HOST_TOTAL_SENT_PACKETS:
			ptr = &(host->totalSentPackets);
			break;
		case HOST_TOTAL_RECEIVED_DATA:
			ptr = &(host->totalReceivedData);
			break;
		case HOST_TOTAL_RECEIVED_PACKETS:
			ptr = &(host->totalReceivedPackets);
			break;
	}
	RETURN_VALUE_IF_NULL_MSG(ptr, 0, "Invalid statistic: " + itos(in_stat) + ".");
	uint32_t ret = *ptr;
	*ptr = 0;
	return ret;
}

int ENetConnection::get_max_channels() const {
	RETURN_VALUE_IF_NULL_MSG(host, 0, "The ENetConnection instance isn't currently active.");
	return host->channelLimit;
}

int ENetConnection::get_local_port() const {
	RETURN_VALUE_IF_NULL_MSG(host, 0, "The ENetConnection instance isn't currently active.");
	RETURN_VALUE_IF_MSG(!(host->socket), 0, "The ENetConnection instance isn't currently bound.");
	ENetAddress address;
	RETURN_VALUE_IF_MSG(enet_socket_get_address(host->socket, &address), 0, "Unable to get socket address");
	return address.port;
}

void ENetConnection::get_peers(List<Ref<ENetPacketPeer>> &out_peers) {
	for (const Ref<ENetPacketPeer> &I : peers) {
		out_peers.push_back(I);
	}
}

TypedArray<ENetPacketPeer> ENetConnection::_get_peers() {
	RETURN_VALUE_IF_NULL_MSG(host, TypedArray<ENetPacketPeer>(), "The ENetConnection instance isn't currently active.");
	TypedArray<ENetPacketPeer> out;
	for (const Ref<ENetPacketPeer> &I : peers) {
		out.push_back(I);
	}
	return out;
}

Error ENetConnection::dtls_server_setup(const Ref<TLSOptions> &in_options) {
#ifdef ORBLIT_ENET
	RETURN_VALUE_IF_NULL_MSG(host, ERR_UNCONFIGURED, "The ENetConnection instance isn't currently active.");
	RETURN_VALUE_IF(in_options.is_null() || !in_options->is_server(), ERR_INVALID_PARAMETER);
	return enet_host_dtls_server_setup(host, in_options.ptr()) ? FAILED : OK;
#else
	RETURN_VALUE_AFTER_ERROR_MSG(ERR_UNAVAILABLE, "ENet DTLS support not available in this build.");
#endif
}

void ENetConnection::refuse_new_connections(bool in_refuse) {
#ifdef ORBLIT_ENET
	RETURN_IF_NULL_MSG(host, "The ENetConnection instance isn't currently active.");
	enet_host_refuse_new_connections(host, in_refuse);
#else
	RETURN_AFTER_ERROR_MSG("ENet DTLS support not available in this build.");
#endif
}

Error ENetConnection::dtls_client_setup(const String &in_hostname, const Ref<TLSOptions> &in_options) {
#ifdef ORBLIT_ENET
	RETURN_VALUE_IF_NULL_MSG(host, ERR_UNCONFIGURED, "The ENetConnection instance isn't currently active.");
	RETURN_VALUE_IF(in_options.is_null() || in_options->is_server(), ERR_INVALID_PARAMETER);
	return enet_host_dtls_client_setup(host, in_hostname.utf8().get_data(), in_options.ptr()) ? FAILED : OK;
#else
	RETURN_VALUE_AFTER_ERROR_MSG(ERR_UNAVAILABLE, "ENet DTLS support not available in this build.");
#endif
}

Error ENetConnection::_create(ENetAddress *in_address, int in_max_peers, int in_max_channels, int in_in_bandwidth, int in_out_bandwidth) {
	RETURN_VALUE_IF_MSG(host != nullptr, ERR_ALREADY_IN_USE, "The ENetConnection instance is already active.");
	RETURN_VALUE_IF_MSG(in_max_peers < 1 || in_max_peers > 4095, ERR_INVALID_PARAMETER, "The number of clients must be set between 1 and 4095 (inclusive).");
	RETURN_VALUE_IF_MSG(in_max_channels < 0 || in_max_channels > ENET_PROTOCOL_MAXIMUM_CHANNEL_COUNT, ERR_INVALID_PARAMETER, "Invalid channel count. Must be between 0 and 255 (0 means maximum, i.e. 255)");
	RETURN_VALUE_IF_MSG(in_in_bandwidth < 0, ERR_INVALID_PARAMETER, "The incoming bandwidth limit must be greater than or equal to 0 (0 disables the limit).");
	RETURN_VALUE_IF_MSG(in_out_bandwidth < 0, ERR_INVALID_PARAMETER, "The outgoing bandwidth limit must be greater than or equal to 0 (0 disables the limit).");

	host = enet_host_create(in_address /* the address to bind the server host to */,
			in_max_peers /* allow up to in_max_peers connections */,
			in_max_channels /* allow up to in_max_channel to be used */,
			in_in_bandwidth /* limit incoming bandwidth if > 0 */,
			in_out_bandwidth /* limit outgoing bandwidth if > 0 */);

	RETURN_VALUE_IF_NULL_MSG(host, ERR_CANT_CREATE, "Couldn't create an ENet host.");
	return OK;
}

Array ENetConnection::_service(int in_timeout) {
	Event event;
	Ref<ENetPacketPeer> peer;
	EventType ret = service(in_timeout, event);
	Array out = { ret, event.peer, event.data, event.channel_id };
	if (event.packet && event.peer.is_valid()) {
		event.peer->_queue_packet(event.packet);
	}
	return out;
}

void ENetConnection::_broadcast(int in_channel, PackedByteArray in_packet, int in_flags_arg) {
	RETURN_IF_NULL_MSG(host, "The ENetConnection instance isn't currently active.");
	RETURN_IF_MSG(in_channel < 0 || in_channel > (int)host->channelLimit, "Invalid channel");
	RETURN_IF_MSG(in_flags_arg & ~ENetPacketPeer::FLAG_ALLOWED, "Invalid flags");
	ENetPacket *pkt = enet_packet_create(in_packet.ptr(), in_packet.size(), in_flags_arg);
	broadcast(in_channel, pkt);
}

void ENetConnection::socket_send(const String &in_address, int in_port_arg, const PackedByteArray &in_packet) {
	RETURN_IF_NULL_MSG(host, "The ENetConnection instance isn't currently active.");
	RETURN_IF_MSG(!(host->socket), "The ENetConnection instance isn't currently bound.");
	RETURN_IF_MSG(in_port_arg < 1 || in_port_arg > 65535, "The remote port number must be between 1 and 65535 (inclusive).");

	IPAddress ip;
	if (in_address.is_valid_ip_address()) {
		ip = in_address;
	} else {
#ifdef ORBLIT_ENET
		ip = IP::get_singleton()->resolve_hostname(in_address);
#else
		ip = IP::get_singleton()->resolve_hostname(in_address, IP::TYPE_IPV4);
#endif
		RETURN_IF_MSG(!ip.is_valid(), "Couldn't resolve the server IP address or domain name.");
	}

	ENetAddress address;
#ifdef ORBLIT_ENET
	enet_address_set_ip(&address, ip.get_ipv6(), 16);
#else
	RETURN_IF_MSG(!ip.is_ipv4(), "Connecting to an IPv6 server isn't supported when using vanilla ENet. Recompile Orblit with the bundled ENet library.");
	address.host = *(uint32_t *)ip.get_ipv4();
#endif
	address.port = in_port_arg;

	ENetBuffer enet_buffers[1];
	enet_buffers[0].data = (void *)in_packet.ptr();
	enet_buffers[0].dataLength = in_packet.size();

	enet_socket_send(host->socket, &address, enet_buffers, 1);
}

void ENetConnection::register_members() {
	ClassRegistry::bind_method(D_METHOD("create_host_bound", "bind_address", "bind_port", "max_peers", "max_channels", "in_bandwidth", "out_bandwidth"), &ENetConnection::create_host_bound, DEFVAL(32), DEFVAL(0), DEFVAL(0), DEFVAL(0));
	ClassRegistry::bind_method(D_METHOD("create_host", "max_peers", "max_channels", "in_bandwidth", "out_bandwidth"), &ENetConnection::create_host, DEFVAL(32), DEFVAL(0), DEFVAL(0), DEFVAL(0));
	ClassRegistry::bind_method(D_METHOD("destroy"), &ENetConnection::destroy);
	ClassRegistry::bind_method(D_METHOD("connect_to_host", "address", "port", "channels", "data"), &ENetConnection::connect_to_host, DEFVAL(0), DEFVAL(0));
	ClassRegistry::bind_method(D_METHOD("service", "timeout"), &ENetConnection::_service, DEFVAL(0));
	ClassRegistry::bind_method(D_METHOD("flush"), &ENetConnection::flush);
	ClassRegistry::bind_method(D_METHOD("bandwidth_limit", "in_bandwidth", "out_bandwidth"), &ENetConnection::bandwidth_limit, DEFVAL(0), DEFVAL(0));
	ClassRegistry::bind_method(D_METHOD("channel_limit", "limit"), &ENetConnection::channel_limit);
	ClassRegistry::bind_method(D_METHOD("broadcast", "channel", "packet", "flags"), &ENetConnection::_broadcast);
	ClassRegistry::bind_method(D_METHOD("compress", "mode"), &ENetConnection::compress);
	ClassRegistry::bind_method(D_METHOD("dtls_server_setup", "server_options"), &ENetConnection::dtls_server_setup);
	ClassRegistry::bind_method(D_METHOD("dtls_client_setup", "hostname", "client_options"), &ENetConnection::dtls_client_setup, DEFVAL(Ref<TLSOptions>()));
	ClassRegistry::bind_method(D_METHOD("refuse_new_connections", "refuse"), &ENetConnection::refuse_new_connections);
	ClassRegistry::bind_method(D_METHOD("pop_statistic", "statistic"), &ENetConnection::pop_statistic);
	ClassRegistry::bind_method(D_METHOD("get_max_channels"), &ENetConnection::get_max_channels);
	ClassRegistry::bind_method(D_METHOD("get_local_port"), &ENetConnection::get_local_port);
	ClassRegistry::bind_method(D_METHOD("get_peers"), &ENetConnection::_get_peers);
	ClassRegistry::bind_method(D_METHOD("socket_send", "destination_address", "destination_port", "packet"), &ENetConnection::socket_send);

	BIND_ENUM_VALUE(COMPRESS_NONE);
	BIND_ENUM_VALUE(COMPRESS_RANGE_CODER);
	BIND_ENUM_VALUE(COMPRESS_FASTLZ);
	BIND_ENUM_VALUE(COMPRESS_ZLIB);
	BIND_ENUM_VALUE(COMPRESS_ZSTD);

	BIND_ENUM_VALUE(EVENT_ERROR);
	BIND_ENUM_VALUE(EVENT_NONE);
	BIND_ENUM_VALUE(EVENT_CONNECT);
	BIND_ENUM_VALUE(EVENT_DISCONNECT);
	BIND_ENUM_VALUE(EVENT_RECEIVE);

	BIND_ENUM_VALUE(HOST_TOTAL_SENT_DATA);
	BIND_ENUM_VALUE(HOST_TOTAL_SENT_PACKETS);
	BIND_ENUM_VALUE(HOST_TOTAL_RECEIVED_DATA);
	BIND_ENUM_VALUE(HOST_TOTAL_RECEIVED_PACKETS);
}

ENetConnection::~ENetConnection() {
	if (host) {
		destroy();
	}
}

size_t ENetConnection::Compressor::enet_compress(void *context, const ENetBuffer *inBuffers, size_t inBufferCount, size_t inLimit, enet_uint8 *outData, size_t outLimit) {
	Compressor *compressor = (Compressor *)(context);

	if (size_t(compressor->src_mem.size()) < inLimit) {
		compressor->src_mem.resize(inLimit);
	}

	size_t total = inLimit;
	size_t ofs = 0;
	while (total) {
		for (size_t i = 0; i < inBufferCount; i++) {
			const size_t to_copy = MIN(total, inBuffers[i].dataLength);
			memcpy(&compressor->src_mem.write[ofs], inBuffers[i].data, to_copy);
			ofs += to_copy;
			total -= to_copy;
		}
	}

	Compression::Mode mode;

	switch (compressor->mode) {
		case COMPRESS_FASTLZ: {
			mode = Compression::MODE_FASTLZ;
		} break;
		case COMPRESS_ZLIB: {
			mode = Compression::MODE_DEFLATE;
		} break;
		case COMPRESS_ZSTD: {
			mode = Compression::MODE_ZSTD;
		} break;
		default: {
			RETURN_VALUE_AFTER_ERROR_MSG(0, vformat("Invalid ENet compression mode: %d", compressor->mode));
		}
	}

	const int64_t req_size = Compression::get_max_compressed_buffer_size(ofs, mode);
	if (compressor->dst_mem.size() < req_size) {
		compressor->dst_mem.resize(req_size);
	}
	const int64_t ret = Compression::compress(compressor->dst_mem.ptrw(), compressor->src_mem.ptr(), ofs, mode);

	if (ret < 0) {
		return 0;
	}

	const size_t ret_size = size_t(ret);
	if (ret_size > outLimit) {
		return 0; // Do not bother
	}

	memcpy(outData, compressor->dst_mem.ptr(), ret_size);

	return ret;
}

size_t ENetConnection::Compressor::enet_decompress(void *context, const enet_uint8 *inData, size_t inLimit, enet_uint8 *outData, size_t outLimit) {
	Compressor *compressor = (Compressor *)(context);
	int64_t ret = -1;
	switch (compressor->mode) {
		case COMPRESS_FASTLZ: {
			ret = Compression::decompress(outData, outLimit, inData, inLimit, Compression::MODE_FASTLZ);
		} break;
		case COMPRESS_ZLIB: {
			ret = Compression::decompress(outData, outLimit, inData, inLimit, Compression::MODE_DEFLATE);
		} break;
		case COMPRESS_ZSTD: {
			ret = Compression::decompress(outData, outLimit, inData, inLimit, Compression::MODE_ZSTD);
		} break;
		default: {
		}
	}
	if (ret < 0) {
		return 0;
	} else {
		return ret;
	}
}

void ENetConnection::Compressor::setup(ENetHost *in_host, CompressionMode in_mode) {
	RETURN_IF_NULL(in_host);
	switch (in_mode) {
		case COMPRESS_NONE: {
			enet_host_compress(in_host, nullptr);
		} break;
		case COMPRESS_RANGE_CODER: {
			enet_host_compress_with_range_coder(in_host);
		} break;
		case COMPRESS_FASTLZ:
		case COMPRESS_ZLIB:
		case COMPRESS_ZSTD: {
			Compressor *compressor = heap_new(Compressor(in_mode));
			enet_host_compress(in_host, &(compressor->enet_compressor));
		} break;
	}
}

ENetConnection::Compressor::Compressor(CompressionMode in_mode) {
	mode = in_mode;
	enet_compressor.context = this;
	enet_compressor.compress = enet_compress;
	enet_compressor.decompress = enet_decompress;
	enet_compressor.destroy = enet_compressor_destroy;
}
