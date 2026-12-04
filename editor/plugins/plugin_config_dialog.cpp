/**************************************************************************/
/*  plugin_config_dialog.cpp                                              */

#include "plugin_config_dialog.h"

#include "core/io/config_file.h"
#include "core/io/dir_access.h"
#include "core/io/resource_saver.h"
#include "core/object/callable_mp.h"
#include "core/object/script_language.h"
#include "editor/editor_node.h"
#include "editor/file_system/editor_file_system.h"
#include "editor/plugins/editor_plugin.h"
#include "editor/settings/project_settings_editor.h"
#include "editor/themes/editor_scale.h"
#include "editor/widgets/editor_validation_panel.h"
#include "scene/ui/grid_container.h"

void PluginConfigDialog::_clear_fields() {
	name_edit->set_text("");
	subfolder_edit->set_text("");
	desc_edit->set_text("");
	author_edit->set_text("");
	version_edit->set_text("");
	script_edit->set_text("");
}

void PluginConfigDialog::_on_confirmed() {
	String path = "res://addons/" + _get_subfolder();

	if (!_edit_mode) {
		Ref<DirAccess> d = DirAccess::create(DirAccess::ACCESS_RESOURCES);
		if (d.is_null() || d->make_dir_recursive(path) != OK) {
			return;
		}
	}
	// Create the plugin.cfg file.
	Ref<ConfigFile> cf = heap_new(ConfigFile);
	cf->load(path.path_join("plugin.cfg"));
	cf->set_value("plugin", "name", name_edit->get_text());
	cf->set_value("plugin", "description", desc_edit->get_text());
	cf->set_value("plugin", "author", author_edit->get_text());
	cf->set_value("plugin", "version", version_edit->get_text());
	// Language-specific settings.
	int lang_index = script_option_edit->get_selected();
	_create_script_for_plugin(path, cf, lang_index);
	// Save and inform the editor.
	cf->save(path.path_join("plugin.cfg"));
	EditorNode::get_singleton()->get_project_settings()->update_plugins();
	EditorFileSystem::get_singleton()->scan();
	_clear_fields();
}

void PluginConfigDialog::_create_script_for_plugin(const String &in_plugin_path, Ref<ConfigFile> in_config_file, int in_script_lang_index) {
	ScriptLanguage *language = ScriptSystem::get_language(in_script_lang_index);
	RETURN_IF(language == nullptr);
	String ext = language->get_extension();
	String script_name = script_edit->get_text().is_empty() ? _get_subfolder() : script_edit->get_text();
	if (script_name.get_extension() != ext) {
		script_name += "." + ext;
	}
	String script_path = in_plugin_path.path_join(script_name);
	in_config_file->set_value("plugin", "script", script_name);
	// If the requested script does not exist, create it.
	if (!_edit_mode && !FileAccess::exists(script_path)) {
		String class_name = script_name.get_basename();
		String template_content = "";
		Vector<ScriptLanguage::ScriptTemplate> templates = language->get_built_in_templates("EditorPlugin");
		if (!templates.is_empty()) {
			template_content = templates[0].content;
		}
		Ref<Script> scr = language->make_template(template_content, class_name, "EditorPlugin");
		scr->set_path(script_path, true);
		ResourceSaver::save(scr);
		in_config_file->save(in_plugin_path.path_join("plugin.cfg"));
	}
}

void PluginConfigDialog::_on_canceled() {
	_clear_fields();
}

void PluginConfigDialog::_on_required_text_changed() {
	if (name_edit->get_text().is_empty()) {
		validation_panel->set_message(MSG_ID_PLUGIN, TTRC("Plugin name cannot be blank."), EditorValidationPanel::MSG_ERROR);
	}
	if (subfolder_edit->is_visible()) {
		if (!subfolder_edit->get_text().is_empty() && !subfolder_edit->get_text().is_valid_filename()) {
			validation_panel->set_message(MSG_ID_SUBFOLDER, TTRC("Subfolder name is not a valid folder name."), EditorValidationPanel::MSG_ERROR);
		} else {
			String path = "res://addons/" + _get_subfolder();
			if (!_edit_mode && DirAccess::exists(path)) { // Only show this error if in "create" mode.
				validation_panel->set_message(MSG_ID_SUBFOLDER, TTRC("Subfolder cannot be one which already exists."), EditorValidationPanel::MSG_ERROR);
			}
		}
	} else {
		validation_panel->set_message(MSG_ID_SUBFOLDER, "", EditorValidationPanel::MSG_OK);
	}
	// Language and script validation.
	int lang_idx = script_option_edit->get_selected();
	ScriptLanguage *language = ScriptSystem::get_language(lang_idx);
	if (language == nullptr) {
		return;
	}
	String ext = language->get_extension();
	if ((!script_edit->get_text().get_extension().is_empty() && script_edit->get_text().get_extension() != ext) || script_edit->get_text().ends_with(".")) {
		validation_panel->set_message(MSG_ID_SCRIPT, vformat(TTR("Script extension must match chosen language extension (.%s)."), ext), EditorValidationPanel::MSG_ERROR);
	}
}

String PluginConfigDialog::_get_subfolder() {
	return subfolder_edit->get_text().is_empty() ? name_edit->get_text().replace_char(' ', '_').to_lower() : subfolder_edit->get_text();
}

String PluginConfigDialog::_to_absolute_plugin_path(const String &in_plugin_name) {
	return "res://addons/" + in_plugin_name + "/plugin.cfg";
}

void PluginConfigDialog::_notification(int in_what) {
	switch (in_what) {
		case NOTIFICATION_VISIBILITY_CHANGED: {
			if (is_visible()) {
				name_edit->grab_focus();
			}
		} break;

		case NOTIFICATION_START: {
			connect(SCENE_NAME(confirmed), member_callable(this, &PluginConfigDialog::_on_confirmed));
			get_cancel_button()->connect(SCENE_NAME(pressed), member_callable(this, &PluginConfigDialog::_on_canceled));
		} break;
	}
}

void PluginConfigDialog::config(const String &in_config_path) {
	if (!in_config_path.is_empty()) {
		Ref<ConfigFile> cf = heap_new(ConfigFile);
		Error err = cf->load(in_config_path);
		RETURN_IF_MSG(err != OK, "Cannot load config file from path '" + in_config_path + "'.");

		name_edit->set_text(cf->get_value("plugin", "name", ""));
		subfolder_edit->set_text(in_config_path.get_base_dir().get_file());
		desc_edit->set_text(cf->get_value("plugin", "description", ""));
		author_edit->set_text(cf->get_value("plugin", "author", ""));
		version_edit->set_text(cf->get_value("plugin", "version", ""));
		script_edit->set_text(cf->get_value("plugin", "script", ""));

		_edit_mode = true;
		set_title(TTR("Edit a Plugin"));
	} else {
		_clear_fields();
		_edit_mode = false;
		set_title(TTR("Create a Plugin"));
	}

	for (Control *control : plugin_edit_hidden_controls) {
		control->set_visible(!_edit_mode);
	}

	validation_panel->update();

	get_ok_button()->set_disabled(!_edit_mode);
	set_ok_button_text(_edit_mode ? TTR("Update") : TTR("Create"));
}

void PluginConfigDialog::register_members() {
	ADD_SIGNAL(MethodInfo("plugin_ready", PropertyInfo(Variant::STRING, "script_path", PROPERTY_HINT_NONE, ""), PropertyInfo(Variant::STRING, "activate_name")));
}

PluginConfigDialog::PluginConfigDialog() {
	get_ok_button()->set_disabled(true);
	set_hide_on_ok(true);

	VBoxContainer *vbox = heap_new(VBoxContainer);
	vbox->set_h_size_flags(Control::SIZE_EXPAND_FILL);
	vbox->set_v_size_flags(Control::SIZE_EXPAND_FILL);
	add_child(vbox);

	GridContainer *grid = heap_new(GridContainer);
	grid->set_columns(2);
	grid->set_v_size_flags(Control::SIZE_EXPAND_FILL);
	vbox->add_child(grid);

	// Plugin Name
	Label *name_lb = heap_new(Label);
	name_lb->set_text(TTR("Plugin Name:"));
	name_lb->set_horizontal_alignment(HORIZONTAL_ALIGNMENT_RIGHT);
	grid->add_child(name_lb);

	name_edit = heap_new(LineEdit);
	name_edit->set_placeholder("MyPlugin");
	name_edit->set_tooltip_text(TTR("Required. This name will be displayed in the list of plugins."));
	name_edit->set_accessibility_name(TTRC("Plugin Name:"));
	name_edit->set_h_size_flags(Control::SIZE_EXPAND_FILL);
	grid->add_child(name_edit);

	// Subfolder
	Label *subfolder_lb = heap_new(Label);
	subfolder_lb->set_text(TTR("Subfolder:"));
	subfolder_lb->set_horizontal_alignment(HORIZONTAL_ALIGNMENT_RIGHT);
	grid->add_child(subfolder_lb);
	plugin_edit_hidden_controls.push_back(subfolder_lb);

	subfolder_edit = heap_new(LineEdit);
	subfolder_edit->set_placeholder(U"\"my_plugin\" → res://addons/my_plugin");
	subfolder_edit->set_tooltip_text(TTR("Optional. The folder name should generally use `snake_case` naming (avoid spaces and special characters).\nIf left empty, the folder will be named after the plugin name converted to `snake_case`."));
	subfolder_edit->set_accessibility_name(TTRC("Subfolder:"));
	subfolder_edit->set_h_size_flags(Control::SIZE_EXPAND_FILL);
	grid->add_child(subfolder_edit);
	plugin_edit_hidden_controls.push_back(subfolder_edit);

	// Description
	Label *desc_lb = heap_new(Label);
	desc_lb->set_text(TTR("Description:"));
	desc_lb->set_horizontal_alignment(HORIZONTAL_ALIGNMENT_RIGHT);
	grid->add_child(desc_lb);

	desc_edit = heap_new(TextEdit);
	desc_edit->set_tooltip_text(TTR("Optional. This description should be kept relatively short (up to 5 lines).\nIt will display when hovering the plugin in the list of plugins."));
	desc_edit->set_accessibility_name(TTRC("Description:"));
	desc_edit->set_custom_minimum_size(Size2(400, 80) * EDSCALE);
	desc_edit->set_line_wrapping_mode(TextEdit::LineWrappingMode::LINE_WRAPPING_BOUNDARY);
	desc_edit->set_h_size_flags(Control::SIZE_EXPAND_FILL);
	desc_edit->set_v_size_flags(Control::SIZE_EXPAND_FILL);
	grid->add_child(desc_edit);

	// Author
	Label *author_lb = heap_new(Label);
	author_lb->set_text(TTR("Author:"));
	author_lb->set_horizontal_alignment(HORIZONTAL_ALIGNMENT_RIGHT);
	grid->add_child(author_lb);

	author_edit = heap_new(LineEdit);
	author_edit->set_placeholder("Godette");
	author_edit->set_accessibility_name(TTRC("Author:"));
	author_edit->set_tooltip_text(TTR("Optional. The author's username, full name, or organization name."));
	author_edit->set_h_size_flags(Control::SIZE_EXPAND_FILL);
	grid->add_child(author_edit);

	// Version
	Label *version_lb = heap_new(Label);
	version_lb->set_text(TTR("Version:"));
	version_lb->set_horizontal_alignment(HORIZONTAL_ALIGNMENT_RIGHT);
	grid->add_child(version_lb);

	version_edit = heap_new(LineEdit);
	version_edit->set_tooltip_text(TTR("Optional. A human-readable version identifier used for informational purposes only."));
	version_edit->set_placeholder("1.0");
	version_edit->set_accessibility_name(TTRC("Version:"));
	version_edit->set_h_size_flags(Control::SIZE_EXPAND_FILL);
	grid->add_child(version_edit);

	// Language dropdown
	Label *script_option_lb = heap_new(Label);
	script_option_lb->set_text(TTR("Language:"));
	script_option_lb->set_horizontal_alignment(HORIZONTAL_ALIGNMENT_RIGHT);
	grid->add_child(script_option_lb);

	script_option_edit = heap_new(OptionButton);
	script_option_edit->set_tooltip_text(TTR("Required. The scripting language to use for the script.\nNote that a plugin may use several languages at once by adding more scripts to the plugin."));
	script_option_edit->set_accessibility_name(TTRC("Language:"));
	int default_lang = -1;
	for (int i = 0; i < ScriptSystem::get_language_count(); i++) {
		ScriptLanguage *lang = ScriptSystem::get_language(i);
		script_option_edit->add_item(lang->get_name());
		if (lang->get_name() == "C#") {
			default_lang = i;
		}
	}
	// With no C#, the first item stays selected. With no language at all, nothing can be selected.
	if (default_lang >= 0) {
		script_option_edit->select(default_lang);
	}
	grid->add_child(script_option_edit);

	// Plugin Script Name
	Label *script_name_label = heap_new(Label);
	script_name_label->set_text(TTR("Script Name:"));
	script_name_label->set_horizontal_alignment(HORIZONTAL_ALIGNMENT_RIGHT);
	grid->add_child(script_name_label);

	script_edit = heap_new(LineEdit);
	script_edit->set_tooltip_text(TTR("Optional. The name of the script file. If left empty, will default to the subfolder name."));
	script_edit->set_placeholder(U"\"plugin.cs\" → res://addons/my_plugin/plugin.cs");
	script_edit->set_accessibility_name(TTRC("Script Name:"));
	script_edit->set_h_size_flags(Control::SIZE_EXPAND_FILL);
	grid->add_child(script_edit);

	Control *spacing = heap_new(Control);
	vbox->add_child(spacing);
	spacing->set_custom_minimum_size(Size2(0, 10 * EDSCALE));

	validation_panel = heap_new(EditorValidationPanel);
	vbox->add_child(validation_panel);
	validation_panel->add_line(MSG_ID_PLUGIN, TTRC("Plugin name is valid."));
	validation_panel->add_line(MSG_ID_SCRIPT, TTRC("Script extension is valid."));
	validation_panel->add_line(MSG_ID_SUBFOLDER, TTRC("Subfolder name is valid."));
	validation_panel->set_update_callback(member_callable(this, &PluginConfigDialog::_on_required_text_changed));
	validation_panel->set_accept_button(get_ok_button());

	script_option_edit->connect(SCENE_NAME(item_selected), member_callable(validation_panel, &EditorValidationPanel::update).unbind(1));
	name_edit->connect(SCENE_NAME(text_changed), member_callable(validation_panel, &EditorValidationPanel::update).unbind(1));
	subfolder_edit->connect(SCENE_NAME(text_changed), member_callable(validation_panel, &EditorValidationPanel::update).unbind(1));
	script_edit->connect(SCENE_NAME(text_changed), member_callable(validation_panel, &EditorValidationPanel::update).unbind(1));
}
