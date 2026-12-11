/**************************************************************************/
/*  resource_format_text.h                                                */

#pragma once

#include "core/io/resource_loader.h"
#include "core/io/resource_saver.h"

// Text scenes and resources, as the loader sees them.
class ResourceFormatLoaderText : public ResourceFormatLoader {
	ORBLIT_SOFTCLASS(ResourceFormatLoaderText, ResourceFormatLoader);

public:
	static ResourceFormatLoaderText *singleton;

	virtual Ref<Resource> load(const String &in_path, const String &in_original_path = "", Error *out_error_arg = nullptr, bool in_use_sub_threads = false, float *out_progress = nullptr, CacheMode in_cache_mode = CACHE_MODE_REUSE) override;
	virtual void get_recognized_extensions_for_type(const String &in_type_arg, List<String> *in_extensions) const override;
	virtual void get_recognized_extensions(List<String> *in_extensions) const override;
	virtual bool handles_type(const String &in_type_arg) const override;
	virtual void get_classes_used(const String &in_path, HashSet<StringName> *out_classes) override;

	virtual String get_resource_type(const String &in_path) const override;
	virtual String get_resource_script_class(const String &in_path) const override;
	virtual ResourceUID::ID get_resource_uid(const String &in_path) const override;
	virtual bool has_custom_uid_support() const override;
	virtual void get_dependencies(const String &in_path, List<String> *in_dependencies, bool in_add_types = false) override;
	virtual Error rename_dependencies(const String &in_path, const HashMap<String, String> &in_map) override;

	ResourceFormatLoaderText() { singleton = this; }
};

// Text scenes and resources, as the saver sees them.
class ResourceFormatSaverText : public ResourceFormatSaver {
	ORBLIT_SOFTCLASS(ResourceFormatSaverText, ResourceFormatSaver);

public:
	static ResourceFormatSaverText *singleton;

	virtual Error save(const Ref<Resource> &in_resource, const String &in_path, uint32_t in_flags_arg = 0) override;
	virtual Error set_uid(const String &in_path, ResourceUID::ID in_uid) override;
	virtual bool recognize(const Ref<Resource> &in_resource) const override;
	virtual void get_recognized_extensions(const Ref<Resource> &in_resource, List<String> *in_extensions) const override;

	ResourceFormatSaverText();
};
