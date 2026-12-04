/**************************************************************************/
/*  crypto_resource_format.h                                              */

#pragma once

#include "core/io/resource_loader.h"
#include "core/io/resource_saver.h"
#include "core/io/resource_uid.h"

class ResourceFormatLoaderCrypto : public ResourceFormatLoader {
	ORBLIT_SOFTCLASS(ResourceFormatLoaderCrypto, ResourceFormatLoader);

public:
	virtual Ref<Resource> load(const String &in_path, const String &in_original_path = "", Error *out_error_arg = nullptr, bool in_use_sub_threads = false, float *out_progress = nullptr, CacheMode in_cache_mode = CACHE_MODE_REUSE) override;
	virtual void get_recognized_extensions(List<String> *in_extensions) const override;
	virtual bool handles_type(const String &in_type_arg) const override;
	virtual String get_resource_type(const String &in_path) const override;

	// Treat certificates as text files, do not generate a `*.{crt,key,pub}.uid` file.
	virtual ResourceUID::ID get_resource_uid(const String &in_path) const override { return ResourceUID::INVALID_ID; }
	virtual bool has_custom_uid_support() const override { return true; }
};

class ResourceFormatSaverCrypto : public ResourceFormatSaver {
	ORBLIT_SOFTCLASS(ResourceFormatSaverCrypto, ResourceFormatSaver);

public:
	virtual Error save(const Ref<Resource> &in_resource, const String &in_path, uint32_t in_flags_arg = 0) override;
	virtual void get_recognized_extensions(const Ref<Resource> &in_resource, List<String> *in_extensions) const override;
	virtual bool recognize(const Ref<Resource> &in_resource) const override;
};
