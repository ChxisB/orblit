/**************************************************************************/
/*  compression.cpp                                                       */

#include "compression.h"

#include "core/io/fast_lz.h"
#include "core/io/zip_io.h"

#include <zlib.h>
#include <zstd.h>

#ifdef BROTLI_ENABLED
#include <brotli/decode.h>
#endif

// Validate our forward-declared magic numbers.
static_assert(Z_DEFAULT_COMPRESSION == -1);
#ifdef ZSTD_WINDOWLOG_LIMIT_DEFAULT
static_assert(ZSTD_WINDOWLOG_LIMIT_DEFAULT == 27);
#endif

namespace {
struct ZstdDecompressorContext {
	ZSTD_DCtx *zstd_d_ctx = nullptr;
	bool zstd_long_distance_matching = false;
	int zstd_window_log_size = 0;

	~ZstdDecompressorContext() {
		if (zstd_d_ctx) {
			ZSTD_freeDCtx(zstd_d_ctx);
		}
	}

	void invalidate(bool in_zstd_long_distance_matching, int in_zstd_window_log_size) {
		if (!zstd_d_ctx || zstd_long_distance_matching != in_zstd_long_distance_matching || zstd_window_log_size != in_zstd_window_log_size) {
			if (zstd_d_ctx) {
				ZSTD_freeDCtx(zstd_d_ctx);
			}

			zstd_d_ctx = ZSTD_createDCtx();
			if (in_zstd_long_distance_matching) {
				ZSTD_DCtx_setParameter(zstd_d_ctx, ZSTD_d_windowLogMax, in_zstd_window_log_size);
			}
			zstd_long_distance_matching = in_zstd_long_distance_matching;
			zstd_window_log_size = in_zstd_window_log_size;
		}
	}
};
} //namespace

int64_t Compression::compress(uint8_t *in_dst, const uint8_t *in_src, int64_t in_src_size, Mode in_mode) {
	switch (in_mode) {
		case MODE_BROTLI: {
			RETURN_VALUE_AFTER_ERROR_MSG(-1, "Only brotli decompression is supported.");
		} break;
		case MODE_FASTLZ: {
			RETURN_VALUE_IF_MSG(in_src_size > INT32_MAX, -1, "Cannot compress a FastLZ/LZ77 file 2 GiB or larger. LZ77 supports larger files, but FastLZ's implementation uses C++ `int` so is limited to 2 GiB. Consider using Zstd instead.");
			if (in_src_size < 16) {
				uint8_t src[16];
				memset(&src[in_src_size], 0, 16 - in_src_size);
				memcpy(src, in_src, in_src_size);
				return FastLZ::compress(src, 16, in_dst);
			} else {
				return FastLZ::compress(in_src, in_src_size, in_dst);
			}

		} break;
		case MODE_DEFLATE:
		case MODE_GZIP: {
			RETURN_VALUE_IF_MSG(in_src_size > INT32_MAX, -1, "Cannot compress a Deflate or GZip file 2 GiB or larger. Deflate and GZip are both limited to 4 GiB, and ZLib's implementation uses C++ `int` so is limited to 2 GiB. Consider using Zstd instead.");
			int window_bits = in_mode == MODE_DEFLATE ? 15 : 15 + 16;

			z_stream strm;
			strm.zalloc = zipio_alloc;
			strm.zfree = zipio_free;
			strm.opaque = Z_NULL;
			int level = in_mode == MODE_DEFLATE ? zlib_level : gzip_level;
			int err = deflateInit2(&strm, level, Z_DEFLATED, window_bits, 8, Z_DEFAULT_STRATEGY);
			if (err != Z_OK) {
				return -1;
			}

			strm.avail_in = in_src_size;
			int aout = deflateBound(&strm, in_src_size);
			strm.avail_out = aout;
			strm.next_in = (Bytef *)in_src;
			strm.next_out = in_dst;
			deflate(&strm, Z_FINISH);
			aout = aout - strm.avail_out;
			deflateEnd(&strm);
			return aout;

		} break;
		case MODE_ZSTD: {
			ZSTD_CCtx *cctx = ZSTD_createCCtx();
			ZSTD_CCtx_setParameter(cctx, ZSTD_c_compressionLevel, zstd_level);
			if (zstd_long_distance_matching) {
				ZSTD_CCtx_setParameter(cctx, ZSTD_c_enableLongDistanceMatching, 1);
				ZSTD_CCtx_setParameter(cctx, ZSTD_c_windowLog, zstd_window_log_size);
			}
			const int64_t max_dst_size = get_max_compressed_buffer_size(in_src_size, MODE_ZSTD);
			const size_t ret = ZSTD_compressCCtx(cctx, in_dst, max_dst_size, in_src, in_src_size, zstd_level);
			ZSTD_freeCCtx(cctx);
			return (int64_t)ret;
		} break;
	}

	RETURN_VALUE_AFTER_ERROR(-1);
}

int64_t Compression::get_max_compressed_buffer_size(int64_t in_src_size, Mode in_mode) {
	switch (in_mode) {
		case MODE_BROTLI: {
			RETURN_VALUE_AFTER_ERROR_MSG(-1, "Only brotli decompression is supported.");
		} break;
		case MODE_FASTLZ: {
			RETURN_VALUE_IF_MSG(in_src_size > INT32_MAX, -1, "Cannot compress a FastLZ/LZ77 file 2 GiB or larger. LZ77 supports larger files, but FastLZ's implementation uses C++ `int` so is limited to 2 GiB. Consider using Zstd instead.");
			int ss = in_src_size + in_src_size * 6 / 100;
			if (ss < 66) {
				ss = 66;
			}
			return ss;

		} break;
		case MODE_DEFLATE:
		case MODE_GZIP: {
			RETURN_VALUE_IF_MSG(in_src_size > INT32_MAX, -1, "Cannot compress a Deflate or GZip file 2 GiB or larger. Deflate and GZip are both limited to 4 GiB, and ZLib's implementation uses C++ `int` so is limited to 2 GiB. Consider using Zstd instead.");
			int window_bits = in_mode == MODE_DEFLATE ? 15 : 15 + 16;

			z_stream strm;
			strm.zalloc = zipio_alloc;
			strm.zfree = zipio_free;
			strm.opaque = Z_NULL;
			int err = deflateInit2(&strm, Z_DEFAULT_COMPRESSION, Z_DEFLATED, window_bits, 8, Z_DEFAULT_STRATEGY);
			if (err != Z_OK) {
				return -1;
			}
			int aout = deflateBound(&strm, in_src_size);
			deflateEnd(&strm);
			return aout;
		} break;
		case MODE_ZSTD: {
			return ZSTD_compressBound(in_src_size);
		} break;
	}

	RETURN_VALUE_AFTER_ERROR(-1);
}

int64_t Compression::decompress(uint8_t *in_dst, int64_t in_dst_max_size, const uint8_t *in_src, int64_t in_src_size, Mode in_mode) {
	switch (in_mode) {
		case MODE_BROTLI: {
#ifdef BROTLI_ENABLED
			size_t ret_size = in_dst_max_size;
			BrotliDecoderResult res = BrotliDecoderDecompress(in_src_size, in_src, &ret_size, in_dst);
			RETURN_VALUE_IF(res != BROTLI_DECODER_RESULT_SUCCESS, -1);
			return ret_size;
#else
			RETURN_VALUE_AFTER_ERROR_MSG(-1, "Orblit was compiled without brotli support.");
#endif
		} break;
		case MODE_FASTLZ: {
			RETURN_VALUE_IF_MSG(in_dst_max_size > INT32_MAX, -1, "Cannot decompress a FastLZ/LZ77 file 2 GiB or larger. LZ77 supports larger files, but FastLZ's implementation uses C++ `int` so is limited to 2 GiB. Consider using Zstd instead.");
			int ret_size = 0;

			if (in_dst_max_size < 16) {
				uint8_t dst[16];
				const int32_t unpacked = FastLZ::decompress(in_src, in_src_size, dst, 16);
				RETURN_VALUE_IF(unpacked == 0, 0);
				memcpy(in_dst, dst, in_dst_max_size);
				ret_size = in_dst_max_size;
			} else {
				ret_size = FastLZ::decompress(in_src, in_src_size, in_dst, in_dst_max_size);
			}
			return ret_size;
		} break;
		case MODE_DEFLATE:
		case MODE_GZIP: {
			RETURN_VALUE_IF_MSG(in_dst_max_size > INT32_MAX, -1, "Cannot decompress a Deflate or GZip file 2 GiB or larger. Deflate and GZip are both limited to 4 GiB, and ZLib's implementation uses C++ `int` so is limited to 2 GiB. Consider using Zstd instead.");
			int window_bits = in_mode == MODE_DEFLATE ? 15 : 15 + 16;

			z_stream strm;
			strm.zalloc = zipio_alloc;
			strm.zfree = zipio_free;
			strm.opaque = Z_NULL;
			strm.avail_in = 0;
			strm.next_in = Z_NULL;
			int err = inflateInit2(&strm, window_bits);
			RETURN_VALUE_IF(err != Z_OK, -1);

			strm.avail_in = in_src_size;
			strm.avail_out = in_dst_max_size;
			strm.next_in = (Bytef *)in_src;
			strm.next_out = in_dst;

			err = inflate(&strm, Z_FINISH);
			int total = strm.total_out;
			inflateEnd(&strm);
			RETURN_VALUE_IF(err != Z_STREAM_END, -1);
			return total;
		} break;
		case MODE_ZSTD: {
			thread_local ZstdDecompressorContext decompressor_ctx;
			decompressor_ctx.invalidate(zstd_long_distance_matching, zstd_window_log_size);

			size_t ret = ZSTD_decompressDCtx(decompressor_ctx.zstd_d_ctx, in_dst, in_dst_max_size, in_src, in_src_size);
			return (int64_t)ret;
		} break;
	}

	RETURN_VALUE_AFTER_ERROR(-1);
}

/**
	This will handle both Gzip and Deflate streams. It will automatically allocate the output buffer into the provided in_dst_vect Vector.
	This is required for compressed data whose final uncompressed size is unknown, as is the case for HTTP response bodies.
	This is much slower however than using Compression::decompress because it may result in multiple full copies of the output buffer.
*/
int Compression::decompress_dynamic(Vector<uint8_t> *in_dst_vect, int64_t in_max_dst_size, const uint8_t *in_src, int64_t in_src_size, Mode in_mode) {
	uint8_t *dst = nullptr;
	int out_mark = 0;

	RETURN_VALUE_IF(in_src_size <= 0, Z_DATA_ERROR);

	if (in_mode == MODE_BROTLI) {
#ifdef BROTLI_ENABLED
		BrotliDecoderResult ret;
		BrotliDecoderState *state = BrotliDecoderCreateInstance(nullptr, nullptr, nullptr);
		RETURN_VALUE_IF_NULL(state, Z_DATA_ERROR);

		// Setup the stream inputs.
		const uint8_t *next_in = in_src;
		size_t avail_in = in_src_size;
		uint8_t *next_out = nullptr;
		size_t avail_out = 0;
		size_t total_out = 0;

		// Ensure the destination buffer is empty.
		in_dst_vect->clear();

		// Decompress until stream ends or end of file.
		do {
			// Add another chunk size to the output buffer.
			// This forces a copy of the whole buffer.
			in_dst_vect->resize(in_dst_vect->size() + gzip_chunk);
			// Get pointer to the actual output buffer.
			dst = in_dst_vect->ptrw();

			// Set the stream to the new output stream.
			// Since it was copied, we need to reset the stream to the new buffer.
			next_out = &(dst[out_mark]);
			avail_out += gzip_chunk;

			ret = BrotliDecoderDecompressStream(state, &avail_in, &next_in, &avail_out, &next_out, &total_out);
			if (ret == BROTLI_DECODER_RESULT_ERROR) {
				PRINT_WARNING(BrotliDecoderErrorString(BrotliDecoderGetErrorCode(state)));
				BrotliDecoderDestroyInstance(state);
				in_dst_vect->clear();
				return Z_DATA_ERROR;
			}

			out_mark += gzip_chunk - avail_out;

			// Enforce max output size.
			if (in_max_dst_size > -1 && total_out > (uint64_t)in_max_dst_size) {
				BrotliDecoderDestroyInstance(state);
				in_dst_vect->clear();
				return Z_BUF_ERROR;
			}
		} while (ret != BROTLI_DECODER_RESULT_SUCCESS);

		// If all done successfully, resize the output if it's larger than the actual output.
		if ((unsigned long)in_dst_vect->size() > total_out) {
			in_dst_vect->resize(total_out);
		}

		// Clean up and return.
		BrotliDecoderDestroyInstance(state);
		return Z_OK;
#else
		RETURN_VALUE_AFTER_ERROR_MSG(Z_ERRNO, "Orblit was compiled without brotli support.");
#endif
	} else {
		// This function only supports GZip and Deflate.
		RETURN_VALUE_IF_MSG(in_mode != MODE_DEFLATE && in_mode != MODE_GZIP, Z_ERRNO, "Dynamic decompression is only supported with gzip, DEFLATE, and Brotli compression methods.");

		int ret;
		z_stream strm;
		int window_bits = in_mode == MODE_DEFLATE ? 15 : 15 + 16;

		// Initialize the stream.
		strm.zalloc = Z_NULL;
		strm.zfree = Z_NULL;
		strm.opaque = Z_NULL;
		strm.avail_in = 0;
		strm.next_in = Z_NULL;

		int err = inflateInit2(&strm, window_bits);
		RETURN_VALUE_IF(err != Z_OK, -1);

		// Setup the stream inputs.
		strm.next_in = (Bytef *)in_src;
		strm.avail_in = in_src_size;

		// Ensure the destination buffer is empty.
		in_dst_vect->clear();

		// Decompress until deflate stream ends or end of file.
		do {
			// Add another chunk size to the output buffer.
			// This forces a copy of the whole buffer.
			in_dst_vect->resize(in_dst_vect->size() + gzip_chunk);
			// Get pointer to the actual output buffer.
			dst = in_dst_vect->ptrw();

			// Set the stream to the new output stream.
			// Since it was copied, we need to reset the stream to the new buffer.
			strm.next_out = &(dst[out_mark]);
			strm.avail_out = gzip_chunk;

			// Run inflate() on input until output buffer is full and needs to be resized or input runs out.
			do {
				ret = inflate(&strm, Z_SYNC_FLUSH);

				switch (ret) {
					case Z_NEED_DICT:
						ret = Z_DATA_ERROR;
						[[fallthrough]];
					case Z_DATA_ERROR:
					case Z_MEM_ERROR:
					case Z_STREAM_ERROR:
					case Z_BUF_ERROR:
						if (strm.msg) {
							PRINT_WARNING(strm.msg);
						}
						(void)inflateEnd(&strm);
						in_dst_vect->clear();
						return ret;
				}
			} while (strm.avail_out > 0 && strm.avail_in > 0);

			out_mark += gzip_chunk;

			// Enforce max output size.
			if (in_max_dst_size > -1 && strm.total_out > (uint64_t)in_max_dst_size) {
				(void)inflateEnd(&strm);
				in_dst_vect->clear();
				return Z_BUF_ERROR;
			}
		} while (ret != Z_STREAM_END);

		// If all done successfully, resize the output if it's larger than the actual output.
		if ((unsigned long)in_dst_vect->size() > strm.total_out) {
			in_dst_vect->resize(strm.total_out);
		}

		// Clean up and return.
		(void)inflateEnd(&strm);
		return Z_OK;
	}
}
