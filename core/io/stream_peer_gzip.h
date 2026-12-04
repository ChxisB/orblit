/**************************************************************************/
/*  stream_peer_gzip.h                                                    */

#pragma once

#include "core/containers/ring_buffer.h"
#include "core/io/stream_peer.h"

class StreamPeerGZIP : public StreamPeer {
	ORBLIT_CLASS(StreamPeerGZIP, StreamPeer);

private:
	void *ctx = nullptr; // Will hold our z_stream instance.
	bool compressing = true;

	RingBuffer<uint8_t> rb;
	Vector<uint8_t> buffer;

	Error _process(uint8_t *in_dst, int in_dst_size, const uint8_t *in_src, int in_src_size, int &out_consumed, int &out_out, bool in_close = false);
	void _close();
	Error _start(bool in_compress, bool in_is_deflate, int in_buffer_size = 65535);

protected:
	static void register_members();

public:
	Error start_compression(bool in_is_deflate, int in_buffer_size = 65535);
	Error start_decompression(bool in_is_deflate, int in_buffer_size = 65535);

	Error finish();
	void clear();

	virtual Error put_data(const uint8_t *in_data_arg, int in_bytes_arg) override;
	virtual Error put_partial_data(const uint8_t *in_data_arg, int in_bytes_arg, int &out_sent) override;

	virtual Error get_data(uint8_t *in_buffer_arg, int in_bytes_arg) override;
	virtual Error get_partial_data(uint8_t *in_buffer_arg, int in_bytes_arg, int &out_received) override;

	virtual int get_available_bytes() const override;

	~StreamPeerGZIP();
};
