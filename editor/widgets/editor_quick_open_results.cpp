/**************************************************************************/
/*  editor_quick_open_results.cpp                                         */

#include "editor_quick_open_results.h"

#include "core/config/project_settings.h"
#include "core/object/callable_mp.h"
#include "core/object/class_registry.h"
#include "core/os/os.h"
#include "editor/docks/filesystem_dock.h"
#include "editor/editor_string_names.h"
#include "editor/file_system/editor_paths.h"
#include "editor/settings/editor_settings.h"
#include "editor/themes/editor_scale.h"
#include "editor/widgets/editor_quick_open_rules.h"
#include "scene/ui/check_button.h"
#include "scene/ui/flow_container.h"
#include "scene/ui/panel_container.h"
#include "scene/ui/popup_menu.h"
#include "scene/ui/scroll_container.h"
#include "scene/ui/separator.h"

static void fill_quick_open_area(Control *out_control) {
	out_control->set_h_size_flags(Control::SIZE_EXPAND_FILL);
	out_control->set_v_size_flags(Control::SIZE_EXPAND_FILL);
}

// Buttons of the options bar have no frame and take focus only for screen readers.
static void flatten_quick_open_button(Button *out_button) {
	out_button->set_focus_mode(Control::FOCUS_ACCESSIBILITY);
	out_button->set_flat(true);
}

static CheckButton *create_quick_open_toggle(const String &in_text, const String &in_tooltip, const Callable &in_toggled) {
	CheckButton *toggle = heap_new(CheckButton);
	flatten_quick_open_button(toggle);
	toggle->set_text(in_text);
	toggle->set_tooltip_text(in_tooltip);
	toggle->connect(SCENE_NAME(toggled), in_toggled);
	return toggle;
}

QuickOpenResultContainer::QuickOpenResultContainer() {
	add_theme_constant_override("separation", 0);
	fill_quick_open_area(this);

	_build_results_area();
	_build_path_line();
	_build_options_bar();
}

// The empty message and the results share one area, and only one of them shows.
void QuickOpenResultContainer::_build_results_area() {
	MarginContainer *area = heap_new(MarginContainer);
	area->set_theme_type_variation("NoBorderHorizontalWindow");
	fill_quick_open_area(area);
	add_child(area);

	_build_empty_message(area);
	_build_result_views(area);
}

void QuickOpenResultContainer::_build_empty_message(Control *in_area) {
	no_results_container = heap_new(PanelContainer);
	no_results_container->hide();
	in_area->add_child(no_results_container);

	no_results_label = heap_new(Label);
	no_results_label->add_theme_font_size_override(SCENE_NAME(font_size), 24 * EDSCALE);
	no_results_label->set_v_size_flags(Control::SIZE_SHRINK_CENTER);
	no_results_label->set_h_size_flags(Control::SIZE_SHRINK_CENTER);
	no_results_label->set_focus_mode(FOCUS_ACCESSIBILITY);
	no_results_container->add_child(no_results_label);
}

void QuickOpenResultContainer::_build_result_views(Control *in_area) {
	scroll_container = heap_new(ScrollContainer);
	scroll_container->set_scroll_hint_mode(ScrollContainer::SCROLL_HINT_MODE_ALL);
	scroll_container->set_horizontal_scroll_mode(ScrollContainer::SCROLL_MODE_DISABLED);
	scroll_container->hide();
	in_area->add_child(scroll_container);

	list = heap_new(VBoxContainer);
	list->add_theme_constant_override(CACHED_NAME("separation"), 0);
	list->set_h_size_flags(Control::SIZE_EXPAND_FILL);
	list->hide();
	scroll_container->add_child(list);

	grid = heap_new(HFlowContainer);
	grid->add_theme_constant_override(CACHED_NAME("h_separation"), 0);
	grid->add_theme_constant_override(CACHED_NAME("v_separation"), 0);
	fill_quick_open_area(grid);
	grid->hide();
	scroll_container->add_child(grid);

	file_context_menu = heap_new(PopupMenu);
	file_context_menu->add_item(TTR("Show in FileSystem"), FILE_SHOW_IN_FILESYSTEM);
	file_context_menu->add_item(OS::get_singleton()->get_platform_string(OS::PLATFORM_STRING_FILE_MANAGER_SHOW), FILE_SHOW_IN_FILE_MANAGER);
	file_context_menu->hide();
	file_context_menu->connect(SCENE_NAME(id_pressed), member_callable(this, &QuickOpenResultContainer::_menu_option));
	scroll_container->add_child(file_context_menu);
}

void QuickOpenResultContainer::_build_path_line() {
	file_details_path = heap_new(Label);
	file_details_path->set_horizontal_alignment(HorizontalAlignment::HORIZONTAL_ALIGNMENT_CENTER);
	file_details_path->set_text_overrun_behavior(TextSystem::OVERRUN_TRIM_ELLIPSIS);
	file_details_path->set_h_size_flags(Control::SIZE_EXPAND_FILL);
	file_details_path->set_focus_mode(FOCUS_ACCESSIBILITY);
	add_child(file_details_path);
}

void QuickOpenResultContainer::_build_options_bar() {
	HBoxContainer *bar = heap_new(HBoxContainer);
	bar->add_theme_constant_override("separation", 4);
	bar->set_alignment(ALIGNMENT_END);
	bar->set_h_size_flags(Control::SIZE_EXPAND_FILL);
	add_child(bar);

	instant_preview_toggle = create_quick_open_toggle(TTRC("Instant Preview"), TTRC("Selected resource will be previewed in the editor before accepting."), member_callable(this, &QuickOpenResultContainer::_toggle_instant_preview));
	bar->add_child(instant_preview_toggle);
	fuzzy_search_toggle = create_quick_open_toggle(TTR("Fuzzy Search"), TTRC("Include approximate matches."), member_callable(this, &QuickOpenResultContainer::_toggle_fuzzy_search));
	bar->add_child(fuzzy_search_toggle);
	include_addons_toggle = create_quick_open_toggle(TTR("Addons"), TTR("Include files from addons"), member_callable(this, &QuickOpenResultContainer::_toggle_include_addons));
	bar->add_child(include_addons_toggle);

	VSeparator *divider = heap_new(VSeparator);
	divider->set_custom_minimum_size(Size2i(0, 14 * EDSCALE));
	divider->set_v_size_flags(Control::SIZE_SHRINK_CENTER);
	bar->add_child(divider);

	display_mode_toggle = heap_new(Button);
	flatten_quick_open_button(display_mode_toggle);
	display_mode_toggle->set_accessibility_name(TTRC("Display Mode"));
	display_mode_toggle->connect(SCENE_NAME(pressed), member_callable(this, &QuickOpenResultContainer::_toggle_display_mode));
	bar->add_child(display_mode_toggle);
}

void QuickOpenResultContainer::init(const Vector<StringName> &in_base_types) {
	_ensure_result_vector_capacity();
	base_types = in_base_types;

	const bool first_open = never_opened;
	_apply_display_mode_setting();
	_apply_option_settings();
	never_opened = false;

	if (first_open) {
		history.load(_get_cache_file_path());
	} else if (base_types.size() == 1) {
		history.prune(base_types[0]);
	}

	_create_initial_results();
}

// The setting either picks a mode from the types each time, or keeps the mode used last.
void QuickOpenResultContainer::_apply_display_mode_setting() {
	const int behavior = GET_EDITOR_SETTING("filesystem/quick_open_dialog/default_display_mode");
	if (behavior == 0) {
		_set_display_mode(get_adaptive_display_mode(base_types));
	} else if (never_opened) {
		const int last = EditorSettings::get_singleton()->get_project_metadata("quick_open_dialog", "last_mode", (int)QuickOpenDisplayMode::LIST);
		_set_display_mode((QuickOpenDisplayMode)last);
	}
}

void QuickOpenResultContainer::_apply_option_settings() {
	instant_preview_toggle->set_pressed_no_signal(GET_EDITOR_SETTING("filesystem/quick_open_dialog/instant_preview"));
	fuzzy_search_toggle->set_pressed_no_signal(GET_EDITOR_SETTING("filesystem/quick_open_dialog/enable_fuzzy_matching"));
	include_addons_toggle->set_pressed_no_signal(GET_EDITOR_SETTING("filesystem/quick_open_dialog/include_addons"));

	const bool highlights = GET_EDITOR_SETTING("filesystem/quick_open_dialog/show_search_highlight");
	for (QuickOpenResultItem *item : result_items) {
		item->enable_highlights = highlights;
	}
}

// There is one item for each result that may show, reused from search to search.
void QuickOpenResultContainer::_ensure_result_vector_capacity() {
	const int wanted = GET_EDITOR_SETTING("filesystem/quick_open_dialog/max_results");
	const int existing = result_items.size();
	for (int i = wanted; i < existing; i++) {
		result_items[i]->queue_destroy();
	}
	result_items.resize(wanted);

	for (int i = existing; i < wanted; i++) {
		QuickOpenResultItem *item = heap_new(QuickOpenResultItem);
		item->connect(SCENE_NAME(gui_input), member_callable(this, &QuickOpenResultContainer::_item_input).bind(i));
		result_items.write[i] = item;
		// Before the first opening there is no display mode yet, and setting one places every item.
		if (!never_opened) {
			_layout_result_item(item);
		}
	}
}

String QuickOpenResultContainer::_get_cache_file_path() const {
	return EditorPaths::get_singleton()->get_project_settings_dir().path_join("quick_open_dialog_cache.cfg");
}

void QuickOpenResultContainer::_update_result_items(int in_new_visible_results_count, int in_new_selection_index) {
	// Items past both the old and the new count are blank already.
	const int touched = MAX(num_visible_results, in_new_visible_results_count);
	num_visible_results = in_new_visible_results_count;
	for (int i = 0; i < touched; i++) {
		if (i < num_visible_results) {
			result_items[i]->set_content(candidates[i]);
		} else {
			result_items[i]->reset();
		}
	}

	const bool any_results = num_visible_results > 0;
	_select_item(any_results ? in_new_selection_index : -1);
	scroll_container->set_visible(any_results);
	no_results_container->set_visible(!any_results);
	if (!any_results) {
		no_results_label->set_text(uids.is_empty() ? TTR("No files found for this type") : TTR("No results found"));
	}
}

void QuickOpenResultContainer::handle_search_box_input(const Ref<InputEvent> &in_event) {
	const Ref<InputEventKey> key = in_event;
	if (key.is_null() || !key->is_pressed() || !_is_navigation_key(key)) {
		return; // The search box gets the event.
	}
	_move_selection_index(key->get_keycode());
	queue_redraw();
	accept_event();
}

bool QuickOpenResultContainer::_is_navigation_key(const Ref<InputEventKey> &in_key) const {
	switch (in_key->get_keycode()) {
		case Key::UP:
		case Key::DOWN:
		case Key::PAGEUP:
		case Key::PAGEDOWN:
			return true;
		case Key::LEFT:
		case Key::RIGHT:
			// With a modifier held they move through the search text instead.
			return content_display_mode == QuickOpenDisplayMode::GRID && in_key->get_modifiers_mask().is_empty();
		default:
			return false;
	}
}

void QuickOpenResultContainer::_move_selection_index(Key in_key) {
	if (num_visible_results <= 0) {
		return;
	}
	if (content_display_mode == QuickOpenDisplayMode::LIST) {
		_select_item(QuickOpenRules::step_list_selection(in_key, selection_index, num_visible_results));
		return;
	}
	_select_item(QuickOpenRules::step_grid_selection(in_key, selection_index, num_visible_results, grid->get_line_max_child_count()));
}

void QuickOpenResultContainer::_select_item(int in_index) {
	if (!has_nothing_selected()) {
		result_items[selection_index]->highlight_item(false);
	}
	selection_index = in_index;
	if (has_nothing_selected()) {
		file_details_path->set_text("");
		return;
	}

	QuickOpenResultItem *item = result_items[selection_index];
	item->highlight_item(true);
	const bool is_recent = history_set.has(candidates[selection_index].uid);
	file_details_path->set_text(get_selected_path() + (is_recent ? TTR(" (recently opened)") : ""));
	emit_signal(CACHED_NAME("selection_changed"));
	_scroll_to(*item);
}

// Scrolls just far enough to bring the whole item into view.
void QuickOpenResultContainer::_scroll_to(const Control &in_item) {
	const int top = static_cast<int>(in_item.get_position().y);
	const int height = static_cast<int>(in_item.get_size().y);
	const int view_height = static_cast<int>(scroll_container->get_size().y);
	const int scrolled = scroll_container->get_v_scroll();

	if (top <= scrolled) {
		scroll_container->set_v_scroll(top);
	} else if (top + height > scrolled + view_height) {
		scroll_container->set_v_scroll(top + height - view_height);
	}
}

void QuickOpenResultContainer::_item_input(const Ref<InputEvent> &in_event, int in_index) {
	const Ref<InputEventMouseButton> click = in_event;
	if (click.is_null() || !click->is_pressed()) {
		return;
	}

	if (click->get_button_index() == MouseButton::LEFT) {
		_select_item(in_index);
		emit_signal(CACHED_NAME("result_clicked"), click->is_double_click());
	} else if (click->get_button_index() == MouseButton::RIGHT) {
		_select_item(in_index);
		file_context_menu->set_position(result_items[in_index]->get_screen_position() + click->get_position());
		file_context_menu->reset_size();
		file_context_menu->popup();
	}
}

void QuickOpenResultContainer::_menu_option(int in_option) {
	RETURN_IF(get_selected() == ResourceUID::INVALID_ID);
	const String path = get_selected_path();

	if (in_option == FILE_SHOW_IN_FILESYSTEM) {
		FileSystemDock::get_singleton()->navigate_to_path(path);
	} else if (in_option == FILE_SHOW_IN_FILE_MANAGER) {
		OS::get_singleton()->shell_show_in_file_manager(ProjectSettings::get_singleton()->globalize_path(path), true);
	}
}

ResourceUID::ID QuickOpenResultContainer::get_selected() const {
	RETURN_VALUE_IF_MSG(has_nothing_selected(), ResourceUID::INVALID_ID, "Tried to get selected file, but nothing was selected.");
	return candidates[selection_index].uid;
}

String QuickOpenResultContainer::get_selected_path() const {
	RETURN_VALUE_IF_MSG(has_nothing_selected(), "", "Tried to get selected file path, but nothing was selected.");
	const String path = ResourceUID::get_singleton()->get_id_path(candidates[selection_index].uid);
	RETURN_VALUE_IF_MSG(path.is_empty(), "", "Failed to get selected file path.");
	return path;
}

// A pick from a search over several types is not remembered, as it is not known which type it was for.
void QuickOpenResultContainer::save_selected_item() {
	if (base_types.size() > 1) {
		return;
	}
	const ResourceUID::ID selected = get_selected();
	history_set.insert(selected);
	history.record(base_types[0], selected);
}

void QuickOpenResultContainer::cleanup() {
	candidates.clear();
	history_set.clear();
	num_visible_results = 0;
	_select_item(-1);

	for (QuickOpenResultItem *item : result_items) {
		item->reset();
	}
}

// Types that are told apart by their picture open as a grid.
QuickOpenDisplayMode QuickOpenResultContainer::get_adaptive_display_mode(const Vector<StringName> &in_base_types) {
	static const Vector<StringName> picture_types = {
		StringName("Font", true),
		StringName("Texture2D", true),
		StringName("Material", true),
		StringName("Mesh", true),
	};

	for (const StringName &base_type : in_base_types) {
		for (const StringName &picture_type : picture_types) {
			if (base_type == picture_type || ClassRegistry::is_parent_class(base_type, picture_type)) {
				return QuickOpenDisplayMode::GRID;
			}
		}
	}
	return QuickOpenDisplayMode::LIST;
}

CanvasItem *QuickOpenResultContainer::_get_result_root() const {
	if (content_display_mode == QuickOpenDisplayMode::LIST) {
		return list;
	}
	return grid;
}

void QuickOpenResultContainer::_layout_result_item(QuickOpenResultItem *in_item) {
	in_item->set_display_mode(content_display_mode);
	if (Entity *parent = in_item->get_parent()) {
		parent->remove_child(in_item);
	}
	_get_result_root()->add_child(in_item);
}

void QuickOpenResultContainer::_set_display_mode(QuickOpenDisplayMode in_display_mode) {
	CanvasItem *old_root = _get_result_root();
	if (old_root->is_visible() && content_display_mode == in_display_mode) {
		return;
	}

	content_display_mode = in_display_mode;
	EditorSettings::get_singleton()->set_project_metadata("quick_open_dialog", "last_mode", (int)content_display_mode);
	old_root->hide();
	_get_result_root()->show();

	for (QuickOpenResultItem *item : result_items) {
		_layout_result_item(item);
	}
	_update_result_items(num_visible_results, selection_index);

	// The button offers the other mode.
	_update_display_mode_icon();
	display_mode_toggle->set_tooltip_text(content_display_mode == QuickOpenDisplayMode::LIST ? TTR("Grid view") : TTR("List view"));
}

void QuickOpenResultContainer::_toggle_display_mode() {
	const bool is_list = content_display_mode == QuickOpenDisplayMode::LIST;
	_set_display_mode(is_list ? QuickOpenDisplayMode::GRID : QuickOpenDisplayMode::LIST);
}

void QuickOpenResultContainer::_update_display_mode_icon() {
	const bool is_list = content_display_mode == QuickOpenDisplayMode::LIST;
	display_mode_toggle->set_button_icon(get_editor_theme_icon(is_list ? CACHED_NAME("FileThumbnail") : CACHED_NAME("FileList")));
}

void QuickOpenResultContainer::set_instant_preview_toggle_visible(bool in_visible) {
	instant_preview_toggle->set_visible(in_visible);
}

bool QuickOpenResultContainer::is_instant_preview_enabled() const {
	return instant_preview_toggle && instant_preview_toggle->is_visible() && instant_preview_toggle->is_pressed();
}

void QuickOpenResultContainer::_toggle_instant_preview(bool in_pressed) {
	EditorSettings::get_singleton()->set("filesystem/quick_open_dialog/instant_preview", in_pressed);
}

void QuickOpenResultContainer::_toggle_fuzzy_search(bool in_pressed) {
	EditorSettings::get_singleton()->set("filesystem/quick_open_dialog/enable_fuzzy_matching", in_pressed);
	update_results();
}

void QuickOpenResultContainer::_toggle_include_addons(bool in_pressed) {
	EditorSettings::get_singleton()->set("filesystem/quick_open_dialog/include_addons", in_pressed);
	cleanup();
	_create_initial_results();
}

void QuickOpenResultContainer::_notification(int in_what) {
	if (in_what != NOTIFICATION_THEME_CHANGED) {
		return;
	}

	const Color dim = get_theme_color("font_readonly_color", EditorStringName(Editor));
	no_results_label->add_theme_color_override(SCENE_NAME(font_color), dim);
	file_details_path->add_theme_color_override(SCENE_NAME(font_color), dim);

	// The results sit on the same panel as a tree.
	const Ref<StyleBox> panel = get_theme_stylebox(SCENE_NAME(panel), CACHED_NAME("Tree"));
	scroll_container->add_theme_style_override(SCENE_NAME(panel), panel);
	no_results_container->add_theme_style_override(SCENE_NAME(panel), panel);

	file_context_menu->set_item_icon(FILE_SHOW_IN_FILESYSTEM, get_editor_theme_icon(CACHED_NAME("ShowInFileSystem")));
	file_context_menu->set_item_icon(FILE_SHOW_IN_FILE_MANAGER, get_editor_theme_icon(CACHED_NAME("Filesystem")));
	_update_display_mode_icon();
}

void QuickOpenResultContainer::register_members() {
	ADD_SIGNAL(MethodInfo("selection_changed"));
	ADD_SIGNAL(MethodInfo("result_clicked", PropertyInfo(Variant::BOOL, "double_click")));
}
