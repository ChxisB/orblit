/**************************************************************************/
/*  text_resource_reader.h                                                */

#pragma once

#include "core/io/file_access.h"
#include "core/io/missing_resource.h"
#include "core/io/resource_loader.h"
#include "core/variant/variant_parser.h"
#include "scene/resources/prefab.h"

#include <initializer_list>

// Reads one `.oscn`, `.ores` or `.ograph` file. Each instance reads once.
class TextResourceReader final {
public:
	struct LoadSettings {
		ResourceFormatLoader::CacheMode cache_mode = ResourceFormatLoader::CACHE_MODE_REUSE;
		ResourceFormatLoader::CacheMode external_cache_mode = ResourceFormatLoader::CACHE_MODE_REUSE;
		bool use_sub_threads = false;
		float *progress = nullptr;
	};

	// `in_local_path` is what errors name and relative paths resolve against.
	explicit TextResourceReader(const String &in_local_path, bool in_readahead = true) :
			local_path(in_local_path), stream(in_readahead) {}

	void configure(const LoadSettings &in_settings) { settings = in_settings; }
	// With `in_skip_first_tag`, the file is left right after the header tag.
	void open(const Ref<FileAccess> &in_file, bool in_skip_first_tag = false);
	Error load();
	[[nodiscard]] Ref<Resource> get_resource() const { return resource; }

	void get_dependencies(const Ref<FileAccess> &in_file, List<String> *out_dependencies, bool in_add_types);
	Error get_classes_used(HashSet<StringName> *out_classes);
	String recognize(const Ref<FileAccess> &in_file);
	String recognize_script_class(const Ref<FileAccess> &in_file);
	ResourceUID::ID get_uid(const Ref<FileAccess> &in_file);

	// Both write a new file beside the old one. The caller swaps them.
	Error rename_dependencies(const Ref<FileAccess> &in_file, const String &in_path, const HashMap<String, String> &in_renames);
	Error set_uid(const Ref<FileAccess> &in_file, ResourceUID::ID in_uid);

private:
	struct ExtResource {
		Ref<ResourceLoader::LoadToken> load_token;
		String path;
		String type;
	};

	// The resource that the properties under a tag belong to.
	struct Target {
		Ref<Resource> resource;
		// Set when its class is gone, so the values are only recorded.
		Ref<MissingResource> missing;
		// False for a cached resource, which keeps the values it has.
		bool filled_here = false;
		// Values that stand in for a missing resource, to be written back.
		Dictionary kept;

		void set(const String &in_name, const Variant &in_value);
		void finish() const;
	};

	// The `("id")` after `ExtResource` or `SubResource` in a value.
	struct ReferenceTokens {
		VariantParser::Stream *stream = nullptr;
		int &line;
		String &message;

		Error read_id(const char *in_expected, String &out_id);
		Error read_close();
	};

	enum class Step {
		NEXT,
		DONE,
		FAILED,
	};

	String local_path;
	Ref<FileAccess> f;
	VariantParser::StreamFile stream;
	VariantParser::ResourceParser parser;
	VariantParser::Tag next_tag;
	int lines = 0;
	Error error = OK;
	String error_text;

	// From the header tag.
	int format_version = 0;
	bool is_scene = false;
	String res_type;
	String script_class;
	ResourceUID::ID res_uid = ResourceUID::INVALID_ID;

	LoadSettings settings;
	bool ignore_resource_parsing = false;
	int resources_total = 0;
	int resource_current = 0;
	HashMap<String, ExtResource> ext_resources;
	HashMap<String, Ref<Resource>> int_resources;
	Ref<Resource> resource;
	Ref<Prefab> prefab;

	[[nodiscard]] static ResourceUID::ID _tag_uid(const VariantParser::Tag &in_tag);
	static Error _skip_reference(const char *in_expected, ReferenceTokens in_tokens, Ref<Resource> &out_res);

	[[nodiscard]] String _get_error_string() const;
	Error _fail(Error in_error, const String &in_text);
	[[nodiscard]] const char *_missing_field(std::initializer_list<const char *> in_names) const;
	[[nodiscard]] Variant _field_or(const String &in_name, const Variant &in_default) const;

	Error _read_header(const VariantParser::Tag &in_header);
	Error _read_header_tag(const Ref<FileAccess> &in_file, VariantParser::Tag &out_header);
	Error _read_checked_header(const Ref<FileAccess> &in_file, VariantParser::Tag &out_header);
	void _bind_reference_parser();
	Error _parse_ext_reference(ReferenceTokens in_tokens, Ref<Resource> &out_res);
	Error _parse_sub_reference(ReferenceTokens in_tokens, Ref<Resource> &out_res) const;
	Error _resolve_dependency(const ExtResource &in_declared, Ref<Resource> &out_res);

	void _count_resources();
	void _advance_progress();
	Error _load_ext_resources();
	Error _load_ext_resource();
	[[nodiscard]] String _ext_resource_path() const;
	Error _load_sub_resources();
	Error _load_sub_resource();
	Error _load_sub_properties(const String &in_type, Target &io_target);
	Error _load_main_section();
	Error _load_main_properties(Target &io_target);
	Error _load_root_nodes();
	Ref<Resource> _claim_for_replace(const String &in_path, const String &in_type) const;
	Ref<Resource> _instantiate(const String &in_type, Ref<MissingResource> &out_missing);
	void _publish(const Ref<Resource> &in_resource) const;

	Ref<Prefab> _parse_node_tags(const Ref<Prefab> &in_scene);
	Step _parse_node(const Ref<SceneState> &in_state);
	int _add_node(const Ref<SceneState> &in_state);
	Error _add_instance(const Ref<SceneState> &in_state, int in_parent, int &out_instance);
	void _add_node_groups(const Ref<SceneState> &in_state, int in_node);
	Step _parse_node_properties(const Ref<SceneState> &in_state, int in_node);
	Step _parse_connection(const Ref<SceneState> &in_state);
	Step _parse_editable(const Ref<SceneState> &in_state);
	Step _read_following_tag();

	[[nodiscard]] String _describe_dependency(bool in_add_types) const;
	Step _list_resource_classes(VariantParser::ResourceParser &in_skipping, HashSet<StringName> &out_classes);
	Step _list_node_classes(VariantParser::ResourceParser &in_skipping, HashSet<StringName> &out_classes);
	Step _skip_properties(VariantParser::ResourceParser &in_skipping, Error in_tolerated);

	[[nodiscard]] String _header_tag(const String &in_uid_attribute) const;
	Ref<FileAccess> _start_dependency_rewrite(const String &in_path);
	Error _rewrite_ext_resource(const Ref<FileAccess> &in_out, const HashMap<String, String> &in_renames);
	Error _copy_after_tags(const Ref<FileAccess> &in_out, uint64_t in_from);
};
