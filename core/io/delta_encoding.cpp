/**************************************************************************/
/*  delta_encoding.cpp                                                    */

#include "delta_encoding.h"

#include "core/containers/vector.h"
#include "core/error/error_list.h"
#include "core/variant/variant.h" // vformat

#include <zstd.h>

#define RETURN_VALUE_IF_ZSTD_ERROR_MSG(m_result, m_retval, m_msg) \
	RETURN_VALUE_IF_MSG(ZSTD_isError(m_result), m_retval, vformat("%s Zstandard reported error code %d: \"%s\".", m_msg, ZSTD_getErrorCode(m_result), ZSTD_getErrorString(ZSTD_getErrorCode(m_result))))

struct ZstdCompressionContext {
	ZSTD_CCtx *context = ZSTD_createCCtx();
	~ZstdCompressionContext() { ZSTD_freeCCtx(context); }
	operator ZSTD_CCtx *() { return context; }
};

struct ZstdDecompressionContext {
	ZSTD_DCtx *context = ZSTD_createDCtx();
	~ZstdDecompressionContext() { ZSTD_freeDCtx(context); }
	operator ZSTD_DCtx *() { return context; }
};

static constexpr uint8_t DELTA_MAGIC[4] = { 'G', 'D', 'D', 'L' };
static constexpr uint8_t DELTA_VERSION_NUMBER = 1;
static constexpr size_t DELTA_HEADER_SIZE = 5;

Error DeltaEncoding::encode_delta(Span<uint8_t> in_old_data, Span<uint8_t> in_new_data, Vector<uint8_t> &out_delta_arg, int in_compression_level) {
	size_t zstd_result = ZSTD_compressBound(in_new_data.size());
	RETURN_VALUE_IF_ZSTD_ERROR_MSG(zstd_result, FAILED, "Failed to encode delta. Calculating compression bounds failed.");

	out_delta_arg.reserve_exact(DELTA_HEADER_SIZE + zstd_result);
	out_delta_arg.resize(DELTA_HEADER_SIZE + zstd_result);

	memcpy(out_delta_arg.ptrw(), DELTA_MAGIC, 4);
	out_delta_arg.write[4] = DELTA_VERSION_NUMBER;

	ZstdCompressionContext zstd_context;

	zstd_result = ZSTD_CCtx_setParameter(zstd_context, ZSTD_c_compressionLevel, in_compression_level);
	RETURN_VALUE_IF_ZSTD_ERROR_MSG(zstd_result, FAILED, "Failed to encode delta. Setting compression level failed.");

	zstd_result = ZSTD_CCtx_setPledgedSrcSize(zstd_context, in_new_data.size());
	RETURN_VALUE_IF_ZSTD_ERROR_MSG(zstd_result, FAILED, "Failed to encode delta. Setting pledged source size failed.");

	zstd_result = ZSTD_CCtx_refPrefix(zstd_context, in_old_data.ptr(), in_old_data.size());
	RETURN_VALUE_IF_ZSTD_ERROR_MSG(zstd_result, FAILED, "Failed to encode delta. Setting prefix dictionary failed.");

	zstd_result = ZSTD_CCtx_setParameter(zstd_context, ZSTD_c_contentSizeFlag, 1);
	RETURN_VALUE_IF_ZSTD_ERROR_MSG(zstd_result, FAILED, "Failed to encode delta. Setting content size flag failed.");

	zstd_result = ZSTD_CCtx_setParameter(zstd_context, ZSTD_c_checksumFlag, 1);
	RETURN_VALUE_IF_ZSTD_ERROR_MSG(zstd_result, FAILED, "Failed to encode delta. Setting checksum flag failed.");

	zstd_result = ZSTD_compress2(zstd_context, out_delta_arg.ptrw() + DELTA_HEADER_SIZE, out_delta_arg.size() - DELTA_HEADER_SIZE, in_new_data.ptr(), in_new_data.size());
	RETURN_VALUE_IF_ZSTD_ERROR_MSG(zstd_result, FAILED, "Failed to encode delta. Compression failed.");

	out_delta_arg.resize(DELTA_HEADER_SIZE + zstd_result);

	return OK;
}

Error DeltaEncoding::decode_delta(Span<uint8_t> in_old_data, Span<uint8_t> in_delta_arg, Vector<uint8_t> &out_new_data) {
	RETURN_VALUE_IF_MSG(in_delta_arg.size() < DELTA_HEADER_SIZE, ERR_INVALID_DATA, vformat("Failed to decode delta. File size (%d) is too small.", in_delta_arg.size()));

	uint8_t magic[4];
	memcpy(magic, in_delta_arg.ptr(), sizeof(magic));
	uint8_t version = in_delta_arg[4];

	RETURN_VALUE_IF_MSG(memcmp(magic, DELTA_MAGIC, 4) != 0, ERR_FILE_CORRUPT, "Failed to decode delta. Header is invalid.");
	RETURN_VALUE_IF_MSG(version != DELTA_VERSION_NUMBER, ERR_FILE_UNRECOGNIZED, vformat("Failed to decode delta. Expected version %d but found %d.", DELTA_VERSION_NUMBER, version));

	size_t zstd_result = ZSTD_getFrameContentSize(in_delta_arg.ptr() + DELTA_HEADER_SIZE, in_delta_arg.size() - DELTA_HEADER_SIZE);
	RETURN_VALUE_IF_ZSTD_ERROR_MSG(zstd_result, FAILED, "Failed to decode delta. Unable to find decompressed size.");

	out_new_data.reserve_exact(zstd_result);
	out_new_data.resize(zstd_result);

	ZstdDecompressionContext zstd_context;

	zstd_result = ZSTD_DCtx_refPrefix(zstd_context, in_old_data.ptr(), in_old_data.size());
	RETURN_VALUE_IF_ZSTD_ERROR_MSG(zstd_result, FAILED, "Failed to decode delta. Setting prefix dictionary failed.");

	zstd_result = ZSTD_decompressDCtx(zstd_context, out_new_data.ptrw(), out_new_data.size(), in_delta_arg.ptr() + DELTA_HEADER_SIZE, in_delta_arg.size() - DELTA_HEADER_SIZE);
	RETURN_VALUE_IF_ZSTD_ERROR_MSG(zstd_result, FAILED, "Failed to decode delta. Decompression failed.");
	RETURN_VALUE_IF(zstd_result != (size_t)out_new_data.size(), ERR_FILE_CORRUPT);

	return OK;
}
