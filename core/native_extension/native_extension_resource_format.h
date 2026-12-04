/**************************************************************************/
/*  native_extension_resource_format.h                                    */

#pragma once

#include "core/io/resource_loader.h"
#include "core/native_extension/native_extension.h"

class NativeExtensionResourceLoader : public ResourceFormatLoader {
	ORBLIT_SOFTCLASS(NativeExtensionResourceLoader, ResourceFormatLoader);

public:
	static Error load_native_extension_resource(const String &in_path, Ref<NativeExtension> &in_extension);

	virtual Ref<Resource> load(const String &in_path, const String &in_original_path, Error *out_error_arg, bool in_use_sub_threads = false, float *out_progress = nullptr, CacheMode in_cache_mode = CACHE_MODE_REUSE) override;
	virtual void get_recognized_extensions(List<String> *in_extensions) const override;
	virtual bool handles_type(const String &in_type_arg) const override;
	virtual String get_resource_type(const String &in_path) const override;
#ifdef TOOLS_ENABLED
	virtual void get_classes_used(const String &in_path, HashSet<StringName> *out_classes) override;
#endif // TOOLS_ENABLED
};
