/**************************************************************************/
/*  aes_context.cpp                                                       */

#include "aes_context.h"

#include "core/object/class_registry.h"

using AESMode = CryptoCore::AESContext::Mode;
using AESCipher = CryptoCore::AESContext::Cipher;

Error AESContext::start(Mode in_mode, const PackedByteArray &in_key, const PackedByteArray &in_iv_arg) {
	RETURN_VALUE_IF_MSG(mode != MODE_MAX, ERR_ALREADY_IN_USE, "AESContext already started. Call 'finish' before starting a new one.");
	RETURN_VALUE_IF_MSG(in_mode < 0 || in_mode >= MODE_MAX, ERR_INVALID_PARAMETER, "Invalid mode requested.");
	// Key check.
	int key_bits = in_key.size() << 3;
	RETURN_VALUE_IF_MSG(key_bits != 128 && key_bits != 256, ERR_INVALID_PARAMETER, "AES key must be either 16 or 32 bytes");

	AESMode ctx_mode = AESMode::NONE;
	AESCipher ctx_cipher = AESCipher::NONE;
	switch (in_mode) {
		case MODE_ECB_ENCRYPT:
			ctx_mode = AESMode::ENCRYPT;
			ctx_cipher = AESCipher::ECB;
			break;
		case MODE_ECB_DECRYPT:
			ctx_mode = AESMode::DECRYPT;
			ctx_cipher = AESCipher::ECB;
			break;
		case MODE_CBC_ENCRYPT:
			ctx_mode = AESMode::ENCRYPT;
			ctx_cipher = AESCipher::CBC;
			break;
		case MODE_CBC_DECRYPT:
			ctx_mode = AESMode::DECRYPT;
			ctx_cipher = AESCipher::CBC;
			break;
		default:
			RETURN_VALUE_AFTER_ERROR(ERR_INVALID_PARAMETER);
	}

	// Initialization vector.
	PackedByteArray iv = in_iv_arg;
	RETURN_VALUE_IF_MSG(ctx_cipher == AESCipher::CBC && iv.size() != 16, ERR_INVALID_PARAMETER, "The initialization vector (IV) must be exactly 16 bytes.");
	if (unlikely(ctx_cipher == AESCipher::ECB && iv.size())) {
		PRINT_WARNING("ECB mode does not require an initialization vector (IV). Pass an empty IV argument when using ECB.");
		iv.clear();
	}
	RETURN_IF_ERROR(ctx.setup(ctx_mode, ctx_cipher, in_key.ptr(), in_key.size(), iv.size() ? iv.ptr() : nullptr, iv.size()));
	mode = in_mode;
	return OK;
}

PackedByteArray AESContext::update(const PackedByteArray &in_src) {
	RETURN_VALUE_IF_MSG(mode < 0 || mode >= MODE_MAX, PackedByteArray(), "AESContext not started. Call 'start' before calling 'update'.");
	int len = in_src.size();
	RETURN_VALUE_IF_MSG(len % 16, PackedByteArray(), "The number of bytes to be encrypted must be multiple of 16. Add padding if needed");
	PackedByteArray out;
	out.resize(len);
	Error err = ctx.update(in_src.ptr(), len, out.ptrw(), len);
	RETURN_VALUE_IF(err != OK, PackedByteArray());
	return out;
}

void AESContext::finish() {
	ctx.finish(nullptr, 0);
	mode = MODE_MAX;
}

void AESContext::register_members() {
	ClassRegistry::bind_method(D_METHOD("start", "mode", "key", "iv"), &AESContext::start, DEFVAL(PackedByteArray()));
	ClassRegistry::bind_method(D_METHOD("update", "src"), &AESContext::update);
	ClassRegistry::bind_method(D_METHOD("finish"), &AESContext::finish);
	BIND_ENUM_VALUE(MODE_ECB_ENCRYPT);
	BIND_ENUM_VALUE(MODE_ECB_DECRYPT);
	BIND_ENUM_VALUE(MODE_CBC_ENCRYPT);
	BIND_ENUM_VALUE(MODE_CBC_DECRYPT);
	BIND_ENUM_VALUE(MODE_MAX);
}
