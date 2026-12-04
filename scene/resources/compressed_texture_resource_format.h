/**************************************************************************/
/*  compressed_texture_resource_format.h                                  */

#pragma once

#include "core/io/resource_loader.h"

class ResourceFormatLoaderCompressedTexture2D : public ResourceFormatLoader {
	ORBLIT_SOFTCLASS(ResourceFormatLoaderCompressedTexture2D, ResourceFormatLoader);

public:
	virtual Ref<Resource> load(const String &in_path, const String &in_original_path = "", Error *out_error_arg = nullptr, bool in_use_sub_threads = false, float *out_progress = nullptr, CacheMode in_cache_mode = CACHE_MODE_REUSE) override;
	virtual void get_recognized_extensions(List<String> *in_extensions) const override;
	virtual bool handles_type(const String &in_type_arg) const override;
	virtual String get_resource_type(const String &in_path) const override;
};

class ResourceFormatLoaderCompressedTextureLayered : public ResourceFormatLoader {
	ORBLIT_SOFTCLASS(ResourceFormatLoaderCompressedTextureLayered, ResourceFormatLoader);

public:
	virtual Ref<Resource> load(const String &in_path, const String &in_original_path = "", Error *out_error_arg = nullptr, bool in_use_sub_threads = false, float *out_progress = nullptr, CacheMode in_cache_mode = CACHE_MODE_REUSE) override;
	virtual void get_recognized_extensions(List<String> *in_extensions) const override;
	virtual bool handles_type(const String &in_type_arg) const override;
	virtual String get_resource_type(const String &in_path) const override;
};

class ResourceFormatLoaderCompressedTexture3D : public ResourceFormatLoader {
	ORBLIT_SOFTCLASS(ResourceFormatLoaderCompressedTexture3D, ResourceFormatLoader);

public:
	virtual Ref<Resource> load(const String &in_path, const String &in_original_path = "", Error *out_error_arg = nullptr, bool in_use_sub_threads = false, float *out_progress = nullptr, CacheMode in_cache_mode = CACHE_MODE_REUSE) override;
	virtual void get_recognized_extensions(List<String> *in_extensions) const override;
	virtual bool handles_type(const String &in_type_arg) const override;
	virtual String get_resource_type(const String &in_path) const override;
};
