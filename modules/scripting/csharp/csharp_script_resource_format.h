/**************************************************************************/
/*  csharp_script_resource_format.h                                       */

#pragma once

#include "core/io/resource_loader.h"
#include "core/io/resource_saver.h"

class ResourceFormatLoaderCSharpScript : public ResourceFormatLoader {
	ORBLIT_SOFTCLASS(ResourceFormatLoaderCSharpScript, ResourceFormatLoader);

public:
	Ref<Resource> load(const String &in_path, const String &in_original_path = "", Error *out_error_arg = nullptr, bool in_use_sub_threads = false, float *out_progress = nullptr, CacheMode in_cache_mode = CACHE_MODE_REUSE) override;
	void get_recognized_extensions(List<String> *in_extensions) const override;
	bool handles_type(const String &in_type_arg) const override;
	String get_resource_type(const String &in_path) const override;
};

class ResourceFormatSaverCSharpScript : public ResourceFormatSaver {
	ORBLIT_SOFTCLASS(ResourceFormatSaverCSharpScript, ResourceFormatSaver);

public:
	Error save(const Ref<Resource> &in_resource, const String &in_path, uint32_t in_flags_arg = 0) override;
	void get_recognized_extensions(const Ref<Resource> &in_resource, List<String> *in_extensions) const override;
	bool recognize(const Ref<Resource> &in_resource) const override;
};
