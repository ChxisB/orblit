/**************************************************************************/
/*  project_settings_editor.h                                             */

#pragma once

#include "core/config/project_settings.h"
#include "editor/editor_data.h"
#include "editor/import/import_defaults_editor.h"
#include "editor/inspector/editor_sectioned_inspector.h"
#include "editor/plugins/editor_plugin_settings.h"
#include "editor/scene/group_settings_editor.h"
#include "editor/settings/action_map_editor.h"
#include "editor/settings/editor_autoload_settings.h"
#include "editor/shader/shader_globals_editor.h"
#include "editor/translations/localization_editor.h"
#include "scene/ui/panel_container.h"
#include "scene/ui/tab_container.h"
#include "scene/ui/texture_rect.h"

class EditorVariantTypeOptionButton;
class FileSystemDock;
class ProjectSettingsNativeExtension;

class ProjectSettingsEditor : public AcceptDialog {
	ORBLIT_CLASS(ProjectSettingsEditor, AcceptDialog);

	inline static ProjectSettingsEditor *singleton = nullptr;

	enum {
		FEATURE_ALL,
		FEATURE_CUSTOM,
		FEATURE_FIRST,
	};

	ProjectSettings *ps = nullptr;
	Timer *timer = nullptr;

	TabContainer *tab_container = nullptr;
	VBoxContainer *general_editor = nullptr;
	SectionedInspector *general_settings_inspector = nullptr;
	ActionMapEditor *action_map_editor = nullptr;
	LocalizationEditor *localization_editor = nullptr;
	EditorAutoloadSettings *autoload_settings = nullptr;
	ShaderGlobalsEditor *shaders_global_shader_uniforms_editor = nullptr;
	GroupSettingsEditor *group_settings = nullptr;
	TabContainer *addons_container = nullptr;
	EditorPluginSettings *plugin_settings = nullptr;
	ProjectSettingsNativeExtension *native_extension_settings = nullptr;

	LineEdit *search_box = nullptr;
	CheckButton *advanced = nullptr;

	HBoxContainer *custom_properties = nullptr;
	LineEdit *property_box = nullptr;
	OptionButton *feature_box = nullptr;
	EditorVariantTypeOptionButton *type_box = nullptr;
	Button *add_button = nullptr;
	Button *del_button = nullptr;

	Label *restart_label = nullptr;
	TextureRect *restart_icon = nullptr;
	PanelContainer *restart_container = nullptr;
	Button *restart_close_button = nullptr;

	ImportDefaultsEditor *import_defaults_editor = nullptr;
	EditorData *data = nullptr;

	bool settings_changed = false;
	bool pending_override_notify = false;

	void _on_category_changed(const String &in_new_category);
	void _on_editor_override_deleted(const String &in_setting);

	void _advanced_toggled(bool in_button_pressed);
	void _update_advanced(bool in_is_advanced);
	void _property_box_changed(const String &in_text);
	void _update_property_box();
	void _feature_selected(int in_index);
	void _select_type(Variant::Type in_type_arg);

	virtual void shortcut_input(const Ref<InputEvent> &in_event) override;

	String _get_setting_name() const;
	void _setting_edited(const String &in_name_arg);
	void _setting_selected(const String &in_path);
	void _add_setting();
	void _delete_setting();

	void _tabs_tab_changed(int in_tab);
	void _focus_current_search_box();
	void _focus_current_path_box();

	void _editor_restart_request();
	void _editor_restart();
	void _editor_restart_close();

	void _add_feature_overrides();

	void _action_added(const String &in_name_arg);
	void _action_edited(const String &in_name_arg, const Dictionary &in_action_arg);
	void _action_removed(const String &in_name_arg);
	void _action_renamed(const String &in_old_name, const String &in_new_name);
	void _action_reordered(const String &in_action_name, const String &in_relative_to, bool in_before);
	void _update_action_map_editor();
	void _update_theme();
	void _save();

protected:
	void _notification(int in_what);
	static void register_members();

public:
	static ProjectSettingsEditor *get_singleton() { return singleton; }

	void popup_project_settings(bool in_clear_filter = false);
	void popup_for_override(const String &in_override);

	void set_plugins_page();
	void set_general_page(const String &in_category);
	void update_plugins();
	void init_autoloads();

	void set_filter(const String &in_filter);

	EditorAutoloadSettings *get_autoload_settings() { return autoload_settings; }
	GroupSettingsEditor *get_group_settings() { return group_settings; }
	TabContainer *get_tabs() { return tab_container; }
	SectionedInspector *get_inspector() { return general_settings_inspector; }

	void queue_save();
	void connect_filesystem_dock_signals(FileSystemDock *in_fs_dock);

	ProjectSettingsEditor(EditorData *in_data_arg);
};
