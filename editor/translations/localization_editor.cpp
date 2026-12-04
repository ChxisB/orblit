/**************************************************************************/
/*  localization_editor.cpp                                               */

#include "localization_editor.h"

#include "core/config/project_settings.h"
#include "core/io/resource_loader.h"
#include "core/object/callable_mp.h"
#include "core/object/class_registry.h"
#include "core/string/translation_system.h"
#include "editor/docks/filesystem_dock.h"
#include "editor/editor_undo_redo_manager.h"
#include "editor/settings/editor_command_palette.h"
#include "editor/settings/editor_settings.h"
#include "editor/settings/project_settings_editor.h"
#include "editor/translations/editor_translation_parser.h"
#include "editor/translations/template_generator.h"
#include "editor/widgets/editor_file_dialog.h"
#include "editor/widgets/editor_quick_open_dialog.h"
#include "editor/widgets/editor_toaster.h"
#include "scene/ui/control.h"
#include "scene/ui/tab_container.h"

void LocalizationEditor::_notification(int in_what) {
	switch (in_what) {
		case NOTIFICATION_ENTER_STAGE: {
			translation_list->connect("button_clicked", member_callable(this, &LocalizationEditor::_translation_delete));
			template_source_list->connect("button_clicked", member_callable(this, &LocalizationEditor::_template_source_delete));
			template_add_builtin->set_pressed(GET_PROJECT_SETTING("internationalization/locale/translation_add_builtin_strings_to_pot"));
			template_add_title->set_pressed(GET_PROJECT_SETTING("internationalization/locale/translation_add_project_title_to_translation_template"));

			List<String> tfn;
			ResourceLoader::get_recognized_extensions_for_type("Translation", &tfn);
			tfn.erase("csv"); // CSV is recognized by the resource importer to generate translation files, but it's not a translation file itself.
			for (const String &E : tfn) {
				translation_file_open->add_filter("*." + E);
			}

			List<String> rfn;
			ResourceLoader::get_recognized_extensions_for_type("Resource", &rfn);
			for (const String &E : rfn) {
				translation_res_file_open_dialog->add_filter("*." + E);
				translation_res_option_file_open_dialog->add_filter("*." + E);
			}

			_update_template_source_file_extensions();
			template_generate_dialog->add_filter("*.pot");
			template_generate_dialog->add_filter("*.csv");
		} break;

		case NOTIFICATION_DRAG_END: {
			for (Tree *tree : trees) {
				tree->set_drop_mode_flags(Tree::DROP_MODE_DISABLED);
			}
		} break;
	}
}

void LocalizationEditor::add_translation(const String &in_translation) {
	PackedStringArray translations;
	translations.push_back(in_translation);
	_translation_add(translations);
}

void LocalizationEditor::_translation_add(const PackedStringArray &in_paths) {
	PackedStringArray translations = GET_PROJECT_SETTING("internationalization/locale/translations");
	int count = 0;
	for (const String &path : in_paths) {
		if (!translations.has(path)) {
			// Don't add duplicate translation paths.
			translations.push_back(path);
			count += 1;
		}
	}
	if (count == 0) {
		return;
	}

	EditorUndoRedoManager *undo_redo = EditorUndoRedoManager::get_singleton();
	undo_redo->create_action(vformat(TTRN("Add %d Translation", "Add %d Translations", count), count));
	undo_redo->add_do_property(ProjectSettings::get_singleton(), "internationalization/locale/translations", translations);
	undo_redo->add_undo_property(ProjectSettings::get_singleton(), "internationalization/locale/translations", GET_PROJECT_SETTING("internationalization/locale/translations"));
	undo_redo->add_do_method(this, "update_translations");
	undo_redo->add_undo_method(this, "update_translations");
	undo_redo->add_do_method(this, "emit_signal", localization_changed);
	undo_redo->add_undo_method(this, "emit_signal", localization_changed);
	undo_redo->commit_action();
}

void LocalizationEditor::_translation_file_open() {
	translation_file_open->popup_file_dialog();
}

void LocalizationEditor::_translation_delete(Object *in_item, int in_column, int in_button, MouseButton in_mouse_button) {
	if (in_mouse_button != MouseButton::LEFT) {
		return;
	}

	TreeItem *ti = Object::cast_to<TreeItem>(in_item);
	RETURN_IF_NULL(ti);

	int idx = ti->get_metadata(0);

	PackedStringArray translations = GET_PROJECT_SETTING("internationalization/locale/translations");

	RETURN_IF_BAD_INDEX(idx, translations.size());

	translations.remove_at(idx);

	EditorUndoRedoManager *undo_redo = EditorUndoRedoManager::get_singleton();
	undo_redo->create_action(TTR("Remove Translation"));
	undo_redo->add_do_property(ProjectSettings::get_singleton(), "internationalization/locale/translations", translations);
	undo_redo->add_undo_property(ProjectSettings::get_singleton(), "internationalization/locale/translations", GET_PROJECT_SETTING("internationalization/locale/translations"));
	undo_redo->add_do_method(this, "update_translations");
	undo_redo->add_undo_method(this, "update_translations");
	undo_redo->add_do_method(this, "emit_signal", localization_changed);
	undo_redo->add_undo_method(this, "emit_signal", localization_changed);
	undo_redo->commit_action();
}

void LocalizationEditor::_translation_res_file_open() {
	translation_res_file_open_dialog->popup_file_dialog();
}

void LocalizationEditor::_translation_res_add(const PackedStringArray &in_paths) {
	Variant prev;
	Dictionary remaps;

	if (ProjectSettings::get_singleton()->has_setting("internationalization/locale/translation_remaps")) {
		remaps = GET_PROJECT_SETTING("internationalization/locale/translation_remaps");
		prev = remaps;
	}

	int count = 0;
	for (const String &path : in_paths) {
		if (!remaps.has(path)) {
			// Don't overwrite with an empty remap array if an array already exists for the given path.
			remaps[path] = PackedStringArray();
			count += 1;
		}
	}
	if (count == 0) {
		return;
	}

	EditorUndoRedoManager *undo_redo = EditorUndoRedoManager::get_singleton();
	undo_redo->create_action(vformat(TTRN("Translation Resource Remap: Add %d Path", "Translation Resource Remap: Add %d Paths", count), count));
	undo_redo->add_do_property(ProjectSettings::get_singleton(), "internationalization/locale/translation_remaps", remaps);
	undo_redo->add_undo_property(ProjectSettings::get_singleton(), "internationalization/locale/translation_remaps", prev);
	undo_redo->add_do_method(this, "update_translations");
	undo_redo->add_undo_method(this, "update_translations");
	undo_redo->add_do_method(this, "emit_signal", localization_changed);
	undo_redo->add_undo_method(this, "emit_signal", localization_changed);
	undo_redo->commit_action();
}

void LocalizationEditor::_translation_res_option_file_open() {
	translation_res_option_file_open_dialog->popup_file_dialog();
}

void LocalizationEditor::_translation_res_option_add(const PackedStringArray &in_paths) {
	RETURN_IF(!ProjectSettings::get_singleton()->has_setting("internationalization/locale/translation_remaps"));

	Dictionary remaps = GET_PROJECT_SETTING("internationalization/locale/translation_remaps");

	TreeItem *k = translation_remap->get_selected();
	RETURN_IF_NULL(k);

	String key = k->get_metadata(0);

	RETURN_IF(!remaps.has(key));
	PackedStringArray r = remaps[key];
	for (int i = 0; i < in_paths.size(); i++) {
		r.push_back(in_paths[i] + ":" + "en");
	}
	remaps[key] = r;

	EditorUndoRedoManager *undo_redo = EditorUndoRedoManager::get_singleton();
	undo_redo->create_action(vformat(TTRN("Translation Resource Remap: Add %d Remap", "Translation Resource Remap: Add %d Remaps", in_paths.size()), in_paths.size()));
	undo_redo->add_do_property(ProjectSettings::get_singleton(), "internationalization/locale/translation_remaps", remaps);
	undo_redo->add_undo_property(ProjectSettings::get_singleton(), "internationalization/locale/translation_remaps", GET_PROJECT_SETTING("internationalization/locale/translation_remaps"));
	undo_redo->add_do_method(this, "update_translations");
	undo_redo->add_undo_method(this, "update_translations");
	undo_redo->add_do_method(this, "emit_signal", localization_changed);
	undo_redo->add_undo_method(this, "emit_signal", localization_changed);
	undo_redo->commit_action();
}

void LocalizationEditor::_translation_res_select() {
	if (updating_translations) {
		return;
	}
	member_callable(this, &LocalizationEditor::update_translations).call_deferred();
}

void LocalizationEditor::_translation_res_option_popup(bool in_arrow_clicked) {
	TreeItem *ed = translation_remap_options->get_edited();
	RETURN_IF_NULL(ed);

	locale_select->set_locale(ed->get_tooltip_text(1));
	locale_select->popup_locale_dialog();
}

void LocalizationEditor::_translation_res_option_selected(const String &in_locale) {
	TreeItem *ed = translation_remap_options->get_edited();
	RETURN_IF_NULL(ed);

	ed->set_text(1, TranslationSystem::get_singleton()->get_locale_name(in_locale));
	ed->set_tooltip_text(1, in_locale);

	LocalizationEditor::_translation_res_option_changed();
}

void LocalizationEditor::_translation_res_option_changed() {
	if (updating_translations) {
		return;
	}

	if (!ProjectSettings::get_singleton()->has_setting("internationalization/locale/translation_remaps")) {
		return;
	}

	Dictionary remaps = GET_PROJECT_SETTING("internationalization/locale/translation_remaps");

	TreeItem *k = translation_remap->get_selected();
	RETURN_IF_NULL(k);
	TreeItem *ed = translation_remap_options->get_edited();
	RETURN_IF_NULL(ed);

	String key = k->get_metadata(0);
	int idx = ed->get_metadata(0);
	String path = ed->get_metadata(1);
	String locale = ed->get_tooltip_text(1);

	RETURN_IF(!remaps.has(key));
	PackedStringArray r = remaps[key];
	r.set(idx, path + ":" + locale);
	remaps[key] = r;

	updating_translations = true;

	EditorUndoRedoManager *undo_redo = EditorUndoRedoManager::get_singleton();
	undo_redo->create_action(TTR("Change Resource Remap Language"));
	undo_redo->add_do_property(ProjectSettings::get_singleton(), "internationalization/locale/translation_remaps", remaps);
	undo_redo->add_undo_property(ProjectSettings::get_singleton(), "internationalization/locale/translation_remaps", GET_PROJECT_SETTING("internationalization/locale/translation_remaps"));
	undo_redo->add_do_method(this, "update_translations");
	undo_redo->add_undo_method(this, "update_translations");
	undo_redo->add_do_method(this, "emit_signal", localization_changed);
	undo_redo->add_undo_method(this, "emit_signal", localization_changed);
	undo_redo->commit_action();
	updating_translations = false;
}

void LocalizationEditor::_translation_res_delete(Object *in_item, int in_column, int in_button, MouseButton in_mouse_button) {
	if (updating_translations) {
		return;
	}

	if (in_mouse_button != MouseButton::LEFT) {
		return;
	}

	if (!ProjectSettings::get_singleton()->has_setting("internationalization/locale/translation_remaps")) {
		return;
	}

	Dictionary remaps = GET_PROJECT_SETTING("internationalization/locale/translation_remaps");

	TreeItem *k = Object::cast_to<TreeItem>(in_item);

	String key = k->get_metadata(0);
	RETURN_IF(!remaps.has(key));

	remaps.erase(key);

	EditorUndoRedoManager *undo_redo = EditorUndoRedoManager::get_singleton();
	undo_redo->create_action(TTR("Remove Resource Remap"));
	undo_redo->add_do_property(ProjectSettings::get_singleton(), "internationalization/locale/translation_remaps", remaps);
	undo_redo->add_undo_property(ProjectSettings::get_singleton(), "internationalization/locale/translation_remaps", GET_PROJECT_SETTING("internationalization/locale/translation_remaps"));
	undo_redo->add_do_method(this, "update_translations");
	undo_redo->add_undo_method(this, "update_translations");
	undo_redo->add_do_method(this, "emit_signal", localization_changed);
	undo_redo->add_undo_method(this, "emit_signal", localization_changed);
	undo_redo->commit_action();
}

void LocalizationEditor::_translation_res_option_delete(Object *in_item, int in_column, int in_button, MouseButton in_mouse_button) {
	if (updating_translations) {
		return;
	}

	if (in_mouse_button != MouseButton::LEFT) {
		return;
	}

	if (!ProjectSettings::get_singleton()->has_setting("internationalization/locale/translation_remaps")) {
		return;
	}

	Dictionary remaps = GET_PROJECT_SETTING("internationalization/locale/translation_remaps");

	TreeItem *k = translation_remap->get_selected();
	RETURN_IF_NULL(k);
	TreeItem *ed = Object::cast_to<TreeItem>(in_item);
	RETURN_IF_NULL(ed);

	String key = k->get_metadata(0);
	int idx = ed->get_metadata(0);

	RETURN_IF(!remaps.has(key));
	PackedStringArray r = remaps[key];
	RETURN_IF_BAD_INDEX(idx, r.size());
	r.remove_at(idx);
	remaps[key] = r;

	EditorUndoRedoManager *undo_redo = EditorUndoRedoManager::get_singleton();
	undo_redo->create_action(TTR("Remove Resource Remap Option"));
	undo_redo->add_do_property(ProjectSettings::get_singleton(), "internationalization/locale/translation_remaps", remaps);
	undo_redo->add_undo_property(ProjectSettings::get_singleton(), "internationalization/locale/translation_remaps", GET_PROJECT_SETTING("internationalization/locale/translation_remaps"));
	undo_redo->add_do_method(this, "update_translations");
	undo_redo->add_undo_method(this, "update_translations");
	undo_redo->add_do_method(this, "emit_signal", localization_changed);
	undo_redo->add_undo_method(this, "emit_signal", localization_changed);
	undo_redo->commit_action();
}

void LocalizationEditor::_template_source_add(const PackedStringArray &in_paths) {
	PackedStringArray sources = GET_PROJECT_SETTING("internationalization/locale/translations_pot_files");
	int count = 0;
	for (const String &path : in_paths) {
		if (!sources.has(path)) {
			sources.push_back(path);
			count += 1;
		}
	}
	if (count == 0) {
		return;
	}

	EditorUndoRedoManager *undo_redo = EditorUndoRedoManager::get_singleton();
	undo_redo->create_action(vformat(TTRN("Add %d file for template generation", "Add %d files for template generation", count), count));
	undo_redo->add_do_property(ProjectSettings::get_singleton(), "internationalization/locale/translations_pot_files", sources);
	undo_redo->add_undo_property(ProjectSettings::get_singleton(), "internationalization/locale/translations_pot_files", GET_PROJECT_SETTING("internationalization/locale/translations_pot_files"));
	undo_redo->add_do_method(this, "update_translations");
	undo_redo->add_undo_method(this, "update_translations");
	undo_redo->add_do_method(this, "emit_signal", localization_changed);
	undo_redo->add_undo_method(this, "emit_signal", localization_changed);
	undo_redo->commit_action();
}

void LocalizationEditor::_template_source_add_one(const String &in_path) {
	if (!in_path.is_empty()) {
		_template_source_add({ in_path });
	}
}

void LocalizationEditor::_template_source_delete(Object *in_item, int in_column, int in_button, MouseButton in_mouse_button) {
	if (in_mouse_button != MouseButton::LEFT) {
		return;
	}

	TreeItem *ti = Object::cast_to<TreeItem>(in_item);
	RETURN_IF_NULL(ti);

	int idx = ti->get_metadata(0);

	PackedStringArray sources = GET_PROJECT_SETTING("internationalization/locale/translations_pot_files");

	RETURN_IF_BAD_INDEX(idx, sources.size());

	sources.remove_at(idx);

	EditorUndoRedoManager *undo_redo = EditorUndoRedoManager::get_singleton();
	undo_redo->create_action(TTR("Remove file from template generation"));
	undo_redo->add_do_property(ProjectSettings::get_singleton(), "internationalization/locale/translations_pot_files", sources);
	undo_redo->add_undo_property(ProjectSettings::get_singleton(), "internationalization/locale/translations_pot_files", GET_PROJECT_SETTING("internationalization/locale/translations_pot_files"));
	undo_redo->add_do_method(this, "update_translations");
	undo_redo->add_undo_method(this, "update_translations");
	undo_redo->add_do_method(this, "emit_signal", localization_changed);
	undo_redo->add_undo_method(this, "emit_signal", localization_changed);
	undo_redo->commit_action();
}

void LocalizationEditor::_template_source_file_open() {
	template_source_open_dialog->popup_file_dialog();
}

void LocalizationEditor::_template_generate_open() {
	template_generate_dialog->popup_file_dialog();
}

void LocalizationEditor::_template_generate_quick_open() {
	template_source_quick_open_dialog->popup_dialog({ "Prefab", "Script" }, member_callable(this, &LocalizationEditor::_template_source_add_one));
}

void LocalizationEditor::_template_generate_command() {
	const String current_path = template_generate_dialog->get_current_path();
	if (!current_path.is_empty() && current_path.get_file().is_valid_filename()) {
		_template_generate(current_path);
		EditorToaster::get_singleton()->popup_str(TTR("Template generated."));
	} else {
		ProjectSettingsEditor::get_singleton()->popup_project_settings();
		_template_generate_open();
	}
}

void LocalizationEditor::_template_add_builtin_toggled() {
	ProjectSettings::get_singleton()->set_setting("internationalization/locale/translation_add_builtin_strings_to_pot", template_add_builtin->is_pressed());
	ProjectSettings::get_singleton()->save();
}

void LocalizationEditor::_template_add_title_toggled() {
	ProjectSettings::get_singleton()->set_setting("internationalization/locale/translation_add_project_title_to_translation_template", template_add_title->is_pressed());
	ProjectSettings::get_singleton()->save();
}

void LocalizationEditor::_template_generate(const String &in_file) {
	EditorSettings::get_singleton()->set_project_metadata("pot_generator", "last_pot_path", in_file);
	TranslationTemplateGenerator::get_singleton()->generate(in_file);
}

void LocalizationEditor::_update_template_source_file_extensions() {
	template_source_open_dialog->clear_filters();
	List<String> translation_parse_file_extensions;
	EditorTranslationParser::get_singleton()->get_recognized_extensions(&translation_parse_file_extensions);
	for (const String &E : translation_parse_file_extensions) {
		template_source_open_dialog->add_filter("*." + E);
	}
}

void LocalizationEditor::connect_filesystem_dock_signals(FileSystemDock *in_fs_dock) {
	in_fs_dock->connect("files_moved", member_callable(this, &LocalizationEditor::_filesystem_files_moved));
	in_fs_dock->connect("file_removed", member_callable(this, &LocalizationEditor::_filesystem_file_removed));
}

void LocalizationEditor::_filesystem_files_moved(const String &in_old_file, const String &in_new_file) {
	// Update source files if the moved file is a part of them.
	PackedStringArray sources = GET_PROJECT_SETTING("internationalization/locale/translations_pot_files");
	if (sources.has(in_old_file)) {
		sources.erase(in_old_file);
		ProjectSettings::get_singleton()->set_setting("internationalization/locale/translations_pot_files", sources);

		PackedStringArray new_file;
		new_file.push_back(in_new_file);
		_template_source_add(new_file);
	}

	// Update remaps if the moved file is a part of them.
	Dictionary remaps;
	bool remaps_changed = false;

	if (ProjectSettings::get_singleton()->has_setting("internationalization/locale/translation_remaps")) {
		remaps = GET_PROJECT_SETTING("internationalization/locale/translation_remaps");
	}

	// Check for the keys.
	if (remaps.has(in_old_file)) {
		PackedStringArray remapped_files = remaps[in_old_file];
		remaps.erase(in_old_file);
		remaps[in_new_file] = remapped_files;
		remaps_changed = true;
		print_verbose(vformat("Changed remap key \"%s\" to \"%s\" due to a moved file.", in_old_file, in_new_file));
	}

	// Check for the Array elements of the values.
	Array remap_keys = remaps.keys();
	for (const Variant &remap_key : remap_keys) {
		PackedStringArray remapped_files = remaps[remap_key];
		bool remapped_files_updated = false;

		for (int j = 0; j < remapped_files.size(); j++) {
			int splitter_pos = remapped_files[j].rfind_char(':');
			String res_path = remapped_files[j].substr(0, splitter_pos);

			if (res_path == in_old_file) {
				String locale_name = remapped_files[j].substr(splitter_pos + 1);
				// Replace the element at that index.
				remapped_files.insert(j, in_new_file + ":" + locale_name);
				remapped_files.remove_at(j + 1);
				remaps_changed = true;
				remapped_files_updated = true;
				print_verbose(vformat("Changed remap value \"%s\" to \"%s\" of key \"%s\" due to a moved file.", res_path + ":" + locale_name, remapped_files[j], remap_key));
			}
		}

		if (remapped_files_updated) {
			remaps[remap_key] = remapped_files;
		}
	}

	if (remaps_changed) {
		ProjectSettings::get_singleton()->set_setting("internationalization/locale/translation_remaps", remaps);
		update_translations();
		emit_signal(localization_changed);
	}
}

void LocalizationEditor::_filesystem_file_removed(const String &in_file) {
	// Check if the source files are affected.
	PackedStringArray sources = GET_PROJECT_SETTING("internationalization/locale/translations_pot_files");
	if (sources.has(in_file)) {
		sources.erase(in_file);
		ProjectSettings::get_singleton()->set_setting("internationalization/locale/translations_pot_files", sources);
	}

	// Check if the remaps are affected.
	Dictionary remaps;

	if (ProjectSettings::get_singleton()->has_setting("internationalization/locale/translation_remaps")) {
		remaps = GET_PROJECT_SETTING("internationalization/locale/translation_remaps");
	}

	bool remaps_changed = remaps.has(in_file);

	if (!remaps_changed) {
		Array remap_keys = remaps.keys();
		for (int i = 0; i < remap_keys.size() && !remaps_changed; i++) {
			PackedStringArray remapped_files = remaps[remap_keys[i]];
			for (int j = 0; j < remapped_files.size() && !remaps_changed; j++) {
				int splitter_pos = remapped_files[j].rfind_char(':');
				String res_path = remapped_files[j].substr(0, splitter_pos);
				remaps_changed = in_file == res_path;
				if (remaps_changed) {
					print_verbose(vformat("Remap value \"%s\" of key \"%s\" has been removed from the file system.", remapped_files[j], remap_keys[i]));
				}
			}
		}
	} else {
		print_verbose(vformat("Remap key \"%s\" has been removed from the file system.", in_file));
	}

	if (remaps_changed) {
		update_translations();
		emit_signal(localization_changed);
	}
}

Variant LocalizationEditor::get_drag_data_fw(const Point2 &in_point, Control *in_from) {
	Tree *tree = Object::cast_to<Tree>(in_from);
	RETURN_VALUE_IF(trees.find(tree) == -1, Variant());

	if (tree->get_button_id_at_position(in_point) != -1) {
		return Variant();
	}

	TreeItem *selected = tree->get_next_selected(nullptr);
	if (!selected) {
		return Variant();
	}
	tree->set_drop_mode_flags(Tree::DROP_MODE_INBETWEEN);

	Label *preview = heap_new(Label);
	preview->set_text(selected->get_text(0));
	set_drag_preview(preview);

	Dictionary drag_data;
	drag_data["type"] = tree_data_types[tree];
	drag_data["item"] = selected;

	return drag_data;
}

bool LocalizationEditor::can_drop_data_fw(const Point2 &in_point, const Variant &in_data_arg, Control *in_from) const {
	Tree *tree = Object::cast_to<Tree>(in_from);
	RETURN_VALUE_IF(trees.find(tree) == -1, false);

	Dictionary drop_data = in_data_arg;
	return drop_data.get("type", "") == tree_data_types[tree];
}

void LocalizationEditor::drop_data_fw(const Point2 &in_point, const Variant &in_data_arg, Control *in_from) {
	Tree *tree = Object::cast_to<Tree>(in_from);
	RETURN_IF(trees.find(tree) == -1);

	if (!can_drop_data_fw(in_point, in_data_arg, in_from)) {
		return;
	}

	TreeItem *item = tree->get_item_at_position(in_point);
	if (!item) {
		return;
	}
	int section = MAX(tree->get_drop_section_at_position(in_point), 0);
	Dictionary drop_data = in_data_arg;

	TreeItem *from = Object::cast_to<TreeItem>(drop_data["item"]);
	if (item == from) {
		return;
	}

	const StringName &setting = tree_settings[tree];
	PackedStringArray setting_value = GET_PROJECT_SETTING(setting);
	const PackedStringArray original_setting_value = setting_value;
	const int index_from = from->get_metadata(0);
	const String path = setting_value[index_from];

	int target_index = item->get_metadata(0);
	target_index = MAX(target_index + section, 0);
	if (target_index > index_from) {
		target_index -= 1; // Account for item being removed.
	}

	if (target_index == index_from) {
		return;
	}

	setting_value.remove_at(index_from);
	setting_value.insert(target_index, path);

	EditorUndoRedoManager *ur_man = EditorUndoRedoManager::get_singleton();
	ur_man->create_action(TTR("Rearrange Localization Items"));
	ur_man->add_do_method(ProjectSettings::get_singleton(), "set", setting, setting_value);
	ur_man->add_do_method(ProjectSettings::get_singleton(), "save");
	ur_man->add_do_method(this, "update_translations");
	ur_man->add_undo_method(ProjectSettings::get_singleton(), "set", setting, original_setting_value);
	ur_man->add_undo_method(ProjectSettings::get_singleton(), "save");
	ur_man->add_undo_method(this, "update_translations");
	ur_man->commit_action();
}

void LocalizationEditor::update_translations() {
	if (updating_translations) {
		return;
	}

	updating_translations = true;

	translation_list->clear();
	TreeItem *root = translation_list->create_item(nullptr);
	translation_list->set_hide_root(true);
	if (ProjectSettings::get_singleton()->has_setting("internationalization/locale/translations")) {
		PackedStringArray translations = GET_PROJECT_SETTING("internationalization/locale/translations");
		for (int i = 0; i < translations.size(); i++) {
			TreeItem *t = translation_list->create_item(root);
			t->set_editable(0, false);
			t->set_text(0, translations[i].replace_first("res://", ""));
			t->set_tooltip_text(0, translations[i]);
			t->set_metadata(0, i);
			t->add_button(0, get_editor_theme_icon(CACHED_NAME("Remove")), 0, false, TTRC("Remove"));
		}
	}

	// Update translation remaps.
	String remap_selected;
	if (translation_remap->get_selected()) {
		remap_selected = translation_remap->get_selected()->get_metadata(0);
	}

	translation_remap->clear();
	translation_remap_options->clear();
	root = translation_remap->create_item(nullptr);
	TreeItem *root2 = translation_remap_options->create_item(nullptr);
	translation_remap->set_hide_root(true);
	translation_remap_options->set_hide_root(true);
	translation_res_option_add_button->set_disabled(true);

	if (ProjectSettings::get_singleton()->has_setting("internationalization/locale/translation_remaps")) {
		Dictionary remaps = GET_PROJECT_SETTING("internationalization/locale/translation_remaps");
		Vector<String> keys;
		for (const KeyValue<Variant, Variant> &kv : remaps) {
			keys.push_back(kv.key);
		}
		keys.sort();

		for (int i = 0; i < keys.size(); i++) {
			TreeItem *t = translation_remap->create_item(root);
			t->set_editable(0, false);
			t->set_text(0, keys[i].replace_first("res://", ""));
			t->set_tooltip_text(0, keys[i]);
			t->set_metadata(0, keys[i]);
			t->add_button(0, get_editor_theme_icon(CACHED_NAME("Remove")), 0, false, TTRC("Remove"));

			// Display that it has been removed if this is the case.
			if (!FileAccess::exists(keys[i])) {
				t->set_text(0, t->get_text(0) + vformat(" (%s)", TTR("Removed")));
				t->set_tooltip_text(0, vformat(TTR("%s cannot be found."), t->get_tooltip_text(0)));
			}

			if (keys[i] == remap_selected) {
				t->select(0);
				translation_res_option_add_button->set_disabled(false);

				PackedStringArray selected = remaps[keys[i]];
				for (int j = 0; j < selected.size(); j++) {
					const String &s2 = selected[j];
					int qp = s2.rfind_char(':');
					String path = s2.substr(0, qp);
					String locale = s2.substr(qp + 1);

					TreeItem *t2 = translation_remap_options->create_item(root2);
					t2->set_editable(0, false);
					t2->set_text(0, path.replace_first("res://", ""));
					t2->set_tooltip_text(0, path);
					t2->set_metadata(0, j);
					t2->add_button(0, get_editor_theme_icon(CACHED_NAME("Remove")), 0, false, TTRC("Remove"));
					t2->set_cell_mode(1, TreeItem::CELL_MODE_CUSTOM);
					t2->set_text(1, TranslationSystem::get_singleton()->get_locale_name(locale));
					t2->set_editable(1, true);
					t2->set_metadata(1, path);
					t2->set_tooltip_text(1, locale);

					// Display that it has been removed if this is the case.
					if (!FileAccess::exists(path)) {
						t2->set_text(0, t2->get_text(0) + vformat(" (%s)", TTR("Removed")));
						t2->set_tooltip_text(0, vformat(TTR("%s cannot be found."), t2->get_tooltip_text(0)));
					}
				}
			}
		}
	}

	// Update translation source files.
	template_source_list->clear();
	root = template_source_list->create_item(nullptr);
	template_source_list->set_hide_root(true);
	PackedStringArray sources = GET_PROJECT_SETTING("internationalization/locale/translations_pot_files");
	for (int i = 0; i < sources.size(); i++) {
		TreeItem *t = template_source_list->create_item(root);
		t->set_editable(0, false);
		t->set_text(0, sources[i].replace_first("res://", ""));
		t->set_tooltip_text(0, sources[i]);
		t->set_metadata(0, i);
		t->add_button(0, get_editor_theme_icon(CACHED_NAME("Remove")), 0, false, TTRC("Remove"));
	}

	// New translation parser plugin might extend possible file extensions in template generation.
	_update_template_source_file_extensions();

	updating_translations = false;
}

void LocalizationEditor::register_members() {
	ClassRegistry::bind_method(D_METHOD("update_translations"), &LocalizationEditor::update_translations);

	ADD_SIGNAL(MethodInfo("localization_changed"));
}

LocalizationEditor::LocalizationEditor() {
	localization_changed = "localization_changed";

	TabContainer *translations = heap_new(TabContainer);
	translations->set_theme_type_variation("TabContainerInner");
	translations->set_v_size_flags(Control::SIZE_EXPAND_FILL);
	add_child(translations);

	{
		VBoxContainer *tvb = heap_new(VBoxContainer);
		tvb->set_name(TTRC("Translations"));
		translations->add_child(tvb);

		HBoxContainer *thb = heap_new(HBoxContainer);
		Label *l = heap_new(Label(TTRC("Translations:")));
		l->set_theme_type_variation("HeaderSmall");
		thb->add_child(l);
		thb->add_spacer();
		tvb->add_child(thb);

		Button *addtr = heap_new(Button(TTRC("Add...")));
		addtr->connect(SCENE_NAME(pressed), member_callable(this, &LocalizationEditor::_translation_file_open));
		thb->add_child(addtr);

		MarginContainer *mc = heap_new(MarginContainer);
		mc->set_theme_type_variation("NoBorderBottomWideWindow");
		mc->set_v_size_flags(SIZE_EXPAND_FILL);
		tvb->add_child(mc);

		translation_list = heap_new(Tree);
		translation_list->set_scroll_hint_mode(Tree::SCROLL_HINT_MODE_TOP);
		mc->add_child(translation_list);
		trees.push_back(translation_list);
		tree_data_types[translation_list] = "localization_editor_translation_item";
		tree_settings[translation_list] = "internationalization/locale/translations";

		locale_select = heap_new(EditorLocaleDialog);
		locale_select->connect("locale_selected", member_callable(this, &LocalizationEditor::_translation_res_option_selected));
		add_child(locale_select);

		translation_file_open = heap_new(EditorFileDialog);
		translation_file_open->set_file_mode(EditorFileDialog::FILE_MODE_OPEN_FILES);
		translation_file_open->connect("files_selected", member_callable(this, &LocalizationEditor::_translation_add));
		add_child(translation_file_open);
	}

	{
		VBoxContainer *tvb = heap_new(VBoxContainer);
		tvb->set_name(TTRC("Remaps"));
		translations->add_child(tvb);

		HBoxContainer *thb = heap_new(HBoxContainer);
		Label *l = heap_new(Label(TTRC("Resources:")));
		l->set_theme_type_variation("HeaderSmall");
		thb->add_child(l);
		thb->add_spacer();
		tvb->add_child(thb);

		Button *addtr = heap_new(Button(TTRC("Add...")));
		addtr->connect(SCENE_NAME(pressed), member_callable(this, &LocalizationEditor::_translation_res_file_open));
		thb->add_child(addtr);

		MarginContainer *mc = heap_new(MarginContainer);
		mc->set_theme_type_variation("NoBorderHorizontalWindow");
		mc->set_v_size_flags(SIZE_EXPAND_FILL);
		tvb->add_child(mc);

		translation_remap = heap_new(Tree);
		translation_remap->set_scroll_hint_mode(Tree::SCROLL_HINT_MODE_BOTH);
		translation_remap->connect("cell_selected", member_callable(this, &LocalizationEditor::_translation_res_select));
		translation_remap->connect("button_clicked", member_callable(this, &LocalizationEditor::_translation_res_delete));
		mc->add_child(translation_remap);

		translation_res_file_open_dialog = heap_new(EditorFileDialog);
		translation_res_file_open_dialog->set_file_mode(EditorFileDialog::FILE_MODE_OPEN_FILES);
		translation_res_file_open_dialog->connect("files_selected", member_callable(this, &LocalizationEditor::_translation_res_add));
		add_child(translation_res_file_open_dialog);

		thb = heap_new(HBoxContainer);
		l = heap_new(Label(TTRC("Remaps by Locale:")));
		l->set_theme_type_variation("HeaderSmall");
		thb->add_child(l);
		thb->add_spacer();
		tvb->add_child(thb);

		addtr = heap_new(Button(TTRC("Add...")));
		addtr->connect(SCENE_NAME(pressed), member_callable(this, &LocalizationEditor::_translation_res_option_file_open));
		translation_res_option_add_button = addtr;
		thb->add_child(addtr);

		mc = heap_new(MarginContainer);
		mc->set_theme_type_variation("NoBorderBottomWideWindow");
		mc->set_v_size_flags(SIZE_EXPAND_FILL);
		tvb->add_child(mc);

		translation_remap_options = heap_new(Tree);
		translation_remap_options->set_v_size_flags(Control::SIZE_EXPAND_FILL);
		translation_remap_options->set_theme_type_variation("TreeTable");
		translation_remap_options->set_hide_folding(true);
		translation_remap_options->set_columns(2);
		translation_remap_options->set_column_title(0, TTRC("Path"));
		translation_remap_options->set_column_title(1, TTRC("Locale"));
		translation_remap_options->set_column_titles_visible(true);
		translation_remap_options->set_column_expand(0, true);
		translation_remap_options->set_column_clip_content(0, true);
		translation_remap_options->set_column_expand(1, false);
		translation_remap_options->set_column_clip_content(1, false);
		translation_remap_options->set_column_custom_minimum_width(1, 250);
		translation_remap_options->connect("item_edited", member_callable(this, &LocalizationEditor::_translation_res_option_changed));
		translation_remap_options->connect("button_clicked", member_callable(this, &LocalizationEditor::_translation_res_option_delete));
		translation_remap_options->connect("custom_popup_edited", member_callable(this, &LocalizationEditor::_translation_res_option_popup));
		mc->add_child(translation_remap_options);

		translation_res_option_file_open_dialog = heap_new(EditorFileDialog);
		translation_res_option_file_open_dialog->set_file_mode(EditorFileDialog::FILE_MODE_OPEN_FILES);
		translation_res_option_file_open_dialog->connect("files_selected", member_callable(this, &LocalizationEditor::_translation_res_option_add));
		add_child(translation_res_option_file_open_dialog);
	}

	{
		VBoxContainer *tvb = heap_new(VBoxContainer);
		tvb->set_name(TTRC("Template Generation"));
		translations->add_child(tvb);

		HBoxContainer *thb = heap_new(HBoxContainer);
		Label *l = heap_new(Label(TTRC("Files with translation strings:")));
		l->set_theme_type_variation("HeaderSmall");
		thb->add_child(l);
		thb->add_spacer();
		tvb->add_child(thb);

		Button *addtr = heap_new(Button(TTRC("Add...")));
		addtr->connect(SCENE_NAME(pressed), member_callable(this, &LocalizationEditor::_template_source_file_open));
		thb->add_child(addtr);

		addtr = heap_new(Button(TTRC("Quick Add...")));
		addtr->connect(SCENE_NAME(pressed), member_callable(this, &LocalizationEditor::_template_generate_quick_open));
		thb->add_child(addtr);

		template_generate_button = heap_new(Button(TTRC("Generate")));
		template_generate_button->connect(SCENE_NAME(pressed), member_callable(this, &LocalizationEditor::_template_generate_open));
		thb->add_child(template_generate_button);

		MarginContainer *mc = heap_new(MarginContainer);
		mc->set_theme_type_variation("NoBorderHorizontalWindow");
		mc->set_v_size_flags(SIZE_EXPAND_FILL);
		tvb->add_child(mc);

		template_source_list = heap_new(Tree);
		template_source_list->set_scroll_hint_mode(Tree::SCROLL_HINT_MODE_BOTH);
		mc->add_child(template_source_list);
		trees.push_back(template_source_list);
		tree_data_types[template_source_list] = "localization_editor_pot_item";
		tree_settings[template_source_list] = "internationalization/locale/translations_pot_files";

		HBoxContainer *checkbox_hb = heap_new(HBoxContainer);
		tvb->add_child(checkbox_hb);

		template_add_builtin = heap_new(CheckBox(TTRC("Add Built-in Strings")));
		template_add_builtin->set_tooltip_text(TTRC("Add strings from built-in components such as certain Control nodes."));
		template_add_builtin->connect(SCENE_NAME(pressed), member_callable(this, &LocalizationEditor::_template_add_builtin_toggled));
		checkbox_hb->add_child(template_add_builtin);

		template_add_title = heap_new(CheckBox(TTRC("Add Project Title")));
		template_add_title->connect(SCENE_NAME(pressed), member_callable(this, &LocalizationEditor::_template_add_title_toggled));
		checkbox_hb->add_child(template_add_title);

		template_generate_dialog = heap_new(EditorFileDialog);
		template_generate_dialog->set_file_mode(EditorFileDialog::FILE_MODE_SAVE_FILE);
		template_generate_dialog->set_current_path(EditorSettings::get_singleton()->get_project_metadata("pot_generator", "last_pot_path", String()));
		template_generate_dialog->connect("file_selected", member_callable(this, &LocalizationEditor::_template_generate));
		add_child(template_generate_dialog);

		template_source_quick_open_dialog = heap_new(EditorQuickOpenDialog);
		add_child(template_source_quick_open_dialog);

		template_source_open_dialog = heap_new(EditorFileDialog);
		template_source_open_dialog->set_file_mode(EditorFileDialog::FILE_MODE_OPEN_FILES);
		template_source_open_dialog->connect("files_selected", member_callable(this, &LocalizationEditor::_template_source_add));
		add_child(template_source_open_dialog);
	}

	for (Tree *tree : trees) {
		SET_DRAG_FORWARDING_GCD(tree, LocalizationEditor);
	}

	EditorCommandPalette::get_singleton()->add_command(TTRC("Generate Translation Template"), "editor/template_generator/generate", member_callable(this, &LocalizationEditor::_template_generate_command));
}
