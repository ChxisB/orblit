/**************************************************************************/
/*  project_export.cpp                                                    */

#include "project_export.h"

#include "core/object/callable_mp.h"
#include "core/object/class_registry.h"
#include "editor/editor_node.h"
#include "editor/editor_string_names.h"
#include "editor/export/editor_export.h"
#include "editor/export/export_android_sdk_row.h"
#include "editor/export/export_encryption_page.h"
#include "editor/export/export_features_page.h"
#include "editor/export/export_options_page.h"
#include "editor/export/export_patching_page.h"
#include "editor/export/export_preset_header.h"
#include "editor/export/export_preset_rules.h"
#include "editor/export/export_preset_sidebar.h"
#include "editor/export/export_resources_page.h"
#include "editor/export/export_runner.h"
#include "editor/export/export_templates_row.h"
#include "editor/export/export_texture_format_error.h"
#include "editor/export/export_widgets.h"
#include "editor/import/resource_importer_texture_settings.h"
#include "editor/settings/editor_settings.h"
#include "editor/themes/editor_scale.h"
#include "scene/ui/button.h"
#include "scene/ui/label.h"
#include "scene/ui/split_container.h"
#include "scene/ui/tab_container.h"
#include "systems/display/display_system.h"

ProjectExportDialog::ProjectExportDialog() {
	set_title(TTRC("Export"));
	set_flag(FLAG_MAXIMIZE_DISABLED, false);
	set_clamp_to_embedder(true);
	set_shortcut_input_enabled(true);

	VBoxContainer *column = heap_new(VBoxContainer);
	add_child(column);
	_build_split(column);
	_build_problem_rows(column);
	_build_buttons();

	set_hide_on_ok(false);
}

void ProjectExportDialog::_build_split(VBoxContainer *in_column) {
	main_split = heap_new(HSplitContainer);
	in_column->add_child(main_split);
	main_split->set_v_size_flags(Control::SIZE_EXPAND_FILL);
	main_split->set_touch_dragger_enabled(GET_EDITOR_SETTING("interface/touchscreen/enable_touch_optimizations"));

	sidebar = heap_new(ExportPresetSidebar(this));
	main_split->add_child(sidebar);
	_build_settings();
	_build_empty_label();
}

void ProjectExportDialog::_build_settings() {
	settings_column = heap_new(VBoxContainer);
	settings_column->hide();
	settings_column->set_h_size_flags(Control::SIZE_EXPAND_FILL);
	main_split->add_child(settings_column);

	header = heap_new(ExportPresetHeader(this, this));
	settings_column->add_child(header);

	TabContainer *sections = heap_new(TabContainer);
	sections->set_use_hidden_tabs_for_min_size(true);
	sections->set_theme_type_variation("TabContainerOdd");
	settings_column->add_child(sections);
	sections->set_v_size_flags(Control::SIZE_EXPAND_FILL);

	options_page = heap_new(ExportOptionsPage(this, header));
	sections->add_child(options_page);
	EditorExport::get_singleton()->connect("export_presets_updated", member_callable(this, &ProjectExportDialog::_presets_updated));

	resources_page = heap_new(ExportResourcesPage(this));
	sections->add_child(resources_page);
	patching_page = heap_new(ExportPatchingPage(this));
	sections->add_child(patching_page);
	features_page = heap_new(ExportFeaturesPage(this));
	sections->add_child(features_page);
	encryption_page = heap_new(ExportEncryptionPage(this));
	sections->add_child(encryption_page);

	// The tags can have changed while another tab was open.
	sections->connect("tab_changed", member_callable(features_page, &ExportFeaturesPage::refresh).unbind(1));
}

void ProjectExportDialog::_build_empty_label() {
	empty_label = heap_new(Label(TTRC("No presets found.\nCreate one so that its parameters can be edited here.")));
	empty_label->set_horizontal_alignment(HORIZONTAL_ALIGNMENT_CENTER);
	empty_label->set_vertical_alignment(VERTICAL_ALIGNMENT_CENTER);
	empty_label->set_autowrap_mode(TextSystem::AUTOWRAP_WORD_SMART);
	empty_label->set_clip_text(true); // Necessary to avoid overexpanding the dialog vertically.
	empty_label->set_h_size_flags(Control::SIZE_EXPAND_FILL);
	empty_label->set_v_size_flags(Control::SIZE_EXPAND_FILL);
	empty_label->hide();
	main_split->add_child(empty_label);
}

static Label *_add_problem_label(VBoxContainer *in_column) {
	Label *label = export_widgets::make_focusable_label();
	in_column->add_child(label);
	label->hide();
	label->set_text_overrun_behavior(TextSystem::OVERRUN_TRIM_WORD_ELLIPSIS);
	return label;
}

// The rows under the split that say why an export can't run, and the runner,
// which keeps its result dialog between them.
void ProjectExportDialog::_build_problem_rows(VBoxContainer *in_column) {
	texture_format_error = heap_new(ProjectExportTextureFormatError);
	in_column->add_child(texture_format_error);
	texture_format_error->hide();

	export_error = _add_problem_label(in_column);
	export_warning = _add_problem_label(in_column);

	templates_row = heap_new(ExportTemplatesRow(this, this));
	in_column->add_child(templates_row);
	templates_row->hide();

	runner = heap_new(ExportRunner(this, this, in_column));
	add_child(runner);

#ifndef ANDROID_ENABLED
	android_row = heap_new(ExportAndroidSdkRow(this, this));
	in_column->add_child(android_row);
	android_row->hide();
#endif
}

void ProjectExportDialog::_build_buttons() {
	set_cancel_button_text(TTRC("Close"));
	set_ok_button_text(TTRC("Export PCK/ZIP..."));
	get_ok_button()->set_tooltip_text(TTRC("Export the project resources as a PCK or ZIP package. This is not a playable build, only the project data without a Orblit executable."));
	get_ok_button()->set_disabled(true);

	const bool on_right = !DisplaySystem::get_singleton()->get_swap_cancel_ok();
	export_button = add_button(TTRC("Export Project..."), on_right, "export");
	export_button->set_tooltip_text(TTRC("Export the project as a playable build (Orblit executable and project data) for the selected preset."));
	export_button->connect(SCENE_NAME(pressed), member_callable(runner, &ExportRunner::choose_project_path));
	// Enabled once a preset that can be exported is selected.
	export_button->set_disabled(true);

	export_all_button = add_button(TTRC("Export All..."), on_right, "export");
	export_all_button->connect(SCENE_NAME(pressed), member_callable(runner, &ExportRunner::ask_export_all));
	export_all_button->set_disabled(true);
}

void ProjectExportDialog::_notification(int in_what) {
	switch (in_what) {
		case NOTIFICATION_VISIBILITY_CHANGED: {
			if (!is_visible()) {
				_remember_and_reset();
			}
		} break;

		case EditorSettings::NOTIFICATION_EDITOR_SETTINGS_CHANGED: {
			if (EditorSettings::get_singleton()->check_changed_settings_in_group("interface/touchscreen")) {
				main_split->set_touch_dragger_enabled(GET_EDITOR_SETTING("interface/touchscreen/enable_touch_optimizations"));
			}
		} break;

		case NOTIFICATION_THEME_CHANGED: {
			_apply_theme_colors();
		} break;

		case NOTIFICATION_START: {
			connect(SCENE_NAME(confirmed), member_callable(runner, &ExportRunner::choose_pack_path));
			update_export_all();
		} break;
	}
}

void ProjectExportDialog::_remember_and_reset() {
	EditorSettings::get_singleton()->set_project_metadata("dialog_bounds", "export", Rect2(get_position(), get_size()));
	encryption_page->hide_key();
	templates_row->cancel_download();
}

void ProjectExportDialog::_apply_theme_colors() {
	const Ref<Theme> editor_theme = EditorNode::get_singleton()->get_editor_theme();
	export_error->add_theme_color_override(SCENE_NAME(font_color), editor_theme->get_color(CACHED_NAME("error_color"), EditorStringName(Editor)));
	export_warning->add_theme_color_override(SCENE_NAME(font_color), editor_theme->get_color(CACHED_NAME("warning_color"), EditorStringName(Editor)));
}

void ProjectExportDialog::shortcut_input(const Ref<InputEvent> &in_event) {
	const Ref<InputEventKey> &key = in_event;

	if (key.is_valid() && key->is_pressed() && !key->is_echo() && ED_IS_SHORTCUT("editor/open_search", in_event)) {
		options_page->focus_filter();
	}
}

void ProjectExportDialog::popup_export() {
	sidebar->list_platforms();
	reload_preset_list();
	if (sidebar->get_current() >= 0) {
		reload_current_preset(); // Looks again for templates installed since.
	}

	// Restore valid window bounds or pop up at default size.
	const Rect2 saved = EditorSettings::get_singleton()->get_project_metadata("dialog_bounds", "export", Rect2());
	if (saved != Rect2()) {
		popup(saved);
	} else {
		popup_centered_clamped(Size2(900, 500) * EDSCALE, 0.7);
	}
}

void ProjectExportDialog::_presets_updated() {
	// Editing nothing first makes the inspector rebuild its rows.
	options_page->clear();
	reload_current_preset();
}

void ProjectExportDialog::reload_current_preset() {
	edit_preset(sidebar->get_current());
}

void ProjectExportDialog::reload_preset_list() {
	const ExportScopedFlag filling(updating);

	Ref<EditorExportPreset> selected;
	if (sidebar->has_current()) {
		selected = get_current_preset();
	}

	int selected_index = -1;
	const int count = EditorExport::get_singleton()->get_export_preset_count();
	sidebar->clear_presets();
	for (int i = 0; i < count; i++) {
		const Ref<EditorExportPreset> preset = EditorExport::get_singleton()->get_export_preset(i);
		if (preset == selected) {
			selected_index = i;
		}
		preset->update_files();
		sidebar->append_preset(preset);
	}

	// With nothing selected before, the last one is marked. Its settings are
	// shown only when the caller reloads it.
	if (selected.is_null() && count > 0) {
		selected_index = count - 1;
		_show_no_preset();
	}

	settings_column->set_visible(selected_index != -1);
	empty_label->set_visible(selected_index == -1);

	if (selected_index != -1) {
		sidebar->select_preset(selected_index);
	}
}

void ProjectExportDialog::edit_preset(int in_index) {
	if (in_index < 0 || in_index >= sidebar->get_preset_count()) {
		_show_no_preset();
		return;
	}

	const Ref<EditorExportPreset> current = EditorExport::get_singleton()->get_export_preset(in_index);
	RETURN_IF(current.is_null());

	const ExportScopedFlag filling(updating);
	_show_preset(current, in_index);
}

void ProjectExportDialog::_show_preset(const Ref<EditorExportPreset> &in_preset, int in_index) {
	sidebar->select_preset(in_index);
	options_page->apply_filter();
	sidebar->set_preset_actions_enabled(true);
	get_ok_button()->set_disabled(false);

	header->show_preset(in_preset);
	options_page->show_preset(in_preset);
	resources_page->show_preset(in_preset);
	patching_page->show_preset(in_preset);
	_show_readiness(in_preset);
	features_page->show_preset(in_preset);
	update_export_all();
	child_controls_changed();
	_show_texture_format_problem();
	encryption_page->show_preset(in_preset);
}

void ProjectExportDialog::_show_no_preset() {
	options_page->clear();
	sidebar->deselect_all();
	sidebar->set_preset_actions_enabled(false);
	patching_page->clear_patches();
	export_error->hide();
	export_warning->hide();
	templates_row->hide();
	texture_format_error->hide();
}

static void _show_problems(Label *in_label, const String &in_problems) {
	if (in_problems.is_empty()) {
		in_label->hide();
		return;
	}
	in_label->set_text(export_preset_rules::bulleted(in_problems));
	in_label->show();
}

// The platform's complaints are errors when they stop the export and warnings
// when they don't.
void ProjectExportDialog::_show_readiness(const Ref<EditorExportPreset> &in_preset) {
	bool needs_templates = false;
	String problems;
	const bool ready = in_preset->get_platform()->can_export(in_preset, problems, needs_templates);

	_show_problems(ready ? export_warning : export_error, problems);
	(ready ? export_error : export_warning)->hide();

	if (!ready && needs_templates) {
		templates_row->show_for(in_preset);
	} else {
		templates_row->hide();
	}
#ifndef ANDROID_ENABLED
	if (ready) {
		android_row->hide();
	} else {
		android_row->show_for(in_preset);
	}
#endif
	export_button->set_disabled(!ready);
}

void ProjectExportDialog::_show_texture_format_problem() {
	const bool wants_desktop = features_page->has_feature("s3tc") || features_page->has_feature("bptc");
	const bool wants_mobile = features_page->has_feature("etc2") || features_page->has_feature("astc");

	if (wants_desktop && !ResourceImporterTextureSettings::should_import_s3tc_bptc()) {
		texture_format_error->show_for_texture_format("S3TC/BPTC", "rendering/textures/vram_compression/import_s3tc_bptc");
	} else if (wants_mobile && !ResourceImporterTextureSettings::should_import_etc2_astc()) {
		texture_format_error->show_for_texture_format("ETC2/ASTC", "rendering/textures/vram_compression/import_etc2_astc");
	} else {
		texture_format_error->hide();
	}
}

static bool _can_export_every_preset() {
	const int count = EditorExport::get_singleton()->get_export_preset_count();
	for (int i = 0; i < count; i++) {
		const Ref<EditorExportPreset> preset = EditorExport::get_singleton()->get_export_preset(i);
		bool needs_templates = false;
		String problems;
		if (preset->get_export_path().is_empty() || !preset->get_platform()->can_export(preset, problems, needs_templates)) {
			return false;
		}
	}
	return count > 0;
}

void ProjectExportDialog::update_export_all() {
	const bool all = _can_export_every_preset();
	export_all_button->set_disabled(!all);
	export_all_button->set_tooltip_text(all ? TTRC("Export the project for all the presets defined.") : TTRC("All presets must have an export path defined for Export All to work."));
}

void ProjectExportDialog::delete_current_preset() {
	const int deleted = sidebar->get_current();
	EditorExport::get_singleton()->remove_export_preset(deleted);
	// The list still has the deleted row, so its count is the one before.
	edit_preset(export_preset_rules::selection_after_delete(deleted, sidebar->get_preset_count()));
	reload_preset_list();

	if (sidebar->get_preset_count() == 0) {
		export_button->set_disabled(true);
		get_ok_button()->set_disabled(true);
	}
	// Removing a preset can be what lets the rest export.
	update_export_all();
}

void ProjectExportDialog::set_export_path(const String &in_value) {
	const Ref<EditorExportPreset> current = get_current_preset();
	RETURN_IF(current.is_null());

	current->set_export_path(in_value);
}

String ProjectExportDialog::get_export_path() {
	const Ref<EditorExportPreset> current = get_current_preset();
	RETURN_VALUE_IF(current.is_null(), String(""));

	return current->get_export_path();
}

Ref<EditorExportPreset> ProjectExportDialog::get_current_preset() const {
	return EditorExport::get_singleton()->get_export_preset(sidebar->get_current());
}

Ref<EditorExportPreset> ProjectExportDialog::find_current_preset() const {
	const int index = sidebar->get_current();
	if (index < 0 || index >= EditorExport::get_singleton()->get_export_preset_count()) {
		return Ref<EditorExportPreset>();
	}
	return EditorExport::get_singleton()->get_export_preset(index);
}

int ProjectExportDialog::get_current_index() const {
	return sidebar->get_current();
}

bool ProjectExportDialog::is_filling() const {
	return updating;
}

bool ProjectExportDialog::is_exporting() const {
	return runner->is_exporting();
}

void ProjectExportDialog::register_members() {
	ClassRegistry::bind_method("set_export_path", &ProjectExportDialog::set_export_path);
	ClassRegistry::bind_method("get_export_path", &ProjectExportDialog::get_export_path);
	ClassRegistry::bind_method("get_current_preset", &ProjectExportDialog::get_current_preset);

	ADD_PROPERTY(PropertyInfo(Variant::STRING, "export_path"), "set_export_path", "get_export_path");
}
