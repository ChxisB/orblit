/**************************************************************************/
/*  resource_format_binary.h                                              */

#pragma once

#include "core/io/resource_loader.h"
#include "core/io/resource_saver.h"
#include "core/io/resource_uid.h"

// Plugs the binary resource format into the resource loader. The parsing is in
// BinaryResourceReader and the rewriting of single fields is in
// BinaryResourceRewrite.
class ResourceFormatLoaderBinary : public ResourceFormatLoader {
	ORBLIT_SOFTCLASS(ResourceFormatLoaderBinary, ResourceFormatLoader);

public:
	virtual Ref<Resource> load(const String &in_path, const String &in_original_path = "", Error *out_error = nullptr, bool in_use_sub_threads = false, float *out_progress = nullptr, CacheMode in_cache_mode = CACHE_MODE_REUSE) override;
	virtual void get_recognized_extensions_for_type(const String &in_type, List<String> *out_extensions) const override;
	virtual void get_recognized_extensions(List<String> *out_extensions) const override;
	virtual bool handles_type(const String &in_type) const override;
	virtual String get_resource_type(const String &in_path) const override;
	virtual String get_resource_script_class(const String &in_path) const override;
	virtual void get_classes_used(const String &in_path, HashSet<StringName> *out_classes) override;
	virtual ResourceUID::ID get_resource_uid(const String &in_path) const override;
	virtual bool has_custom_uid_support() const override;
	virtual void get_dependencies(const String &in_path, List<String> *out_dependencies, bool in_add_types = false) override;
	virtual Error rename_dependencies(const String &in_path, const HashMap<String, String> &in_map) override;
};

// Plugs the writer into the resource saver. BinaryResourceWriter does the work.
class ResourceFormatSaverBinary : public ResourceFormatSaver {
	ORBLIT_SOFTCLASS(ResourceFormatSaverBinary, ResourceFormatSaver);

public:
	virtual Error save(const Ref<Resource> &in_resource, const String &in_path, uint32_t in_flags = 0) override;
	virtual Error set_uid(const String &in_path, ResourceUID::ID in_uid) override;
	virtual bool recognize(const Ref<Resource> &in_resource) const override;
	virtual void get_recognized_extensions(const Ref<Resource> &in_resource, List<String> *out_extensions) const override;
};
