/**************************************************************************/
/*  project_settings.h                                                    */

#pragma once

#include "core/containers/rb_map.h"
#include "core/object/object.h"
#include "core/os/spin_lock.h"
#include "core/os/thread_safe.h"

template <typename T>
class TypedArray;

// The project's configuration: the engine's defaults, overlaid by project.orblit or
// project.binary and by override files. Each setting keeps the place it is listed and
// saved in, and the initial value that the editor reverts it to.
class ProjectSettings : public Object {
	ORBLIT_CLASS(ProjectSettings, Object);
	_THREAD_SAFE_CLASS_
	friend class TestProjectSettingsInternalsAccessor;

public:
	typedef HashMap<String, Variant> CustomMap;

	struct AutoloadInfo {
		StringName name;
		String path;
		bool is_singleton = false;
	};

	static const int CONFIG_VERSION = 5;
	// Names the project data folder, as in "res://.orblit/editor".
	static inline const String PROJECT_DATA_DIR_NAME_SUFFIX = "orblit";
	static inline const String EDITOR_SETTING_OVERRIDE_PREFIX = PNAME("editor_overrides") + String("/");
	// Custom settings are numbered from here, so the built-in ones list first.
	constexpr static const int32_t NO_BUILTIN_ORDER_BASE = 1 << 16;

protected:
	struct VariantContainer {
		Variant variant;
		Variant initial;
		int order = 0;
		bool basic = false;
		bool internal = false;
		bool restart_if_changed = false;
#ifdef DEBUG_ENABLED
		bool ignore_value_in_docs = false;
#endif // DEBUG_ENABLED

		VariantContainer() {}
		VariantContainer(const Variant &in_variant, int in_order_arg) :
				variant(in_variant), order(in_order_arg) {}

		// The PropertyUsageFlags the inspector lists the setting with.
		[[nodiscard]] uint32_t get_usage(bool in_hidden) const;
	};

	static inline ProjectSettings *singleton = nullptr;

	// Key order is the order save_custom writes settings in.
	RBMap<StringName, VariantContainer> props;
	HashMap<StringName, PropertyInfo> custom_prop_info;
	HashSet<String> custom_features;
	// Setting name to its (feature, overriding setting) pairs, in the order they were added.
	HashMap<StringName, LocalVector<Pair<StringName, StringName>>> feature_overrides;
	LocalVector<String> hidden_prefixes;
	List<String> input_presets;

	HashMap<StringName, AutoloadInfo> autoloads;
	HashMap<StringName, String> global_groups;
	HashMap<StringName, HashSet<StringName>> scene_groups_cache;
	Array global_class_list;
	bool is_global_class_list_loaded = false;

	String resource_path;
	String project_data_dir_name;
	bool using_datapack = false;
	bool project_loaded = false;
	uint64_t last_save_time = 0;

	int last_order = NO_BUILTIN_ORDER_BASE;
	int last_builtin_order = 0;
	// Starts at 1, so a cache that starts at 0 reads its setting on first use.
	uint32_t _version = 1;
	HashSet<StringName> changed_settings;
	bool is_changed = false;

	// Values and how the inspector lists them, in project_settings.cpp.
	bool _set(const StringName &in_name_arg, const Variant &in_value);
	bool _get(const StringName &in_name_arg, Variant &out_ret) const;
	void _erase_setting(const StringName &in_name_arg);
	void _add_custom_features(const String &in_comma_separated);
	void _store_setting(const StringName &in_name_arg, const Variant &in_value);
	void _register_feature_overrides(const StringName &in_name_arg);
	void _register_autoload(const String &in_setting, const String &in_value, bool in_front_insert);
	void _get_property_list(List<PropertyInfo> *in_list_arg) const;
	[[nodiscard]] bool _is_hidden(const String &in_name) const;
	bool _property_can_revert(const StringName &in_name_arg) const;
	bool _property_get_revert(const StringName &in_name_arg, Variant &out_property) const;
	void _add_property_info_bind(const Dictionary &in_info);
	void _queue_changed(const StringName &in_name_arg);
	void _emit_changed();
#ifdef TOOLS_ENABLED
	void _copy_editor_setting_hint(const String &in_name, PropertyInfo &out_info) const;
#endif // TOOLS_ENABLED

	// Finding the project at start up, in project_settings_setup.cpp.
	Error _setup(const String &in_path, const String &in_main_pack, bool in_upwards = false, bool in_ignore_override = false);
	Error _setup_from_main_pack(const String &in_main_pack, bool in_ignore_override);
	[[nodiscard]] bool _mount_executable_pack(const String &in_exec_path);
	Error _setup_from_folder(const String &in_path, bool in_upwards, bool in_ignore_override);
#if defined(MACOS_ENABLED) || defined(APPLE_EMBEDDED_ENABLED)
	Error _setup_from_bundle(bool in_ignore_override);
#endif
	Error _load_mounted_settings(bool in_ignore_override, const String &in_override, const String &in_second_override = String());
	void _load_override_files(bool in_ignore_override, const String &in_override, const String &in_second_override = String());
	bool load_resource_pack(const String &in_pack, bool in_replace_files, int in_offset_arg);
	bool _load_resource_pack(const String &in_pack, bool in_replace_files = true, int in_offset_arg = 0, bool in_main_pack = false);
	void _use_pack_dir_access();

	// The two halves of localize_path, for a folder that exists and for any other path.
	[[nodiscard]] String _localize_folder(const String &in_path, const String &in_folder) const;
	[[nodiscard]] String _localize_by_parent(const String &in_path) const;
	// Fills global_class_list from the cache file.
	void _load_global_class_list();

	// Reading project files, in project_settings_load.cpp.
	Error _load_settings_text(const String &in_path);
	Error _load_settings_binary(const String &in_path);
	Error _load_settings_text_or_binary(const String &in_text_path, const String &in_bin_path);

	// Writing project files, in project_settings_save.cpp.
	Error _save_custom_bnd(const String &in_file);
	[[nodiscard]] RBMap<String, List<String>> _collect_saved(const CustomMap &in_custom, bool in_merge_with_current) const;
	[[nodiscard]] Variant _saved_value(const String &in_name, const CustomMap &in_custom) const;
	Error _save_settings_text(const String &in_file, const RBMap<String, List<String>> &in_props, const CustomMap &in_custom = CustomMap(), const String &in_custom_features = String());
	Error _save_settings_binary(const String &in_file, const RBMap<String, List<String>> &in_props, const CustomMap &in_custom = CustomMap(), const String &in_custom_features = String());
#ifdef TOOLS_ENABLED
	const static PackedStringArray _get_supported_features();
	const static PackedStringArray _trim_to_supported_features(const PackedStringArray &in_project_features);
	void _update_feature_list();
#endif // TOOLS_ENABLED

	// The engine's own settings, in project_settings_defaults.cpp.
	void _add_builtin_input_map();

	// The class registry's hook, in project_settings.cpp.
	static void register_members();

public:
#ifdef TOOLS_ENABLED
	HashMap<String, PropertyInfo> editor_settings_info;

	const static PackedStringArray get_required_features();
	const static PackedStringArray get_unsupported_features(const PackedStringArray &in_project_features);
	virtual void get_argument_options(const StringName &in_function, int in_idx_arg, List<String> *out_options) const override;
#endif // TOOLS_ENABLED

	static ProjectSettings *get_singleton() { return singleton; }

	// One setting: its value, and how it is listed and reverted.
	bool has_setting(const String &in_var_arg) const;
	void set_setting(const String &in_setting, const Variant &in_value);
	Variant get_setting(const String &in_setting, const Variant &in_default_value = Variant()) const;
	Variant get_setting_with_override(const StringName &in_name_arg) const;
	Variant get_setting_with_override_and_custom_features(const StringName &in_name_arg, const Vector<String> &in_features) const;
	void clear(const String &in_name_arg);
	int get_order(const String &in_name_arg) const;
	void set_order(const String &in_name_arg, int in_order_arg);
	void set_builtin_order(const String &in_name_arg);
	bool is_builtin_setting(const String &in_name_arg) const;
	void set_initial_value(const String &in_name_arg, const Variant &in_value);
	void set_as_basic(const String &in_name_arg, bool in_basic);
	void set_as_internal(const String &in_name_arg, bool in_internal);
	void set_restart_if_changed(const String &in_name_arg, bool in_restart);
	void set_ignore_value_in_docs(const String &in_name_arg, bool in_ignore);
	bool get_ignore_value_in_docs(const String &in_name_arg) const;
	void add_hidden_prefix(const String &in_prefix);
	void set_custom_property_info(const PropertyInfo &in_info);
	const HashMap<StringName, PropertyInfo> &get_custom_property_info() const { return custom_prop_info; }
	List<String> get_input_presets() const { return List<String>(input_presets); }
	bool has_custom_feature(const String &in_feature) const { return custom_features.has(in_feature); }

	// Changes since the last "settings_changed" signal. The version backs cached reads.
	uint32_t get_version() const { return _version; }
	PackedStringArray get_changed_settings() const;
	bool check_changed_settings_in_group(const String &in_setting_prefix) const;

	// Editor settings that this project overrides.
	void set_editor_setting_override(const String &in_setting, const Variant &in_value);
	bool has_editor_setting_override(const String &in_setting) const;
	Variant get_editor_setting_override(const String &in_setting) const;

	// Where the project lives, in project_settings_paths.cpp.
	String localize_path(const String &in_path) const;
	String globalize_path(const String &in_path) const;
	String get_resource_path() const { return resource_path; }
	String get_project_data_dir_name() const { return project_data_dir_name; }
	// Such as "res://.orblit".
	String get_project_data_path() const { return "res://" + project_data_dir_name; }
	String get_imported_files_path() const { return get_project_data_path().path_join("imported"); }

	// Loading and saving.
	Error setup(const String &in_path, const String &in_main_pack, bool in_upwards = false, bool in_ignore_override = false);
	Error load_custom(const String &in_path);
	Error save_custom(const String &in_path = "", const CustomMap &in_custom = CustomMap(), const Vector<String> &in_custom_features = Vector<String>(), bool in_merge_with_current = true);
	Error save();
	uint64_t get_last_saved_time() const { return last_save_time; }
	bool is_using_datapack() const { return using_datapack; }
	bool is_project_loaded() const { return project_loaded; }

	// Script classes, autoloads and groups, in project_settings_globals.cpp.
	TypedArray<Dictionary> get_global_class_list();
	void refresh_global_class_list();
	static Array merge_global_class_lists(const Array &in_known, const Array &in_added);
	void store_global_class_list(const Array &in_classes);
	String get_global_class_list_path() const { return get_project_data_path().path_join("global_script_class_cache.cfg"); }

	const HashMap<StringName, AutoloadInfo> &get_autoload_list() const { return autoloads; }
	bool has_autoload(const StringName &in_autoload) const { return autoloads.has(in_autoload); }
	AutoloadInfo get_autoload(const StringName &in_name_arg) const;
	void add_autoload(const AutoloadInfo &in_autoload, bool in_front_insert = false);
	void remove_autoload(const StringName &in_autoload);
	void fix_autoload_paths();

	const HashMap<StringName, String> &get_global_groups_list() const { return global_groups; }
	bool has_global_group(const StringName &in_name_arg) const { return global_groups.has(in_name_arg); }
	void add_global_group(const StringName &in_name_arg, const String &in_description);
	void remove_global_group(const StringName &in_name_arg);

	const HashMap<StringName, HashSet<StringName>> &get_scene_groups_cache() const { return scene_groups_cache; }
	void add_scene_groups_cache(const StringName &in_path, const HashSet<StringName> &in_cache);
	void remove_scene_groups_cache(const StringName &in_path);
	String get_scene_groups_cache_path() const { return get_project_data_path().path_join("scene_groups_cache.cfg"); }
	void load_scene_groups_cache();
	void save_scene_groups_cache();

	ProjectSettings();
	// A detached copy of one project file, for reading another project.
	ProjectSettings(const String &in_path);
	~ProjectSettings();
};

// The engine's settings are declared with these. Each sets the default, the inspector
// flags and the place in the list, then answers the value in force.
Variant _GLOBAL_DEF(const String &in_var_arg, const Variant &in_default, bool in_restart_if_changed = false, bool in_ignore_value_in_docs = false, bool in_basic = false, bool in_internal = false);
Variant _GLOBAL_DEF(const PropertyInfo &in_info, const Variant &in_default, bool in_restart_if_changed = false, bool in_ignore_value_in_docs = false, bool in_basic = false, bool in_internal = false);

#define DEFINE_PROJECT_SETTING(m_var, m_value) _GLOBAL_DEF(m_var, m_value)
#define DEFINE_PROJECT_SETTING_RESTART(m_var, m_value) _GLOBAL_DEF(m_var, m_value, true)
#define DEFINE_PROJECT_SETTING_NO_VALUE(m_var, m_value) _GLOBAL_DEF(m_var, m_value, false, true)
#define DEFINE_PROJECT_SETTING_RESTART_NO_VALUE(m_var, m_value) _GLOBAL_DEF(m_var, m_value, true, true)
#define GET_PROJECT_SETTING(m_var) ProjectSettings::get_singleton()->get_setting_with_override(m_var)

#define DEFINE_PROJECT_SETTING_BASIC(m_var, m_value) _GLOBAL_DEF(m_var, m_value, false, false, true)
#define DEFINE_PROJECT_SETTING_RESTART_BASIC(m_var, m_value) _GLOBAL_DEF(m_var, m_value, true, false, true)
#define DEFINE_PROJECT_SETTING_NO_VALUE_BASIC(m_var, m_value) _GLOBAL_DEF(m_var, m_value, false, true, true)
#define DEFINE_PROJECT_SETTING_RESTART_NO_VALUE_BASIC(m_var, m_value) _GLOBAL_DEF(m_var, m_value, true, true, true)

#define DEFINE_PROJECT_SETTING_INTERNAL(m_var, m_value) _GLOBAL_DEF(m_var, m_value, false, false, false, true)

// A setting read once, and again only after the settings change.
template <typename T>
class CachedProjectSetting final {
	static_assert(std::is_trivially_destructible<T>::value, "GLOBAL_GET_CACHED must use a trivial type that allows static lifetime.");

	T value{};
	uint32_t version = 0;
	SpinLock lock;

public:
	[[nodiscard]] T read(const char *in_name) {
		const uint32_t current = ProjectSettings::get_singleton()->get_version();
		const bool stale = version != current;
		lock.lock();
		if (stale) {
			version = current;
			value = ProjectSettings::get_singleton()->get_setting_with_override(in_name);
		}
		const T copy = value;
		lock.unlock();
		return copy;
	}
};

// GET_PROJECT_SETTING with one cache for each place it is written.
#define GET_PROJECT_SETTING_CACHED(m_type, m_setting_name) ([](const char *in_name_arg) -> m_type { \
	static CachedProjectSetting<m_type> cached; \
	return cached.read(in_name_arg); \
})(m_setting_name)
