/**************************************************************************/
/*  dynamic_font_import_settings_configs.cpp                              */

#include "editor/import/dynamic_font_import_settings.h"
#include "editor/inspector/editor_inspector.h"

Ref<DynamicFontImportSettingsData> DynamicFontImportSettingsDialog::_get_selected_data() const {
	TreeItem *vars_item = vars_list->get_selected();
	if (!vars_item) {
		return Ref<DynamicFontImportSettingsData>();
	}
	return vars_item->get_metadata(0);
}

Ref<DynamicFontImportSettingsData> DynamicFontImportSettingsDialog::_new_variation_data() {
	Ref<DynamicFontImportSettingsData> font_data;
	font_data.instantiate();
	font_data->owner = this;
	for (const ResourceImporter::ImportOption &entry : options_variations) {
		font_data->defaults[entry.option.name] = entry.default_value;
	}
	font_data->options = options_variations;
	font_data->fd = font_main;
	return font_data;
}

void DynamicFontImportSettingsDialog::_setup_config_item(TreeItem *p_item, const String &p_name) {
	p_item->set_text(0, p_name);
	p_item->set_editable(0, true);
	p_item->add_button(1, get_editor_theme_icon(CACHED_NAME("Remove")), BUTTON_REMOVE_VAR, false, TTR("Remove Variation"));
	p_item->set_button_color(1, 0, Color(1, 1, 1, 0.75));
}

void DynamicFontImportSettingsDialog::_load_configurations(const Array &p_configurations) {
	for (int i = 0; i < p_configurations.size(); i++) {
		const Dictionary preload_config = p_configurations[i];
		TreeItem *vars_item = vars_list->create_item(vars_list_root);
		RETURN_IF_NULL(vars_item);
		_setup_config_item(vars_item, preload_config.get("name", vformat("Configuration %d", i)));

		Ref<DynamicFontImportSettingsData> import_variation_data_custom = _new_variation_data();
		RETURN_IF(import_variation_data_custom.is_null());
		vars_item->set_metadata(0, import_variation_data_custom);
		import_variation_data_custom->load_preload_config(preload_config);
	}
	if (p_configurations.is_empty()) {
		_variation_add();
	}
	vars_list->set_selected(vars_list_root->get_child(0));
}

void DynamicFontImportSettingsDialog::_variation_add() {
	TreeItem *vars_item = vars_list->create_item(vars_list_root);
	RETURN_IF_NULL(vars_item);
	_setup_config_item(vars_item, TTR("New Configuration"));

	Ref<DynamicFontImportSettingsData> import_variation_data = _new_variation_data();
	RETURN_IF(import_variation_data.is_null());
	inspector_vars->edit(import_variation_data.ptr());
	import_variation_data->notify_property_list_changed();
	vars_item->set_metadata(0, import_variation_data);

	_variations_validate();
}

void DynamicFontImportSettingsDialog::_update_fill_buttons() {
	const bool nothing_selected = !vars_list->get_selected();
	btn_fill->set_disabled(nothing_selected);
	btn_fill_locales->set_disabled(nothing_selected);
}

void DynamicFontImportSettingsDialog::_variation_selected() {
	TreeItem *vars_item = vars_list->get_selected();
	if (vars_item) {
		Ref<DynamicFontImportSettingsData> import_variation_data = vars_item->get_metadata(0);
		RETURN_IF(import_variation_data.is_null());

		inspector_vars->edit(import_variation_data.ptr());
		import_variation_data->notify_property_list_changed();

		label_glyphs->set_text(vformat(TTR("Preloaded glyphs: %d"), import_variation_data->selected_glyphs.size()));
		_range_selected();
		_change_text_opts();
	}
	_update_fill_buttons();
}

void DynamicFontImportSettingsDialog::_variation_remove(Object *in_item, int in_column, int in_id_arg, MouseButton in_button) {
	if (in_button != MouseButton::LEFT) {
		return;
	}

	TreeItem *vars_item = (TreeItem *)in_item;
	RETURN_IF_NULL(vars_item);

	inspector_vars->edit(nullptr);
	vars_list_root->remove_child(vars_item);
	heap_delete(vars_item);

	TreeItem *first = vars_list_root->get_first_child();
	if (first) {
		Ref<DynamicFontImportSettingsData> remaining = first->get_metadata(0);
		inspector_vars->edit(remaining.ptr());
		remaining->notify_property_list_changed();
	}

	_variations_validate();
	_update_fill_buttons();
}

void DynamicFontImportSettingsDialog::_variation_changed(const String &in_edited_property) {
	_variations_validate();
}

void DynamicFontImportSettingsDialog::_variations_validate() {
	String warn;
	if (!vars_list_root->get_first_child()) {
		warn = TTR("Warning: There are no configurations specified, no glyphs will be pre-rendered.");
	}
	for (TreeItem *vars_item_a = vars_list_root->get_first_child(); vars_item_a; vars_item_a = vars_item_a->get_next()) {
		Ref<DynamicFontImportSettingsData> import_variation_data_a = vars_item_a->get_metadata(0);
		RETURN_IF(import_variation_data_a.is_null());

		for (TreeItem *vars_item_b = vars_list_root->get_first_child(); vars_item_b; vars_item_b = vars_item_b->get_next()) {
			if (vars_item_b == vars_item_a) {
				continue;
			}
			Ref<DynamicFontImportSettingsData> import_variation_data_b = vars_item_b->get_metadata(0);
			RETURN_IF(import_variation_data_b.is_null());
			if (import_variation_data_a->has_same_settings(**import_variation_data_b)) {
				warn = TTR("Warning: Multiple configurations have identical settings. Duplicates will be ignored.");
				break;
			}
		}
	}
	warn += _get_rendering_notes();
	label_warn->set_text(warn);
	label_warn->set_visible(!warn.is_empty());
}
