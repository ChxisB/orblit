/**************************************************************************/
/*  resource_format_loader.h                                              */

#pragma once

#include "core/io/resource.h"
#include "core/io/resource_loader_constants.h"
#include "core/object/orblit_virtual.gen.h"

// One file format that resources can be loaded from. Scripts and extensions add formats by
// overriding the underscored virtuals. ResourceLoader asks each registered one in turn.
class ResourceFormatLoader : public RefCounted {
	ORBLIT_CLASS(ResourceFormatLoader, RefCounted);

public:
	using CacheMode = ResourceLoaderConstants::CacheMode;
	static constexpr CacheMode CACHE_MODE_IGNORE = ResourceLoaderConstants::CACHE_MODE_IGNORE;
	static constexpr CacheMode CACHE_MODE_REUSE = ResourceLoaderConstants::CACHE_MODE_REUSE;
	static constexpr CacheMode CACHE_MODE_REPLACE = ResourceLoaderConstants::CACHE_MODE_REPLACE;
	static constexpr CacheMode CACHE_MODE_IGNORE_DEEP = ResourceLoaderConstants::CACHE_MODE_IGNORE_DEEP;
	static constexpr CacheMode CACHE_MODE_REPLACE_DEEP = ResourceLoaderConstants::CACHE_MODE_REPLACE_DEEP;

	// Which files the format takes.
	virtual void get_recognized_extensions(List<String> *in_extensions) const;
	virtual void get_recognized_extensions_for_type(const String &in_type_arg, List<String> *in_extensions) const;
	virtual bool handles_type(const String &in_type_arg) const;
	virtual bool recognize_path(const String &in_path, const String &in_for_type = String()) const;
	virtual bool exists(const String &in_path) const;

	// What can be told about a file without loading it.
	virtual String get_resource_type(const String &in_path) const;
	virtual String get_resource_script_class(const String &in_path) const;
	virtual void get_classes_used(const String &in_path, HashSet<StringName> *out_classes);
	virtual void get_dependencies(const String &in_path, List<String> *in_dependencies, bool in_add_types = false);
	virtual bool has_custom_uid_support() const;
	virtual ResourceUID::ID get_resource_uid(const String &in_path) const;
	// The id kept beside a file that cannot hold one itself.
	static ResourceUID::ID read_uid_file(const String &in_path);

	// Import answers. Only the importer has anything to say here.
	virtual bool is_imported(const String &in_path) const { return false; }
	virtual bool is_import_valid(const String &in_path) const { return true; }
	virtual int get_import_order(const String &in_path) const { return 0; }
	virtual String get_import_group_file(const String &in_path) const { return ""; }

	virtual Error rename_dependencies(const String &in_path, const HashMap<String, String> &in_map);
	virtual Ref<Resource> load(const String &in_path, const String &in_original_path = "", Error *out_error_arg = nullptr, bool in_use_sub_threads = false, float *out_progress = nullptr, CacheMode in_cache_mode = CACHE_MODE_REUSE);

	virtual ~ResourceFormatLoader() {}

protected:
	static void register_members();

	ORBLIT_VIRTUAL4RC_REQUIRED(Variant, _load, String, String, bool, int)

	ORBLIT_VIRTUAL0RC(Vector<String>, _get_recognized_extensions)
	ORBLIT_VIRTUAL1RC(bool, _handles_type, StringName)
	ORBLIT_VIRTUAL2RC(bool, _recognize_path, String, StringName)
	ORBLIT_VIRTUAL1RC(bool, _exists, String)

	ORBLIT_VIRTUAL1RC(String, _get_resource_type, String)
	ORBLIT_VIRTUAL1RC(String, _get_resource_script_class, String)
	ORBLIT_VIRTUAL1RC(ResourceUID::ID, _get_resource_uid, String)
	ORBLIT_VIRTUAL1RC(Vector<String>, _get_classes_used, String)
	ORBLIT_VIRTUAL2RC(Vector<String>, _get_dependencies, String, bool)
	ORBLIT_VIRTUAL2RC(Error, _rename_dependencies, String, Dictionary)
};
