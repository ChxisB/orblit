/**************************************************************************/
/*  project_manager_layout.cpp                                            */

#include "core/config/engine.h"
#include "core/object/callable_mp.h"
#include "core/os/keyboard.h"
#include "core/version.h"
#include "editor/project_manager/launcher_art.h"
#include "editor/project_manager/new_project_page.h"
#include "editor/project_manager/project_list.h"
#include "editor/project_manager/project_manager.h"
#include "editor/project_manager/project_template.h"
#include "editor/settings/editor_settings.h"
#include "editor/themes/editor_scale.h"
#include "editor/widgets/editor_title_bar.h"
#include "editor/widgets/editor_version_button.h"
#include "scene/ui/box_container.h"
#include "scene/ui/flow_container.h"
#include "scene/ui/label.h"
#include "scene/ui/line_edit.h"
#include "scene/ui/margin_container.h"
#include "scene/ui/menu_bar.h"
#include "scene/ui/menu_button.h"
#include "scene/ui/option_button.h"
#include "scene/ui/panel.h"
#include "scene/ui/panel_container.h"
#include "scene/ui/popup_menu.h"
#include "scene/ui/texture_rect.h"
#include "systems/display/display_system.h"

#ifdef ENGINE_UPDATE_CHECK_ENABLED
#include "editor/project_manager/engine_update_label.h"
#endif

static Button *make_launcher_button(const String &in_text, const StringName &in_variation, const Callable &in_pressed) {
	Button *button = heap_new(Button);
	button->set_text(in_text);
	button->set_theme_type_variation(in_variation);
	button->connect(SCENE_NAME(pressed), in_pressed);
	return button;
}

static Label *make_launcher_label(const String &in_text, const StringName &in_variation) {
	Label *label = heap_new(Label);
	label->set_text(in_text);
	label->set_theme_type_variation(in_variation);
	label->set_autowrap_mode(TextSystem::AUTOWRAP_WORD_SMART);
	return label;
}

// A blank piece of layout. The filter says whether clicks pass through it.
static Control *add_launcher_gap(Entity *in_parent, Control::MouseFilter in_filter) {
	Control *gap = heap_new(Control);
	gap->set_mouse_filter(in_filter);
	in_parent->add_child(gap);
	return gap;
}

static void set_launcher_margins(MarginContainer *in_container, int in_width) {
	for (const char *side : { "margin_left", "margin_right", "margin_bottom" }) {
		in_container->add_theme_constant_override(side, in_width * EDSCALE);
	}
}

// Hooks one of the menus the operating system fills into the global menu.
static void add_native_system_menu(MenuBar *in_bar, NativeMenu::SystemMenus in_menu_id, const char *in_name) {
	if (!NativeMenu::get_singleton()->has_system_menu(in_menu_id)) {
		return;
	}
	PopupMenu *menu = heap_new(PopupMenu);
	menu->set_system_menu(in_menu_id);
	menu->set_name(in_name);
	in_bar->add_child(menu);
}

void ProjectManager::_build_window(bool in_can_expand) {
	background_panel = heap_new(Panel);
	add_child(background_panel);
	background_panel->set_anchors_and_offsets_preset(Control::PRESET_FULL_RECT);

	// The columns, the New project page and the title bar share one rectangle, so the picture can run up behind the title bar.
	root_container = heap_new(MarginContainer);
	add_child(root_container);
	root_container->set_anchors_and_offsets_preset(Control::PRESET_FULL_RECT);

	_register_shortcuts();

	body = heap_new(HBoxContainer);
	body->add_theme_constant_override("separation", 0);
	root_container->add_child(body);
	_build_art(body);
	_build_start_column(body);

	_build_new_project_page();
	_build_title_layer(in_can_expand);
}

void ProjectManager::_build_new_project_page() {
	new_project_holder = heap_new(VBoxContainer);
	new_project_holder->add_theme_constant_override("separation", 0);
	new_project_holder->hide();
	root_container->add_child(new_project_holder);
	_add_title_clearance(new_project_holder);

	new_project_page = heap_new(NewProjectPage);
	_connect_form(new_project_page->get_form());
	new_project_page->connect("closed", member_callable(this, &ProjectManager::_new_project_closed));
	new_project_page->set_v_size_flags(Control::SIZE_EXPAND_FILL);
	new_project_holder->add_child(new_project_page);
}

// Added last, so the title bar stays on top and can still drag the window.
void ProjectManager::_build_title_layer(bool in_can_expand) {
	VBoxContainer *layer = heap_new(VBoxContainer);
	layer->set_mouse_filter(Control::MOUSE_FILTER_IGNORE);
	layer->add_theme_constant_override("separation", 0);
	root_container->add_child(layer);
	_build_title_bar(in_can_expand, layer);
	add_launcher_gap(layer, Control::MOUSE_FILTER_IGNORE)->set_v_size_flags(Control::SIZE_EXPAND_FILL);
}

void ProjectManager::_build_title_bar(bool in_can_expand, Entity *in_parent) {
	title_bar = heap_new(EditorTitleBar);
	in_parent->add_child(title_bar);

	// The spacers keep the window buttons clear on either side. They pass clicks on, so dragging works.
	if (in_can_expand) {
		left_menu_spacer = add_launcher_gap(title_bar, Control::MOUSE_FILTER_PASS);
	}

	HBoxContainer *menus = heap_new(HBoxContainer);
	menus->set_alignment(BoxContainer::ALIGNMENT_BEGIN);
	menus->set_h_size_flags(Control::SIZE_FILL);
	menus->set_stretch_ratio(1.0);
	title_bar->add_child(menus);

	const bool global_menu = !bool(GET_EDITOR_SETTING("interface/editor/appearance/use_embedded_menu")) && NativeMenu::get_singleton()->has_feature(NativeMenu::FEATURE_GLOBAL_MENU);
	if (global_menu) {
		MenuBar *menu_bar = heap_new(MenuBar);
		menu_bar->set_start_index(0); // Ahead of the system's own entries.
		menu_bar->set_prefer_global_menu(true);
		menus->add_child(menu_bar);
		add_native_system_menu(menu_bar, NativeMenu::WINDOW_MENU_ID, TTRC("Window"));
		add_native_system_menu(menu_bar, NativeMenu::HELP_MENU_ID, TTRC("Help"));
	}
	add_launcher_gap(title_bar, Control::MOUSE_FILTER_PASS)->set_h_size_flags(Control::SIZE_EXPAND_FILL);

	if (in_can_expand) {
		right_menu_spacer = add_launcher_gap(title_bar, Control::MOUSE_FILTER_PASS);
	}
}

// The picture runs the full height of the window, with the name at the top and the headline at the bottom.
void ProjectManager::_build_art(Entity *in_parent) {
	art = heap_new(LauncherArt);
	art->set_h_size_flags(Control::SIZE_EXPAND_FILL);
	art->set_stretch_ratio(ART_SHARE);
	in_parent->add_child(art);

	MarginContainer *overlay = heap_new(MarginContainer);
	overlay->set_mouse_filter(Control::MOUSE_FILTER_IGNORE);
	overlay->set_anchors_and_offsets_preset(Control::PRESET_FULL_RECT);
	set_launcher_margins(overlay, COLUMN_MARGIN);
	art->add_child(overlay);

	VBoxContainer *column = heap_new(VBoxContainer);
	column->set_mouse_filter(Control::MOUSE_FILTER_IGNORE);
	column->add_theme_constant_override("separation", 14 * EDSCALE);
	overlay->add_child(column);

	_add_title_clearance(column);

	title_bar_logo = make_launcher_button("", "LauncherArtWordmark", member_callable(this, &ProjectManager::_show_about));
	title_bar_logo->set_accessibility_name("Orblit");
	title_bar_logo->set_tooltip_text(TTR("About Orblit"));
	title_bar_logo->set_h_size_flags(Control::SIZE_SHRINK_BEGIN);
	column->add_child(title_bar_logo);

	add_launcher_gap(column, Control::MOUSE_FILTER_IGNORE)->set_v_size_flags(Control::SIZE_EXPAND_FILL);

	column->add_child(make_launcher_label(TTRC("Build worlds that move."), "LauncherArtHeading"));
	column->add_child(make_launcher_label(TTRC("Water, voxels, networking and a visual scripter in one editor."), "LauncherArtLead"));
	// The scene in the picture is shared under CC BY 4.0, which asks for credit where it is shown.
	column->add_child(make_launcher_label(TTRC("Amazon Lumberyard Bistro, NVIDIA ORCA. CC BY 4.0."), "LauncherArtCredit"));
}

void ProjectManager::_build_start_column(Entity *in_parent) {
	MarginContainer *margins = heap_new(MarginContainer);
	margins->set_h_size_flags(Control::SIZE_EXPAND_FILL);
	margins->set_stretch_ratio(START_SHARE);
	set_launcher_margins(margins, COLUMN_MARGIN);
	in_parent->add_child(margins);

	VBoxContainer *column = heap_new(VBoxContainer);
	column->add_theme_constant_override("separation", 14 * EDSCALE);
	margins->add_child(column);

	_add_title_clearance(column);
	_build_header(column);
	_build_filter_row(column);
	_build_project_list(column);
	_build_footer(column);
}

void ProjectManager::_build_header(Entity *in_parent) {
	HBoxContainer *row = heap_new(HBoxContainer);
	in_parent->add_child(row);

	page_heading = heap_new(Label);
	page_heading->set_theme_type_variation("LauncherPageHeading");
	row->add_child(page_heading);

	loading_label = heap_new(Label(TTRC("Loading, please wait...")));
	loading_label->set_accessibility_live(AccessibilitySystemEnums::AccessibilityLiveMode::LIVE_ASSERTIVE);
	loading_label->hide();
	row->add_child(loading_label);

	add_launcher_gap(row, Control::MOUSE_FILTER_STOP)->set_h_size_flags(Control::SIZE_EXPAND_FILL);

	new_project_button = make_launcher_button(TTRC("New project"), "LauncherAccentButton", member_callable(this, &ProjectManager::_new_project).bind(String()));
	new_project_button->set_shortcut(ED_SHORTCUT("project_manager/new_project", TTRC("New Project"), KeyModifierMask::CMD_OR_CTRL | Key::N));
	row->add_child(new_project_button);

	open_project_button = make_launcher_button(TTRC("Open"), "LauncherOutlineButton", member_callable(this, &ProjectManager::_import_project));
	open_project_button->set_tooltip_text(TTRC("Open a folder that already holds a project."));
	open_project_button->set_shortcut(ED_SHORTCUT("project_manager/import_project", TTRC("Import Project"), KeyModifierMask::CMD_OR_CTRL | Key::I));
	row->add_child(open_project_button);

	clone_project_button = make_launcher_button(TTRC("Clone"), "LauncherOutlineButton", member_callable(this, &ProjectManager::_clone_project));
	clone_project_button->set_tooltip_text(TTRC("Copy a project from a Git address."));
	row->add_child(clone_project_button);
}

void ProjectManager::_build_filter_row(Entity *in_parent) {
	filter_row = heap_new(HBoxContainer);
	in_parent->add_child(filter_row);

	search_box = heap_new(LineEdit);
	search_box->set_placeholder(TTRC("Find a project by name or folder"));
	search_box->set_accessibility_name(TTRC("Filter Projects"));
	search_box->set_tooltip_text(TTRC("This field filters projects by name and last path component.\nTo filter projects by name and full path, the query must contain at least one `/` character."));
	search_box->set_clear_button_enabled(true);
	search_box->connect(SCENE_NAME(text_changed), member_callable(this, &ProjectManager::_on_search_term_changed));
	search_box->connect(SCENE_NAME(text_submitted), member_callable(this, &ProjectManager::_on_search_term_submitted));
	search_box->set_h_size_flags(Control::SIZE_EXPAND_FILL);
	filter_row->add_child(search_box);

	filter_option = heap_new(OptionButton);
	filter_option->set_clip_text(true);
	filter_option->set_fit_to_longest_item(false);
	filter_option->set_custom_minimum_size(Size2(140, 0) * EDSCALE);
	filter_option->set_accessibility_name(TTRC("Sort projects"));
	filter_option->set_tooltip_text(TTRC("Sort projects"));
	filter_option->connect(SCENE_NAME(item_selected), member_callable(this, &ProjectManager::_on_order_option_changed));
	filter_row->add_child(filter_option);
	// The positions are the values of the sorting_order setting.
	for (const char *order : { TTRC("Last Edited"), TTRC("Name"), TTRC("Path"), TTRC("Tags") }) {
		filter_option->add_item(order);
	}

	_build_more_menu(filter_row);
}

void ProjectManager::_build_more_menu(Entity *in_parent) {
	more_button = heap_new(MenuButton);
	more_button->set_theme_type_variation("LauncherOutlineButton");
	more_button->set_accessibility_name(TTRC("More"));
	more_button->set_tooltip_text(TTRC("More"));
	in_parent->add_child(more_button);

	PopupMenu *popup = more_button->get_popup();
	popup->add_shortcut(ED_SHORTCUT("project_manager/scan_projects", TTRC("Scan for projects"), KeyModifierMask::CMD_OR_CTRL | Key::S), MORE_SCAN);
	popup->add_item(TTRC("Remove missing projects"), MORE_REMOVE_MISSING);
	popup->add_separator();
	popup->add_item(TTRC("About Orblit"), MORE_ABOUT);
	popup->connect(SCENE_NAME(id_pressed), member_callable(this, &ProjectManager::_on_more_selected));
	popup->connect("about_to_popup", member_callable(this, &ProjectManager::_update_more_menu));
}

void ProjectManager::_build_project_list(Entity *in_parent) {
	project_list = heap_new(ProjectList);
	project_list->set_horizontal_scroll_mode(ScrollContainer::SCROLL_MODE_DISABLED);
	project_list->set_v_size_flags(Control::SIZE_EXPAND_FILL);
	in_parent->add_child(project_list);
	project_list->connect(ProjectList::SIGNAL_LIST_CHANGED, member_callable(this, &ProjectManager::_update_list_placeholder));
	project_list->connect(ProjectList::SIGNAL_PROJECT_ASK_OPEN, member_callable(this, &ProjectManager::_open_selected_projects_check_recovery_mode));
	project_list->connect(ProjectList::SIGNAL_MENU_OPTION_SELECTED, member_callable(this, &ProjectManager::_project_list_menu_option));

	_build_empty_state(in_parent);
}

// What a first-time user sees: a tile, two lines and the two ways to begin.
void ProjectManager::_build_empty_state(Entity *in_parent) {
	empty_list_placeholder = heap_new(VBoxContainer);
	empty_list_placeholder->set_v_size_flags(Control::SIZE_EXPAND_FILL);
	empty_list_placeholder->set_alignment(BoxContainer::ALIGNMENT_CENTER);
	empty_list_placeholder->add_theme_constant_override("separation", 6 * EDSCALE);
	empty_list_placeholder->hide();
	in_parent->add_child(empty_list_placeholder);

	PanelContainer *tile = heap_new(PanelContainer);
	tile->set_theme_type_variation("LauncherEmptyTile");
	tile->set_custom_minimum_size(Size2(56, 56) * EDSCALE);
	tile->set_h_size_flags(Control::SIZE_SHRINK_CENTER);
	empty_list_placeholder->add_child(tile);

	empty_list_icon = heap_new(TextureRect);
	empty_list_icon->set_stretch_mode(TextureRect::STRETCH_KEEP_CENTERED);
	tile->add_child(empty_list_icon);

	add_launcher_gap(empty_list_placeholder, Control::MOUSE_FILTER_STOP)->set_custom_minimum_size(Size2(0, 10) * EDSCALE);

	Label *title = make_launcher_label(TTRC("No projects yet"), "LauncherCardTitle");
	title->set_horizontal_alignment(HORIZONTAL_ALIGNMENT_CENTER);
	empty_list_placeholder->add_child(title);

	Label *lead = make_launcher_label(TTRC("Start from a template or open a folder. Your projects will list here."), "LauncherCardLine");
	lead->set_horizontal_alignment(HORIZONTAL_ALIGNMENT_CENTER);
	lead->set_custom_minimum_size(Size2(320, 0) * EDSCALE);
	lead->set_h_size_flags(Control::SIZE_SHRINK_CENTER);
	empty_list_placeholder->add_child(lead);

	add_launcher_gap(empty_list_placeholder, Control::MOUSE_FILTER_STOP)->set_custom_minimum_size(Size2(0, 18) * EDSCALE);

	FlowContainer *actions = heap_new(FlowContainer);
	actions->set_alignment(FlowContainer::ALIGNMENT_CENTER);
	actions->add_theme_constant_override("h_separation", 10 * EDSCALE);
	actions->add_theme_constant_override("v_separation", 10 * EDSCALE);
	empty_list_placeholder->add_child(actions);

	empty_list_create_project = make_launcher_button(TTRC("Create your first project"), "LauncherAccentButton", member_callable(this, &ProjectManager::_new_project).bind(String()));
	actions->add_child(empty_list_create_project);

	empty_list_open_sample = make_launcher_button(TTRC("Open the Lantern Cove sample"), "LauncherOutlineButton", member_callable(this, &ProjectManager::_new_project).bind(String(ProjectTemplates::SAMPLE_ID)));
	actions->add_child(empty_list_open_sample);
}

void ProjectManager::_build_footer(Entity *in_parent) {
	HBoxContainer *footer = heap_new(HBoxContainer);
	in_parent->add_child(footer);

	// The short form keeps the long build string from crowding the buttons.
	footer->add_child(heap_new(EditorVersionButton(EditorVersionButton::FORMAT_BASIC)));

#ifdef ENGINE_UPDATE_CHECK_ENABLED
	EngineUpdateLabel *update_label = heap_new(EngineUpdateLabel);
	footer->add_child(update_label);
	update_label->connect("offline_clicked", member_callable(this, &ProjectManager::_show_quick_settings));
#endif

	add_launcher_gap(footer, Control::MOUSE_FILTER_STOP)->set_h_size_flags(Control::SIZE_EXPAND_FILL);

	learn_button = make_launcher_button(TTRC("Learn"), "PageGhostButton", member_callable(this, &ProjectManager::_open_guide));
	learn_button->set_tooltip_text(TTRC("Opens the guide in your browser."));
	footer->add_child(learn_button);

	quick_settings_button = make_launcher_button(TTRC("Settings"), "PageGhostButton", member_callable(this, &ProjectManager::_show_quick_settings));
	footer->add_child(quick_settings_button);
}

Control *ProjectManager::_add_title_clearance(Entity *in_parent) {
	Control *clearance = add_launcher_gap(in_parent, Control::MOUSE_FILTER_IGNORE);
	title_clearances.push_back(clearance);
	return clearance;
}

void ProjectManager::_update_compact_mode() {
	art->set_visible(get_size().width >= ART_MIN_WINDOW_WIDTH * EDSCALE);
}

// Follows the title bar as the window buttons move, such as in and out of full screen.
void ProjectManager::_titlebar_resized() {
	if (!title_bar) {
		return;
	}
	DisplaySystem *display = DisplaySystem::get_singleton();
	const int32_t center = int32_t(title_bar->get_global_position().y + title_bar->get_size().y / 2);
	display->window_set_window_buttons_offset(Vector2i(center, center), DisplaySystemEnums::MAIN_WINDOW_ID);

	const Vector3i margins = display->window_get_safe_title_margins(DisplaySystemEnums::MAIN_WINDOW_ID);
	const bool is_rtl = root_container->is_layout_rtl();
	if (left_menu_spacer) {
		left_menu_spacer->set_custom_minimum_size(Size2(is_rtl ? margins.y : margins.x, 0));
	}
	if (right_menu_spacer) {
		right_menu_spacer->set_custom_minimum_size(Size2(is_rtl ? margins.x : margins.y, 0));
	}

	title_bar->set_custom_minimum_size(Size2(0, margins.z - title_bar->get_global_position().y));
	const real_t clearance = MAX(title_bar->get_combined_minimum_size().height, MIN_TITLE_CLEARANCE * EDSCALE);
	for (Control *spacer : title_clearances) {
		spacer->set_custom_minimum_size(Size2(0, clearance));
	}
}
