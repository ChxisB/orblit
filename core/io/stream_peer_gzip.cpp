/**************************************************************************/
/*  stream_peer_gzip.cpp                                                  */

#include "core/io/stream_peer_gzip.h"

#include "core/io/zip_io.h"
#include "core/object/class_registry.h"

#include <zlib.h>

void StreamPeerGZIP::register_members() {
	ClassRegistry::bind_method(D_METHOD("start_compression", "use_deflate", "buffer_size"), &StreamPeerGZIP::start_compression, DEFVAL(false), DEFVAL(65535));
	ClassRegistry::bind_method(D_METHOD("start_decompression", "use_deflate", "buffer_size"), &StreamPeerGZIP::start_decompression, DEFVAL(false), DEFVAL(65535));
	ClassRegistry::bind_method(D_METHOD("finish"), &StreamPeerGZIP::finish);
	ClassRegistry::bind_method(D_METHOD("clear"), &StreamPeerGZIP::clear);
}

StreamPeerGZIP::~StreamPeerGZIP() {
	_close();
}

void StreamPeerGZIP::_close() {
	if (ctx) {
		z_stream *strm = (z_stream *)ctx;
		if (compressing) {
			deflateEnd(strm);
		} else {
			inflateEnd(strm);
		}
		heap_free(strm);
		ctx = nullptr;
	}
}

void StreamPeerGZIP::clear() {
	_close();
	rb.clear();
	buffer.clear();
}

Error StreamPeerGZIP::start_compression(bool in_is_deflate, int in_buffer_size) {
	return _start(true, in_is_deflate, in_buffer_size);
}

Error StreamPeerGZIP::start_decompression(bool in_is_deflate, int in_buffer_size) {
	return _start(false, in_is_deflate, in_buffer_size);
}

Error StreamPeerGZIP::_start(bool in_compress, bool in_is_deflate, int in_buffer_size) {
	RETURN_VALUE_IF(ctx != nullptr, ERR_ALREADY_IN_USE);
	RETURN_VALUE_IF_MSG(in_buffer_size <= 0, ERR_INVALID_PARAMETER, "Invalid buffer size. It should be a positive integer.");
	clear();
	compressing = in_compress;
	rb.resize(Math::nearest_shift(uint32_t(in_buffer_size - 1)));
	buffer.resize(1024);

	// Create ctx.
	ctx = heap_alloc(sizeof(z_stream));
	z_stream &strm = *(z_stream *)ctx;
	strm.next_in = Z_NULL;
	strm.avail_in = 0;
	strm.zalloc = zipio_alloc;
	strm.zfree = zipio_free;
	strm.opaque = Z_NULL;
	int window_bits = in_is_deflate ? 15 : (15 + 16);
	int err = Z_OK;
	int level = Z_DEFAULT_COMPRESSION;
	if (compressing) {
		err = deflateInit2(&strm, level, Z_DEFLATED, window_bits, 8, Z_DEFAULT_STRATEGY);
	} else {
		err = inflateInit2(&strm, window_bits);
	}
	RETURN_VALUE_IF(err != Z_OK, FAILED);
	return OK;
}

Error StreamPeerGZIP::_process(uint8_t *in_dst, int in_dst_size, const uint8_t *in_src, int in_src_size, int &out_consumed, int &out_out, bool in_close) {
	RETURN_VALUE_IF_NULL(ctx, ERR_UNCONFIGURED);
	z_stream &strm = *(z_stream *)ctx;
	strm.avail_in = in_src_size;
	strm.avail_out = in_dst_size;
	strm.next_in = (Bytef *)in_src;
	strm.next_out = (Bytef *)in_dst;
	int flush = in_close ? Z_FINISH : Z_NO_FLUSH;
	if (compressing) {
		int err = deflate(&strm, flush);
		RETURN_VALUE_IF(err != (in_close ? Z_STREAM_END : Z_OK), FAILED);
	} else {
		int err = inflate(&strm, flush);
		RETURN_VALUE_IF(err != Z_OK && err != Z_STREAM_END, FAILED);
	}
	out_out = in_dst_size - strm.avail_out;
	out_consumed = in_src_size - strm.avail_in;
	return OK;
}

Error StreamPeerGZIP::put_data(const uint8_t *in_data_arg, int in_bytes_arg) {
	int wrote = 0;
	RETURN_IF_ERROR(put_partial_data(in_data_arg, in_bytes_arg, wrote));
	RETURN_VALUE_IF(in_bytes_arg != wrote, ERR_OUT_OF_MEMORY);
	return OK;
}

Error StreamPeerGZIP::put_partial_data(const uint8_t *in_data_arg, int in_bytes_arg, int &out_sent) {
	RETURN_VALUE_IF_NULL(ctx, ERR_UNCONFIGURED);
	RETURN_VALUE_IF(in_bytes_arg < 0, ERR_INVALID_PARAMETER);

	// Ensure we have enough space in temporary buffer.
	if (buffer.size() < in_bytes_arg) {
		buffer.resize(in_bytes_arg);
	}

	out_sent = 0;
	while (out_sent < in_bytes_arg && rb.space_left() > 1024) { // Keep the ring buffer size meaningful.
		int sent = 0;
		int to_write = 0;
		// Compress or decompress
		RETURN_IF_ERROR(_process(buffer.ptrw(), MIN(buffer.size(), rb.space_left()), in_data_arg + out_sent, in_bytes_arg - out_sent, sent, to_write));
		// When decompressing, we might need to do another round.
		out_sent += sent;

		// We can't write more than this buffer is full.
		if (sent == 0 && to_write == 0) {
			return OK;
		}
		if (to_write) {
			// Copy to ring buffer.
			int wrote = rb.write(buffer.ptr(), to_write);
			RETURN_VALUE_IF(wrote != to_write, ERR_BUG);
		}
	}
	return OK;
}

Error StreamPeerGZIP::get_data(uint8_t *in_buffer_arg, int in_bytes_arg) {
	int received = 0;
	RETURN_IF_ERROR(get_partial_data(in_buffer_arg, in_bytes_arg, received));
	RETURN_VALUE_IF(in_bytes_arg != received, ERR_UNAVAILABLE);
	return OK;
}

Error StreamPeerGZIP::get_partial_data(uint8_t *in_buffer_arg, int in_bytes_arg, int &out_received) {
	RETURN_VALUE_IF(in_bytes_arg < 0, ERR_INVALID_PARAMETER);

	out_received = MIN(in_bytes_arg, rb.data_left());
	if (out_received == 0) {
		return OK;
	}
	int received = rb.read(in_buffer_arg, out_received);
	RETURN_VALUE_IF(received != out_received, ERR_BUG);
	return OK;
}

int StreamPeerGZIP::get_available_bytes() const {
	return rb.data_left();
}

Error StreamPeerGZIP::finish() {
	RETURN_VALUE_IF(!ctx || !compressing, ERR_UNAVAILABLE);
	// Ensure we have enough space in temporary buffer.
	if (buffer.size() < get_available_bytes()) {
		buffer.resize(get_available_bytes()); // get_available_bytes() is what we can store in RingBuffer.
	}
	int consumed = 0;
	int to_write = 0;
	Error err = _process(buffer.ptrw(), buffer.size(), nullptr, 0, consumed, to_write, true); // compress
	if (err != OK) {
		return err;
	}
	int wrote = rb.write(buffer.ptr(), to_write);
	RETURN_VALUE_IF(wrote != to_write, ERR_OUT_OF_MEMORY);
	return OK;
}
