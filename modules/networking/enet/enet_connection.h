/**************************************************************************/
/*  enet_connection.h                                                     */

#pragma once

#include "enet_packet_peer.h"

#include "core/crypto/crypto.h"
#include "core/object/ref_counted.h"

#include <enet/enet.h>

template <typename T>
class TypedArray;

class ENetConnection : public RefCounted {
	ORBLIT_CLASS(ENetConnection, RefCounted);

public:
	enum CompressionMode {
		COMPRESS_NONE = 0,
		COMPRESS_RANGE_CODER,
		COMPRESS_FASTLZ,
		COMPRESS_ZLIB,
		COMPRESS_ZSTD,
	};

	enum HostStatistic {
		HOST_TOTAL_SENT_DATA,
		HOST_TOTAL_SENT_PACKETS,
		HOST_TOTAL_RECEIVED_DATA,
		HOST_TOTAL_RECEIVED_PACKETS,
	};

	enum EventType {
		EVENT_ERROR = -1,
		EVENT_NONE = 0,
		EVENT_CONNECT,
		EVENT_DISCONNECT,
		EVENT_RECEIVE,
	};

	struct Event {
		Ref<ENetPacketPeer> peer;
		enet_uint8 channel_id = 0;
		enet_uint32 data = 0;
		ENetPacket *packet = nullptr;
	};

protected:
	static void register_members();

private:
	ENetHost *host = nullptr;
	List<Ref<ENetPacketPeer>> peers;

	EventType _parse_event(const ENetEvent &in_event, Event &out_event);
	Error _create(ENetAddress *in_address, int in_max_peers, int in_max_channels, int in_in_bandwidth, int in_out_bandwidth);
	Array _service(int in_timeout = 0);
	void _broadcast(int in_channel, PackedByteArray in_packet, int in_flags_arg);
	TypedArray<ENetPacketPeer> _get_peers();

	class Compressor {
	private:
		CompressionMode mode = COMPRESS_NONE;
		Vector<uint8_t> src_mem;
		Vector<uint8_t> dst_mem;
		ENetCompressor enet_compressor;

		Compressor(CompressionMode mode);

		static size_t enet_compress(void *context, const ENetBuffer *inBuffers, size_t inBufferCount, size_t inLimit, enet_uint8 *outData, size_t outLimit);
		static size_t enet_decompress(void *context, const enet_uint8 *inData, size_t inLimit, enet_uint8 *outData, size_t outLimit);
		static void enet_compressor_destroy(void *context) {
			heap_delete((Compressor *)context);
		}

	public:
		static void setup(ENetHost *in_host, CompressionMode in_mode);
	};

public:
	void broadcast(enet_uint8 in_channel, ENetPacket *in_packet);
	void socket_send(const String &in_address, int in_port_arg, const PackedByteArray &in_packet);
	Error create_host_bound(const IPAddress &in_bind_address = IPAddress("*"), int in_port_arg = 0, int in_max_peers = 32, int in_max_channels = 0, int in_in_bandwidth = 0, int in_out_bandwidth = 0);
	Error create_host(int in_max_peers = 32, int in_max_channels = 0, int in_in_bandwidth = 0, int in_out_bandwidth = 0);
	void destroy();
	Ref<ENetPacketPeer> connect_to_host(const String &in_address, int in_port_arg, int in_channels_arg, int in_data_arg = 0);
	EventType service(int in_timeout, Event &out_event);
	int check_events(EventType &out_type_arg, Event &out_event);
	void flush();
	void bandwidth_limit(int in_in_bandwidth = 0, int in_out_bandwidth = 0);
	void channel_limit(int in_max_channels);
	void bandwidth_throttle();
	void compress(CompressionMode in_mode);
	double pop_statistic(HostStatistic in_stat);
	int get_max_channels() const;

	// Extras
	void get_peers(List<Ref<ENetPacketPeer>> &out_peers);
	int get_local_port() const;

	// Orblit additions
	Error dtls_server_setup(const Ref<TLSOptions> &in_options);
	Error dtls_client_setup(const String &in_hostname, const Ref<TLSOptions> &in_options);
	void refuse_new_connections(bool in_refuse);

	ENetConnection() {}
	~ENetConnection();
};

DECLARE_VARIANT_ENUM(ENetConnection::CompressionMode);
DECLARE_VARIANT_ENUM(ENetConnection::EventType);
DECLARE_VARIANT_ENUM(ENetConnection::HostStatistic);
