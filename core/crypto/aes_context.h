/**************************************************************************/
/*  aes_context.h                                                         */

#pragma once

#include "core/crypto/crypto_core.h"
#include "core/object/ref_counted.h"
#include "core/variant/type_info.h"

class AESContext : public RefCounted {
	ORBLIT_CLASS(AESContext, RefCounted);

public:
	enum Mode : int32_t {
		MODE_ECB_ENCRYPT,
		MODE_ECB_DECRYPT,
		MODE_CBC_ENCRYPT,
		MODE_CBC_DECRYPT,
		MODE_MAX
	};

private:
	Mode mode = MODE_MAX;
	CryptoCore::AESContext ctx;

protected:
	static void register_members();

public:
	Error start(Mode in_mode, const PackedByteArray &in_key, const PackedByteArray &in_iv_arg = PackedByteArray());
	PackedByteArray update(const PackedByteArray &in_src);
	void finish();
};

DECLARE_VARIANT_ENUM(AESContext::Mode);
