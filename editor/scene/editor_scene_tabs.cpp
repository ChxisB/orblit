/**************************************************************************/
/*  editor_scene_tabs.cpp                                                 */

#include "editor_scene_tabs.h"

#include "core/config/project_settings.h"
#include "core/io/resource_loader.h"
#include "core/object/callable_mp.h"
#include "core/os/os.h"
#include "editor/docks/inspector_dock.h"
#include "editor/editor_main_screen.h"
#include "editor/editor_node.h"
#include "editor/editor_string_names.h"
#include "editor/editor_undo_redo_manager.h"
#include "editor/inspector/editor_context_menu_plugin.h"
#include "editor/inspector/editor_resource_preview.h"
#include "editor/run/editor_run_bar.h"
#include "editor/run/game_view_plugin.h"
#include "editor/settings/editor_settings.h"
#include "editor/themes/editor_scale.h"
#include "scene/ui/box_container.h"
#include "scene/ui/button.h"
#include "scene/ui/menu_button.h"
#include "scene/ui/panel.h"
#include "scene/ui/panel_container.h"
#include "scene/ui/popup_menu.h"
#include "scene/ui/tab_bar.h"
#include "scene/ui/texture_rect.h"

// The scene tabs share a header card with the menus, so they stop here.
static constexpr int TABS_MAX_WIDTH = 400;

void EditorSceneTabs::_notification(int in_what) {
	switch (in_what) {
		case NOTIFICATION_THEME_CHANGED: {
			tabbar_panel->add_theme_style_override(SCENE_NAME(panel), get_theme_stylebox(CACHED_NAME("SceneTabsBackground"), EditorStringName(EditorStyles)));
			scene_tabs->add_theme_constant_override("icon_max_width", get_theme_constant(CACHED_NAME("class_icon_size"), EditorStringName(Editor)));

			scene_list->set_button_icon(get_editor_theme_icon(CACHED_NAME("GuiTabMenuHl")));
			_update_tab_titles();

			scene_tab_add->set_button_icon(get_editor_theme_icon(CACHED_NAME("Add")));
			scene_tab_add->add_theme_color_override("icon_normal_color", Color(0.6f, 0.6f, 0.6f, 0.8f));

			scene_tab_add_ph->set_custom_minimum_size(scene_tab_add->get_minimum_size());
		} break;

		case EditorSettings::NOTIFICATION_EDITOR_SETTINGS_CHANGED: {
			if (EditorSettings::get_singleton()->check_changed_settings_in_group("interface/scene_tabs")) {
				scene_tabs->set_tab_close_display_policy((TabBar::CloseButtonDisplayPolicy)GET_EDITOR_SETTING("interface/scene_tabs/display_close_button").operator int());
				scene_tabs->set_max_tab_width(int(GET_EDITOR_SETTING("interface/scene_tabs/maximum_width")) * EDSCALE);
				_scene_tabs_resized();
			}
		} break;

		case NOTIFICATION_LAYOUT_DIRECTION_CHANGED:
		case NOTIFICATION_TRANSLATION_CHANGED: {
			_update_tab_titles();
		} break;
	}
}

void EditorSceneTabs::_scene_tab_changed(int in_tab) {
	tab_preview_panel->hide();

	emit_signal("tab_changed", in_tab);
}

void EditorSceneTabs::_scene_tab_script_edited(int in_tab) {
	Ref<Script> scr = EditorNode::get_editor_data().get_scene_root_script(in_tab);
	if (scr.is_valid()) {
		InspectorDock::get_singleton()->edit_resource(scr);
	}
}

void EditorSceneTabs::_scene_tab_closed(int in_tab) {
	emit_signal("tab_closed", in_tab);
}

void EditorSceneTabs::_scene_tab_hovered(int in_tab) {
	if (!bool(GET_EDITOR_SETTING("interface/scene_tabs/show_thumbnail_on_hover"))) {
		return;
	}

	// Currently the tab previews are displayed under the running game process when embed.
	// Right now, the easiest technique to fix that is to prevent displaying the tab preview
	// when the user is in the Game View.
	if (EditorNode::get_singleton()->get_editor_main_screen()->get_current_tab_control() == GameView::get_dock() && EditorRunBar::get_singleton()->is_playing()) {
		return;
	}

	int current_tab = scene_tabs->get_current_tab();

	if (in_tab == current_tab || in_tab < 0) {
		tab_preview_panel->hide();
	} else {
		String path = EditorNode::get_editor_data().get_scene_path(in_tab);
		if (!path.is_empty()) {
			EditorResourcePreview::get_singleton()->queue_resource_preview(path, member_callable(this, &EditorSceneTabs::_tab_preview_done).bind(in_tab));
		}
	}
}

void EditorSceneTabs::_scene_tab_exit() {
	tab_preview_panel->hide();
}

void EditorSceneTabs::_scene_tab_input(const Ref<InputEvent> &in_input) {
	Ref<InputEventMouseButton> mb = in_input;

	if (mb.is_valid()) {
		int tab_idx = scene_tabs->get_tab_idx_at_point(mb->get_position());
		if (tab_idx < 0 && mb->get_button_index() == MouseButton::LEFT && mb->is_double_click()) {
			int tab_buttons = 0;
			if (scene_tabs->get_offset_buttons_visible()) {
				tab_buttons = get_theme_icon(CACHED_NAME("increment"), CACHED_NAME("TabBar"))->get_width() + get_theme_icon(CACHED_NAME("decrement"), CACHED_NAME("TabBar"))->get_width();
			}

			if ((is_layout_rtl() && mb->get_position().x > tab_buttons) || (!is_layout_rtl() && mb->get_position().x < scene_tabs->get_size().width - tab_buttons)) {
				EditorNode::get_singleton()->trigger_menu_option(EditorNode::SCENE_NEW_SCENE, true);
			}
		} else if (mb->get_button_index() == MouseButton::RIGHT && mb->is_pressed()) {
			// Context menu.
			_update_context_menu(tab_idx);

			scene_tabs_context_menu->set_position(scene_tabs->get_screen_position() + mb->get_position());
			scene_tabs_context_menu->reset_size();
			scene_tabs_context_menu->popup();
		}
	}
}

void EditorSceneTabs::unhandled_key_input(const Ref<InputEvent> &in_event) {
	if (!tab_preview_panel->is_visible()) {
		return;
	}

	Ref<InputEventKey> k = in_event;
	if (k.is_valid() && k->is_action_pressed(CACHED_NAME("ui_cancel"), false, true)) {
		tab_preview_panel->hide();
	}
}

void EditorSceneTabs::_reposition_active_tab(int in_to_index) {
	EditorNode::get_editor_data().move_edited_scene_to_index(in_to_index);
	update_scene_tabs();
}

void EditorSceneTabs::_update_context_menu(int in_index) {
#define DISABLE_LAST_OPTION_IF(m_condition) \
	if (m_condition) { \
		scene_tabs_context_menu->set_item_disabled(-1, true); \
	}

	scene_tabs_context_menu->clear();
	scene_tabs_context_menu->reset_size();

	int tab_id = in_index;
	bool no_root_node = !EditorNode::get_editor_data().get_edited_scene_root(tab_id);

	scene_tabs_context_menu->add_shortcut(ED_GET_SHORTCUT("editor/new_scene"), EditorNode::SCENE_NEW_SCENE);
	if (tab_id >= 0) {
		scene_tabs_context_menu->add_shortcut(ED_GET_SHORTCUT("editor/save_scene"), SCENE_SAVE_SCENE);
		DISABLE_LAST_OPTION_IF(no_root_node);
		scene_tabs_context_menu->add_shortcut(ED_GET_SHORTCUT("editor/save_scene_as"), SCENE_SAVE_AS_SCENE);
		DISABLE_LAST_OPTION_IF(no_root_node);
	}

	bool has_unsaved_scenes = false;
	for (int i = 0; i < EditorNode::get_editor_data().get_edited_scene_count(); i++) {
		if (EditorNode::get_singleton()->is_scene_unsaved(i)) {
			has_unsaved_scenes = true;
			break;
		}
	}
	scene_tabs_context_menu->add_shortcut(ED_GET_SHORTCUT("editor/save_all_scenes"), EditorNode::SCENE_SAVE_ALL_SCENES);
	DISABLE_LAST_OPTION_IF(!has_unsaved_scenes);

	if (tab_id >= 0) {
		const String scene_path = EditorNode::get_editor_data().get_scene_path(tab_id);
		const String main_scene_path = GET_PROJECT_SETTING("application/run/main_scene");

		scene_tabs_context_menu->add_separator();
		scene_tabs_context_menu->add_item(TTR("Show in FileSystem"), SCENE_SHOW_IN_FILESYSTEM);
		DISABLE_LAST_OPTION_IF(!ResourceLoader::exists(scene_path));
		scene_tabs_context_menu->add_item(TTR("Play This Scene"), SCENE_RUN);
		DISABLE_LAST_OPTION_IF(no_root_node);
		scene_tabs_context_menu->add_item(TTR("Set as Main Scene"), SCENE_SET_AS_MAIN_SCENE);
		DISABLE_LAST_OPTION_IF(no_root_node || (!main_scene_path.is_empty() && ResourceUID::ensure_path(main_scene_path) == scene_path));

		scene_tabs_context_menu->add_separator();
		scene_tabs_context_menu->add_shortcut(ED_GET_SHORTCUT("editor/close_scene"), SCENE_CLOSE);
		scene_tabs_context_menu->set_item_text(-1, TTR("Close Tab"));
		scene_tabs_context_menu->add_shortcut(ED_GET_SHORTCUT("editor/reopen_closed_scene"), EditorNode::SCENE_OPEN_PREV);
		scene_tabs_context_menu->set_item_text(-1, TTR("Undo Close Tab"));
		DISABLE_LAST_OPTION_IF(!EditorNode::get_singleton()->has_previous_closed_scenes());
		scene_tabs_context_menu->add_item(TTR("Close Other Tabs"), SCENE_CLOSE_OTHERS);
		DISABLE_LAST_OPTION_IF(EditorNode::get_editor_data().get_edited_scene_count() <= 1);
		scene_tabs_context_menu->add_item(TTR("Close Tabs to the Right"), SCENE_CLOSE_RIGHT);
		DISABLE_LAST_OPTION_IF(EditorNode::get_editor_data().get_edited_scene_count() == tab_id + 1);
		scene_tabs_context_menu->add_shortcut(ED_GET_SHORTCUT("editor/close_all_scenes"), EditorNode::SCENE_CLOSE_ALL);
		scene_tabs_context_menu->set_item_text(-1, TTRC("Close All Tabs"));
	} else {
		scene_tabs_context_menu->add_separator();
		scene_tabs_context_menu->add_shortcut(ED_GET_SHORTCUT("editor/reopen_closed_scene"), EditorNode::SCENE_OPEN_PREV);
		scene_tabs_context_menu->set_item_text(-1, TTRC("Undo Close Tab"));
		DISABLE_LAST_OPTION_IF(!EditorNode::get_singleton()->has_previous_closed_scenes());
		scene_tabs_context_menu->add_shortcut(ED_GET_SHORTCUT("editor/close_all_scenes"), EditorNode::SCENE_CLOSE_ALL);
		scene_tabs_context_menu->set_item_text(-1, TTRC("Close All Tabs"));
	}
#undef DISABLE_LAST_OPTION_IF

	if (EditorContextMenuPluginManager::get_singleton()->has_plugins_for_slot(EditorContextMenuPlugin::CONTEXT_SLOT_SCENE_TABS)) {
		EditorContextMenuPluginManager::get_singleton()->add_options_from_plugins(scene_tabs_context_menu, EditorContextMenuPlugin::CONTEXT_SLOT_SCENE_TABS, _get_context_data(tab_id));
	}

	last_hovered_tab = tab_id;
}

int EditorSceneTabs::get_option_tab() const {
	return last_hovered_tab >= 0 ? last_hovered_tab : scene_tabs->get_current_tab();
}

void EditorSceneTabs::_custom_menu_option(int in_option) {
	if (in_option >= EditorContextMenuPlugin::BASE_ID) {
		EditorContextMenuPluginManager::get_singleton()->activate_custom_option(EditorContextMenuPlugin::CONTEXT_SLOT_SCENE_TABS, in_option);
	}
}

void EditorSceneTabs::_update_scene_list() {
	PopupMenu *popup = scene_list->get_popup();
	popup->clear();

	for (int i = 0; i < scene_tabs->get_tab_count(); i++) {
		popup->add_item(scene_tabs->get_tab_title(i), i);
		popup->set_item_icon(i, scene_tabs->get_tab_icon(i));
	}
}

void EditorSceneTabs::update_scene_tabs() {
	static bool menu_initialized = false;
	tab_preview_panel->hide();

	if (menu_initialized && scene_tabs->get_tab_count() == EditorNode::get_editor_data().get_edited_scene_count()) {
		_update_tab_titles();
		return;
	}
	menu_initialized = true;

	if (NativeMenu::get_singleton()->has_feature(NativeMenu::FEATURE_GLOBAL_MENU)) {
		RID dock_rid = NativeMenu::get_singleton()->get_system_menu(NativeMenu::DOCK_MENU_ID);
		NativeMenu::get_singleton()->clear(dock_rid);
	}

	scene_tabs->set_block_signals(true);
	scene_tabs->set_tab_count(EditorNode::get_editor_data().get_edited_scene_count());
	scene_tabs->set_block_signals(false);

	if (NativeMenu::get_singleton()->has_feature(NativeMenu::FEATURE_GLOBAL_MENU)) {
		RID dock_rid = NativeMenu::get_singleton()->get_system_menu(NativeMenu::DOCK_MENU_ID);
		for (int i = 0; i < EditorNode::get_editor_data().get_edited_scene_count(); i++) {
			int global_menu_index = NativeMenu::get_singleton()->add_item(dock_rid, EditorNode::get_editor_data().get_scene_title(i), member_callable(this, &EditorSceneTabs::_global_menu_scene), Callable(), i);
			scene_tabs->set_tab_metadata(i, global_menu_index);
		}
		NativeMenu::get_singleton()->add_separator(dock_rid);
		NativeMenu::get_singleton()->add_item(dock_rid, TTR("New Window"), member_callable(this, &EditorSceneTabs::_global_menu_new_window));
	}

	_update_tab_titles();
}

void EditorSceneTabs::_update_tab_titles() {
	bool show_rb = GET_EDITOR_SETTING("interface/scene_tabs/show_script_button");
	const String main_scene_path = ResourceUID::ensure_path(GET_PROJECT_SETTING("application/run/main_scene"));

	// Get all scene names, which may be ambiguous.
	Vector<String> disambiguated_scene_names;
	Vector<String> full_path_names;
	for (int i = 0; i < EditorNode::get_editor_data().get_edited_scene_count(); i++) {
		disambiguated_scene_names.append(EditorNode::get_editor_data().get_scene_title(i));
		full_path_names.append(EditorNode::get_editor_data().get_scene_path(i));
	}
	EditorNode::disambiguate_filenames(full_path_names, disambiguated_scene_names);

	Ref<Texture2D> script_icon = get_editor_theme_icon(CACHED_NAME("Script"));
	for (int i = 0; i < EditorNode::get_editor_data().get_edited_scene_count(); i++) {
		Entity *type_node = EditorNode::get_editor_data().get_edited_scene_root(i);
		Ref<Texture2D> icon;
		if (type_node) {
			icon = EditorNode::get_singleton()->get_object_icon(type_node);
		}
		scene_tabs->set_tab_icon(i, icon);

		bool unsaved = EditorUndoRedoManager::get_singleton()->is_history_unsaved(EditorNode::get_editor_data().get_scene_history_id(i));
		scene_tabs->set_tab_title(i, disambiguated_scene_names[i] + (unsaved ? "(*)" : ""));

		if (!main_scene_path.is_empty() && main_scene_path == EditorNode::get_editor_data().get_scene_path(i)) {
			scene_tabs->set_font_color_override(i, TabBar::DRAW_DISABLED, get_theme_color(CACHED_NAME("accent_color"), EditorStringName(Editor)) * Color(1, 1, 1, 0.7));
			scene_tabs->set_font_color_override(i, TabBar::DRAW_NORMAL, get_theme_color(CACHED_NAME("accent_color"), EditorStringName(Editor)) * Color(1, 1, 1, 0.7));
			scene_tabs->set_font_color_override(i, TabBar::DRAW_HOVER, get_theme_color(CACHED_NAME("accent_color"), EditorStringName(Editor)));
			scene_tabs->set_font_color_override(i, TabBar::DRAW_PRESSED, get_theme_color(CACHED_NAME("accent_color"), EditorStringName(Editor)));
		} else {
			scene_tabs->set_font_color_override(i, TabBar::DRAW_DISABLED, get_theme_color(CACHED_NAME("font_disabled_color"), CACHED_NAME("TabBar")));
			scene_tabs->set_font_color_override(i, TabBar::DRAW_NORMAL, get_theme_color(CACHED_NAME("font_unselected_color"), CACHED_NAME("TabBar")));
			scene_tabs->set_font_color_override(i, TabBar::DRAW_HOVER, get_theme_color(CACHED_NAME("font_hovered_color"), CACHED_NAME("TabBar")));
			scene_tabs->set_font_color_override(i, TabBar::DRAW_PRESSED, get_theme_color(CACHED_NAME("font_selected_color"), CACHED_NAME("TabBar")));
		}

		if (NativeMenu::get_singleton()->has_feature(NativeMenu::FEATURE_GLOBAL_MENU)) {
			RID dock_rid = NativeMenu::get_singleton()->get_system_menu(NativeMenu::DOCK_MENU_ID);
			int global_menu_index = scene_tabs->get_tab_metadata(i);
			NativeMenu::get_singleton()->set_item_text(dock_rid, global_menu_index, EditorNode::get_editor_data().get_scene_title(i) + (unsaved ? "(*)" : ""));
			NativeMenu::get_singleton()->set_item_tag(dock_rid, global_menu_index, i);
		}

		if (show_rb && EditorNode::get_editor_data().get_scene_root_script(i).is_valid()) {
			scene_tabs->set_tab_button_icon(i, script_icon);
		} else {
			scene_tabs->set_tab_button_icon(i, nullptr);
		}
	}

	int current_tab = EditorNode::get_editor_data().get_edited_scene();
	if (scene_tabs->get_tab_count() > 0 && scene_tabs->get_current_tab() != current_tab) {
		scene_tabs->set_block_signals(true);
		scene_tabs->set_current_tab(current_tab);
		scene_tabs->set_block_signals(false);
	}

	_scene_tabs_resized();
}

void EditorSceneTabs::_scene_tabs_resized() {
	const Size2 add_button_size = Size2(scene_tab_add->get_size().x, scene_tabs->get_size().y);
	if (scene_tabs->get_offset_buttons_visible()) {
		// Move the add button to a fixed position.
		if (scene_tab_add->get_parent() == scene_tabs) {
			scene_tabs->remove_child(scene_tab_add);
			scene_tab_add_ph->add_child(scene_tab_add);
			scene_tab_add->set_rect(Rect2(Point2(), add_button_size));
		}
	} else {
		// Move the add button to be after the last tab.
		if (scene_tab_add->get_parent() == scene_tab_add_ph) {
			scene_tab_add_ph->remove_child(scene_tab_add);
			scene_tabs->add_child(scene_tab_add);
		}

		if (scene_tabs->get_tab_count() == 0) {
			scene_tab_add->set_rect(Rect2(Point2(), add_button_size));
			return;
		}

		Rect2 last_tab = scene_tabs->get_tab_rect(scene_tabs->get_tab_count() - 1);
		int hsep = scene_tabs->get_theme_constant(CACHED_NAME("h_separation"));
		if (scene_tabs->is_layout_rtl()) {
			scene_tab_add->set_rect(Rect2(Point2(last_tab.position.x - add_button_size.x - hsep, last_tab.position.y), add_button_size));
		} else {
			scene_tab_add->set_rect(Rect2(Point2(last_tab.position.x + last_tab.size.width + hsep, last_tab.position.y), add_button_size));
		}
	}
}

void EditorSceneTabs::_tab_preview_done(const String &in_path, const Ref<Texture2D> &in_preview, const Ref<Texture2D> &in_small_preview, int in_tab) {
	if (in_preview.is_valid()) {
		tab_preview->set_texture(in_preview);

		Rect2 rect = scene_tabs->get_tab_rect(in_tab);
		rect.position += scene_tabs->get_global_position();
		tab_preview_panel->set_global_position(rect.position + Vector2(0, rect.size.height));
		tab_preview_panel->show();
	}
}

Dictionary EditorSceneTabs::_get_context_data(int in_current_tab) {
	EditorContextMenuPlugin::OptionsData context_data;
	context_data["selected_scene"] = (in_current_tab >= 0 ? EditorNode::get_editor_data().get_scene_path(in_current_tab) : String());
	return context_data;
}

void EditorSceneTabs::_global_menu_scene(const Variant &in_tag) {
	int idx = (int)in_tag;
	scene_tabs->set_current_tab(idx);
}

void EditorSceneTabs::_global_menu_new_window(const Variant &in_tag) {
	if (OS::get_singleton()->get_main_loop()) {
		List<String> args;
		args.push_back("-p");
		OS::get_singleton()->create_instance(args);
	}
}

void EditorSceneTabs::shortcut_input(const Ref<InputEvent> &in_event) {
	RETURN_IF(in_event.is_null());
	if (!in_event->is_pressed() || in_event->is_echo()) {
		return;
	}

	if (ED_IS_SHORTCUT("editor/next_tab", in_event)) {
		int next_tab = EditorNode::get_editor_data().get_edited_scene() + 1;
		next_tab %= EditorNode::get_editor_data().get_edited_scene_count();
		set_current_tab(next_tab);
		accept_event();
	} else if (ED_IS_SHORTCUT("editor/prev_tab", in_event)) {
		int next_tab = EditorNode::get_editor_data().get_edited_scene() - 1;
		next_tab = next_tab >= 0 ? next_tab : EditorNode::get_editor_data().get_edited_scene_count() - 1;
		set_current_tab(next_tab);
		accept_event();
	} else {
		const Callable custom_callback = EditorContextMenuPluginManager::get_singleton()->match_custom_shortcut(EditorContextMenuPlugin::CONTEXT_SLOT_SCENE_TABS, in_event);
		if (custom_callback.is_valid()) {
			EditorContextMenuPluginManager::get_singleton()->invoke_callback(custom_callback, EditorSceneTabs::_get_context_data(get_current_tab()));
			accept_event();
		}
	}
}

void EditorSceneTabs::add_extra_button(Button *in_button) {
	tabbar_container->add_child(in_button);
}

void EditorSceneTabs::set_current_tab(int in_tab) {
	scene_tabs->set_current_tab(in_tab);
}

int EditorSceneTabs::get_current_tab() const {
	return scene_tabs->get_current_tab();
}

void EditorSceneTabs::_project_settings_changed() {
	if (ProjectSettings::get_singleton()->check_changed_settings_in_group("application/run/main_scene")) {
		update_scene_tabs();
	}
}

void EditorSceneTabs::register_members() {
	ADD_SIGNAL(MethodInfo("tab_changed", PropertyInfo(Variant::INT, "tab_index")));
	ADD_SIGNAL(MethodInfo("tab_closed", PropertyInfo(Variant::INT, "tab_index")));
}

EditorSceneTabs::EditorSceneTabs() {
	singleton = this;

	set_shortcut_input_enabled(true);
	set_unhandled_key_input_enabled(true);

	tabbar_panel = heap_new(PanelContainer);
	add_child(tabbar_panel);
	tabbar_container = heap_new(HBoxContainer);
	tabbar_panel->add_child(tabbar_container);

	scene_tabs = heap_new(TabBar);
	scene_tabs->add_tab("unsaved");
	scene_tabs->set_tab_close_display_policy((TabBar::CloseButtonDisplayPolicy)GET_EDITOR_SETTING("interface/scene_tabs/display_close_button").operator int());
	scene_tabs->set_max_tab_width(int(GET_EDITOR_SETTING("interface/scene_tabs/maximum_width")) * EDSCALE);
	scene_tabs->set_drag_to_rearrange_enabled(true);
	scene_tabs->set_auto_translate_mode(AUTO_TRANSLATE_MODE_DISABLED);
	scene_tabs->set_h_size_flags(Control::SIZE_EXPAND_FILL);
	// The bar asks for the width of its tabs up to this, then scrolls.
	scene_tabs->set_custom_maximum_size(Size2(TABS_MAX_WIDTH * EDSCALE, -1));
	tabbar_container->add_child(scene_tabs);

	scene_tabs->connect("tab_changed", member_callable(this, &EditorSceneTabs::_scene_tab_changed));
	scene_tabs->connect("tab_button_pressed", member_callable(this, &EditorSceneTabs::_scene_tab_script_edited));
	scene_tabs->connect("tab_close_pressed", member_callable(this, &EditorSceneTabs::_scene_tab_closed));
	scene_tabs->connect("tab_hovered", member_callable(this, &EditorSceneTabs::_scene_tab_hovered));
	scene_tabs->connect(SCENE_NAME(mouse_exited), member_callable(this, &EditorSceneTabs::_scene_tab_exit));
	scene_tabs->connect(SCENE_NAME(gui_input), member_callable(this, &EditorSceneTabs::_scene_tab_input));
	scene_tabs->connect("active_tab_rearranged", member_callable(this, &EditorSceneTabs::_reposition_active_tab));
	scene_tabs->connect(SCENE_NAME(resized), member_callable(this, &EditorSceneTabs::_scene_tabs_resized), CONNECT_DEFERRED);

	scene_tabs_context_menu = heap_new(PopupMenu);
	tabbar_container->add_child(scene_tabs_context_menu);
	scene_tabs_context_menu->connect(SCENE_NAME(id_pressed), member_callable(EditorNode::get_singleton(), &EditorNode::trigger_menu_option).bind(false));
	scene_tabs_context_menu->connect(SCENE_NAME(id_pressed), member_callable(this, &EditorSceneTabs::_custom_menu_option));

	scene_tab_add = heap_new(Button);
	scene_tab_add->set_flat(true);
	scene_tab_add->set_tooltip_text(TTR("Add a new scene."));
	scene_tabs->add_child(scene_tab_add);
	scene_tab_add->connect(SCENE_NAME(pressed), member_callable(EditorNode::get_singleton(), &EditorNode::trigger_menu_option).bind(EditorNode::SCENE_NEW_SCENE, false));

	scene_tab_add_ph = heap_new(Control);
	scene_tab_add_ph->set_mouse_filter(Control::MOUSE_FILTER_IGNORE);
	scene_tab_add_ph->set_custom_minimum_size(scene_tab_add->get_minimum_size());
	tabbar_container->add_child(scene_tab_add_ph);

	scene_list = heap_new(MenuButton);
	scene_list->set_flat(false);
	scene_list->set_theme_type_variation("FlatMenuButton");
	scene_list->set_accessibility_name(TTRC("Show Opened Scenes List"));
	scene_list->set_shortcut(ED_SHORTCUT("editor/show_opened_scenes_list", TTRC("Show Opened Scenes List"), KeyModifierMask::ALT | Key::T));
	scene_list->get_popup()->set_auto_translate_mode(AUTO_TRANSLATE_MODE_DISABLED);
	scene_list->get_popup()->set_search_bar_enabled(true);
	scene_list->get_popup()->set_search_bar_min_item_count(10);
	scene_list->get_popup()->connect("about_to_popup", member_callable(this, &EditorSceneTabs::_update_scene_list));
	scene_list->get_popup()->connect(SCENE_NAME(id_pressed), member_callable(this, &EditorSceneTabs::set_current_tab));
	tabbar_container->add_child(scene_list);

	// On-hover tab preview.

	Control *tab_preview_anchor = heap_new(Control);
	tab_preview_anchor->set_mouse_filter(Control::MOUSE_FILTER_IGNORE);
	add_child(tab_preview_anchor);

	tab_preview_panel = heap_new(Panel);
	tab_preview_panel->set_size(Size2(100, 100) * EDSCALE);
	tab_preview_panel->hide();
	tab_preview_panel->set_self_modulate(Color(1, 1, 1, 0.7));
	tab_preview_anchor->add_child(tab_preview_panel);

	tab_preview = heap_new(TextureRect);
	tab_preview->set_stretch_mode(TextureRect::STRETCH_KEEP_ASPECT_CENTERED);
	tab_preview->set_size(Size2(96, 96) * EDSCALE);
	tab_preview->set_position(Point2(2, 2) * EDSCALE);
	tab_preview_panel->add_child(tab_preview);

	ProjectSettings::get_singleton()->connect("settings_changed", member_callable(this, &EditorSceneTabs::_project_settings_changed));
}
