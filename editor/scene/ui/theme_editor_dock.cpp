/**************************************************************************/
/*  theme_editor_dock.cpp                                                 */

#include "core/io/resource_loader.h"
#include "core/object/callable_mp.h"
#include "editor/docks/filesystem_dock.h"
#include "editor/docks/inspector_dock.h"
#include "editor/editor_node.h"
#include "editor/editor_string_names.h"
#include "editor/scene/ui/theme_editor_plugin.h"
#include "editor/settings/editor_command_palette.h"
#include "editor/settings/editor_settings.h"
#include "editor/themes/editor_scale.h"
#include "editor/widgets/editor_file_dialog.h"
#include "scene/ui/label.h"
#include "scene/ui/panel_container.h"
#include "scene/ui/separator.h"
#include "scene/ui/split_container.h"
#include "scene/ui/tab_bar.h"

void ThemeEditor::edit(const Ref<Theme> &in_theme) {
	if (theme == in_theme) {
		return;
	}

	theme = in_theme;
	theme_type_editor->set_edited_theme(in_theme);
	theme_edit_dialog->set_edited_theme(in_theme);

	for (int child = 0; child < preview_tabs_content->get_child_count(); child++) {
		ThemeEditorPreview *preview = Object::cast_to<ThemeEditorPreview>(preview_tabs_content->get_child(child));
		if (preview) {
			preview->set_preview_theme(in_theme);
		}
	}

	// A theme that was never saved has an empty path, so the name stays blank.
	if (theme.is_valid()) {
		_update_theme_name(theme->get_path().get_file());
	}
}

void ThemeEditor::_theme_save_button_cbk(bool in_save_as) {
	RETURN_IF_MSG(theme.is_null(), "Invalid state of the Theme Editor; the Theme resource is missing.");

	if (!in_save_as) {
		EditorNode::get_singleton()->save_resource(theme);
		return;
	}
	EditorNode::get_singleton()->save_resource_as(theme);
}

void ThemeEditor::_theme_edit_button_cbk() {
	// The window is large, but it must stay inside the editor window.
	theme_edit_dialog->popup_centered_clamped(Size2(850, 700) * EDSCALE, 0.8);
}

void ThemeEditor::_dock_closed_cbk() {
	const bool inspector_shows_theme = theme.is_valid() && InspectorDock::get_inspector_singleton()->get_edited_object() == theme.ptr();
	if (inspector_shows_theme) {
		EditorNode::get_singleton()->push_item(nullptr);
	}
	theme = Ref<Theme>();
}

void ThemeEditor::_theme_close_button_cbk() {
	close();
	_dock_closed_cbk();
}

Ref<Theme> ThemeEditor::get_edited_theme() {
	return theme;
}

void ThemeEditor::_scene_closed(const String &in_path) {
	if (theme.is_null() || !theme->is_built_in()) {
		return;
	}

	// A built-in theme lives in the scene file, so it goes away with the scene.
	if (theme->get_path().get_slice("::", 0) == in_path) {
		theme = Ref<Theme>();
		EditorNode::get_singleton()->hide_unused_editors(plugin);
	}
}

void ThemeEditor::_resource_saved(const Ref<Resource> &in_resource) {
	if (theme.is_valid() && theme == in_resource) {
		_update_theme_name(theme->get_path().get_file());
	}
}

void ThemeEditor::_files_moved(const String &in_old_path, const String &in_new_path) {
	if (theme.is_null()) {
		return;
	}

	// The path of the theme may not carry the new path yet, so both are valid.
	const String current_path = theme->get_path();
	if (current_path == in_old_path || current_path == in_new_path) {
		_update_theme_name(in_new_path.get_file());
	}
}

void ThemeEditor::_fit_theme_name_width() {
	const int name_width = theme_name->get_minimum_size().x + theme_name->get_character_bounds(0).size.x;
	theme_name->set_custom_minimum_size(Size2(name_width, 0));
}

void ThemeEditor::_update_theme_name(const String &in_name_arg) {
	theme_name->set_text(in_name_arg);
	theme_name->set_tooltip_text(in_name_arg);
	_fit_theme_name_width();
}

void ThemeEditor::_notification(int in_what) {
	if (in_what == NOTIFICATION_START) {
		connect("closed", member_callable(this, &ThemeEditor::_dock_closed_cbk));
		EditorNode::get_singleton()->connect("scene_closed", member_callable(this, &ThemeEditor::_scene_closed));
		EditorNode::get_singleton()->connect("resource_saved", member_callable(this, &ThemeEditor::_resource_saved));
		FileSystemDock::get_singleton()->connect("files_moved", member_callable(this, &ThemeEditor::_files_moved));
	} else if (in_what == NOTIFICATION_THEME_CHANGED) {
		theme_edit_button->set_button_icon(get_editor_theme_icon(CACHED_NAME("Tools")));
		theme_close_button->set_button_icon(get_editor_theme_icon(CACHED_NAME("Close")));
		add_preview_button->set_button_icon(get_editor_theme_icon(CACHED_NAME("Add")));
		add_preview_button_ph->set_custom_minimum_size(add_preview_button->get_minimum_size());

		if (GET_EDITOR_SETTING("interface/theme/style") == "Classic") {
			preview_tabs->add_theme_style_override("tab_selected", get_theme_stylebox(CACHED_NAME("ThemeEditorPreviewFG"), EditorStringName(EditorStyles)));
			preview_tabs->add_theme_style_override("tab_unselected", get_theme_stylebox(CACHED_NAME("ThemeEditorPreviewBG"), EditorStringName(EditorStyles)));
			preview_tabs_content->add_theme_style_override(SCENE_NAME(panel), get_theme_stylebox(SCENE_NAME(panel), CACHED_NAME("TabContainerOdd")));
		}

		_fit_theme_name_width();
	} else if (in_what == NOTIFICATION_LAYOUT_DIRECTION_CHANGED || in_what == NOTIFICATION_TRANSLATION_CHANGED) {
		_preview_tabs_resized();
	}
}

void ThemeEditor::save_layout_to_config(Ref<ConfigFile> &in_layout, const String &in_section) const {
	in_layout->set_value(in_section, "split_offset", (int)Math::round(main_hs->get_split_offset() / EDSCALE));
}

void ThemeEditor::load_layout_from_config(const Ref<ConfigFile> &in_layout, const String &in_section) {
	if (!in_layout->has_section_key(in_section, "split_offset")) {
		return;
	}

	const int saved_offset = in_layout->get_value(in_section, "split_offset");
	main_hs->set_split_offset(saved_offset * EDSCALE);
}

HBoxContainer *ThemeEditor::_build_top_menu() {
	HBoxContainer *top_menu = heap_new(HBoxContainer);

	Label *theme_caption = heap_new(Label);
	theme_caption->set_text(TTRC("Theme:"));
	top_menu->add_child(theme_caption);

	// File names are not translated, and a long one is trimmed at the end.
	theme_name = heap_new(Label);
	theme_name->set_auto_translate_mode(AUTO_TRANSLATE_MODE_DISABLED);
	theme_name->set_text_overrun_behavior(TextSystem::OVERRUN_TRIM_ELLIPSIS);
	theme_name->set_h_size_flags(Control::SIZE_EXPAND_FILL);
	theme_name->set_theme_type_variation("HeaderSmall");
	theme_name->set_mouse_filter(Control::MOUSE_FILTER_PASS);
	top_menu->add_child(theme_name);

	theme_edit_button = heap_new(Button);
	theme_edit_button->set_flat(true);
	theme_edit_button->set_text(TTRC("Manage Items..."));
	theme_edit_button->set_tooltip_text(TTRC("Add, remove, organize, and import Theme items."));
	theme_edit_button->connect(SCENE_NAME(pressed), member_callable(this, &ThemeEditor::_theme_edit_button_cbk));
	top_menu->add_child(theme_edit_button);

	top_menu->add_child(heap_new(VSeparator));

	Button *save_button = heap_new(Button);
	save_button->set_text(TTRC("Save"));
	save_button->set_flat(true);
	save_button->connect(SCENE_NAME(pressed), member_callable(this, &ThemeEditor::_theme_save_button_cbk).bind(false));
	top_menu->add_child(save_button);

	Button *save_as_button = heap_new(Button);
	save_as_button->set_text(TTRC("Save As..."));
	save_as_button->set_flat(true);
	save_as_button->connect(SCENE_NAME(pressed), member_callable(this, &ThemeEditor::_theme_save_button_cbk).bind(true));
	top_menu->add_child(save_as_button);

	top_menu->add_child(heap_new(VSeparator));

	theme_close_button = heap_new(Button);
	theme_close_button->set_tooltip_text(TTRC("Close"));
	theme_close_button->set_flat(true);
	theme_close_button->connect(SCENE_NAME(pressed), member_callable(this, &ThemeEditor::_theme_close_button_cbk));
	top_menu->add_child(theme_close_button);

	theme_edit_dialog = heap_new(ThemeItemEditorDialog(theme_type_editor));
	theme_edit_dialog->hide();
	top_menu->add_child(theme_edit_dialog);

	return top_menu;
}

void ThemeEditor::_build_preview_area(HSplitContainer *in_split) {
	VBoxContainer *preview_column = heap_new(VBoxContainer);
	preview_column->set_h_size_flags(SIZE_EXPAND_FILL);
	preview_column->add_theme_constant_override("separation", 2 * EDSCALE);
	in_split->add_child(preview_column);

	PanelContainer *tab_strip_panel = heap_new(PanelContainer);
	tab_strip_panel->set_h_size_flags(SIZE_EXPAND_FILL);
	tab_strip_panel->set_theme_type_variation("PanelContainerTabbarInner");
	preview_column->add_child(tab_strip_panel);

	HBoxContainer *tab_strip = heap_new(HBoxContainer);
	tab_strip_panel->add_child(tab_strip);

	preview_tabs_content = heap_new(PanelContainer);
	preview_tabs_content->set_v_size_flags(SIZE_EXPAND_FILL);
	preview_tabs_content->set_draw_behind_parent(true);
	preview_column->add_child(preview_tabs_content);

	preview_tabs = heap_new(TabBar);
	preview_tabs->set_h_size_flags(SIZE_EXPAND_FILL);
	preview_tabs->set_theme_type_variation("TabContainerInner");
	tab_strip->add_child(preview_tabs);
	preview_tabs->connect("tab_changed", member_callable(this, &ThemeEditor::_change_preview_tab));
	preview_tabs->connect("tab_button_pressed", member_callable(this, &ThemeEditor::_remove_preview_tab));
	preview_tabs->connect(SCENE_NAME(resized), member_callable(this, &ThemeEditor::_preview_tabs_resized), CONNECT_DEFERRED);

	// The button sits inside the tab bar, so clicks must still reach the tabs below it.
	add_preview_button = heap_new(Button);
	add_preview_button->set_flat(true);
	add_preview_button->set_tooltip_text(TTRC("Add Preview"));
	add_preview_button->set_mouse_filter(Control::MOUSE_FILTER_PASS);
	preview_tabs->add_child(add_preview_button);
	add_preview_button->connect(SCENE_NAME(pressed), member_callable(this, &ThemeEditor::_add_preview_button_cbk));

	// The add button parks here when the tab bar scrolls, so it stays reachable.
	add_preview_button_ph = heap_new(Control);
	add_preview_button_ph->set_mouse_filter(Control::MOUSE_FILTER_IGNORE);
	add_preview_button_ph->set_custom_minimum_size(add_preview_button->get_minimum_size());
	tab_strip->add_child(add_preview_button_ph);

	DefaultThemeEditorPreview *default_preview = heap_new(DefaultThemeEditorPreview);
	preview_tabs_content->add_child(default_preview);
	default_preview->connect("control_picked", member_callable(this, &ThemeEditor::_preview_control_picked));
	preview_tabs->add_tab(TTRC("Default Preview"));
}

void ThemeEditor::_build_scene_dialog(HSplitContainer *in_split) {
	preview_scene_dialog = heap_new(EditorFileDialog);
	preview_scene_dialog->set_file_mode(EditorFileDialog::FILE_MODE_OPEN_FILE);
	preview_scene_dialog->set_title(TTRC("Select UI Scene:"));

	List<String> scene_extensions;
	ResourceLoader::get_recognized_extensions_for_type("Prefab", &scene_extensions);
	for (const String &extension : scene_extensions) {
		preview_scene_dialog->add_filter("*." + extension, TTRC("Scene"));
	}

	in_split->add_child(preview_scene_dialog);
	preview_scene_dialog->connect("file_selected", member_callable(this, &ThemeEditor::_preview_scene_dialog_cbk));
}

ThemeEditor::ThemeEditor() {
	// The dock lives in the bottom panel and goes away when its theme closes.
	set_closable(true);
	set_transient(true);
	set_global(false);
	set_custom_minimum_size(Size2(0, 200 * EDSCALE));

	set_icon_name("ThemeDock");
	set_name(TTRC("Theme"));
	// The shortcut also appears in the command palette.
	set_dock_shortcut(ED_SHORTCUT_AND_COMMAND("bottom_panels/toggle_theme_bottom_panel", TTRC("Toggle Theme Dock")));
	set_available_layouts(EditorDock::DOCK_LAYOUT_HORIZONTAL | EditorDock::DOCK_LAYOUT_FLOATING);
	set_default_slot(EditorDock::DOCK_SLOT_BOTTOM);

	VBoxContainer *content_column = heap_new(VBoxContainer);
	add_child(content_column);

	theme_type_editor = heap_new(ThemeTypeEditor);
	HBoxContainer *top_menu = _build_top_menu();
	content_column->add_child(top_menu);

	main_hs = heap_new(HSplitContainer);
	main_hs->set_v_size_flags(SIZE_EXPAND_FILL);
	content_column->add_child(main_hs);
	main_hs->set_split_offset(520 * EDSCALE);

	_build_preview_area(main_hs);
	_build_scene_dialog(main_hs);

	// Dropping a scene file on the menu or the tabs adds a preview of it.
	SET_DRAG_FORWARDING_CD(preview_tabs, ThemeEditor);
	SET_DRAG_FORWARDING_CD(top_menu, ThemeEditor);

	theme_type_editor->set_custom_minimum_size(Size2(280, 0) * EDSCALE);
	main_hs->add_child(theme_type_editor);
}
