/**************************************************************************/
/*  crypto_core.cpp                                                       */

#include "crypto_core.h"

#include "core/os/os.h"
#include "core/string/ustring.h"

#include <mbedtls/base64.h>
#include <psa/crypto.h>

// MD5
CryptoCore::MD5Context::MD5Context() {
	ctx = heap_alloc_zeroed(sizeof(psa_hash_operation_t));
}

CryptoCore::MD5Context::~MD5Context() {
	psa_hash_abort((psa_hash_operation_t *)ctx);
	heap_free((psa_hash_operation_t *)ctx);
}

Error CryptoCore::MD5Context::start() {
	int ret = psa_hash_setup((psa_hash_operation_t *)ctx, PSA_ALG_MD5);
	return ret ? FAILED : OK;
}

Error CryptoCore::MD5Context::update(const uint8_t *in_src, size_t in_len_arg) {
	int ret = psa_hash_update((psa_hash_operation_t *)ctx, in_src, in_len_arg);
	return ret ? FAILED : OK;
}

Error CryptoCore::MD5Context::finish(unsigned char out_hash[16]) {
	size_t size = 0;
	int ret = psa_hash_finish((psa_hash_operation_t *)ctx, out_hash, 16, &size);
	if (ret) {
		psa_hash_abort((psa_hash_operation_t *)ctx);
		return FAILED;
	}
	RETURN_VALUE_IF(size != 16, ERR_BUG);
	return OK;
}

// SHA1
CryptoCore::SHA1Context::SHA1Context() {
	ctx = heap_alloc_zeroed(sizeof(psa_hash_operation_t));
}

CryptoCore::SHA1Context::~SHA1Context() {
	psa_hash_abort((psa_hash_operation_t *)ctx);
	heap_free((psa_hash_operation_t *)ctx);
}

Error CryptoCore::SHA1Context::start() {
	int ret = psa_hash_setup((psa_hash_operation_t *)ctx, PSA_ALG_SHA_1);
	return ret ? FAILED : OK;
}

Error CryptoCore::SHA1Context::update(const uint8_t *in_src, size_t in_len_arg) {
	int ret = psa_hash_update((psa_hash_operation_t *)ctx, in_src, in_len_arg);
	return ret ? FAILED : OK;
}

Error CryptoCore::SHA1Context::finish(unsigned char out_hash[20]) {
	size_t size = 0;
	int ret = psa_hash_finish((psa_hash_operation_t *)ctx, out_hash, 20, &size);
	if (ret) {
		psa_hash_abort((psa_hash_operation_t *)ctx);
		return FAILED;
	}
	RETURN_VALUE_IF(size != 20, ERR_BUG);
	return OK;
}

// SHA256
CryptoCore::SHA256Context::SHA256Context() {
	ctx = heap_alloc_zeroed(sizeof(psa_hash_operation_t));
}

CryptoCore::SHA256Context::~SHA256Context() {
	psa_hash_abort((psa_hash_operation_t *)ctx);
	heap_free((psa_hash_operation_t *)ctx);
}

Error CryptoCore::SHA256Context::start() {
	int ret = psa_hash_setup((psa_hash_operation_t *)ctx, PSA_ALG_SHA_256);
	return ret ? FAILED : OK;
}

Error CryptoCore::SHA256Context::update(const uint8_t *in_src, size_t in_len_arg) {
	int ret = psa_hash_update((psa_hash_operation_t *)ctx, in_src, in_len_arg);
	return ret ? FAILED : OK;
}

Error CryptoCore::SHA256Context::finish(unsigned char out_hash[32]) {
	size_t size = 0;
	int ret = psa_hash_finish((psa_hash_operation_t *)ctx, out_hash, 32, &size);
	if (ret) {
		psa_hash_abort((psa_hash_operation_t *)ctx);
		return FAILED;
	}
	RETURN_VALUE_IF(size != 32, ERR_BUG);
	return OK;
}

// AES256
CryptoCore::AESContext::AESContext() {
	ctx = heap_alloc_zeroed(sizeof(psa_cipher_operation_t));
}

CryptoCore::AESContext::~AESContext() {
	psa_cipher_abort((psa_cipher_operation_t *)ctx);
	psa_destroy_key(key_id);
	heap_free((psa_cipher_operation_t *)ctx);
}

void CryptoCore::AESContext::reset() {
	psa_cipher_abort((psa_cipher_operation_t *)ctx);
	psa_destroy_key(key_id);
	key_id = PSA_KEY_ID_NULL;
	alg = PSA_ALG_NONE;
}

Error CryptoCore::AESContext::setup(Mode in_mode, Cipher in_cipher, const uint8_t *in_key, size_t in_key_length, const uint8_t *in_iv_arg, size_t in_iv_size) {
	reset();
	psa_key_attributes_t attr = PSA_KEY_ATTRIBUTES_INIT;
	switch (in_mode) {
		case Mode::NONE:
			return OK;
		case Mode::ENCRYPT:
		case Mode::DECRYPT:
			break;
		default:
			return ERR_INVALID_PARAMETER;
	}
	switch (in_cipher) {
		case Cipher::CBC:
			alg = PSA_ALG_CBC_NO_PADDING;
			break;
		case Cipher::ECB:
			alg = PSA_ALG_ECB_NO_PADDING;
			break;
		case Cipher::CFB:
			alg = PSA_ALG_CFB;
			break;
		default:
			return ERR_INVALID_PARAMETER;
	}
	psa_set_key_usage_flags(&attr, PSA_KEY_USAGE_ENCRYPT | PSA_KEY_USAGE_DECRYPT);
	psa_set_key_algorithm(&attr, alg);
	psa_set_key_type(&attr, PSA_KEY_TYPE_AES);
	psa_set_key_bits(&attr, in_key_length << 3);
	int ret = psa_import_key(&attr, in_key, in_key_length, &key_id);
	if (ret) {
		return FAILED;
	}
	if (in_mode == Mode::ENCRYPT) {
		ret = psa_cipher_encrypt_setup((psa_cipher_operation_t *)ctx, key_id, alg);
	} else {
		ret = psa_cipher_decrypt_setup((psa_cipher_operation_t *)ctx, key_id, alg);
	}
	if (ret == PSA_SUCCESS && in_iv_size) {
		ret = psa_cipher_set_iv((psa_cipher_operation_t *)ctx, in_iv_arg, in_iv_size);
	}
	if (ret) {
		reset();
		return FAILED;
	}
	return OK;
}

Error CryptoCore::AESContext::update(const uint8_t *in_src, size_t in_src_size, uint8_t *out_dst, size_t in_dst_size) {
	size_t size = 0;
	int ret = psa_cipher_update((psa_cipher_operation_t *)ctx, in_src, in_src_size, out_dst, in_dst_size, &size);
	if (ret) {
		return FAILED;
	}
	RETURN_VALUE_IF(in_dst_size != size, ERR_BUG);
	return OK;
}

Error CryptoCore::AESContext::finish(uint8_t *out_dst, size_t in_dst_size) {
	size_t size = 0;
	int ret = psa_cipher_finish((psa_cipher_operation_t *)ctx, out_dst, in_dst_size, &size);
	reset();
	if (ret) {
		return FAILED;
	}
	RETURN_VALUE_IF(in_dst_size != size, ERR_BUG);
	return OK;
}

// CryptoCore
Error CryptoCore::generate_random(uint8_t *out_buffer_arg, size_t in_buffer_len) {
	if (unlikely(!initialized)) {
		// Fall back to raw get_entropy (might affect performance).
		return OS::get_singleton()->get_entropy(out_buffer_arg, in_buffer_len);
	}
	int ret = psa_generate_random(out_buffer_arg, in_buffer_len);
	RETURN_VALUE_IF(ret, FAILED);
	return OK;
}

String CryptoCore::b64_encode_str(const uint8_t *in_src, size_t in_src_len) {
	size_t b64len = in_src_len / 3 * 4 + 4 + 1;
	Vector<uint8_t> b64buff;
	b64buff.resize(b64len);
	uint8_t *w64 = b64buff.ptrw();
	size_t strlen = 0;
	int ret = b64_encode(&w64[0], b64len, &strlen, in_src, in_src_len);
	w64[strlen] = 0;
	return ret ? String() : (const char *)&w64[0];
}

Error CryptoCore::b64_encode(uint8_t *out_dst, size_t in_dst_len, size_t *out_len_arg, const uint8_t *in_src, size_t in_src_len) {
	int ret = mbedtls_base64_encode(out_dst, in_dst_len, out_len_arg, in_src, in_src_len);
	return ret ? FAILED : OK;
}

Error CryptoCore::b64_decode(uint8_t *out_dst, size_t in_dst_len, size_t *out_len_arg, const uint8_t *in_src, size_t in_src_len) {
	int ret = mbedtls_base64_decode(out_dst, in_dst_len, out_len_arg, in_src, in_src_len);
	return ret ? FAILED : OK;
}

Error CryptoCore::md5(const uint8_t *in_src, size_t in_src_len, unsigned char out_hash[16]) {
	RETURN_VALUE_IF(PSA_HASH_LENGTH(PSA_ALG_MD5) != 16, ERR_BUG);
	size_t size = 0;
	int ret = psa_hash_compute(PSA_ALG_MD5, in_src, in_src_len, out_hash, 16, &size);
	return ret ? FAILED : OK;
}

Error CryptoCore::sha1(const uint8_t *in_src, size_t in_src_len, unsigned char out_hash[20]) {
	RETURN_VALUE_IF(PSA_HASH_LENGTH(PSA_ALG_SHA_1) != 20, ERR_BUG);
	size_t size = 0;
	int ret = psa_hash_compute(PSA_ALG_SHA_1, in_src, in_src_len, out_hash, 20, &size);
	return ret ? FAILED : OK;
}

Error CryptoCore::sha256(const uint8_t *in_src, size_t in_src_len, unsigned char out_hash[32]) {
	RETURN_VALUE_IF(PSA_HASH_LENGTH(PSA_ALG_SHA_256) != 32, ERR_BUG);
	size_t size = 0;
	int ret = psa_hash_compute(PSA_ALG_SHA_256, in_src, in_src_len, out_hash, 32, &size);
	return ret ? FAILED : OK;
}

Error CryptoCore::encrypt_cfb(const uint8_t *in_src, uint8_t *out_dst, size_t in_length_arg, const uint8_t *in_key, size_t in_key_length, const uint8_t in_iv_arg[16]) {
	AESContext ctx;
	Error err = ctx.setup(AESContext::Mode::ENCRYPT, AESContext::Cipher::CFB, in_key, in_key_length, in_iv_arg, 16);
	RETURN_VALUE_IF(err, err);
	err = ctx.update(in_src, in_length_arg, out_dst, in_length_arg);
	RETURN_VALUE_IF(err, err);
	err = ctx.finish(nullptr, 0);
	RETURN_VALUE_IF(err, err);
	return OK;
}

Error CryptoCore::decrypt_cfb(const uint8_t *in_src, uint8_t *out_dst, size_t in_length_arg, const uint8_t *in_key, size_t in_key_length, const uint8_t in_iv_arg[16]) {
	AESContext ctx;
	Error err = ctx.setup(AESContext::Mode::DECRYPT, AESContext::Cipher::CFB, in_key, in_key_length, in_iv_arg, 16);
	RETURN_VALUE_IF(err, err);
	err = ctx.update(in_src, in_length_arg, out_dst, in_length_arg);
	RETURN_VALUE_IF(err, err);
	err = ctx.finish(nullptr, 0);
	RETURN_VALUE_IF(err, err);
	return OK;
}

bool CryptoCore::initialized = false;
void CryptoCore::initialize() {
	RETURN_IF(initialized);
#ifdef ORBLIT_MBEDTLS_PLATFORM
	orblit_mbedtls_platform_init();
#endif

	int status = psa_crypto_init();
	RETURN_IF_MSG(status != PSA_SUCCESS, "Failed to initialize psa crypto. Cryptographic functions will not work.");
	initialized = true;
}
void CryptoCore::finalize() {
	if (!initialized) {
		return;
	}
	initialized = false;
	mbedtls_psa_crypto_free(); // Not part of PSA for reasons.
#ifdef ORBLIT_MBEDTLS_PLATFORM
	orblit_mbedtls_platform_free();
#endif
}
