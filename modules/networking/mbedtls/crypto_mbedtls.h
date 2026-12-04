/**************************************************************************/
/*  crypto_mbedtls.h                                                      */

#pragma once

#include "core/crypto/crypto.h"

#include <mbedtls/ssl.h>

#if MBEDTLS_VERSION_MAJOR < 4
int orblit_mbedtls_random_compat(void *in_rng, unsigned char *out_output, size_t in_output_len);
#define ORBLIT_MBEDTLS_COMPAT_ARGS(x) x, orblit_mbedtls_random_compat, nullptr
#define ORBLIT_MBEDTLS_COMPAT_SSL_CONF mbedtls_ssl_conf_rng(&conf, orblit_mbedtls_random_compat, nullptr);
#else
#define ORBLIT_MBEDTLS_COMPAT_ARGS(x) x
#define ORBLIT_MBEDTLS_COMPAT_SSL_CONF
#endif

class CryptoMbedTLS;
class TLSContextMbedTLS;
class CryptoKeyMbedTLS : public CryptoKey {
	ORBLIT_SOFTCLASS(CryptoKeyMbedTLS, CryptoKey);

private:
	psa_key_id_t pk_slot = PSA_KEY_ID_NULL;
	psa_key_type_t pk_type = PSA_KEY_TYPE_NONE;
	size_t pk_size = 0;

	bool public_only = true;

	void _clear();
	int _parse_key(const uint8_t *in_buf_arg, int in_size_arg, bool in_public_only);

public:
	static CryptoKey *create(bool in_notify_postinitialize = true);
	static void make_default() { CryptoKey::_create = create; }
	static void finalize() { CryptoKey::_create = nullptr; }

	static Ref<CryptoKeyMbedTLS> generate(psa_key_type_t in_type_arg, size_t in_size_arg);

	psa_key_id_t get_key_id() const { return pk_slot; }
	psa_key_type_t get_key_type() const { return pk_type; }
	size_t get_key_size() const { return pk_size; }

	psa_key_id_t reimport(psa_key_usage_t in_usage, psa_algorithm_t in_alg); // You *MUST* call psa_destroy_key when you are done with the key.

	Error load(const String &in_path, bool in_public_only) override;
	Error save(const String &in_path, bool in_public_only) override;
	String save_to_string(bool in_public_only) override;
	Error load_from_string(const String &in_string_key, bool in_public_only) override;
	bool is_public_only() const override { return public_only; }

	CryptoKeyMbedTLS() {}
	~CryptoKeyMbedTLS() override {
		_clear();
	}
};

class X509CertificateMbedTLS : public X509Certificate {
	ORBLIT_SOFTCLASS(X509CertificateMbedTLS, X509Certificate);

private:
	mbedtls_x509_crt cert;
	int locks;

public:
	static X509Certificate *create(bool in_notify_postinitialize = true);
	static void make_default() { X509Certificate::_create = create; }
	static void finalize() { X509Certificate::_create = nullptr; }

	mbedtls_x509_crt *get_context() { return &cert; }

	Error load(const String &in_path) override;
	Error load_from_memory(const uint8_t *in_buffer_arg, int in_len_arg) override;
	Error save(const String &in_path) override;
	String save_to_string() override;
	Error load_from_string(const String &in_string_key) override;

	X509CertificateMbedTLS() {
		mbedtls_x509_crt_init(&cert);
		locks = 0;
	}
	~X509CertificateMbedTLS() override {
		mbedtls_x509_crt_free(&cert);
		RETURN_IF(locks);
	}

	_FORCE_INLINE_ void lock() { locks++; }
	_FORCE_INLINE_ void unlock() { locks--; }
};

class HMACContextMbedTLS : public HMACContext {
private:
	psa_mac_operation_t mac_op = PSA_MAC_OPERATION_INIT;
	psa_key_id_t key_slot = PSA_KEY_ID_NULL;
	int hash_len = 0;

	void _clear();

public:
	static HMACContext *create(bool in_notify_postinitialize = true);
	static void make_default() { HMACContext::_create = create; }
	static void finalize() { HMACContext::_create = nullptr; }

	static bool is_hash_type_allowed(HashingContext::HashType in_hash_type);

	Error start(HashingContext::HashType in_hash_type, const PackedByteArray &in_key) override;
	Error update(const PackedByteArray &in_data_arg) override;
	PackedByteArray finish() override;

	HMACContextMbedTLS() {}
	~HMACContextMbedTLS() override;
};

class CryptoMbedTLS : public Crypto {
private:
	static Ref<X509CertificateMbedTLS> default_certs;

public:
	static Crypto *create(bool in_notify_postinitialize = true);
	static void initialize_crypto();
	static void finalize_crypto();
	static Ref<X509CertificateMbedTLS> get_default_certificates();
	static void load_default_certificates(const String &in_path);
	static psa_algorithm_t psa_alg_from_hashtype(HashingContext::HashType in_hash_type, int &out_size_arg);
	static mbedtls_md_type_t md_type_from_hashtype(HashingContext::HashType in_hash_type, int &out_size_arg);

	PackedByteArray generate_random_bytes(int in_bytes_arg) override;
	Ref<CryptoKey> generate_rsa(int in_bits_arg) override;
	Ref<X509Certificate> generate_self_signed_certificate(Ref<CryptoKey> in_key, const String &in_issuer_name, const String &in_not_before, const String &in_not_after) override;
	Vector<uint8_t> sign(HashingContext::HashType in_hash_type, const Vector<uint8_t> &in_hash, Ref<CryptoKey> in_key) override;
	bool verify(HashingContext::HashType in_hash_type, const Vector<uint8_t> &in_hash, const Vector<uint8_t> &in_signature, Ref<CryptoKey> in_key) override;
	Vector<uint8_t> encrypt(Ref<CryptoKey> in_key, const Vector<uint8_t> &in_plaintext) override;
	Vector<uint8_t> decrypt(Ref<CryptoKey> in_key, const Vector<uint8_t> &in_ciphertext) override;

	CryptoMbedTLS();
	~CryptoMbedTLS() override;
};
