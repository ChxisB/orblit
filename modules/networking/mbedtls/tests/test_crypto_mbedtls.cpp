/**************************************************************************/
/*  test_crypto_mbedtls.cpp                                               */

#include "test_crypto_mbedtls.h"

#include "../crypto_mbedtls.h"

#include "core/crypto/crypto_resource_format.h"
#include "core/io/file_access.h"
#include "tests/test_macros.h"
#include "tests/test_utils.h"

namespace TestCryptoMbedTLS {

void hmac_digest_test(HashingContext::HashType ht, String expected_hex) {
	CryptoMbedTLS crypto;
	PackedByteArray key = String("supersecretkey").to_utf8_buffer();
	PackedByteArray msg = String("Return of the MAC!").to_utf8_buffer();
	PackedByteArray digest = crypto.hmac_digest(ht, key, msg);
	String hex = String::hex_encode_buffer(digest.ptr(), digest.size());
	CHECK(hex == expected_hex);
}

void hmac_context_digest_test(HashingContext::HashType ht, String expected_hex) {
	HMACContextMbedTLS ctx;
	PackedByteArray key = String("supersecretkey").to_utf8_buffer();
	PackedByteArray msg1 = String("Return of ").to_utf8_buffer();
	PackedByteArray msg2 = String("the MAC!").to_utf8_buffer();
	Error err = ctx.start(ht, key);
	CHECK(err == OK);
	err = ctx.update(msg1);
	CHECK(err == OK);
	err = ctx.update(msg2);
	CHECK(err == OK);
	PackedByteArray digest = ctx.finish();
	String hex = String::hex_encode_buffer(digest.ptr(), digest.size());
	CHECK(hex == expected_hex);
}

Ref<CryptoKey> load_key(const String &in_key_path, bool in_public_only) {
	Ref<CryptoKey> key(heap_new(CryptoKeyMbedTLS));
	REQUIRE(key.is_valid());
	Error err = key->load(in_key_path, in_public_only);
	REQUIRE(err == OK);
	return key;
}

String read_file_s(const String &in_file_path) {
	Ref<FileAccess> file_access = FileAccess::open(in_file_path, FileAccess::READ);
	REQUIRE(file_access.is_valid());
	return file_access->get_as_utf8_string();
}

bool files_equal(const String &in_in_path, const String &in_out_path) {
	const String s_in = read_file_s(in_in_path);
	const String s_out = read_file_s(in_out_path);
	return s_in == s_out;
}

void crypto_key_public_only_test(const String &in_key_path, bool in_public_only) {
	Ref<CryptoKey> crypto_key = load_key(in_key_path, in_public_only);
	bool is_equal = crypto_key->is_public_only() == in_public_only;
	CHECK(is_equal);
}

void crypto_key_save_test(const String &in_in_path, const String &in_out_path, bool in_public_only) {
	Ref<CryptoKey> crypto_key = load_key(in_in_path, in_public_only);
	crypto_key->save(in_out_path, in_public_only);
	bool is_equal = files_equal(in_in_path, in_out_path);
	CHECK(is_equal);
}

void crypto_key_save_public_only_test(const String &in_in_priv_path, const String &in_in_pub_path, const String &in_out_path) {
	Ref<CryptoKey> crypto_key = load_key(in_in_priv_path, false);
	crypto_key->save(in_out_path, true);
	bool is_equal = files_equal(in_in_pub_path, in_out_path);
	CHECK(is_equal);
}

void crypto_key_generate_save_load(const String &in_out_priv_path, const String &in_out_pub_path) {
	Ref<Crypto> c(heap_new(CryptoMbedTLS));
	REQUIRE(c.is_valid());
	Ref<CryptoKey> key = c->generate_rsa(1024);
	CHECK(key->save_to_string() != key->save_to_string(true));
	Error err = key->save(in_out_priv_path);
	REQUIRE(err == OK);
	err = key->save(in_out_pub_path, true);
	REQUIRE(err == OK);
	Ref<CryptoKey> priv = load_key(in_out_priv_path, false);
	Ref<CryptoKey> pub = load_key(in_out_pub_path, true);
	CHECK(pub->save_to_string(true) != priv->save_to_string());
	CHECK(pub->save_to_string(true) == priv->save_to_string(true));
	CHECK(pub->save_to_string(true) == key->save_to_string(true));
	CHECK(key->save_to_string() == priv->save_to_string());
}

void crypto_generate_sign_verify_test(HashingContext::HashType in_hash_type, const Vector<uint8_t> &in_hash) {
	Ref<Crypto> c(heap_new(CryptoMbedTLS));
	REQUIRE(c.is_valid());
	Ref<CryptoKey> key = c->generate_rsa(1024);
	Vector<uint8_t> signature = c->sign(in_hash_type, in_hash, key);
	CHECK(signature.size() > 0);
	bool valid = c->verify(in_hash_type, in_hash, signature, key);
	CHECK(valid);
	Ref<CryptoKey> pub(heap_new(CryptoKeyMbedTLS));
	pub->load_from_string(key->save_to_string(true), true);
	valid = c->verify(in_hash_type, in_hash, signature, pub);
	CHECK(valid);
}

void crypto_sign_verify_test(const String &in_in_priv_path, const String &in_in_pub_path, HashingContext::HashType in_hash_type, const Vector<uint8_t> &in_hash) {
	Ref<CryptoKey> priv = load_key(in_in_priv_path, false);
	Ref<CryptoKey> pub = load_key(in_in_pub_path, true);
	Ref<Crypto> c(heap_new(CryptoMbedTLS));
	REQUIRE(c.is_valid());
	Vector<uint8_t> signature = c->sign(in_hash_type, in_hash, priv);
	CHECK(signature.size() > 0);
	bool valid = c->verify(in_hash_type, in_hash, signature, pub);
	CHECK(valid);
}

void crypto_verify_test(const String &in_in_pub_path, HashingContext::HashType in_hash_type, const Vector<uint8_t> &in_hash, const Vector<uint8_t> &in_signature, bool in_expected) {
	Ref<CryptoKey> pub = load_key(in_in_pub_path, true);
	Ref<Crypto> c(heap_new(CryptoMbedTLS));
	REQUIRE(c.is_valid());
	bool valid = c->verify(in_hash_type, in_hash, in_signature, pub);
	CHECK_EQ(valid, in_expected);
}

bool equals(const PackedByteArray &in_a_arg, const PackedByteArray &in_b_arg) {
	if (in_a_arg.size() != in_b_arg.size()) {
		return false;
	}
	if (in_a_arg.is_empty()) {
		return true;
	}
	return memcmp(in_a_arg.ptr(), in_b_arg.ptr(), in_a_arg.size()) == 0;
}

void crypto_encrypt_decrypt_test(const String &in_in_priv_path, const String &in_in_pub_path, const Vector<uint8_t> &in_message) {
	Ref<CryptoKey> priv = load_key(in_in_priv_path, false);
	Ref<CryptoKey> pub = load_key(in_in_pub_path, true);
	Ref<Crypto> c(heap_new(CryptoMbedTLS));
	REQUIRE(c.is_valid());
	Vector<uint8_t> ciphertext = c->encrypt(pub, in_message);
	Vector<uint8_t> plaintext = c->decrypt(priv, ciphertext);
	CHECK(equals(plaintext, in_message));
}

void crypto_decrypt_test(const String &in_in_priv_path, const Vector<uint8_t> &in_ciphertext, const Vector<uint8_t> &in_message, bool in_valid, bool in_try_pub_key) {
	Ref<CryptoKey> priv = load_key(in_in_priv_path, in_try_pub_key);
	Ref<Crypto> c(heap_new(CryptoMbedTLS));
	REQUIRE(c.is_valid());
	Vector<uint8_t> plaintext = c->decrypt(priv, in_ciphertext);
	CHECK_EQ(equals(plaintext, in_message), in_valid);
}

void crypto_resource_format_loader_test(const String &in_path, Error in_expected) {
	Ref<ResourceFormatLoaderCrypto> loader;
	const String el = in_path.get_extension().to_lower();
	loader.instantiate();
	Error err = ERR_BUG;
	Ref<Resource> res = loader->load(in_path, "", &err);
	CHECK_EQ(err, in_expected);
	CHECK_EQ(in_expected == OK, res.is_valid());
	if (res.is_null()) {
		return;
	}
	if (el == "pub" || el == "key") {
		CHECK_EQ(res->get_class(), "CryptoKey");
		CryptoKey *key = Object::cast_to<CryptoKey>(res.ptr());
		CHECK(key != nullptr);
		if (!key) {
			return;
		}
		CHECK_EQ(key->is_public_only(), el == "pub");
	} else if (el == "crt") {
		CHECK_EQ(res->get_class(), "X509Certificate");
	} else {
		CHECK(false);
	}
}

} // namespace TestCryptoMbedTLS
