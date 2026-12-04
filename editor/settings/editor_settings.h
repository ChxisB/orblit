/**************************************************************************/
/*  editor_settings.h                                                     */

#pragma once

#include "core/input/shortcut.h"
#include "core/io/config_file.h"
#include "core/io/resource.h"
#include "core/os/thread_safe.h"

class EditorPlugin;

class EditorSettings : public Resource {
	ORBLIT_CLASS(EditorSettings, Resource);

	_THREAD_SAFE_CLASS_

public:
	struct Plugin {
		EditorPlugin *instance = nullptr;
		String path;
		String name;
		String author;
		String version;
		String description;
		bool installs = false;
		String script;
		Vector<String> install_files;
	};

	enum NetworkMode {
		NETWORK_OFFLINE,
		NETWORK_ONLINE,
	};

	// Keep values synced with DisplaySystemEnums constants.
	enum InitialScreen {
		INITIAL_SCREEN_AUTO = -5, // Remembers last screen position.
		INITIAL_SCREEN_WITH_MOUSE_FOCUS = -4,
		INITIAL_SCREEN_WITH_KEYBOARD_FOCUS = -3,
		INITIAL_SCREEN_PRIMARY = -2,
	};

private:
	struct VariantContainer {
		int order = 0;
		Variant variant;
		Variant initial;
		bool basic = false;
		bool has_default_value = false;
		bool hide_from_editor = false;
		bool save = false;
		bool restart_if_changed = false;

		VariantContainer() {}

		VariantContainer(const Variant &in_variant, int in_order_arg) :
				order(in_order_arg),
				variant(in_variant) {
		}
	};

	static Ref<EditorSettings> singleton;

	HashSet<String> changed_settings;

	mutable Ref<ConfigFile> project_metadata;
	bool project_metadata_dirty = false;
	HashMap<String, PropertyInfo> hints;
	HashMap<String, VariantContainer> props;
	int last_order;

	Ref<Resource> clipboard;
	mutable HashMap<String, Ref<Shortcut>> shortcuts;
	HashMap<String, List<Ref<InputEvent>>> builtin_action_overrides;

	Vector<String> favorites;
	HashMap<String, PackedStringArray> favorite_properties;
	Vector<String> recent_dirs;

	bool save_changed_setting = true;
	bool optimize_save = true; //do not save stuff that came from config but was not set from engine
	bool initialized = false;

	bool _set(const StringName &in_name_arg, const Variant &in_value);
	bool _set_only(const StringName &in_name_arg, const Variant &in_value);
	bool _get(const StringName &in_name_arg, Variant &out_ret) const;
	void _initial_set(const StringName &in_name_arg, const Variant &in_value, bool in_basic = false);
	void _get_property_list(List<PropertyInfo> *in_list_arg) const;
	void _add_property_info_bind(const Dictionary &in_info);
	bool _property_can_revert(const StringName &in_name_arg) const;
	bool _property_get_revert(const StringName &in_name_arg, Variant &out_property) const;

	void _set_initialized();
	void _load_defaults(Ref<ConfigFile> in_extra_config = Ref<ConfigFile>());
	void _load_default_visual_shader_editor_theme();
	static String _guess_exec_args_for_extenal_editor(const String &in_value);
	const String _get_project_metadata_path() const;

	// Bind helpers.
	Vector<String> _get_shortcut_list();

protected:
	static void register_members();

public:
	enum {
		NOTIFICATION_EDITOR_SETTINGS_CHANGED = 10000
	};

	static EditorSettings *get_singleton();
	static String get_existing_settings_path();
	static String get_newest_settings_path();

	static void create();
	void init_shortcuts();
	void setup_network();
	static void save();
	static void destroy();
	void set_optimize_save(bool in_optimize);

	bool has_default_value(const String &in_setting) const;
	void set_setting(const String &in_setting, const Variant &in_value);
	Variant get_setting(const String &in_setting) const;
	bool has_setting(const String &in_setting) const;
	void erase(const String &in_setting);
	void raise_order(const String &in_setting);
	void set_initial_value(const StringName &in_setting, const Variant &in_value, bool in_update_current = false);
	void set_restart_if_changed(const StringName &in_setting, bool in_restart);
	void set_basic(const StringName &in_setting, bool in_basic);
	void set_manually(const StringName &in_setting, const Variant &in_value, bool in_emit_signal = false) {
		if (in_emit_signal) {
			_set(in_setting, in_value);
		} else {
			_set_only(in_setting, in_value);
		}
	}
	void add_property_hint(const PropertyInfo &in_hint);
	PackedStringArray get_changed_settings() const;
	bool check_changed_settings_in_group(const String &in_setting_prefix) const;
	void mark_setting_changed(const String &in_setting);

	void set_resource_clipboard(const Ref<Resource> &in_resource) { clipboard = in_resource; }
	Ref<Resource> get_resource_clipboard() const { return clipboard; }

	void set_project_metadata(const String &in_section, const String &in_key, const Variant &in_data_arg);
	Variant get_project_metadata(const String &in_section, const String &in_key, const Variant &in_default) const;
	void save_project_metadata();

	void set_favorites(const Vector<String> &in_favorites, bool in_update_file_dialog = true);
	void set_favorites_bind(const Vector<String> &in_favorites);
	Vector<String> get_favorites() const;
	Vector<String> get_favorite_folders() const;
	void set_favorite_properties(const HashMap<String, PackedStringArray> &in_favorite_properties);
	HashMap<String, PackedStringArray> get_favorite_properties() const;
	void set_recent_dirs(const Vector<String> &in_recent_dirs, bool in_update_file_dialog = true);
	void set_recent_dirs_bind(const Vector<String> &in_recent_dirs);
	Vector<String> get_recent_dirs() const;
	void load_favorites_and_recent_dirs();

	static HashMap<StringName, Color> get_orblit2_text_editor_theme();
	static bool is_default_text_editor_theme(const String &in_theme_name);
	void update_text_editor_themes_list();

	Vector<String> get_script_templates(const String &in_extension, const String &in_custom_path = String());
	String get_editor_layouts_config() const;
	static float get_auto_display_scale();

	void _add_shortcut_default(const String &in_path, const Ref<Shortcut> &in_shortcut);
	void add_shortcut(const String &in_path, const Ref<Shortcut> &in_shortcut);
	void remove_shortcut(const String &in_path);
	bool is_shortcut(const String &in_path, const Ref<InputEvent> &in_event) const;
	bool has_shortcut(const String &in_path) const;
	Ref<Shortcut> get_shortcut(const String &in_path) const;
	void get_shortcut_list(List<String> *out_shortcuts);

	void set_builtin_action_override(const String &in_name_arg, const TypedArray<InputEvent> &in_events);
	const Array get_builtin_action_overrides(const String &in_name_arg) const;

	void notify_changes();

#ifdef TOOLS_ENABLED
	virtual void get_argument_options(const StringName &in_function, int in_idx_arg, List<String> *out_options) const override;
#endif

	EditorSettings();
};

//not a macro any longer

#define DEFINE_EDITOR_SETTING(m_var, m_val) _EDITOR_DEF(m_var, Variant(m_val))
#define DEFINE_EDITOR_SETTING_RESTART(m_var, m_val) _EDITOR_DEF(m_var, Variant(m_val), true)
#define DEFINE_EDITOR_SETTING_BASIC(m_var, m_val) _EDITOR_DEF(m_var, Variant(m_val), false, true)
Variant _EDITOR_DEF(const String &in_setting, const Variant &in_default, bool in_restart_if_changed = false, bool in_basic = false);

#define GET_EDITOR_SETTING(m_var) _EDITOR_GET(m_var)
Variant _EDITOR_GET(const String &in_setting);

#define ED_IS_SHORTCUT(in_name_arg, in_ev) (EditorSettings::get_singleton()->is_shortcut(in_name_arg, in_ev))
Ref<Shortcut> ED_SHORTCUT(const String &in_path, const String &in_name_arg, Key in_keycode = Key::NONE, bool in_physical = false);
Ref<Shortcut> ED_SHORTCUT_ARRAY(const String &in_path, const String &in_name_arg, const PackedInt32Array &in_keycodes, bool in_physical = false);
void ED_SHORTCUT_OVERRIDE(const String &in_path, const String &in_feature, Key in_keycode = Key::NONE, bool in_physical = false);
void ED_SHORTCUT_OVERRIDE_ARRAY(const String &in_path, const String &in_feature, const PackedInt32Array &in_keycodes, bool in_physical = false);
Ref<Shortcut> ED_GET_SHORTCUT(const String &in_path);
