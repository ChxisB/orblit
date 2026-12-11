/**************************************************************************/
/*  find_in_files.cpp                                                     */

#include "find_in_files.h"

#include "core/io/resource_loader.h"
#include "core/object/callable_mp.h"
#include "editor/docks/editor_dock_manager.h"
#include "editor/editor_node.h"
#include "editor/editor_string_names.h"
#include "editor/settings/editor_command_palette.h"
#include "editor/themes/editor_scale.h"
#include "scene/ui/button.h"
#include "scene/ui/line_edit.h"
#include "scene/ui/popup_menu.h"
#include "scene/ui/split_container.h"
#include "scene/ui/tab_container.h"

FindInFilesContainer::FindInFilesContainer() {
	_set_up_dock();

	hsplit = heap_new(HSplitContainer);
	add_child(hsplit);
	_build_search_panel();
	_build_tabs();
	_build_tab_menu();

	EditorNode::get_singleton()->get_gui_base()->connect(SCENE_NAME(theme_changed), member_callable(this, &FindInFilesContainer::_on_theme_changed));
}

void FindInFilesContainer::_set_up_dock() {
	set_name(TTRC("Find in Files"));
	set_icon_name("Search");
	set_dock_shortcut(ED_SHORTCUT_AND_COMMAND("bottom_panels/toggle_search_results_bottom_panel", TTRC("Toggle Find in Files Bottom Panel")));
	// The dock comes and goes with searches, so it is not one to manage or save.
	set_global(false);
	set_transient(true);
	set_closable(true);
	// Results are wide lines of code, which rules out the side slots.
	set_default_slot(EditorDock::DOCK_SLOT_BOTTOM);
	set_available_layouts(DOCK_LAYOUT_HORIZONTAL | DOCK_LAYOUT_FLOATING);
	set_custom_minimum_size(Size2(0, 200 * EDSCALE));
}

void FindInFilesContainer::_build_search_panel() {
	search_control = heap_new(FindInFilesSearchPanel);
	search_control->set_scroll_hint_mode(ScrollContainer::SCROLL_HINT_MODE_BOTTOM_AND_RIGHT);
	search_control->connect("find_requested", member_callable(this, &FindInFilesContainer::_start_find_in_files));
	search_control->connect("replace_all_requested", member_callable(this, &FindInFilesContainer::_replace_all));
	search_control->connect("close_tab_requested", member_callable(this, &FindInFilesContainer::_close_current_tab));
	const Callable preview = member_callable(this, &FindInFilesContainer::_set_replace_text);
	search_control->get_replace_line_edit()->connect(SCENE_NAME(text_changed), preview);
	search_control->get_rename_line_edit()->connect(SCENE_NAME(text_changed), preview);
	hsplit->add_child(search_control);
}

void FindInFilesContainer::_build_tabs() {
	tabs = heap_new(TabContainer);
	hsplit->add_child(tabs);
	tabs->set_tabs_visible(false);
	tabs->connect("tab_changed", member_callable(this, &FindInFilesContainer::_on_tab_changed).unbind(1));
	tabs->set_drag_to_rearrange_enabled(true);

	TabBar *bar = tabs->get_tab_bar();
	bar->set_select_with_rmb(true);
	bar->set_tab_close_display_policy(TabBar::CLOSE_BUTTON_SHOW_ACTIVE_ONLY);
	bar->connect("tab_close_pressed", member_callable(this, &FindInFilesContainer::_on_tab_close_pressed));
	bar->connect(SCENE_NAME(gui_input), member_callable(this, &FindInFilesContainer::_bar_input));

	new_tab_button = heap_new(Button);
	new_tab_button->set_flat(true);
	new_tab_button->connect(SCENE_NAME(pressed), member_callable(this, &FindInFilesContainer::create_new_panel));
	tabs->get_internal_container()->add_child(new_tab_button);
}

void FindInFilesContainer::_build_tab_menu() {
	tabs_context_menu = heap_new(PopupMenu);
	// In the order of PanelMenuOptions.
	const char *labels[] = { TTRC("Close Tab"), TTRC("Close Other Tabs"), TTRC("Close Tabs to the Right"), TTRC("Close All Tabs") };
	for (int i = 0; i <= PANEL_CLOSE_ALL; i++) {
		tabs_context_menu->add_item(labels[i], i);
	}
	tabs_context_menu->connect(SCENE_NAME(id_pressed), member_callable(this, &FindInFilesContainer::_bar_menu_option));
	add_child(tabs_context_menu);
}

FindInFilesResultsPanel *FindInFilesContainer::_get_current_panel() const {
	return Object::cast_to<FindInFilesResultsPanel>(tabs->get_current_tab_control());
}

FindInFilesResultsPanel *FindInFilesContainer::_make_results_panel() {
	FindInFilesResultsPanel *panel = heap_new(FindInFilesResultsPanel);
	panel->connect("result_selected", member_callable(this, &FindInFilesContainer::_result_selected));
	panel->connect("files_modified", member_callable(this, &FindInFilesContainer::_files_modified));
	panel->get_new_tab_button()->connect(SCENE_NAME(pressed), member_callable(this, &FindInFilesContainer::create_new_panel));
	return panel;
}

void FindInFilesContainer::_add_panel(FindInFilesResultsPanel *p_panel, int p_index) {
	tabs->add_child(p_panel);
	tabs->move_child(p_panel, p_index);
	tabs->set_current_tab(p_index);
	_update_bar_visibility();
}

// The new tab goes beside the current one and starts from its settings.
FindInFilesResultsPanel *FindInFilesContainer::create_new_panel() {
	const FindInFilesResultsPanel *previous = _get_current_panel();
	const bool copy_previous = previous && !previous->get_finder()->is_rename_mode();

	FindInFilesResultsPanel *panel = _make_results_panel();
	_add_panel(panel, tabs->get_current_tab() + 1);
	_update_current_title();

	FindInFilesSearch *finder = panel->get_finder();
	if (copy_previous) {
		finder->copy_from(previous->get_finder());
		search_control->set_replace_text(previous->get_replace_text());
	} else {
		search_control->set_replace(false);
	}
	search_control->set_finder(finder, !copy_previous);
	search_control->set_search_text(finder->get_search_text());
	return panel;
}

void FindInFilesContainer::create_rename_control(const String &p_symbol, const EditorLanguage::LookupResult &p_lookup) {
	FindInFilesResultsPanel *panel = _make_results_panel();
	_add_panel(panel, tabs->get_tab_count());

	const Ref<Script> scr = ResourceLoader::load(p_lookup.script_path);
	RETURN_IF(scr.is_null());

	panel->get_finder()->prepare_rename(p_symbol, p_lookup, scr->get_language()->get_extension());
	search_control->show_rename(panel->get_finder());
	panel->set_symbol_rename(p_lookup);
	panel->start_search();
}

void FindInFilesContainer::_start_find_in_files() {
	if (search_control->get_search_text().is_empty()) {
		return;
	}
	FindInFilesResultsPanel *panel = _get_current_panel();
	_update_current_title();
	panel->set_with_replace(search_control->is_replace_pressed());
	panel->start_search();
}

void FindInFilesContainer::_update_current_title() {
	const bool renaming = _get_current_panel()->get_finder()->is_rename_mode();
	const String heading = renaming ? TTR("Rename: %s") : TTR("Find: %s");
	tabs->set_tab_title(tabs->get_current_tab(), vformat(heading, search_control->get_search_text()));
}

void FindInFilesContainer::_on_tab_changed() {
	if (const FindInFilesResultsPanel *panel = _get_current_panel()) {
		search_control->show_search(panel->get_finder(), panel->get_replace_text());
	}
}

// A single search needs no tab bar. Its terms then show in the panel header.
void FindInFilesContainer::_update_bar_visibility() {
	if (!update_bar) {
		return;
	}
	const bool bar_visible = tabs->get_tab_count() > 1;
	tabs->set_tabs_visible(bar_visible);

	for (int i = 0; i < tabs->get_tab_count(); i++) {
		FindInFilesResultsPanel *panel = Object::cast_to<FindInFilesResultsPanel>(tabs->get_tab_control(i));
		if (panel) {
			panel->set_tabbed(bar_visible);
		}
	}
}

void FindInFilesContainer::_close_panel(FindInFilesResultsPanel *p_panel) {
	RETURN_IF_MSG(p_panel->get_parent() != tabs, "This panel is not a child!");
	tabs->remove_child(p_panel);
	p_panel->queue_destroy();
	_update_bar_visibility();
	if (tabs->get_tab_count() == 0) {
		close();
	}
}

void FindInFilesContainer::_close_current_tab() {
	_close_panel(_get_current_panel());
}

void FindInFilesContainer::_on_tab_close_pressed(int p_tab) {
	if (FindInFilesResultsPanel *panel = Object::cast_to<FindInFilesResultsPanel>(tabs->get_tab_control(p_tab))) {
		_close_panel(panel);
	}
}

void FindInFilesContainer::_on_dock_closed() {
	// The pause after typing can still be running. No tab is left to search into.
	search_control->cancel_pending_search();
	while (tabs->get_tab_count() > 0) {
		Control *panel = tabs->get_tab_control(0);
		tabs->remove_child(panel);
		panel->queue_destroy();
	}
	_update_bar_visibility();
}

// Closes from the last tab back to the first one given.
void FindInFilesContainer::_close_tabs_from(int p_first, const Control *p_keep) {
	update_bar = false;
	for (int i = tabs->get_tab_count() - 1; i >= p_first; i--) {
		if (tabs->get_tab_control(i) != p_keep) {
			_on_tab_close_pressed(i);
		}
	}
	update_bar = true;
}

void FindInFilesContainer::_bar_menu_option(int p_option) {
	const int current = tabs->get_current_tab();
	switch (p_option) {
		case PANEL_CLOSE: {
			_on_tab_close_pressed(current);
		} break;
		case PANEL_CLOSE_OTHERS: {
			_close_tabs_from(0, tabs->get_tab_control(current));
			_update_bar_visibility();
		} break;
		case PANEL_CLOSE_RIGHT: {
			_close_tabs_from(current + 1, nullptr);
			_update_bar_visibility();
		} break;
		case PANEL_CLOSE_ALL: {
			_close_tabs_from(0, nullptr);
		} break;
	}
}

void FindInFilesContainer::_bar_input(const Ref<InputEvent> &p_event) {
	const int hovered = tabs->get_tab_bar()->get_hovered_tab();
	const Ref<InputEventMouseButton> button = p_event;
	if (hovered < 0 || button.is_null() || !button->is_pressed() || button->get_button_index() != MouseButton::RIGHT) {
		return;
	}
	tabs_context_menu->set_item_disabled(tabs_context_menu->get_item_index(PANEL_CLOSE_RIGHT), hovered == tabs->get_tab_count() - 1);
	tabs_context_menu->set_position(tabs->get_tab_bar()->get_screen_position() + button->get_position());
	tabs_context_menu->reset_size();
	tabs_context_menu->popup();
}

void FindInFilesContainer::_set_replace_text(const String &p_text) {
	_get_current_panel()->set_replace_text(p_text);
}

void FindInFilesContainer::_replace_all() {
	_get_current_panel()->replace_all();
}

void FindInFilesContainer::_result_selected(const String &p_path, int p_line_number, int p_begin, int p_end) {
	emit_signal(CACHED_NAME("result_selected"), p_path, p_line_number, p_begin, p_end);
}

void FindInFilesContainer::_files_modified() {
	emit_signal(CACHED_NAME("files_modified"));
}

void FindInFilesContainer::_notification(int p_what) {
	switch (p_what) {
		case NOTIFICATION_POSTINITIALIZE: {
			connect("closed", member_callable(this, &FindInFilesContainer::_on_dock_closed));
		} break;
		case NOTIFICATION_THEME_CHANGED: {
			new_tab_button->set_button_icon(get_editor_theme_icon(CACHED_NAME("Add")));
		} break;
		case NOTIFICATION_VISIBILITY_CHANGED: {
			if (is_visible() && tabs->get_tab_count() == 0) {
				create_new_panel();
			}
		} break;
	}
}

// Pulls the dock out to the edges of the bottom panel that frames it.
void FindInFilesContainer::_on_theme_changed() {
	const Ref<StyleBox> frame = EditorNode::get_singleton()->get_editor_theme()->get_stylebox(CACHED_NAME("BottomPanel"), EditorStringName(EditorStyles));
	if (frame.is_valid()) {
		begin_bulk_theme_override();
		add_theme_constant_override("margin_top", -frame->get_margin(SIDE_TOP));
		add_theme_constant_override("margin_left", -frame->get_margin(SIDE_LEFT));
		add_theme_constant_override("margin_right", -frame->get_margin(SIDE_RIGHT));
		add_theme_constant_override("margin_bottom", get_current_slot() == DOCK_SLOT_BOTTOM ? 0 : -frame->get_margin(SIDE_BOTTOM));
		end_bulk_theme_override();
	}
	hsplit->add_theme_style_override("split_bar_background", get_theme_stylebox(SCENE_NAME(panel), "ItemListSecondary"));
}

void FindInFilesContainer::update_layout(EditorDock::DockLayout p_layout, int p_slot) {
	for (Entity *child : tabs->iterate_children()) {
		if (FindInFilesResultsPanel *panel = Object::cast_to<FindInFilesResultsPanel>(child)) {
			panel->update_layout(p_layout, p_slot);
		}
	}
	const bool at_bottom = p_slot == DOCK_SLOT_BOTTOM;
	search_control->set_scroll_hint_mode(at_bottom ? ScrollContainer::SCROLL_HINT_MODE_BOTTOM_AND_RIGHT : ScrollContainer::SCROLL_HINT_MODE_DISABLED);
	// The splitter style is only right once the dock has moved.
	member_callable(this, &FindInFilesContainer::_on_theme_changed).call_deferred();
}

void FindInFilesContainer::register_members() {
	ADD_SIGNAL(find_in_files_result_signal());
	ADD_SIGNAL(MethodInfo("files_modified"));
}

void FindInFilesContainer::open_search(const String &p_text, bool p_replace) {
	EditorDockManager::get_singleton()->focus_dock(this);
	// A rename tab keeps its symbol, so typed text needs a tab of its own.
	if (search_control->is_rename_mode()) {
		create_new_panel();
	}
	search_control->set_search_text(p_text);
	search_control->set_replace(p_replace);
}

void FindInFiles::open_dock(const String &p_initial_text, bool p_replace) {
	container->open_search(p_initial_text, p_replace);
}

FindInFiles::FindInFiles() {
	find_in_files = this;
	container = heap_new(FindInFilesContainer);
	EditorDockManager::get_singleton()->add_dock(container);
	container->close();
}
