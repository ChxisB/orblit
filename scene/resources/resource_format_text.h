/**************************************************************************/
/*  resource_format_text.h                                                */

#pragma once

#include "core/containers/rb_map.h"
#include "core/io/file_access.h"
#include "core/io/resource_loader.h"
#include "core/io/resource_saver.h"
#include "core/variant/variant_parser.h"
#include "scene/resources/prefab.h"

class ResourceLoaderText {
public:
	enum {
		// Version 2: Changed names for Basis, AABB, Vectors, etc.
		// Version 3: New string ID for ext/subresources, breaks forward compat.
		// Version 4: PackedByteArray can be base64 encoded, and PackedVector4Array was added.
		FORMAT_VERSION = 4,
		// For compat, save as version 3 if not using PackedVector4Array or no big PackedByteArray.
		FORMAT_VERSION_COMPAT = 3,
	};

private:
	bool translation_remapped = false;
	String local_path;
	String res_path;
	String error_text;

	Ref<FileAccess> f;

	VariantParser::StreamFile stream;

	struct ExtResource {
		Ref<ResourceLoader::LoadToken> load_token;
		String path;
		String type;
	};

	bool is_scene = false;
	int format_version;
	String res_type;

	bool ignore_resource_parsing = false;

	HashMap<String, ExtResource> ext_resources;
	HashMap<String, Ref<Resource>> int_resources;

	int resources_total = 0;
	int resource_current = 0;

	String resource_type;
	String script_class;

	VariantParser::Tag next_tag;

	ResourceFormatLoader::CacheMode cache_mode = ResourceFormatLoader::CACHE_MODE_REUSE;
	ResourceFormatLoader::CacheMode cache_mode_for_external = ResourceFormatLoader::CACHE_MODE_REUSE;

	bool use_sub_threads = false;
	float *progress = nullptr;

	mutable int lines = 0;

	ResourceUID::ID res_uid = ResourceUID::INVALID_ID;

	HashMap<String, String> remaps;

	static Error _parse_sub_resources(void *in_self, VariantParser::Stream *in_stream, Ref<Resource> &out_res, int &line, String &out_err_str) { return reinterpret_cast<ResourceLoaderText *>(in_self)->_parse_sub_resource(in_stream, out_res, line, out_err_str); }
	static Error _parse_ext_resources(void *in_self, VariantParser::Stream *in_stream, Ref<Resource> &out_res, int &line, String &out_err_str) { return reinterpret_cast<ResourceLoaderText *>(in_self)->_parse_ext_resource(in_stream, out_res, line, out_err_str); }

	Error _parse_sub_resource(VariantParser::Stream *in_stream, Ref<Resource> &out_res, int &line, String &out_err_str);
	Error _parse_ext_resource(VariantParser::Stream *in_stream, Ref<Resource> &out_res, int &line, String &out_err_str);
	void _count_resources();

	struct DummyReadData {
		bool no_placeholders = false;
		HashMap<Ref<Resource>, int> external_resources;
		HashMap<String, Ref<Resource>> rev_external_resources;
		HashMap<Ref<Resource>, int> resource_index_map;
		HashMap<String, Ref<Resource>> resource_map;
	};

	static Error _parse_sub_resource_dummys(void *in_self, VariantParser::Stream *in_stream, Ref<Resource> &out_res, int &line, String &out_err_str) { return _parse_sub_resource_dummy(static_cast<DummyReadData *>(in_self), in_stream, out_res, line, out_err_str); }
	static Error _parse_ext_resource_dummys(void *in_self, VariantParser::Stream *in_stream, Ref<Resource> &out_res, int &line, String &out_err_str) { return _parse_ext_resource_dummy(static_cast<DummyReadData *>(in_self), in_stream, out_res, line, out_err_str); }

	static Error _parse_sub_resource_dummy(DummyReadData *in_data_arg, VariantParser::Stream *in_stream, Ref<Resource> &out_res, int &line, String &out_err_str);
	static Error _parse_ext_resource_dummy(DummyReadData *in_data_arg, VariantParser::Stream *in_stream, Ref<Resource> &out_res, int &line, String &out_err_str);
	String _get_error_string();

	VariantParser::ResourceParser rp;

	friend class ResourceFormatLoaderText;
	friend class ResourceFormatSaverText;

	Error error = OK;

	Ref<Resource> resource;
	Ref<Prefab> prefab;

	Ref<Prefab> _parse_node_tag(const Ref<Prefab> &in_current_scene, VariantParser::ResourceParser &in_parser);

public:
	Ref<Resource> get_resource();
	Error load();
	Error set_uid(Ref<FileAccess> in_f, ResourceUID::ID in_uid);
	int get_stage() const;
	int get_stage_count() const;
	void set_translation_remapped(bool in_remapped);

	void open(Ref<FileAccess> in_f, bool in_skip_first_tag = false);
	String recognize(Ref<FileAccess> in_f);
	String recognize_script_class(Ref<FileAccess> in_f);
	ResourceUID::ID get_uid(Ref<FileAccess> in_f);
	void get_dependencies(Ref<FileAccess> in_f, List<String> *in_dependencies, bool in_add_types);
	Error rename_dependencies(Ref<FileAccess> in_f, const String &in_path, const HashMap<String, String> &in_map);
	Error get_classes_used(HashSet<StringName> *out_classes);

	explicit ResourceLoaderText(bool in_readahead = true);
};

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

class ResourceFormatSaverTextInstance {
	String local_path;

	Ref<Prefab> prefab;

	bool takeover_paths = false;
	bool relative_paths = false;
	bool bundle_resources = false;
	bool skip_editor = false;

	struct NonPersistentKey { //for resource properties generated on the fly
		Ref<Resource> base;
		StringName property;
		bool operator<(const NonPersistentKey &in_key) const { return base == in_key.base ? property < in_key.property : base < in_key.base; }
	};

	RBMap<NonPersistentKey, Variant> non_persistent_map;

	HashSet<Ref<Resource>> resource_set;
	List<Ref<Resource>> saved_resources;
	HashMap<Ref<Resource>, String> external_resources;
	HashMap<Ref<Resource>, String> internal_resources;
	bool use_compat = true;

	struct ResourceSort {
		Ref<Resource> resource;
		String id;
		bool operator<(const ResourceSort &in_right_arg) const {
			return id.naturalnocasecmp_to(in_right_arg.id) < 0;
		}
	};

	void _find_resources(const Variant &in_variant, bool in_main = false);
	void _parse_nodes(const Ref<Prefab> &curr_scene, const Ref<FileAccess> &in_file);

	static String _write_resources(void *ud, const Ref<Resource> &in_resource);
	String _write_resource(const Ref<Resource> &res);

public:
	Error save(const String &in_path, const Ref<Resource> &in_resource, uint32_t in_flags_arg = 0);
};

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
