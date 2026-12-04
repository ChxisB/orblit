/**************************************************************************/
/*  crypto_mbedtls.cpp                                                    */

#include "crypto_mbedtls.h"

#include "mbedtls_cpp_compat.h"

#include "core/io/certs_compressed.gen.h"
#include "core/io/compression.h"
#include "core/io/file_access.h"
#include "core/object/class_registry.h"
#include "core/os/os.h"

#include <mbedtls/debug.h>
#include <mbedtls/md.h>
#include <mbedtls/pem.h>
#include <mbedtls/psa_util.h>

#define PEM_BEGIN_CRT "-----BEGIN CERTIFICATE-----\n"
#define PEM_END_CRT "-----END CERTIFICATE-----\n"
#define PEM_MIN_SIZE 54

#if MBEDTLS_VERSION_MAJOR < 4
int orblit_mbedtls_random_compat(void *in_rng, unsigned char *out_output, size_t in_output_len) {
	return psa_generate_random(out_output, in_output_len);
}
#endif

CryptoKey *CryptoKeyMbedTLS::create(bool in_notify_postinitialize) {
	return static_cast<CryptoKey *>(ClassRegistry::creator<CryptoKeyMbedTLS>(in_notify_postinitialize));
}

Ref<CryptoKeyMbedTLS> CryptoKeyMbedTLS::generate(psa_key_type_t in_type_arg, size_t in_size_arg) {
	psa_key_id_t slot = PSA_KEY_ID_NULL;
	psa_key_attributes_t attr = PSA_KEY_ATTRIBUTES_INIT;
	psa_set_key_type(&attr, in_type_arg);
	psa_set_key_usage_flags(&attr, PSA_KEY_USAGE_EXPORT | PSA_KEY_USAGE_COPY);
	psa_set_key_bits(&attr, in_size_arg);
	int ret = psa_generate_key(&attr, &slot);
	RETURN_VALUE_IF(ret != 0, nullptr);
	Ref<CryptoKeyMbedTLS> out;
	out.instantiate();
	out->public_only = false;
	out->pk_slot = slot;
	out->pk_type = in_type_arg;
	out->pk_size = in_size_arg;
	return out;
}

Error CryptoKeyMbedTLS::load(const String &in_path, bool in_public_only) {
	PackedByteArray out;
	Ref<FileAccess> f = FileAccess::open(in_path, FileAccess::READ);
	RETURN_VALUE_IF_MSG(f.is_null(), ERR_FILE_CANT_OPEN, "Cannot open CryptoKeyMbedTLS file '" + in_path + "'.");

	uint64_t flen = f->get_length();
	out.resize(flen + 1);
	f->get_buffer(out.ptrw(), flen);
	out.write[flen] = 0; // string terminator

	int ret = _parse_key(out.ptr(), out.size(), in_public_only);
	// We MUST zeroize the memory for safety!
	mbedtls_platform_zeroize(out.ptrw(), out.size());
	RETURN_VALUE_IF_MSG(ret, FAILED, "Error parsing key '" + itos(ret) + "'.");

	public_only = in_public_only;
	return OK;
}

Error CryptoKeyMbedTLS::save(const String &in_path, bool in_public_only) {
	RETURN_VALUE_IF_MSG(public_only && !in_public_only, ERR_INVALID_PARAMETER, "The key only has the public part. Cannot save as a private key.");
	Ref<FileAccess> f = FileAccess::open(in_path, FileAccess::WRITE);
	RETURN_VALUE_IF_MSG(f.is_null(), ERR_FILE_CANT_OPEN, "Cannot save CryptoKeyMbedTLS file '" + in_path + "'.");

	mbedtls_pk_context ctx;
	mbedtls_pk_init(&ctx);
	int ret = 0;
	if (in_public_only) {
		ret = mbedtls_pk_copy_public_from_psa(pk_slot, &ctx);
	} else {
		ret = mbedtls_pk_copy_from_psa(pk_slot, &ctx);
	}
	if (ret) {
		mbedtls_pk_free(&ctx);
		RETURN_VALUE_AFTER_ERROR_MSG(FAILED, "Failed to import key: " + itos(ret));
	}

	unsigned char w[16000];
	memset(w, 0, sizeof(w));
	if (in_public_only) {
		ret = mbedtls_pk_write_pubkey_pem(&ctx, w, sizeof(w));
	} else {
		ret = mbedtls_pk_write_key_pem(&ctx, w, sizeof(w));
	}
	mbedtls_pk_free(&ctx);

	if (ret != 0) {
		mbedtls_platform_zeroize(w, sizeof(w)); // Zeroize anything we might have written.
		RETURN_VALUE_AFTER_ERROR_MSG(FAILED, "Error writing key '" + itos(ret) + "'.");
	}

	size_t len = strlen((char *)w);
	f->store_buffer(w, len);
	mbedtls_platform_zeroize(w, sizeof(w)); // Zeroize temporary buffer.
	return OK;
}

Error CryptoKeyMbedTLS::load_from_string(const String &in_string_key, bool in_public_only) {
	const CharString string_key_utf8 = in_string_key.utf8();
	int ret = _parse_key((const unsigned char *)string_key_utf8.get_data(), string_key_utf8.size(), in_public_only);
	RETURN_VALUE_IF_MSG(ret, FAILED, "Error parsing key '" + itos(ret) + "'.");

	public_only = in_public_only;
	return OK;
}

String CryptoKeyMbedTLS::save_to_string(bool in_public_only) {
	RETURN_VALUE_IF_MSG(public_only && !in_public_only, "", "The key only has the public part. Cannot save as a private key.");
	mbedtls_pk_context ctx;
	mbedtls_pk_init(&ctx);
	int ret = 0;
	if (in_public_only) {
		ret = mbedtls_pk_copy_public_from_psa(pk_slot, &ctx);
	} else {
		ret = mbedtls_pk_copy_from_psa(pk_slot, &ctx);
	}
	if (ret) {
		mbedtls_pk_free(&ctx);
		RETURN_VALUE_AFTER_ERROR_MSG("", "Failed to import key: " + itos(ret));
	}

	unsigned char w[16000];
	memset(w, 0, sizeof(w));
	if (in_public_only) {
		ret = mbedtls_pk_write_pubkey_pem(&ctx, w, sizeof(w));
	} else {
		ret = mbedtls_pk_write_key_pem(&ctx, w, sizeof(w));
	}
	mbedtls_pk_free(&ctx);
	if (ret != 0) {
		mbedtls_platform_zeroize(w, sizeof(w));
		RETURN_VALUE_AFTER_ERROR_MSG("", "Error saving key '" + itos(ret) + "'.");
	}
	String s = String::utf8((char *)w);
	return s;
}

psa_key_id_t CryptoKeyMbedTLS::reimport(psa_key_usage_t in_usage, psa_algorithm_t in_alg) {
	RETURN_VALUE_IF(pk_slot == PSA_KEY_ID_NULL, PSA_KEY_ID_NULL);

	// We can't copy the key, as we are not allowed to change the usage/algorithm.
	// We will need to export and reimport the key.
	psa_key_id_t slot = PSA_KEY_ID_NULL;
	int size = PSA_EXPORT_KEY_OUTPUT_SIZE(pk_type, pk_size);
	uint8_t *buf = (uint8_t *)alloca(size);
	size_t out_size = 0;
	int ret = psa_export_key(pk_slot, buf, size, &out_size);
	RETURN_VALUE_IF_MSG(ret, slot, "Failed to export the key: " + itos(ret));

	psa_key_attributes_t attr = PSA_KEY_ATTRIBUTES_INIT;
	psa_set_key_type(&attr, pk_type);
	psa_set_key_bits(&attr, pk_size);
	psa_set_key_usage_flags(&attr, in_usage);
	psa_set_key_algorithm(&attr, in_alg);
	ret = psa_import_key(&attr, buf, out_size, &slot);
	mbedtls_platform_zeroize(buf, size);

	RETURN_VALUE_IF_MSG(ret, slot, "Failed to re-import key: " + itos(ret));
	return slot;
}

void CryptoKeyMbedTLS::_clear() {
	psa_destroy_key(pk_slot);
	pk_slot = PSA_KEY_ID_NULL;
	pk_type = PSA_KEY_TYPE_NONE;
	pk_size = 0;
}

int CryptoKeyMbedTLS::_parse_key(const uint8_t *in_buf_arg, int in_size_arg, bool in_public_only) {
	_clear();

	// Not yet fully supported via PSA
	// See: https://github.com/ARM-software/psa-api/issues/50
	psa_key_usage_t flags = PSA_KEY_USAGE_VERIFY_HASH;
	mbedtls_pk_context ctx;
	mbedtls_pk_init(&ctx);
	int ret = -1;
	if (in_public_only) {
		ret = mbedtls_pk_parse_public_key(&ctx, in_buf_arg, in_size_arg);
	} else {
		flags = PSA_KEY_USAGE_SIGN_HASH;
		ret = mbedtls_pk_parse_key(&ctx, in_buf_arg, in_size_arg, nullptr, ORBLIT_MBEDTLS_COMPAT_ARGS(0));
	}
	if (ret) {
		mbedtls_pk_free(&ctx);
		RETURN_VALUE_AFTER_ERROR_MSG(PSA_ERROR_GENERIC_ERROR, "Failed to parse key " + itos(ret));
	}
	psa_key_attributes_t import_attr = PSA_KEY_ATTRIBUTES_INIT;
	ret = mbedtls_pk_get_psa_attributes(&ctx, flags, &import_attr);
	if (ret) {
		mbedtls_pk_free(&ctx);
		RETURN_VALUE_AFTER_ERROR_MSG(PSA_ERROR_GENERIC_ERROR, "Failed to get key attributes " + itos(ret));
	}
	pk_type = psa_get_key_type(&import_attr);
	pk_size = psa_get_key_bits(&import_attr);
	psa_reset_key_attributes(&import_attr);

	psa_key_attributes_t attr = PSA_KEY_ATTRIBUTES_INIT;
	psa_set_key_type(&attr, pk_type);
	psa_set_key_bits(&attr, pk_size);
	psa_set_key_usage_flags(&attr, PSA_KEY_USAGE_EXPORT | PSA_KEY_USAGE_COPY);
	ret = mbedtls_pk_import_into_psa(&ctx, &attr, &pk_slot);
	mbedtls_pk_free(&ctx);
	if (ret != PSA_SUCCESS) {
		_clear();
	}
	return ret;
}

X509Certificate *X509CertificateMbedTLS::create(bool in_notify_postinitialize) {
	return static_cast<X509Certificate *>(ClassRegistry::creator<X509CertificateMbedTLS>(in_notify_postinitialize));
}

Error X509CertificateMbedTLS::load(const String &in_path) {
	RETURN_VALUE_IF_MSG(locks, ERR_ALREADY_IN_USE, "Certificate is already in use.");

	PackedByteArray out;
	Ref<FileAccess> f = FileAccess::open(in_path, FileAccess::READ);
	RETURN_VALUE_IF_MSG(f.is_null(), ERR_FILE_CANT_OPEN, vformat("Cannot open X509CertificateMbedTLS file '%s'.", in_path));

	uint64_t flen = f->get_length();
	out.resize(flen + 1);
	f->get_buffer(out.ptrw(), flen);
	out.write[flen] = 0; // string terminator

	int ret = mbedtls_x509_crt_parse(&cert, out.ptr(), out.size());
	RETURN_VALUE_IF_MSG(ret < 0, FAILED, vformat("Error parsing X509 certificates from file '%s': %d.", in_path, ret));
	if (ret > 0) { // Some certs parsed fine, don't error.
		print_verbose(vformat("MbedTLS: Some X509 certificates could not be parsed from file '%s' (%d certificates skipped).", in_path, ret));
	}

	return OK;
}

Error X509CertificateMbedTLS::load_from_memory(const uint8_t *in_buffer_arg, int in_len_arg) {
	RETURN_VALUE_IF_MSG(locks, ERR_ALREADY_IN_USE, "Certificate is already in use.");

	int ret = mbedtls_x509_crt_parse(&cert, in_buffer_arg, in_len_arg);
	RETURN_VALUE_IF_MSG(ret < 0, FAILED, vformat("Error parsing X509 certificates: %d.", ret));
	if (ret > 0) { // Some certs parsed fine, don't error.
		print_verbose(vformat("MbedTLS: Some X509 certificates could not be parsed (%d certificates skipped).", ret));
	}
	return OK;
}

Error X509CertificateMbedTLS::save(const String &in_path) {
	Ref<FileAccess> f = FileAccess::open(in_path, FileAccess::WRITE);
	RETURN_VALUE_IF_MSG(f.is_null(), ERR_FILE_CANT_OPEN, vformat("Cannot save X509CertificateMbedTLS file '%s'.", in_path));

	mbedtls_x509_crt *crt = &cert;
	while (crt) {
		unsigned char w[4096];
		size_t wrote = 0;
		int ret = mbedtls_pem_write_buffer(PEM_BEGIN_CRT, PEM_END_CRT, cert.raw.p, cert.raw.len, w, sizeof(w), &wrote);
		if (ret != 0 || wrote == 0) {
			RETURN_VALUE_AFTER_ERROR_MSG(FAILED, "Error writing certificate '" + itos(ret) + "'.");
		}

		f->store_buffer(w, wrote - 1); // don't write the string terminator
		crt = crt->next;
	}
	return OK;
}

String X509CertificateMbedTLS::save_to_string() {
	String buffer;
	mbedtls_x509_crt *crt = &cert;
	while (crt) {
		unsigned char w[4096];
		size_t wrote = 0;
		int ret = mbedtls_pem_write_buffer(PEM_BEGIN_CRT, PEM_END_CRT, cert.raw.p, cert.raw.len, w, sizeof(w), &wrote);
		RETURN_VALUE_IF_MSG(ret != 0 || wrote == 0, String(), "Error saving the certificate.");

		// PEM is base64, aka ascii
		buffer += String::ascii(Span((char *)w, wrote - 1));
		crt = crt->next;
	}
	if (buffer.length() <= PEM_MIN_SIZE) {
		// When the returned value of variable 'buffer' would consist of no Base-64 data, return an empty String instead.
		return String();
	}
	return buffer;
}

Error X509CertificateMbedTLS::load_from_string(const String &in_string_key) {
	RETURN_VALUE_IF_MSG(locks, ERR_ALREADY_IN_USE, "Certificate is already in use.");
	CharString cs = in_string_key.utf8();

	int ret = mbedtls_x509_crt_parse(&cert, (const unsigned char *)cs.get_data(), cs.size());
	RETURN_VALUE_IF_MSG(ret < 0, FAILED, vformat("Error parsing X509 certificates: %d.", ret));
	if (ret > 0) { // Some certs parsed fine, don't error.
		print_verbose(vformat("MbedTLS: Some X509 certificates could not be parsed (%d certificates skipped).", ret));
	}

	return OK;
}

bool HMACContextMbedTLS::is_hash_type_allowed(HashingContext::HashType in_hash_type) {
	switch (in_hash_type) {
		case HashingContext::HASH_SHA1:
		case HashingContext::HASH_SHA256:
			return true;
		default:
			return false;
	}
}

HMACContext *HMACContextMbedTLS::create(bool in_notify_postinitialize) {
	return static_cast<HMACContext *>(ClassRegistry::creator<HMACContextMbedTLS>(in_notify_postinitialize));
}

Error HMACContextMbedTLS::start(HashingContext::HashType in_hash_type, const PackedByteArray &in_key) {
	RETURN_VALUE_IF_MSG(key_slot != PSA_KEY_ID_NULL, ERR_FILE_ALREADY_IN_USE, "HMACContext already started.");

	// HMAC keys can be any size.
	RETURN_VALUE_IF_MSG(in_key.is_empty(), ERR_INVALID_PARAMETER, "Key must not be empty.");

	bool allowed = HMACContextMbedTLS::is_hash_type_allowed(in_hash_type);
	RETURN_VALUE_IF_MSG(!allowed, ERR_INVALID_PARAMETER, "Unsupported hash type.");

	psa_algorithm_t ht = PSA_ALG_HMAC(CryptoMbedTLS::psa_alg_from_hashtype(in_hash_type, hash_len));
	psa_key_attributes_t attr = PSA_KEY_ATTRIBUTES_INIT;
	psa_set_key_type(&attr, PSA_KEY_TYPE_HMAC);
	psa_set_key_algorithm(&attr, ht);
	psa_set_key_usage_flags(&attr, PSA_KEY_USAGE_SIGN_HASH);
	int ret = psa_import_key(&attr, in_key.ptr(), in_key.size(), &key_slot);
	RETURN_VALUE_IF_MSG(ret != PSA_SUCCESS, FAILED, "Error import key: " + itos(ret));

	ret = psa_mac_sign_setup(&mac_op, key_slot, ht);
	if (ret != PSA_SUCCESS) {
		_clear();
		RETURN_VALUE_AFTER_ERROR_MSG(FAILED, "Failed to setup HMAC signing: " + itos(ret));
	}
	return OK;
}

Error HMACContextMbedTLS::update(const PackedByteArray &in_data_arg) {
	RETURN_VALUE_IF_MSG(key_slot == PSA_KEY_ID_NULL, ERR_INVALID_DATA, "Start must be called before update.");

	RETURN_VALUE_IF_MSG(in_data_arg.is_empty(), ERR_INVALID_PARAMETER, "Src must not be empty.");

	int ret = psa_mac_update(&mac_op, (const uint8_t *)in_data_arg.ptr(), (size_t)in_data_arg.size());
	RETURN_VALUE_IF_MSG(ret != PSA_SUCCESS, FAILED, "Failed to update HMAC: " + itos(ret));
	return OK;
}

PackedByteArray HMACContextMbedTLS::finish() {
	RETURN_VALUE_IF_MSG(key_slot == PSA_KEY_ID_NULL, PackedByteArray(), "Start must be called before finish.");
	RETURN_VALUE_IF_MSG(hash_len == 0, PackedByteArray(), "Unsupported hash type.");

	PackedByteArray out;
	out.resize(hash_len);
	size_t mac_length = 0;
	int ret = psa_mac_sign_finish(&mac_op, out.ptrw(), (size_t)out.size(), &mac_length);
	_clear();
	RETURN_VALUE_IF_MSG(ret, PackedByteArray(), "Error received while finishing HMAC");
	RETURN_VALUE_IF(mac_length != (size_t)out.size(), PackedByteArray()); // Bug?
	return out;
}

void HMACContextMbedTLS::_clear() {
	if (key_slot == PSA_KEY_ID_NULL) {
		return;
	}
	hash_len = 0;
	psa_mac_abort(&mac_op);
	mac_op = PSA_MAC_OPERATION_INIT;
	psa_destroy_key(key_slot);
	key_slot = PSA_KEY_ID_NULL;
}

HMACContextMbedTLS::~HMACContextMbedTLS() {
	_clear();
}

Crypto *CryptoMbedTLS::create(bool in_notify_postinitialize) {
	return static_cast<Crypto *>(ClassRegistry::creator<CryptoMbedTLS>(in_notify_postinitialize));
}

void CryptoMbedTLS::initialize_crypto() {
	Crypto::_create = create;
	Crypto::_load_default_certificates = load_default_certificates;
	X509CertificateMbedTLS::make_default();
	CryptoKeyMbedTLS::make_default();
	HMACContextMbedTLS::make_default();
}

void CryptoMbedTLS::finalize_crypto() {
	Crypto::_create = nullptr;
	Crypto::_load_default_certificates = nullptr;
	default_certs = nullptr;
	X509CertificateMbedTLS::finalize();
	CryptoKeyMbedTLS::finalize();
	HMACContextMbedTLS::finalize();
}

CryptoMbedTLS::CryptoMbedTLS() {
}

CryptoMbedTLS::~CryptoMbedTLS() {
}

Ref<X509CertificateMbedTLS> CryptoMbedTLS::default_certs;

Ref<X509CertificateMbedTLS> CryptoMbedTLS::get_default_certificates() {
	return default_certs;
}

void CryptoMbedTLS::load_default_certificates(const String &in_path) {
	RETURN_IF(default_certs.is_valid());

	default_certs = heap_new(X509CertificateMbedTLS);
	RETURN_IF(default_certs.is_null());

	if (!in_path.is_empty()) {
		// Use certs defined in project settings.
		default_certs->load(in_path);
	} else {
		// Try to use system certs otherwise.
		String system_certs = OS::get_singleton()->get_system_ca_certificates();
		if (!system_certs.is_empty()) {
			CharString cs = system_certs.utf8();
			default_certs->load_from_memory((const uint8_t *)cs.get_data(), cs.size());
			print_verbose("Loaded system CA certificates");
		}
#ifdef BUILTIN_CERTS_ENABLED
		else {
			// Use builtin certs if there are no system certs.
			PackedByteArray certs;
			certs.resize(_certs_uncompressed_size + 1);
			const int64_t decompressed_size = Compression::decompress(certs.ptrw(), _certs_uncompressed_size, _certs_compressed, _certs_compressed_size, Compression::MODE_ZSTD);
			RETURN_IF_MSG(decompressed_size != _certs_uncompressed_size, "Error decompressing builtin CA certificates. Decompressed size did not match expected size.");
			certs.write[_certs_uncompressed_size] = 0; // Make sure it ends with string terminator
			default_certs->load_from_memory(certs.ptr(), certs.size());
			print_verbose("Loaded builtin CA certificates");
		}
#endif
	}
}

Ref<CryptoKey> CryptoMbedTLS::generate_rsa(int in_bits_arg) {
	return CryptoKeyMbedTLS::generate(PSA_KEY_TYPE_RSA_KEY_PAIR, in_bits_arg);
}

Ref<X509Certificate> CryptoMbedTLS::generate_self_signed_certificate(Ref<CryptoKey> in_key, const String &in_issuer_name, const String &in_not_before, const String &in_not_after) {
	Ref<CryptoKeyMbedTLS> key = static_cast<Ref<CryptoKeyMbedTLS>>(in_key);
	RETURN_VALUE_IF_MSG(key.is_null(), nullptr, "Invalid private key argument.");

	uint8_t rand_serial[20] = {};
	int ret = psa_generate_random(rand_serial, sizeof(rand_serial));
	RETURN_VALUE_IF(ret, nullptr);

	mbedtls_pk_context ctx;
	mbedtls_pk_init(&ctx);
	ret = mbedtls_pk_copy_from_psa(key->get_key_id(), &ctx);
	if (ret) {
		mbedtls_pk_free(&ctx);
		RETURN_VALUE_AFTER_ERROR_MSG(nullptr, "Failed to import private key: " + itos(ret));
	}

	mbedtls_x509write_cert crt;
	mbedtls_x509write_crt_init(&crt);
	mbedtls_x509write_crt_set_subject_key(&crt, &ctx);
	mbedtls_x509write_crt_set_issuer_key(&crt, &ctx);
	mbedtls_x509write_crt_set_subject_name(&crt, in_issuer_name.utf8().get_data());
	mbedtls_x509write_crt_set_issuer_name(&crt, in_issuer_name.utf8().get_data());
	mbedtls_x509write_crt_set_version(&crt, MBEDTLS_X509_CRT_VERSION_3);
	mbedtls_x509write_crt_set_md_alg(&crt, MBEDTLS_MD_SHA256);
	mbedtls_x509write_crt_set_serial_raw(&crt, rand_serial, sizeof(rand_serial));
	mbedtls_x509write_crt_set_validity(&crt, in_not_before.utf8().get_data(), in_not_after.utf8().get_data());
	mbedtls_x509write_crt_set_basic_constraints(&crt, 1, 0);

	unsigned char buf[4096];
	memset(buf, 0, 4096);

	ret = mbedtls_x509write_crt_pem(&crt, buf, ORBLIT_MBEDTLS_COMPAT_ARGS(4096));
	mbedtls_x509write_crt_free(&crt);
	mbedtls_pk_free(&ctx);
	RETURN_VALUE_IF_MSG(ret != 0, nullptr, "Failed to generate certificate: " + itos(ret));
	buf[4095] = '\0'; // Make sure strlen can't fail.

	Ref<X509CertificateMbedTLS> out;
	out.instantiate();
	out->load_from_memory(buf, strlen((char *)buf) + 1); // Use strlen to find correct output size.
	return out;
}

PackedByteArray CryptoMbedTLS::generate_random_bytes(int in_bytes_arg) {
	RETURN_VALUE_IF(in_bytes_arg < 0, PackedByteArray());
	PackedByteArray out;
	out.resize(in_bytes_arg);
	int ret = psa_generate_random(out.ptrw(), out.size());
	RETURN_VALUE_IF(ret != PSA_SUCCESS, PackedByteArray());
	return out;
}

psa_algorithm_t CryptoMbedTLS::psa_alg_from_hashtype(HashingContext::HashType in_hash_type, int &out_size_arg) {
	switch (in_hash_type) {
		case HashingContext::HASH_MD5:
			out_size_arg = 16;
			return PSA_ALG_MD5;
		case HashingContext::HASH_SHA1:
			out_size_arg = 20;
			return PSA_ALG_SHA_1;
		case HashingContext::HASH_SHA256:
			out_size_arg = 32;
			return PSA_ALG_SHA_256;
		default:
			out_size_arg = 0;
			RETURN_VALUE_AFTER_ERROR_MSG(PSA_ALG_NONE, "Invalid hash type.");
	}
}

mbedtls_md_type_t CryptoMbedTLS::md_type_from_hashtype(HashingContext::HashType in_hash_type, int &out_size_arg) {
	switch (in_hash_type) {
		case HashingContext::HASH_MD5:
			out_size_arg = 16;
			return MBEDTLS_MD_MD5;
		case HashingContext::HASH_SHA1:
			out_size_arg = 20;
			return MBEDTLS_MD_SHA1;
		case HashingContext::HASH_SHA256:
			out_size_arg = 32;
			return MBEDTLS_MD_SHA256;
		default:
			out_size_arg = 0;
			RETURN_VALUE_AFTER_ERROR_MSG(MBEDTLS_MD_NONE, "Invalid hash type.");
	}
}

Vector<uint8_t> CryptoMbedTLS::sign(HashingContext::HashType in_hash_type, const Vector<uint8_t> &in_hash, Ref<CryptoKey> in_key) {
	int size;
	psa_algorithm_t hash_type = CryptoMbedTLS::psa_alg_from_hashtype(in_hash_type, size);
	RETURN_VALUE_IF_MSG(hash_type == PSA_ALG_NONE, Vector<uint8_t>(), "Invalid hash type.");
	RETURN_VALUE_IF_MSG(in_hash.size() != size, Vector<uint8_t>(), "Invalid hash provided. Size must be " + itos(size));
	Ref<CryptoKeyMbedTLS> key = static_cast<Ref<CryptoKeyMbedTLS>>(in_key);
	RETURN_VALUE_IF_MSG(key.is_null(), Vector<uint8_t>(), "Invalid key provided.");
	RETURN_VALUE_IF_MSG(key->is_public_only(), Vector<uint8_t>(), "Invalid key provided. Cannot sign with public_only keys.");
	psa_key_type_t key_type = key->get_key_type();
	psa_algorithm_t alg = PSA_ALG_NONE;
	if (PSA_KEY_TYPE_IS_RSA(key_type)) {
		alg = PSA_ALG_RSA_PKCS1V15_SIGN(hash_type);
	} else if (PSA_KEY_TYPE_IS_ECC(key_type)) {
		alg = PSA_ALG_ECDSA(hash_type);
	}
	RETURN_VALUE_IF_MSG(alg == PSA_ALG_NONE, Vector<uint8_t>(), "Unknown key type: " + itos(key_type));
	unsigned char buf[PSA_SIGNATURE_MAX_SIZE];
	psa_key_id_t pk = key->reimport(PSA_KEY_USAGE_SIGN_HASH, alg);
	size_t sig_size = 0;
	int ret = psa_sign_hash(pk, alg, in_hash.ptr(), in_hash.size(), buf, sizeof(buf), &sig_size);
	psa_destroy_key(pk);
	RETURN_VALUE_IF_MSG(ret, Vector<uint8_t>(), "Error while signing: " + itos(ret));

	Vector<uint8_t> out;
	if (PSA_KEY_TYPE_IS_ECC(key_type)) {
		// Historically, mbedTLS used DER format for ECDA signatures.
		// We need to convert the output from raw to DER before returning it for compatility.
		size_t key_size = key->get_key_size();
		size_t out_size = 0;
		uint8_t der[ORBLIT_MBEDTLS_ECDSA_DER_MAX_LEN];
		ret = orblit_mbedtls_ecdsa_raw_to_der(key_size, buf, sig_size, der, sizeof(der), &out_size);
		RETURN_VALUE_IF_MSG(ret, Vector<uint8_t>(), "Failed to convert signature to DER format: " + itos(ret));
		out.resize(out_size);
		memcpy(out.ptrw(), der, out_size);
	} else {
		out.resize(sig_size);
		memcpy(out.ptrw(), buf, sig_size);
	}
	return out;
}

bool CryptoMbedTLS::verify(HashingContext::HashType in_hash_type, const Vector<uint8_t> &in_hash, const Vector<uint8_t> &in_signature, Ref<CryptoKey> in_key) {
	int size;
	psa_algorithm_t hash_type = CryptoMbedTLS::psa_alg_from_hashtype(in_hash_type, size);
	RETURN_VALUE_IF_MSG(hash_type == PSA_ALG_NONE, false, "Invalid hash type.");
	RETURN_VALUE_IF_MSG(in_hash.size() != size, false, "Invalid hash provided. Size must be " + itos(size));
	Ref<CryptoKeyMbedTLS> key = static_cast<Ref<CryptoKeyMbedTLS>>(in_key);
	RETURN_VALUE_IF_MSG(key.is_null(), false, "Invalid key provided.");
	psa_key_type_t key_type = key->get_key_type();
	psa_algorithm_t alg = PSA_ALG_NONE;
	Vector<uint8_t> sig;
	if (PSA_KEY_TYPE_IS_RSA(key_type)) {
		alg = PSA_ALG_RSA_PKCS1V15_SIGN(hash_type);
		sig = in_signature;
	} else if (PSA_KEY_TYPE_IS_ECC(key_type)) {
		alg = PSA_ALG_ECDSA(hash_type);
		// Historically, mbedTLS used DER format for ECDA signatures.
		// We need to convert the input from DER to raw before returning it for compatility.
		size_t key_size = key->get_key_size();
		size_t out_size = 0;
		uint8_t raw_sig[PSA_SIGNATURE_MAX_SIZE];
		int ret = orblit_mbedtls_ecdsa_der_to_raw(key_size, in_signature.ptr(), in_signature.size(), raw_sig, sizeof(raw_sig), &out_size);
		if (ret) {
			return false;
		}
		sig.resize(out_size);
		memcpy(sig.ptrw(), raw_sig, out_size);
	}
	RETURN_VALUE_IF_MSG(alg == PSA_ALG_NONE, false, "Unknown key type: " + itos(key_type));
	psa_key_id_t pk = key->reimport(PSA_KEY_USAGE_VERIFY_HASH, alg);
	int ret = psa_verify_hash(pk, alg, in_hash.ptr(), in_hash.size(), sig.ptr(), sig.size());
	psa_destroy_key(pk);
	return ret == PSA_SUCCESS;
}

Vector<uint8_t> CryptoMbedTLS::encrypt(Ref<CryptoKey> in_key, const Vector<uint8_t> &in_plaintext) {
	Ref<CryptoKeyMbedTLS> key = static_cast<Ref<CryptoKeyMbedTLS>>(in_key);
	RETURN_VALUE_IF_MSG(key.is_null(), Vector<uint8_t>(), "Invalid key provided.");
	uint8_t buf[PSA_ASYMMETRIC_ENCRYPT_OUTPUT_MAX_SIZE];
	size_t size;
	psa_key_id_t pk = key->reimport(PSA_KEY_USAGE_ENCRYPT, PSA_ALG_RSA_PKCS1V15_CRYPT);
	int ret = psa_asymmetric_encrypt(pk, PSA_ALG_RSA_PKCS1V15_CRYPT, in_plaintext.ptr(), in_plaintext.size(), nullptr, 0, buf, sizeof(buf), &size);
	psa_destroy_key(pk);
	RETURN_VALUE_IF_MSG(ret, Vector<uint8_t>(), "Error while encrypting: " + itos(ret));
	Vector<uint8_t> out;
	out.resize(size);
	memcpy(out.ptrw(), buf, size);
	return out;
}

Vector<uint8_t> CryptoMbedTLS::decrypt(Ref<CryptoKey> in_key, const Vector<uint8_t> &in_ciphertext) {
	Ref<CryptoKeyMbedTLS> key = static_cast<Ref<CryptoKeyMbedTLS>>(in_key);
	RETURN_VALUE_IF_MSG(key.is_null(), Vector<uint8_t>(), "Invalid key provided.");
	RETURN_VALUE_IF_MSG(key->is_public_only(), Vector<uint8_t>(), "Invalid key provided. Cannot decrypt using a public_only key.");
	psa_key_id_t pk = key->reimport(PSA_KEY_USAGE_DECRYPT, PSA_ALG_RSA_PKCS1V15_CRYPT);
	uint8_t buf[PSA_ASYMMETRIC_DECRYPT_OUTPUT_MAX_SIZE];
	size_t size;
	int ret = psa_asymmetric_decrypt(pk, PSA_ALG_RSA_PKCS1V15_CRYPT, in_ciphertext.ptr(), in_ciphertext.size(), nullptr, 0, buf, sizeof(buf), &size);
	psa_destroy_key(pk);
	RETURN_VALUE_IF_MSG(ret, Vector<uint8_t>(), "Error while decrypting: " + itos(ret));
	Vector<uint8_t> out;
	out.resize(size);
	memcpy(out.ptrw(), buf, size);
	return out;
}
