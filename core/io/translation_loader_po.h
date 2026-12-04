/**************************************************************************/
/*  translation_loader_po.h                                               */

#pragma once

#include "core/io/file_access.h"
#include "core/io/resource_loader.h"

class TranslationLoaderPO : public ResourceFormatLoader {
	ORBLIT_SOFTCLASS(TranslationLoaderPO, ResourceFormatLoader);

public:
	static Ref<Resource> load_translation(Ref<FileAccess> out_file, Error *out_error_arg = nullptr);
	virtual Ref<Resource> load(const String &in_path, const String &in_original_path = "", Error *out_error_arg = nullptr, bool in_use_sub_threads = false, float *out_progress = nullptr, CacheMode in_cache_mode = CACHE_MODE_REUSE) override;
	virtual void get_recognized_extensions(List<String> *in_extensions) const override;
	virtual bool handles_type(const String &in_type_arg) const override;
	virtual String get_resource_type(const String &in_path) const override;

	// Treat translations as text/binary files, do not generate a `*.{po,mo}.uid` file.
	virtual ResourceUID::ID get_resource_uid(const String &in_path) const override { return ResourceUID::INVALID_ID; }
	virtual bool has_custom_uid_support() const override { return true; }
};
