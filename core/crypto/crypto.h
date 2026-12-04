/**************************************************************************/
/*  crypto.h                                                              */

#pragma once

#include "core/crypto/hashing_context.h"
#include "core/io/resource.h"
#include "core/object/ref_counted.h"

class CryptoKey : public Resource {
	ORBLIT_CLASS(CryptoKey, Resource);

protected:
	static void register_members();
	static CryptoKey *(*_create)(bool in_notify_postinitialize);

public:
	static CryptoKey *create(bool in_notify_postinitialize = true);
	virtual Error load(const String &in_path, bool in_public_only = false) = 0;
	virtual Error save(const String &in_path, bool in_public_only = false) = 0;
	virtual String save_to_string(bool in_public_only = false) = 0;
	virtual Error load_from_string(const String &in_string_key, bool in_public_only = false) = 0;
	virtual bool is_public_only() const = 0;
};

class X509Certificate : public Resource {
	ORBLIT_CLASS(X509Certificate, Resource);

protected:
	static void register_members();
	static X509Certificate *(*_create)(bool in_notify_postinitialize);

public:
	static X509Certificate *create(bool in_notify_postinitialize = true);
	virtual Error load(const String &in_path) = 0;
	virtual Error load_from_memory(const uint8_t *in_buffer_arg, int in_len_arg) = 0;
	virtual Error save(const String &in_path) = 0;
	virtual String save_to_string() = 0;
	virtual Error load_from_string(const String &in_string_arg) = 0;
};

class TLSOptions : public RefCounted {
	ORBLIT_CLASS(TLSOptions, RefCounted);

private:
	enum Mode {
		MODE_CLIENT = 0,
		MODE_CLIENT_UNSAFE = 1,
		MODE_SERVER = 2,
	};

	Mode mode = MODE_CLIENT;
	String common_name;
	Ref<X509Certificate> trusted_ca_chain;
	Ref<X509Certificate> own_certificate;
	Ref<CryptoKey> private_key;

protected:
	static void register_members();

public:
	static Ref<TLSOptions> client(Ref<X509Certificate> in_trusted_chain = Ref<X509Certificate>(), const String &in_common_name_override = String());
	static Ref<TLSOptions> client_unsafe(Ref<X509Certificate> in_trusted_chain);
	static Ref<TLSOptions> server(Ref<CryptoKey> in_own_key, Ref<X509Certificate> in_own_certificate);

	String get_common_name_override() const { return common_name; }
	Ref<X509Certificate> get_trusted_ca_chain() const { return trusted_ca_chain; }
	Ref<X509Certificate> get_own_certificate() const { return own_certificate; }
	Ref<CryptoKey> get_private_key() const { return private_key; }
	bool is_server() const { return mode == MODE_SERVER; }
	bool is_unsafe_client() const { return mode == MODE_CLIENT_UNSAFE; }
};

class HMACContext : public RefCounted {
	ORBLIT_CLASS(HMACContext, RefCounted);

protected:
	static void register_members();
	static HMACContext *(*_create)(bool in_notify_postinitialize);

public:
	static HMACContext *create(bool in_notify_postinitialize = true);

	virtual Error start(HashingContext::HashType in_hash_type, const PackedByteArray &in_key) = 0;
	virtual Error update(const PackedByteArray &in_data_arg) = 0;
	virtual PackedByteArray finish() = 0;

	virtual ~HMACContext() {}
};

class Crypto : public RefCounted {
	ORBLIT_CLASS(Crypto, RefCounted);

protected:
	static void register_members();
	static Crypto *(*_create)(bool in_notify_postinitialize);
	static void (*_load_default_certificates)(const String &in_path);

public:
	static Crypto *create(bool in_notify_postinitialize = true);
	static void load_default_certificates(const String &in_path);

	virtual PackedByteArray generate_random_bytes(int in_bytes_arg) = 0;
	virtual Ref<CryptoKey> generate_rsa(int in_bytes_arg) = 0;
	virtual Ref<X509Certificate> generate_self_signed_certificate(Ref<CryptoKey> in_key, const String &in_issuer_name, const String &in_not_before, const String &in_not_after) = 0;

	virtual Vector<uint8_t> sign(HashingContext::HashType in_hash_type, const Vector<uint8_t> &in_hash, Ref<CryptoKey> in_key) = 0;
	virtual bool verify(HashingContext::HashType in_hash_type, const Vector<uint8_t> &in_hash, const Vector<uint8_t> &in_signature, Ref<CryptoKey> in_key) = 0;
	virtual Vector<uint8_t> encrypt(Ref<CryptoKey> in_key, const Vector<uint8_t> &in_plaintext) = 0;
	virtual Vector<uint8_t> decrypt(Ref<CryptoKey> in_key, const Vector<uint8_t> &in_ciphertext) = 0;

	PackedByteArray hmac_digest(HashingContext::HashType in_hash_type, const PackedByteArray &in_key, const PackedByteArray &in_msg_arg);

	// Compares two PackedByteArrays for equality without leaking timing information in order to prevent timing attacks.
	// @see: https://paragonie.com/blog/2015/11/preventing-timing-attacks-on-string-comparison-with-double-hmac-strategy
	bool constant_time_compare(const PackedByteArray &in_trusted, const PackedByteArray &in_received);
};
