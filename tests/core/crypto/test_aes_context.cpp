/**************************************************************************/
/*  test_aes_context.cpp                                                  */

#include "tests/test_macros.h"

TEST_FORCE_LINK(test_aes_context)

#include "core/crypto/aes_context.h"

namespace TestAes_context {

constexpr int BLOCK_SIZE = 16;
constexpr int KEY_SIZES[] = { 16, 32 };

const AESContext::Mode ALL_MODES[] = {
	AESContext::MODE_ECB_ENCRYPT,
	AESContext::MODE_ECB_DECRYPT,
	AESContext::MODE_CBC_ENCRYPT,
	AESContext::MODE_CBC_DECRYPT,
};

// Known answers from FIPS 197 appendix C and NIST SP 800-38A appendix F.
struct KnownAnswer {
	AESContext::Mode encrypt_mode;
	AESContext::Mode decrypt_mode;
	const char *key;
	const char *iv;
	const char *plain;
	const char *cipher;
};

const KnownAnswer KNOWN_ANSWERS[] = {
	{ AESContext::MODE_ECB_ENCRYPT, AESContext::MODE_ECB_DECRYPT,
			"000102030405060708090a0b0c0d0e0f", "",
			"00112233445566778899aabbccddeeff", "69c4e0d86a7b0430d8cdb78070b4c55a" },
	{ AESContext::MODE_ECB_ENCRYPT, AESContext::MODE_ECB_DECRYPT,
			"000102030405060708090a0b0c0d0e0f101112131415161718191a1b1c1d1e1f", "",
			"00112233445566778899aabbccddeeff", "8ea2b7ca516745bfeafc49904b496089" },
	{ AESContext::MODE_ECB_ENCRYPT, AESContext::MODE_ECB_DECRYPT,
			"2b7e151628aed2a6abf7158809cf4f3c", "",
			"6bc1bee22e409f96e93d7e117393172aae2d8a571e03ac9c9eb76fac45af8e51",
			"3ad77bb40d7a3660a89ecaf32466ef97f5d3d58503b9699de785895a96fdbaaf" },
	{ AESContext::MODE_CBC_ENCRYPT, AESContext::MODE_CBC_DECRYPT,
			"2b7e151628aed2a6abf7158809cf4f3c", "000102030405060708090a0b0c0d0e0f",
			"6bc1bee22e409f96e93d7e117393172aae2d8a571e03ac9c9eb76fac45af8e51",
			"7649abac8119b246cee98e9b12e9197d5086cb9b507219ee95db113a917678b2" },
	{ AESContext::MODE_CBC_ENCRYPT, AESContext::MODE_CBC_DECRYPT,
			"603deb1015ca71be2b73aef0857d77811f352c073b6108d72d9810a30914dff4", "000102030405060708090a0b0c0d0e0f",
			"6bc1bee22e409f96e93d7e117393172a", "f58c4c04d6e5f1ba779eabfb5f7bfbd6" },
};

PackedByteArray bytes_of_size(int size) {
	PackedByteArray bytes;
	bytes.resize(size);
	return bytes;
}

// Bytes 0, 1, 2, ... so that every block of the data differs.
PackedByteArray counting_bytes(int size) {
	PackedByteArray bytes = bytes_of_size(size);
	for (int i = 0; i < size; i++) {
		bytes.set(i, uint8_t(i));
	}
	return bytes;
}

bool is_cbc(AESContext::Mode mode) {
	return mode == AESContext::MODE_CBC_ENCRYPT || mode == AESContext::MODE_CBC_DECRYPT;
}

// Starts a context with a valid IV for the mode, so tests of other arguments stay short.
Error start_with_key_size(AESContext &context, AESContext::Mode mode, int key_size) {
	return context.start(mode, bytes_of_size(key_size), bytes_of_size(is_cbc(mode) ? BLOCK_SIZE : 0));
}

PackedByteArray run_once(AESContext &context, AESContext::Mode mode, const PackedByteArray &key, const PackedByteArray &iv, const PackedByteArray &input) {
	CHECK(context.start(mode, key, iv) == OK);
	const PackedByteArray output = context.update(input);
	context.finish();
	return output;
}

TEST_CASE("[AESContext] Start accepts 16 and 32 byte keys in every mode") {
	Ref<AESContext> context;
	context.instantiate();
	for (const AESContext::Mode mode : ALL_MODES) {
		for (const int key_size : KEY_SIZES) {
			CHECK_MESSAGE(start_with_key_size(*context.ptr(), mode, key_size) == OK, vformat("Mode %d, key of %d bytes.", int(mode), key_size));
			context->finish();
		}
	}
}

TEST_CASE("[AESContext] Start rejects every other key size") {
	MUTE_ERROR_PRINTING;
	Ref<AESContext> context;
	context.instantiate();
	for (const AESContext::Mode mode : ALL_MODES) {
		for (const int key_size : { 0, 1, 15, 17, 24, 31, 33, 64 }) {
			CHECK_MESSAGE(start_with_key_size(*context.ptr(), mode, key_size) == ERR_INVALID_PARAMETER, vformat("Mode %d, key of %d bytes.", int(mode), key_size));
		}
		CHECK_MESSAGE(start_with_key_size(*context.ptr(), mode, 16) == OK, "A rejected key must not leave the context in use.");
		context->finish();
	}
	UNMUTE_ERROR_PRINTING;
}

TEST_CASE("[AESContext] Start rejects a mode that does not exist") {
	MUTE_ERROR_PRINTING;
	Ref<AESContext> context;
	context.instantiate();
	CHECK(context->start(AESContext::MODE_MAX, bytes_of_size(16), bytes_of_size(16)) == ERR_INVALID_PARAMETER);
	UNMUTE_ERROR_PRINTING;
}

TEST_CASE("[AESContext] A running context refuses to start again until it is finished") {
	MUTE_ERROR_PRINTING;
	Ref<AESContext> context;
	context.instantiate();
	for (const AESContext::Mode mode : ALL_MODES) {
		CHECK(start_with_key_size(*context.ptr(), mode, 16) == OK);
		CHECK(start_with_key_size(*context.ptr(), mode, 16) == ERR_ALREADY_IN_USE);
		context->finish();
		CHECK(start_with_key_size(*context.ptr(), mode, 16) == OK);
		context->finish();
	}
	UNMUTE_ERROR_PRINTING;
}

TEST_CASE("[AESContext] Block chaining needs an initialization vector of exactly 16 bytes") {
	MUTE_ERROR_PRINTING;
	Ref<AESContext> context;
	context.instantiate();
	const PackedByteArray key = bytes_of_size(16);
	for (const AESContext::Mode mode : { AESContext::MODE_CBC_ENCRYPT, AESContext::MODE_CBC_DECRYPT }) {
		for (const int iv_size : { 0, 1, 15, 17, 32 }) {
			CHECK_MESSAGE(context->start(mode, key, bytes_of_size(iv_size)) == ERR_INVALID_PARAMETER, vformat("Mode %d, IV of %d bytes.", int(mode), iv_size));
		}
		CHECK(context->start(mode, key, bytes_of_size(BLOCK_SIZE)) == OK);
		context->finish();
	}
	UNMUTE_ERROR_PRINTING;
}

TEST_CASE("[AESContext] Electronic codebook mode ignores an initialization vector") {
	MUTE_ERROR_PRINTING;
	Ref<AESContext> context;
	context.instantiate();
	const PackedByteArray key = bytes_of_size(16);
	const PackedByteArray input = counting_bytes(BLOCK_SIZE);
	const PackedByteArray expected = run_once(*context.ptr(), AESContext::MODE_ECB_ENCRYPT, key, PackedByteArray(), input);

	for (const int iv_size : { 1, 16, 40 }) {
		CHECK(run_once(*context.ptr(), AESContext::MODE_ECB_ENCRYPT, key, counting_bytes(iv_size), input) == expected);
	}
	UNMUTE_ERROR_PRINTING;
}

TEST_CASE("[AESContext] Update returns nothing before start or after finish") {
	MUTE_ERROR_PRINTING;
	Ref<AESContext> context;
	context.instantiate();
	const PackedByteArray block = counting_bytes(BLOCK_SIZE);
	CHECK(context->update(block).is_empty());

	CHECK(start_with_key_size(*context.ptr(), AESContext::MODE_ECB_ENCRYPT, 16) == OK);
	CHECK(context->update(block).size() == BLOCK_SIZE);
	context->finish();
	CHECK(context->update(block).is_empty());
	UNMUTE_ERROR_PRINTING;
}

TEST_CASE("[AESContext] Update takes whole blocks only") {
	MUTE_ERROR_PRINTING;
	Ref<AESContext> context;
	context.instantiate();
	for (const int key_size : KEY_SIZES) {
		CHECK(start_with_key_size(*context.ptr(), AESContext::MODE_ECB_ENCRYPT, key_size) == OK);
		for (const int blocks : { 0, 1, 2, 5 }) {
			CHECK(context->update(counting_bytes(blocks * BLOCK_SIZE)).size() == blocks * BLOCK_SIZE);
		}
		for (const int ragged : { 1, 15, 17, 33 }) {
			CHECK_MESSAGE(context->update(counting_bytes(ragged)).is_empty(), vformat("%d bytes.", ragged));
		}
		context->finish();
	}
	UNMUTE_ERROR_PRINTING;
}

TEST_CASE("[AESContext] Encrypting then decrypting returns the original data") {
	Ref<AESContext> context;
	context.instantiate();
	const PackedByteArray data = counting_bytes(4 * BLOCK_SIZE);
	const PackedByteArray iv = counting_bytes(BLOCK_SIZE);
	const PackedByteArray no_iv;

	for (const int key_size : KEY_SIZES) {
		const PackedByteArray key = counting_bytes(key_size);
		const AESContext::Mode encrypt_modes[] = { AESContext::MODE_ECB_ENCRYPT, AESContext::MODE_CBC_ENCRYPT };
		const AESContext::Mode decrypt_modes[] = { AESContext::MODE_ECB_DECRYPT, AESContext::MODE_CBC_DECRYPT };
		for (int family = 0; family < 2; family++) {
			const PackedByteArray &family_iv = family == 0 ? no_iv : iv;
			const PackedByteArray encrypted = run_once(*context.ptr(), encrypt_modes[family], key, family_iv, data);
			CHECK(encrypted.size() == data.size());
			CHECK(encrypted != data);
			CHECK(run_once(*context.ptr(), decrypt_modes[family], key, family_iv, encrypted) == data);
		}
	}
}

TEST_CASE("[AESContext] Published test vectors") {
	Ref<AESContext> context;
	context.instantiate();
	for (const KnownAnswer &answer : KNOWN_ANSWERS) {
		const PackedByteArray key = String(answer.key).hex_decode();
		const PackedByteArray iv = String(answer.iv).hex_decode();
		const PackedByteArray plain = String(answer.plain).hex_decode();
		const PackedByteArray cipher = String(answer.cipher).hex_decode();

		CHECK_MESSAGE(run_once(*context.ptr(), answer.encrypt_mode, key, iv, plain) == cipher, vformat("Encrypting %s.", answer.plain));
		CHECK_MESSAGE(run_once(*context.ptr(), answer.decrypt_mode, key, iv, cipher) == plain, vformat("Decrypting %s.", answer.cipher));
	}
}

TEST_CASE("[AESContext] Equal blocks encrypt alike in ECB and differently in CBC") {
	Ref<AESContext> context;
	context.instantiate();
	const PackedByteArray key = counting_bytes(16);
	const PackedByteArray iv = counting_bytes(BLOCK_SIZE);
	PackedByteArray repeated = counting_bytes(BLOCK_SIZE);
	repeated.append_array(counting_bytes(BLOCK_SIZE));

	const PackedByteArray ecb = run_once(*context.ptr(), AESContext::MODE_ECB_ENCRYPT, key, PackedByteArray(), repeated);
	CHECK(ecb.slice(0, BLOCK_SIZE) == ecb.slice(BLOCK_SIZE));

	const PackedByteArray cbc = run_once(*context.ptr(), AESContext::MODE_CBC_ENCRYPT, key, iv, repeated);
	CHECK(cbc.slice(0, BLOCK_SIZE) != cbc.slice(BLOCK_SIZE));
}

TEST_CASE("[AESContext] Block chaining carries over between updates") {
	Ref<AESContext> context;
	context.instantiate();
	const PackedByteArray key = counting_bytes(32);
	const PackedByteArray iv = counting_bytes(BLOCK_SIZE);
	const PackedByteArray data = counting_bytes(3 * BLOCK_SIZE);
	const PackedByteArray in_one_call = run_once(*context.ptr(), AESContext::MODE_CBC_ENCRYPT, key, iv, data);

	CHECK(context->start(AESContext::MODE_CBC_ENCRYPT, key, iv) == OK);
	PackedByteArray block_by_block;
	for (int block = 0; block < 3; block++) {
		block_by_block.append_array(context->update(data.slice(block * BLOCK_SIZE, (block + 1) * BLOCK_SIZE)));
	}
	context->finish();
	CHECK(block_by_block == in_one_call);
}

} // namespace TestAes_context
