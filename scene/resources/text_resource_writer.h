/**************************************************************************/
/*  text_resource_writer.h                                                */

#pragma once

#include "core/containers/rb_map.h"
#include "core/io/file_access.h"
#include "core/io/resource.h"
#include "scene/resources/prefab.h"

// Writes one resource or scene as text. Each instance saves once.
class TextResourceWriter final {
public:
	[[nodiscard]] Error save(const String &in_path, const Ref<Resource> &in_resource, uint32_t in_flags);

private:
	// Names a property whose value is made anew on each read, so the value seen
	// while collecting resources is the one to write.
	struct PropertyKey {
		Ref<Resource> base;
		StringName property;

		bool operator<(const PropertyKey &in_other) const { return base == in_other.base ? property < in_other.property : base < in_other.base; }
	};

	String local_path;
	// Set when the file is a scene.
	Ref<Prefab> prefab;
	// When set, each sub resource takes this and its id as its path.
	String takeover_prefix;
	bool relative_paths = false;
	bool bundle_resources = false;
	bool skip_editor = false;
	// Cleared by any value that only format version 4 can hold.
	bool use_compat = true;

	RBMap<PropertyKey, Variant> non_persistent_map;
	HashSet<Ref<Resource>> resource_set;
	List<Ref<Resource>> saved_resources;
	HashMap<Ref<Resource>, String> external_resources;
	HashMap<Ref<Resource>, String> internal_resources;

	void _configure(const String &in_path, uint32_t in_flags);

	void _find_resources(const Variant &in_value, bool in_main = false);
	void _find_in_resource(const Ref<Resource> &in_resource, bool in_main);
	void _find_in_properties(const Ref<Resource> &in_resource);
	void _find_in_dictionary(const Dictionary &in_dictionary);
	void _add_external(const Ref<Resource> &in_resource);
	void _add_instanced_scenes();
	void _assign_external_ids();

	void _write_header(const Ref<FileAccess> &in_file, const Ref<Resource> &in_resource) const;
	void _write_ext_resources(const Ref<FileAccess> &in_file) const;
	void _drop_repeated_ids(HashSet<String> &out_used) const;
	void _write_sections(const Ref<FileAccess> &in_file);
	bool _write_sub_resource(const Ref<FileAccess> &in_file, const Ref<Resource> &in_resource, HashSet<String> &io_used);
	void _write_main_resource(const Ref<FileAccess> &in_file, const Ref<Resource> &in_resource, bool in_has_nested_scene);
	void _write_sub_resource_tag(const Ref<FileAccess> &in_file, const Ref<Resource> &in_resource, HashSet<String> &io_used);
	bool _write_properties(const Ref<FileAccess> &in_file, const Ref<Resource> &in_resource, bool in_needs_heading);
	[[nodiscard]] bool _is_left_out(const String &in_name, bool in_is_scene) const;
	[[nodiscard]] Variant _saved_value(const Ref<Resource> &in_resource, const PropertyInfo &in_property, const Dictionary &in_missing) const;

	void _write_nodes(const Ref<Prefab> &in_scene, const Ref<FileAccess> &in_file);
	void _write_node(const Ref<SceneState> &in_state, int in_node, const Ref<FileAccess> &in_file);
	void _write_connections(const Ref<SceneState> &in_state, const Ref<FileAccess> &in_file);

	[[nodiscard]] String _encode(const Variant &in_value);
	static String _encode_reference(void *in_self, const Ref<Resource> &in_resource);
	[[nodiscard]] String _write_reference(const Ref<Resource> &in_resource) const;
};
