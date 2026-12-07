/**************************************************************************/
/*  swf_loader.h                                                          */

#pragma once

#include "core/io/resource_loader.h"

class ResourceFormatLoaderSwf final : public ResourceFormatLoader {
	ORBLIT_SOFTCLASS(ResourceFormatLoaderSwf, ResourceFormatLoader);

public:
	Ref<Resource> load(const String &in_path, const String &in_original_path = "", Error *out_error_arg = nullptr, bool in_use_sub_threads = false, float *out_progress = nullptr, CacheMode in_cache_mode = CACHE_MODE_REUSE) override;
	void get_recognized_extensions(List<String> *in_extensions) const override;
	bool handles_type(const String &in_type_arg) const override;
	String get_resource_type(const String &in_path) const override;
};
