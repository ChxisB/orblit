/**************************************************************************/
/*  project_settings_native_extension.cpp                                 */

#include "project_settings_native_extension.h"

#include "core/config/project_settings.h"
#include "core/io/config_file.h"
#include "core/native_extension/native_extension_manager.h"
#include "core/object/callable_mp.h"
#include "core/os/os.h"
#include "editor/themes/editor_scale.h"
#include "scene/ui/label.h"
#include "scene/ui/tree.h"

class NativeExtensionPluginCreatorBase;

void ProjectSettingsNativeExtension::_notification(int in_what) {
	switch (in_what) {
		case NOTIFICATION_VISIBILITY_CHANGED:
		case NOTIFICATION_WM_WINDOW_FOCUS_IN: {
			if (is_visible_in_stage()) {
				_update_extension_tree();
			}
		} break;
		case NOTIFICATION_START: {
			extension_list->connect("button_clicked", member_callable(this, &ProjectSettingsNativeExtension::_cell_button_pressed));
			extension_list->connect("item_activated", member_callable(this, &ProjectSettingsNativeExtension::_on_item_activated));
		} break;
	}
}

void ProjectSettingsNativeExtension::_cell_button_pressed(Object *in_item, int in_column, int in_id_arg, MouseButton in_button) {
	if (in_button != MouseButton::LEFT) {
		return;
	}
	TreeItem *item = Object::cast_to<TreeItem>(in_item);
	if (item == nullptr) {
		return;
	}
	if (in_id_arg == COLUMN_RELOAD) {
		const String path = item->get_metadata(COLUMN_PATH);
		NativeExtensionManager::get_singleton()->reload_extension(path);
		_update_extension_tree();
	}
}

void ProjectSettingsNativeExtension::_on_item_activated() {
	TreeItem *item = extension_list->get_selected();
	if (item == nullptr) {
		return;
	}
	const String global_path = ProjectSettings::get_singleton()->globalize_path(item->get_metadata(COLUMN_PATH));
	OS::get_singleton()->shell_open(global_path);
}

void ProjectSettingsNativeExtension::_update_extension_tree() {
	extension_list->clear();
	TreeItem *root = extension_list->create_item();
	NativeExtensionManager *gdext_man = NativeExtensionManager::get_singleton();
	const Vector<String> extensions = gdext_man->get_loaded_extensions();
	for (const String &extension_path : extensions) {
		const Ref<NativeExtension> native_extension = gdext_man->get_extension(extension_path);
		CONTINUE_IF(native_extension.is_null());
		TreeItem *item = extension_list->create_item(root);
		item->set_text(COLUMN_PATH, extension_path);
		Ref<ConfigFile> gdext_config;
		gdext_config.instantiate();
		Error err = gdext_config->load(extension_path);
		CONTINUE_IF(err != OK);
		item->set_text(COLUMN_MIN_VERSION, gdext_config->get_value("configuration", "compatibility_minimum", ""));
		item->set_text(COLUMN_MAX_VERSION, gdext_config->get_value("configuration", "compatibility_maximum", ""));
		if (native_extension->is_reloadable()) {
			item->add_button(COLUMN_RELOAD, get_editor_theme_icon(CACHED_NAME("Reload")), COLUMN_RELOAD, false, TTRC("Reload Extension"));
		}
		item->set_metadata(COLUMN_PATH, extension_path);
	}
}

ProjectSettingsNativeExtension::ProjectSettingsNativeExtension() {
	// Create the title label.
	HBoxContainer *title_hb = heap_new(HBoxContainer);
	Label *label = heap_new(Label(TTRC("Installed NativeExtensions:")));
	label->set_theme_type_variation("HeaderSmall");
	title_hb->add_child(label);
	title_hb->add_spacer();
	add_child(title_hb);
	// Create the tree.
	extension_list = heap_new(Tree);
	extension_list->set_v_size_flags(SIZE_EXPAND_FILL);
	extension_list->set_hide_root(true);
	extension_list->set_theme_type_variation("TreeTable");
	extension_list->set_hide_folding(true);
	// Configure tree columns.
	extension_list->set_columns(COLUMN_MAX);
	extension_list->set_column_titles_visible(true);
	extension_list->set_column_title(COLUMN_PATH, TTRC("Path"));
	extension_list->set_column_title(COLUMN_MIN_VERSION, TTRC("Min Version"));
	extension_list->set_column_title(COLUMN_MAX_VERSION, TTRC("Max Version"));
	extension_list->set_column_title(COLUMN_RELOAD, TTRC("Reload"));
	extension_list->set_column_title_alignment(COLUMN_PATH, HORIZONTAL_ALIGNMENT_LEFT);
	extension_list->set_column_title_alignment(COLUMN_MIN_VERSION, HORIZONTAL_ALIGNMENT_LEFT);
	extension_list->set_column_title_alignment(COLUMN_MAX_VERSION, HORIZONTAL_ALIGNMENT_LEFT);
	extension_list->set_column_title_alignment(COLUMN_RELOAD, HORIZONTAL_ALIGNMENT_LEFT);
	extension_list->set_column_expand(COLUMN_PATH, true);
	extension_list->set_column_expand(COLUMN_MIN_VERSION, false);
	extension_list->set_column_expand(COLUMN_MAX_VERSION, false);
	extension_list->set_column_expand(COLUMN_RELOAD, false);
	extension_list->set_column_clip_content(COLUMN_PATH, true);
	extension_list->set_column_clip_content(COLUMN_MIN_VERSION, true);
	extension_list->set_column_clip_content(COLUMN_MAX_VERSION, true);
	extension_list->set_column_clip_content(COLUMN_RELOAD, true);
	extension_list->set_column_custom_minimum_width(COLUMN_PATH, 300 * EDSCALE);
	extension_list->set_column_custom_minimum_width(COLUMN_MIN_VERSION, 100 * EDSCALE);
	extension_list->set_column_custom_minimum_width(COLUMN_MAX_VERSION, 100 * EDSCALE);
	extension_list->set_column_custom_minimum_width(COLUMN_RELOAD, 40 * EDSCALE);
	add_child(extension_list);
}
