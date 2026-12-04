/**************************************************************************/
/*  crypto_core.h                                                         */

#pragma once

#include "core/error/error_list.h"

#include <cstddef>
#include <cstdint>

class String;

class CryptoCore {
private:
	static bool initialized;

public:
	static void initialize();
	static void finalize();

	class MD5Context {
	private:
		void *ctx = nullptr;

	public:
		MD5Context();
		~MD5Context();

		Error start();
		Error update(const uint8_t *in_src, size_t in_len_arg);
		Error finish(unsigned char out_hash[16]);
	};

	class SHA1Context {
	private:
		void *ctx = nullptr;

	public:
		SHA1Context();
		~SHA1Context();

		Error start();
		Error update(const uint8_t *in_src, size_t in_len_arg);
		Error finish(unsigned char out_hash[20]);
	};

	class SHA256Context {
	private:
		void *ctx = nullptr;

	public:
		SHA256Context();
		~SHA256Context();

		Error start();
		Error update(const uint8_t *in_src, size_t in_len_arg);
		Error finish(unsigned char out_hash[32]);
	};

	class AESContext {
	public:
		enum class Mode {
			NONE,
			ENCRYPT,
			DECRYPT,
		};
		enum class Cipher {
			NONE,
			CBC,
			CFB,
			ECB,
		};

	private:
		uint32_t key_id = 0;
		uint32_t alg = 0;
		void *ctx = nullptr;

		void reset();

	public:
		AESContext();
		~AESContext();

		Error setup(Mode in_mode, Cipher in_cipher, const uint8_t *in_key, size_t in_key_length, const uint8_t *in_iv_arg, size_t in_iv_size);
		Error update(const uint8_t *in_src, size_t in_src_size, uint8_t *out_dst, size_t in_dst_size);
		Error finish(uint8_t *out_dst, size_t in_dst_size);
	};

	static Error generate_random(uint8_t *out_buffer_arg, size_t in_buffer_len);

	static String b64_encode_str(const uint8_t *in_src, size_t in_src_len);
	static Error b64_encode(uint8_t *out_dst, size_t in_dst_len, size_t *out_len_arg, const uint8_t *in_src, size_t in_src_len);
	static Error b64_decode(uint8_t *out_dst, size_t in_dst_len, size_t *out_len_arg, const uint8_t *in_src, size_t in_src_len);

	static Error md5(const uint8_t *in_src, size_t in_src_len, unsigned char out_hash[16]);
	static Error sha1(const uint8_t *in_src, size_t in_src_len, unsigned char out_hash[20]);
	static Error sha256(const uint8_t *in_src, size_t in_src_len, unsigned char out_hash[32]);

	static Error encrypt_cfb(const uint8_t *in_src, uint8_t *out_dst, size_t in_length_arg, const uint8_t *in_key, size_t in_key_length, const uint8_t in_iv_arg[16]);
	static Error decrypt_cfb(const uint8_t *in_src, uint8_t *out_dst, size_t in_length_arg, const uint8_t *in_key, size_t in_key_length, const uint8_t in_iv_arg[16]);
};
