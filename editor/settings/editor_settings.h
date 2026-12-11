/**************************************************************************/
/*  editor_settings.h                                                     */

#pragma once

#include "core/input/shortcut.h"
#include "core/io/config_file.h"
#include "core/io/resource.h"
#include "core/os/thread_safe.h"

class EditorPlugin;

// The settings of the editor itself, saved per user. The defaults live in editor_settings_defaults.cpp,
// the shortcut handling in editor_settings_shortcuts.cpp and the saved lists in editor_settings_files.cpp.
class EditorSettings : public Resource {
	ORBLIT_CLASS(EditorSettings, Resource);

	_THREAD_SAFE_CLASS_

public:
	enum NetworkMode {
		NETWORK_OFFLINE, // Nothing is fetched from the internet.
		NETWORK_ONLINE, // Templates and update checks may use the network.
	};

	// The values must stay equal to the DisplaySystemEnums constants.
	enum InitialScreen {
		INITIAL_SCREEN_AUTO = -5, // The screen the editor used last.
		INITIAL_SCREEN_WITH_MOUSE_FOCUS = -4, // The screen that holds the mouse pointer.
		INITIAL_SCREEN_WITH_KEYBOARD_FOCUS = -3, // The screen of the focused window.
		INITIAL_SCREEN_PRIMARY = -2, // The primary screen of the OS.
	};

	enum {
		NOTIFICATION_EDITOR_SETTINGS_CHANGED = 10000
	};

private:
	friend class EditorSettingsDefaults;

	// A setting with its current value, its default and the flags that steer the settings dialog.
	struct VariantContainer {
		Variant initial; // The default, shown by the revert button.
		Variant variant; // The current value.
		int order = 0; // Position in the settings list.
		bool has_default_value = false;
		bool basic = false;
		bool restart_if_changed = false;
		bool hide_from_editor = false;
		bool save = false;

		VariantContainer() {}

		VariantContainer(const Variant &in_variant, int in_order_arg) :
				variant(in_variant),
				order(in_order_arg) {
		}
	};

	static Ref<EditorSettings> singleton;

	HashMap<String, VariantContainer> props;
	HashMap<String, PropertyInfo> hints;
	HashSet<String> changed_settings;
	int last_order;

	bool initialized = false;
	bool save_changed_setting = true;
	bool optimize_save = true; // Skip the values that were loaded but never set by the engine.

	mutable HashMap<String, Ref<Shortcut>> shortcuts; // By path. Built-in actions are added when first asked for.
	HashMap<String, List<Ref<InputEvent>>> builtin_action_overrides; // Actions whose events the user changed.

	Vector<String> favorites; // File dialog favorites. Folders end with a slash.
	HashMap<String, PackedStringArray> favorite_properties; // By class name.
	Vector<String> recent_dirs;

	mutable Ref<ConfigFile> project_metadata;
	bool project_metadata_dirty = false;

	Ref<Resource> clipboard;

	bool _set(const StringName &in_name_arg, const Variant &in_value);
	bool _set_only(const StringName &in_name_arg, const Variant &in_value);
	bool _get(const StringName &in_name_arg, Variant &out_ret) const;
	void _get_property_list(List<PropertyInfo> *in_list_arg) const;
	bool _property_can_revert(const StringName &in_name_arg) const;
	bool _property_get_revert(const StringName &in_name_arg, Variant &out_property) const;
	void _initial_set(const StringName &in_name_arg, const Variant &in_value, bool in_basic = false);

	// The two array properties that carry the shortcuts and the action overrides to the settings file.
	void _set_shortcut_definitions(const Variant &in_value);
	void _set_action_overrides(const Variant &in_value);
	Array _get_shortcut_definitions() const;
	Array _get_action_overrides() const;

	void _set_initialized();
	void _load_defaults(Ref<ConfigFile> in_extra_config = Ref<ConfigFile>());
	static void _finish_loading();
	static void _create_with_defaults(const String &in_config_path, const Ref<ConfigFile> &in_extra_config);
	const String _get_project_metadata_path() const;

	// Bind helpers.
	void _add_property_info_bind(const Dictionary &in_info);
	Vector<String> _get_shortcut_list();

protected:
	static void register_members();

public:
	static EditorSettings *get_singleton();

	static void create();
	static void save();
	static void destroy();

	static String get_existing_settings_path();
	static String get_newest_settings_path();
	String get_editor_layouts_config() const;

	void init_shortcuts();
	void setup_network();
	static float get_auto_display_scale();
	void notify_changes();

	// Settings

	void set_setting(const String &in_setting, const Variant &in_value);
	Variant get_setting(const String &in_setting) const;
	bool has_setting(const String &in_setting) const;
	bool has_default_value(const String &in_setting) const;
	void erase(const String &in_setting);
	void raise_order(const String &in_setting);
	void set_optimize_save(bool in_optimize);

	void set_initial_value(const StringName &in_setting, const Variant &in_value, bool in_update_current = false);
	void set_restart_if_changed(const StringName &in_setting, bool in_restart);
	void set_basic(const StringName &in_setting, bool in_basic);
	void add_property_hint(const PropertyInfo &in_hint);
	void set_manually(const StringName &in_setting, const Variant &in_value, bool in_emit_signal = false) {
		if (in_emit_signal) {
			_set(in_setting, in_value);
		} else {
			_set_only(in_setting, in_value);
		}
	}

	PackedStringArray get_changed_settings() const;
	bool check_changed_settings_in_group(const String &in_setting_prefix) const;
	void mark_setting_changed(const String &in_setting);

	// Shortcuts

	void _add_shortcut_default(const String &in_path, const Ref<Shortcut> &in_shortcut);
	void add_shortcut(const String &in_path, const Ref<Shortcut> &in_shortcut);
	void remove_shortcut(const String &in_path);
	bool is_shortcut(const String &in_path, const Ref<InputEvent> &in_event) const;
	bool has_shortcut(const String &in_path) const;
	Ref<Shortcut> get_shortcut(const String &in_path) const;
	void get_shortcut_list(List<String> *out_shortcuts);

	void set_builtin_action_override(const String &in_name_arg, const TypedArray<InputEvent> &in_events);
	const Array get_builtin_action_overrides(const String &in_name_arg) const;

	// Project metadata, favorites and recent folders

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

	void set_resource_clipboard(const Ref<Resource> &in_resource) { clipboard = in_resource; }
	Ref<Resource> get_resource_clipboard() const { return clipboard; }

	// Text editor themes and script templates

	static HashMap<StringName, Color> get_orblit2_text_editor_theme();
	static bool is_default_text_editor_theme(const String &in_theme_name);
	void update_text_editor_themes_list();
	Vector<String> get_script_templates(const String &in_extension, const String &in_custom_path = String());

#ifdef TOOLS_ENABLED
	virtual void get_argument_options(const StringName &in_function, int in_idx_arg, List<String> *out_options) const override;
#endif

	EditorSettings();
};

// Short forms for the settings and shortcuts that the rest of the editor uses all the time.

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
