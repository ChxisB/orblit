/**************************************************************************/
/*  project_settings.h                                                    */

#pragma once

#include "core/containers/rb_map.h"
#include "core/object/object.h"
#include "core/os/thread_safe.h"

template <typename T>
class TypedArray;

class ProjectSettings : public Object {
	ORBLIT_CLASS(ProjectSettings, Object);
	_THREAD_SAFE_CLASS_
	friend class TestProjectSettingsInternalsAccessor;

	bool is_changed = false;

	// Starting version from 1 ensures that all callers can reset their tested version to 0,
	// and will always detect the initial project settings as a "change".
	uint32_t _version = 1;

	// Track changed settings for get_changed_settings functionality
	HashSet<StringName> changed_settings;

public:
	typedef HashMap<String, Variant> CustomMap;
	// This constant is used to make the ".orblit" folder and paths like "res://.orblit/editor".
	static inline const String PROJECT_DATA_DIR_NAME_SUFFIX = "orblit";
	static inline const String EDITOR_SETTING_OVERRIDE_PREFIX = PNAME("editor_overrides") + String("/");

	// Properties that are not for built in values begin from this value, so builtin ones are displayed first.
	constexpr static const int32_t NO_BUILTIN_ORDER_BASE = 1 << 16;

#ifdef TOOLS_ENABLED
	const static PackedStringArray get_required_features();
	const static PackedStringArray get_unsupported_features(const PackedStringArray &in_project_features);
#endif // TOOLS_ENABLED

	struct AutoloadInfo {
		StringName name;
		String path;
		bool is_singleton = false;
	};

protected:
	struct VariantContainer {
		int order = 0;
		bool persist = false;
		bool basic = false;
		bool internal = false;
		Variant variant;
		Variant initial;
		bool hide_from_editor = false;
		bool restart_if_changed = false;
#ifdef DEBUG_ENABLED
		bool ignore_value_in_docs = false;
#endif // DEBUG_ENABLED

		VariantContainer() {}

		VariantContainer(const Variant &in_variant, int in_order_arg, bool in_persist = false) :
				order(in_order_arg),
				persist(in_persist),
				variant(in_variant) {
		}
	};

	int last_order = NO_BUILTIN_ORDER_BASE;
	int last_builtin_order = 0;
	uint64_t last_save_time = 0;

	RBMap<StringName, VariantContainer> props; // NOTE: Key order is used e.g. in the save_custom method.
	String resource_path;
	HashMap<StringName, PropertyInfo> custom_prop_info;
	bool using_datapack = false;
	bool project_loaded = false;
	List<String> input_presets;

	HashSet<String> custom_features;
	HashMap<StringName, LocalVector<Pair<StringName, StringName>>> feature_overrides;

	LocalVector<String> hidden_prefixes;
	HashMap<StringName, AutoloadInfo> autoloads;
	HashMap<StringName, String> global_groups;
	HashMap<StringName, HashSet<StringName>> scene_groups_cache;

	Array global_class_list;
	bool is_global_class_list_loaded = false;

	String project_data_dir_name;

	bool _set(const StringName &in_name_arg, const Variant &in_value);
	bool _get(const StringName &in_name_arg, Variant &out_ret) const;
	void _get_property_list(List<PropertyInfo> *in_list_arg) const;
	bool _property_can_revert(const StringName &in_name_arg) const;
	bool _property_get_revert(const StringName &in_name_arg, Variant &out_property) const;

	void _queue_changed(const StringName &in_name_arg);
	void _emit_changed();

	static inline ProjectSettings *singleton = nullptr;

	Error _load_settings_text(const String &in_path);
	Error _load_settings_binary(const String &in_path);
	Error _load_settings_text_or_binary(const String &in_text_path, const String &in_bin_path);

	Error _save_settings_text(const String &in_file, const RBMap<String, List<String>> &in_props, const CustomMap &in_custom = CustomMap(), const String &in_custom_features = String());
	Error _save_settings_binary(const String &in_file, const RBMap<String, List<String>> &in_props, const CustomMap &in_custom = CustomMap(), const String &in_custom_features = String());

	Error _save_custom_bnd(const String &in_file);

#ifdef TOOLS_ENABLED
	const static PackedStringArray _get_supported_features();
	const static PackedStringArray _trim_to_supported_features(const PackedStringArray &in_project_features);
#endif // TOOLS_ENABLED

	void _convert_to_last_version(int in_from_version);

	bool load_resource_pack(const String &in_pack, bool in_replace_files, int in_offset_arg);
	bool _load_resource_pack(const String &in_pack, bool in_replace_files = true, int in_offset_arg = 0, bool in_main_pack = false);

	void _add_property_info_bind(const Dictionary &in_info);

	Error _setup(const String &in_path, const String &in_main_pack, bool in_upwards = false, bool in_ignore_override = false);

	void _add_builtin_input_map();

protected:
	static void register_members();

public:
	static const int CONFIG_VERSION = 5;

#ifdef TOOLS_ENABLED
	HashMap<String, PropertyInfo> editor_settings_info;
#endif

	void set_setting(const String &in_setting, const Variant &in_value);
	Variant get_setting(const String &in_setting, const Variant &in_default_value = Variant()) const;
	TypedArray<Dictionary> get_global_class_list();
	void refresh_global_class_list();
	static Array merge_global_class_lists(const Array &in_known, const Array &in_added);
	void store_global_class_list(const Array &in_classes);
	String get_global_class_list_path() const;

	bool has_setting(const String &in_var_arg) const;
	String localize_path(const String &in_path) const;
	String globalize_path(const String &in_path) const;

	void set_initial_value(const String &in_name_arg, const Variant &in_value);
	void set_as_basic(const String &in_name_arg, bool in_basic);
	void set_as_internal(const String &in_name_arg, bool in_internal);
	void set_restart_if_changed(const String &in_name_arg, bool in_restart);
	void set_ignore_value_in_docs(const String &in_name_arg, bool in_ignore);
	bool get_ignore_value_in_docs(const String &in_name_arg) const;
	void add_hidden_prefix(const String &in_prefix);

	String get_project_data_dir_name() const;
	String get_project_data_path() const;
	String get_resource_path() const;
	String get_imported_files_path() const;

	static ProjectSettings *get_singleton();

	void clear(const String &in_name_arg);
	int get_order(const String &in_name_arg) const;
	void set_order(const String &in_name_arg, int in_order_arg);
	void set_builtin_order(const String &in_name_arg);
	bool is_builtin_setting(const String &in_name_arg) const;

	Error setup(const String &in_path, const String &in_main_pack, bool in_upwards = false, bool in_ignore_override = false);

	Error load_custom(const String &in_path);
	Error save_custom(const String &in_path = "", const CustomMap &in_custom = CustomMap(), const Vector<String> &in_custom_features = Vector<String>(), bool in_merge_with_current = true);
	Error save();
	void set_custom_property_info(const PropertyInfo &in_info);
	const HashMap<StringName, PropertyInfo> &get_custom_property_info() const;
	uint64_t get_last_saved_time() { return last_save_time; }

	List<String> get_input_presets() const { return List<String>(input_presets); }

	Variant get_setting_with_override(const StringName &in_name_arg) const;
	Variant get_setting_with_override_and_custom_features(const StringName &in_name_arg, const Vector<String> &in_features) const;

	bool is_using_datapack() const;
	bool is_project_loaded() const;

	bool has_custom_feature(const String &in_feature) const;

	// Change tracking methods
	PackedStringArray get_changed_settings() const;
	bool check_changed_settings_in_group(const String &in_setting_prefix) const;

	const HashMap<StringName, AutoloadInfo> &get_autoload_list() const;
	void add_autoload(const AutoloadInfo &in_autoload, bool in_front_insert = false);
	void remove_autoload(const StringName &in_autoload);
	bool has_autoload(const StringName &in_autoload) const;
	AutoloadInfo get_autoload(const StringName &in_name_arg) const;
	void fix_autoload_paths();

	const HashMap<StringName, String> &get_global_groups_list() const;
	void add_global_group(const StringName &in_name_arg, const String &in_description);
	void remove_global_group(const StringName &in_name_arg);
	bool has_global_group(const StringName &in_name_arg) const;

	const HashMap<StringName, HashSet<StringName>> &get_scene_groups_cache() const;
	void add_scene_groups_cache(const StringName &in_path, const HashSet<StringName> &in_cache);
	void remove_scene_groups_cache(const StringName &in_path);
	void save_scene_groups_cache();
	String get_scene_groups_cache_path() const;
	void load_scene_groups_cache();

	// Testing a version allows fast cached GET_GLOBAL macros.
	uint32_t get_version() const { return _version; }

#ifdef TOOLS_ENABLED
	virtual void get_argument_options(const StringName &in_function, int in_idx_arg, List<String> *out_options) const override;
#endif

	void set_editor_setting_override(const String &in_setting, const Variant &in_value);
	bool has_editor_setting_override(const String &in_setting) const;
	Variant get_editor_setting_override(const String &in_setting) const;

	ProjectSettings();
	ProjectSettings(const String &in_path);
	~ProjectSettings();
};

// Not a macro any longer.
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

/////////////////////////////////////////////////////////////////////////////////////////
// Cached versions of GET_PROJECT_SETTING.
// Cached but uses a typed variable for storage, this can be more efficient.
// Variables prefixed with _ggc_ to avoid shadowing warnings.
#define GET_PROJECT_SETTING_CACHED(m_type, m_setting_name) ([](const char *in_name_arg) -> m_type {\
static_assert(std::is_trivially_destructible<m_type>::value, "GLOBAL_GET_CACHED must use a trivial type that allows static lifetime.");\
static m_type _ggc_local_var;\
static uint32_t _ggc_local_version = 0;\
static SpinLock _ggc_spin;\
uint32_t _ggc_new_version = ProjectSettings::get_singleton()->get_version();\
if (_ggc_local_version != _ggc_new_version) {\
	_ggc_spin.lock();\
	_ggc_local_version = _ggc_new_version;\
	_ggc_local_var = ProjectSettings::get_singleton()->get_setting_with_override(in_name_arg);\
	m_type _ggc_temp = _ggc_local_var;\
	_ggc_spin.unlock();\
	return _ggc_temp;\
}\
_ggc_spin.lock();\
m_type _ggc_temp2 = _ggc_local_var;\
_ggc_spin.unlock();\
return _ggc_temp2; })(m_setting_name)
