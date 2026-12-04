/**************************************************************************/
/*  shader_include_resource_format.h                                      */

#pragma once

#include "core/io/resource_loader.h"
#include "core/io/resource_saver.h"

class ResourceFormatLoaderShaderInclude : public ResourceFormatLoader {
	ORBLIT_SOFTCLASS(ResourceFormatLoaderShaderInclude, ResourceFormatLoader);

public:
	virtual Ref<Resource> load(const String &in_path, const String &in_original_path = "", Error *out_error_arg = nullptr, bool in_use_sub_threads = false, float *out_progress = nullptr, CacheMode in_cache_mode = CACHE_MODE_REUSE) override;
	virtual void get_recognized_extensions(List<String> *in_extensions) const override;
	virtual bool handles_type(const String &in_type_arg) const override;
	virtual String get_resource_type(const String &in_path) const override;
};

class ResourceFormatSaverShaderInclude : public ResourceFormatSaver {
	ORBLIT_SOFTCLASS(ResourceFormatSaverShaderInclude, ResourceFormatSaver);

public:
	virtual Error save(const Ref<Resource> &in_resource, const String &in_path, uint32_t in_flags_arg = 0) override;
	virtual void get_recognized_extensions(const Ref<Resource> &in_resource, List<String> *in_extensions) const override;
	virtual bool recognize(const Ref<Resource> &in_resource) const override;
};
