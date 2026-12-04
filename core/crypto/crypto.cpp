/**************************************************************************/
/*  crypto.cpp                                                            */

#include "crypto.h"

#include "core/object/class_registry.h"

/// Resources

CryptoKey *(*CryptoKey::_create)(bool in_notify_postinitialize) = nullptr;
CryptoKey *CryptoKey::create(bool in_notify_postinitialize) {
	if (_create) {
		return _create(in_notify_postinitialize);
	}
	return nullptr;
}

void CryptoKey::register_members() {
	ClassRegistry::bind_method(D_METHOD("save", "path", "public_only"), &CryptoKey::save, DEFVAL(false));
	ClassRegistry::bind_method(D_METHOD("load", "path", "public_only"), &CryptoKey::load, DEFVAL(false));
	ClassRegistry::bind_method(D_METHOD("is_public_only"), &CryptoKey::is_public_only);
	ClassRegistry::bind_method(D_METHOD("save_to_string", "public_only"), &CryptoKey::save_to_string, DEFVAL(false));
	ClassRegistry::bind_method(D_METHOD("load_from_string", "string_key", "public_only"), &CryptoKey::load_from_string, DEFVAL(false));
}

X509Certificate *(*X509Certificate::_create)(bool in_notify_postinitialize) = nullptr;
X509Certificate *X509Certificate::create(bool in_notify_postinitialize) {
	if (_create) {
		return _create(in_notify_postinitialize);
	}
	return nullptr;
}

void X509Certificate::register_members() {
	ClassRegistry::bind_method(D_METHOD("save", "path"), &X509Certificate::save);
	ClassRegistry::bind_method(D_METHOD("load", "path"), &X509Certificate::load);
	ClassRegistry::bind_method(D_METHOD("save_to_string"), &X509Certificate::save_to_string);
	ClassRegistry::bind_method(D_METHOD("load_from_string", "string"), &X509Certificate::load_from_string);
}

/// TLSOptions

Ref<TLSOptions> TLSOptions::client(Ref<X509Certificate> in_trusted_chain, const String &in_common_name_override) {
	Ref<TLSOptions> opts;
	opts.instantiate();
	opts->mode = MODE_CLIENT;
	opts->trusted_ca_chain = in_trusted_chain;
	opts->common_name = in_common_name_override;
	return opts;
}

Ref<TLSOptions> TLSOptions::client_unsafe(Ref<X509Certificate> in_trusted_chain) {
	Ref<TLSOptions> opts;
	opts.instantiate();
	opts->mode = MODE_CLIENT_UNSAFE;
	opts->trusted_ca_chain = in_trusted_chain;
	return opts;
}

Ref<TLSOptions> TLSOptions::server(Ref<CryptoKey> in_own_key, Ref<X509Certificate> in_own_certificate) {
	Ref<TLSOptions> opts;
	opts.instantiate();
	opts->mode = MODE_SERVER;
	opts->own_certificate = in_own_certificate;
	opts->private_key = in_own_key;
	return opts;
}

void TLSOptions::register_members() {
	ClassRegistry::bind_static_method("TLSOptions", D_METHOD("client", "trusted_chain", "common_name_override"), &TLSOptions::client, DEFVAL(Ref<X509Certificate>()), DEFVAL(String()));
	ClassRegistry::bind_static_method("TLSOptions", D_METHOD("client_unsafe", "trusted_chain"), &TLSOptions::client_unsafe, DEFVAL(Ref<X509Certificate>()));
	ClassRegistry::bind_static_method("TLSOptions", D_METHOD("server", "key", "certificate"), &TLSOptions::server);

	ClassRegistry::bind_method(D_METHOD("is_server"), &TLSOptions::is_server);
	ClassRegistry::bind_method(D_METHOD("is_unsafe_client"), &TLSOptions::is_unsafe_client);
	ClassRegistry::bind_method(D_METHOD("get_common_name_override"), &TLSOptions::get_common_name_override);
	ClassRegistry::bind_method(D_METHOD("get_trusted_ca_chain"), &TLSOptions::get_trusted_ca_chain);
	ClassRegistry::bind_method(D_METHOD("get_private_key"), &TLSOptions::get_private_key);
	ClassRegistry::bind_method(D_METHOD("get_own_certificate"), &TLSOptions::get_own_certificate);
}

/// HMACContext

void HMACContext::register_members() {
	ClassRegistry::bind_method(D_METHOD("start", "hash_type", "key"), &HMACContext::start);
	ClassRegistry::bind_method(D_METHOD("update", "data"), &HMACContext::update);
	ClassRegistry::bind_method(D_METHOD("finish"), &HMACContext::finish);
}

HMACContext *(*HMACContext::_create)(bool in_notify_postinitialize) = nullptr;
HMACContext *HMACContext::create(bool in_notify_postinitialize) {
	if (_create) {
		return _create(in_notify_postinitialize);
	}
	RETURN_VALUE_AFTER_ERROR_MSG(nullptr, "HMACContext is not available when the mbedtls module is disabled.");
}

/// Crypto

void (*Crypto::_load_default_certificates)(const String &in_path) = nullptr;
Crypto *(*Crypto::_create)(bool in_notify_postinitialize) = nullptr;
Crypto *Crypto::create(bool in_notify_postinitialize) {
	if (_create) {
		return _create(in_notify_postinitialize);
	}
	RETURN_VALUE_AFTER_ERROR_MSG(nullptr, "Crypto is not available when the mbedtls module is disabled.");
}

void Crypto::load_default_certificates(const String &in_path) {
	if (_load_default_certificates) {
		_load_default_certificates(in_path);
	}
}

PackedByteArray Crypto::hmac_digest(HashingContext::HashType in_hash_type, const PackedByteArray &in_key, const PackedByteArray &in_msg_arg) {
	Ref<HMACContext> ctx = Ref<HMACContext>(HMACContext::create());
	RETURN_VALUE_IF_MSG(ctx.is_null(), PackedByteArray(), "HMAC is not available without mbedtls module.");
	Error err = ctx->start(in_hash_type, in_key);
	RETURN_VALUE_IF(err != OK, PackedByteArray());
	err = ctx->update(in_msg_arg);
	RETURN_VALUE_IF(err != OK, PackedByteArray());
	return ctx->finish();
}

// Compares two HMACS for equality without leaking timing information in order to prevent timing attacks.
// @see: https://paragonie.com/blog/2015/11/preventing-timing-attacks-on-string-comparison-with-double-hmac-strategy
bool Crypto::constant_time_compare(const PackedByteArray &in_trusted, const PackedByteArray &in_received) {
	const uint8_t *t = in_trusted.ptr();
	const uint8_t *r = in_received.ptr();
	int tlen = in_trusted.size();
	int rlen = in_received.size();
	// If the lengths are different then nothing else matters.
	if (tlen != rlen) {
		return false;
	}

	uint8_t v = 0;
	for (int i = 0; i < tlen; i++) {
		v |= t[i] ^ r[i];
	}
	return v == 0;
}

void Crypto::register_members() {
	ClassRegistry::bind_method(D_METHOD("generate_random_bytes", "size"), &Crypto::generate_random_bytes);
	ClassRegistry::bind_method(D_METHOD("generate_rsa", "size"), &Crypto::generate_rsa);
	ClassRegistry::bind_method(D_METHOD("generate_self_signed_certificate", "key", "issuer_name", "not_before", "not_after"), &Crypto::generate_self_signed_certificate, DEFVAL("CN=myserver,O=myorganisation,C=IT"), DEFVAL("20140101000000"), DEFVAL("20340101000000"));
	ClassRegistry::bind_method(D_METHOD("sign", "hash_type", "hash", "key"), &Crypto::sign);
	ClassRegistry::bind_method(D_METHOD("verify", "hash_type", "hash", "signature", "key"), &Crypto::verify);
	ClassRegistry::bind_method(D_METHOD("encrypt", "key", "plaintext"), &Crypto::encrypt);
	ClassRegistry::bind_method(D_METHOD("decrypt", "key", "ciphertext"), &Crypto::decrypt);
	ClassRegistry::bind_method(D_METHOD("hmac_digest", "hash_type", "key", "msg"), &Crypto::hmac_digest);
	ClassRegistry::bind_method(D_METHOD("constant_time_compare", "trusted", "received"), &Crypto::constant_time_compare);
}
