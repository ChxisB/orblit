/**************************************************************************/
/*  texture_loader_dds.h                                                  */

#pragma once

#include "core/io/resource_loader.h"

class ResourceFormatDDS : public ResourceFormatLoader {
	ORBLIT_SOFTCLASS(ResourceFormatDDS, ResourceFormatLoader);

public:
	virtual Ref<Resource> load(const String &in_path, const String &in_original_path = "", Error *out_error_arg = nullptr, bool in_use_sub_threads = false, float *out_progress = nullptr, CacheMode in_cache_mode = CACHE_MODE_REUSE) override;
	virtual void get_recognized_extensions(List<String> *in_extensions) const override;
	virtual bool handles_type(const String &in_type_arg) const override;
	virtual String get_resource_type(const String &in_path) const override;

	ResourceFormatDDS();
	virtual ~ResourceFormatDDS() {}
};
