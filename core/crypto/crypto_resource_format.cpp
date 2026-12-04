/**************************************************************************/
/*  crypto_resource_format.cpp                                            */

#include "crypto_resource_format.h"

#include "core/crypto/crypto.h"

Ref<Resource> ResourceFormatLoaderCrypto::load(const String &in_path, const String &in_original_path, Error *out_error_arg, bool in_use_sub_threads, float *out_progress, CacheMode in_cache_mode) {
	Ref<Resource> out;
	Error err = ERR_UNAVAILABLE;
	String el = in_path.get_extension().to_lower();
	if (el == "crt") {
		Ref<X509Certificate> cert = X509Certificate::create();
		if (cert.is_valid() && (err = cert->load(in_path)) == OK) {
			out = cert;
		}
	} else if (el == "key" || el == "pub") {
		Ref<CryptoKey> key = CryptoKey::create();
		if (key.is_valid() && (err = key->load(in_path, el == "pub")) == OK) {
			out = key;
		}
	} else {
		err = ERR_FILE_UNRECOGNIZED;
	}
	if (out_error_arg) {
		*out_error_arg = err;
	}
	return out;
}

void ResourceFormatLoaderCrypto::get_recognized_extensions(List<String> *in_extensions) const {
	in_extensions->push_back("crt");
	in_extensions->push_back("key");
	in_extensions->push_back("pub");
}

bool ResourceFormatLoaderCrypto::handles_type(const String &in_type_arg) const {
	return in_type_arg == "X509Certificate" || in_type_arg == "CryptoKey";
}

String ResourceFormatLoaderCrypto::get_resource_type(const String &in_path) const {
	String el = in_path.get_extension().to_lower();
	if (el == "crt") {
		return "X509Certificate";
	} else if (el == "key" || el == "pub") {
		return "CryptoKey";
	}
	return "";
}

Error ResourceFormatSaverCrypto::save(const Ref<Resource> &in_resource, const String &in_path, uint32_t in_flags_arg) {
	Error err;
	Ref<X509Certificate> cert = in_resource;
	Ref<CryptoKey> key = in_resource;
	if (cert.is_valid()) {
		err = cert->save(in_path);
	} else if (key.is_valid()) {
		err = key->save(in_path, in_path.has_extension("pub"));
	} else {
		RETURN_VALUE_AFTER_ERROR(ERR_INVALID_PARAMETER);
	}
	RETURN_VALUE_IF_MSG(err != OK, err, vformat("Cannot save Crypto resource to file '%s'.", in_path));
	return OK;
}

void ResourceFormatSaverCrypto::get_recognized_extensions(const Ref<Resource> &in_resource, List<String> *in_extensions) const {
	const X509Certificate *cert = Object::cast_to<X509Certificate>(*in_resource);
	const CryptoKey *key = Object::cast_to<CryptoKey>(*in_resource);
	if (cert) {
		in_extensions->push_back("crt");
	}
	if (key) {
		if (!key->is_public_only()) {
			in_extensions->push_back("key");
		}
		in_extensions->push_back("pub");
	}
}

bool ResourceFormatSaverCrypto::recognize(const Ref<Resource> &in_resource) const {
	return Object::cast_to<X509Certificate>(*in_resource) || Object::cast_to<CryptoKey>(*in_resource);
}
