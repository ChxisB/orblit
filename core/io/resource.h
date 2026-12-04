/**************************************************************************/
/*  resource.h                                                            */

#pragma once

#include "core/containers/self_list.h"
#include "core/io/resource_uid.h" // IWYU pragma: export. Make available to all resources.
#include "core/object/orblit_virtual.gen.h"
#include "core/object/ref_counted.h"

class Entity;
class RWLock;

#define RES_BASE_EXTENSION(m_ext) \
public: \
	static void register_custom_data_to_otdb() { \
		Resource::_add_resource_base_extension_to_registry(m_ext, get_static_class_name()); \
	} \
	virtual String get_base_extension() const override { \
		return m_ext; \
	} \
\
private:

class Resource : public RefCounted {
	ORBLIT_CLASS(Resource, RefCounted);

public:
	static constexpr AncestralClass static_ancestral_class = AncestralClass::RESOURCE;

	static void register_custom_data_to_otdb();
	virtual String get_base_extension() const { return "oresb"; }

protected:
	static void _add_resource_base_extension_to_registry(const String &in_extension, const String &in_class);
	struct DuplicateParams {
		bool deep = false;
		ResourceDeepDuplicateMode subres_mode = RESOURCE_DEEP_DUPLICATE_MAX;
		Entity *local_scene = nullptr;
	};

private:
	friend class ResourceCache;

	String name;
	String path_cache;
	String scene_unique_id;

#ifdef TOOLS_ENABLED
	uint64_t last_modified_time = 0;
	uint64_t import_last_modified_time = 0;
	String import_path;
#endif

	enum EmitChangedState {
		EMIT_CHANGED_UNBLOCKED,
		EMIT_CHANGED_BLOCKED,
		EMIT_CHANGED_BLOCKED_PENDING_EMIT,
	};
	EmitChangedState emit_changed_state = EMIT_CHANGED_UNBLOCKED;
	bool local_to_scene = false;
	friend class SceneState;
	Entity *local_scene = nullptr;

	SelfList<Resource> remapped_list;

	using DuplicateRemapCacheT = HashMap<Ref<Resource>, Ref<Resource>>;
	static thread_local inline DuplicateRemapCacheT *thread_duplicate_remap_cache = nullptr;
	static thread_local inline bool thread_duplicate_remap_cache_needs_deallocation = true;

	Variant _duplicate_recursive(const Variant &in_variant, const DuplicateParams &in_params, uint32_t in_usage = 0) const;
	void _find_sub_resources(const Variant &in_variant, HashSet<Ref<Resource>> &in_resources_found);

	// Only for binding the deep duplicate method, so it doesn't need actual members.
	enum DeepDuplicateMode : int;

	_ALWAYS_INLINE_ Ref<Resource> _duplicate_deep_bind(DeepDuplicateMode in_deep_subresources_mode) const;

protected:
	virtual void _resource_path_changed();
	static void register_members();

	void _block_emit_changed();
	void _unblock_emit_changed();

	void _set_path(const String &in_path);
	void _take_over_path(const String &in_path);

	virtual void reset_local_to_scene();
	ORBLIT_VIRTUAL0(_setup_local_to_scene);

	ORBLIT_VIRTUAL0RC(RID, _get_rid);

	ORBLIT_VIRTUAL1C(_set_path_cache, String);
	ORBLIT_VIRTUAL0(_reset_state);

	virtual Ref<Resource> _duplicate(const DuplicateParams &in_params) const;
	virtual String _to_string() override;

public:
	static Entity *(*_get_local_scene_func)(); // Used by the editor.
	static void (*_update_configuration_warning)(); // Used by the editor.

	void update_configuration_warning();
	virtual bool editor_can_reload_from_file();
	virtual void reset_state(); // For resources that store state in non-exposed properties, such as via _validate_property or _get_property_list, this function must be implemented to clear them.
	virtual Error copy_from(const Ref<Resource> &in_resource);
	virtual void reload_from_file();

	void emit_changed();
	void connect_changed(const Callable &in_callable, uint32_t in_flags_arg = 0);
	void disconnect_changed(const Callable &in_callable);

	void set_name(const String &in_name_arg);
	String get_name() const;

	virtual void set_path(const String &in_path, bool in_take_over = false);
	String get_path() const;
	virtual void set_path_cache(const String &in_path); // Set raw path without involving resource cache.
	_FORCE_INLINE_ bool is_built_in() const { return path_cache.is_empty() || path_cache.contains("::") || path_cache.begins_with("local://"); }

	static void seed_scene_unique_id(uint32_t in_seed);
	static String generate_scene_unique_id();
	void set_scene_unique_id(const String &in_id_arg);
	String get_scene_unique_id() const;

	Ref<Resource> duplicate(bool in_deep = false) const;
	Ref<Resource> duplicate_deep(ResourceDeepDuplicateMode in_deep_subresources_mode = RESOURCE_DEEP_DUPLICATE_INTERNAL) const;
	Ref<Resource> _duplicate_from_variant(bool in_deep, ResourceDeepDuplicateMode in_deep_subresources_mode, int in_recursion_count) const;
	static void _teardown_duplicate_from_variant();
	Ref<Resource> duplicate_for_local_scene(Entity *in_for_scene, HashMap<Ref<Resource>, Ref<Resource>> &in_remap_cache) const;
	void configure_for_local_scene(Entity *in_for_scene, HashMap<Ref<Resource>, Ref<Resource>> &in_remap_cache);

	void set_local_to_scene(bool in_enable);
	bool is_local_to_scene() const;
	virtual void setup_local_to_scene();

	Entity *get_local_scene() const;

#ifdef TOOLS_ENABLED

	virtual uint32_t hash_edited_version_for_preview() const;

	virtual void set_last_modified_time(uint64_t in_time) { last_modified_time = in_time; }
	uint64_t get_last_modified_time() const { return last_modified_time; }

	virtual void set_import_last_modified_time(uint64_t in_time) { import_last_modified_time = in_time; }
	uint64_t get_import_last_modified_time() const { return import_last_modified_time; }

	void set_import_path(const String &in_path) { import_path = in_path; }
	String get_import_path() const { return import_path; }

#endif

	void set_as_translation_remapped(bool in_remapped);

	virtual RID get_rid() const; // Some resources may offer conversion to RID.

	// Helps keep IDs the same when loading/saving scenes. An empty ID clears the entry, and an empty ID is returned when not found.
	static void set_resource_id_for_path(const String &in_referrer_path, const String &in_resource_path, const String &in_id_arg);
	void set_id_for_path(const String &in_referrer_path, const String &in_id_arg) { set_resource_id_for_path(in_referrer_path, get_path(), in_id_arg); }
	String get_id_for_path(const String &in_referrer_path) const;

	Resource();
	~Resource();
};

DECLARE_VARIANT_ENUM(Resource::DeepDuplicateMode);

class ResourceCache {
	friend class Resource;
	friend class ResourceLoader; // Need the lock.
	static Mutex lock;
	static HashMap<String, Resource *> resources;
#ifdef TOOLS_ENABLED
	static HashMap<String, HashMap<String, String>> resource_path_cache; // Each oscn has a set of resource paths and IDs.
	static RWLock path_cache_lock;
#endif // TOOLS_ENABLED
	friend void unregister_core_types();
	static void clear();
	friend void register_core_types();

public:
	static bool has(const String &in_path);
	static Ref<Resource> get_ref(const String &in_path);
	static void get_cached_resources(List<Ref<Resource>> *in_resources);
	static int get_cached_resource_count();
};
