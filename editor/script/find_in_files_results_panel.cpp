/**************************************************************************/
/*  find_in_files_results_panel.cpp                                       */

#include "find_in_files_results_panel.h"

#include "core/object/callable_mp.h"
#include "editor/themes/editor_scale.h"
#include "scene/ui/box_container.h"
#include "scene/ui/button.h"
#include "scene/ui/label.h"
#include "scene/ui/progress_bar.h"
#include "scene/ui/tree.h"

FindInFilesResultsPanel::FindInFilesResultsPanel() {
	finder = heap_new(FindInFilesSearch);
	finder->connect("result_found", member_callable(this, &FindInFilesResultsPanel::_on_result_found));
	finder->connect(SCENE_NAME(finished), member_callable(this, &FindInFilesResultsPanel::_on_finished));
	add_child(finder);

	VBoxContainer *column = heap_new(VBoxContainer);
	add_child(column);

	HBoxContainer *header = heap_new(HBoxContainer);
	header->set_alignment(BoxContainer::ALIGNMENT_END);
	_build_header(header);
	column->add_child(header);

	MarginContainer *results_area = heap_new(MarginContainer);
	results_area->set_theme_type_variation("NoBorderHorizontalBottom");
	results_area->set_v_size_flags(SIZE_EXPAND_FILL);
	column->add_child(results_area);
	_build_tree(results_area);
}

void FindInFilesResultsPanel::_build_header(HBoxContainer *p_header) {
	new_tab_button = heap_new(Button);
	new_tab_button->set_tooltip_text(TTRC("Create a new Search Tab"));
	p_header->add_child(new_tab_button);

	_build_search_labels(p_header);

	status_label = heap_new(Label);
	status_label->set_focus_mode(FOCUS_ACCESSIBILITY);
	p_header->add_child(status_label);

	refresh_button = _add_header_button(p_header, TTRC("Refresh"), member_callable(this, &FindInFilesResultsPanel::start_search));
	cancel_button = _add_header_button(p_header, TTRC("Cancel"), member_callable(this, &FindInFilesResultsPanel::stop_search));
}

// The search and its progress share the middle of the header.
void FindInFilesResultsPanel::_build_search_labels(HBoxContainer *p_header) {
	find_label = heap_new(Label);
	find_label->set_text(TTRC("Find:"));
	p_header->add_child(find_label);

	search_text_label = heap_new(Label);
	// The user's own text is never translated.
	search_text_label->set_auto_translate_mode(AUTO_TRANSLATE_MODE_DISABLED);
	search_text_label->set_text_overrun_behavior(TextSystem::OVERRUN_TRIM_ELLIPSIS);
	search_text_label->set_h_size_flags(Control::SIZE_EXPAND_FILL);
	// Hovering shows all of a trimmed search.
	search_text_label->set_mouse_filter(Control::MOUSE_FILTER_PASS);
	search_text_label->set_focus_mode(FOCUS_ACCESSIBILITY);
	p_header->add_child(search_text_label);

	progress_bar = heap_new(ProgressBar);
	progress_bar->set_visible(false);
	// Twice the share of the search text.
	progress_bar->set_stretch_ratio(2.0);
	progress_bar->set_h_size_flags(SIZE_EXPAND_FILL);
	progress_bar->set_v_size_flags(SIZE_SHRINK_CENTER);
	p_header->add_child(progress_bar);

	// Keeps the status on the right while the search text is hidden.
	progress_bar_placeholder = heap_new(Control);
	progress_bar_placeholder->set_h_size_flags(Control::SIZE_EXPAND_FILL);
	p_header->add_child(progress_bar_placeholder);
}

Button *FindInFilesResultsPanel::_add_header_button(HBoxContainer *p_header, const String &p_text, const Callable &p_pressed) {
	Button *button = heap_new(Button);
	button->set_text(p_text);
	button->connect(SCENE_NAME(pressed), p_pressed);
	button->hide();
	p_header->add_child(button);
	return button;
}

void FindInFilesResultsPanel::_build_tree(Control *p_parent) {
	results_display = heap_new(Tree);
	results_display->create_item();
	results_display->set_hide_root(true);

	// Rows are file paths and source lines.
	results_display->set_auto_translate_mode(AUTO_TRANSLATE_MODE_DISABLED);
	results_display->set_accessibility_name(TTRC("Find in Files"));

	// A whole row is picked, and picking it again opens the file again.
	results_display->set_select_mode(Tree::SELECT_ROW);
	results_display->set_allow_reselect(true);
	results_display->set_allow_rmb_select(true);

	results_display->add_theme_constant_override("inner_item_margin_left", 0);
	results_display->add_theme_constant_override("inner_item_margin_right", 0);
	results_display->set_scroll_hint_mode(Tree::SCROLL_HINT_MODE_BOTH);

	results_display->connect("button_clicked", member_callable(this, &FindInFilesResultsPanel::_on_button_clicked));
	results_display->connect("item_edited", member_callable(this, &FindInFilesResultsPanel::_on_item_edited));
	results_display->connect(SCENE_NAME(item_selected), member_callable(this, &FindInFilesResultsPanel::_on_result_selected));
	p_parent->add_child(results_display);
}

void FindInFilesResultsPanel::set_with_replace(bool p_with_replace) {
	with_replace = p_with_replace;
	// A narrow first column of checkboxes lets matches be left out.
	results_display->set_columns(with_replace ? 2 : 1);
	results_display->set_column_expand(0, !with_replace);
	if (with_replace) {
		results_display->set_column_custom_minimum_width(0, 48 * EDSCALE);
	}
}

void FindInFilesResultsPanel::set_replace_text(const String &p_text) {
	replace_text = p_text;
	if (with_replace) {
		_update_replace_preview();
	}
}

void FindInFilesResultsPanel::set_symbol_rename(const EditorLanguage::LookupResult &p_symbol) {
	symbol_rename = p_symbol;
	set_with_replace(true);
}

// With tabs, the bar names the search and offers a new one.
void FindInFilesResultsPanel::set_tabbed(bool p_tabbed) {
	new_tab_button->set_visible(!p_tabbed);
	const bool named_here = !p_tabbed && !finder->is_rename_mode();
	find_label->set_visible(named_here);
	search_text_label->set_visible(named_here);
	progress_bar_placeholder->set_visible(!named_here);
}

void FindInFilesResultsPanel::update_layout(EditorDock::DockLayout p_layout, int p_slot) {
	const bool at_bottom = p_slot == EditorDock::DOCK_SLOT_BOTTOM;
	results_display->set_scroll_hint_mode(at_bottom ? Tree::SCROLL_HINT_MODE_BOTH : Tree::SCROLL_HINT_MODE_TOP);
}

void FindInFilesResultsPanel::_clear() {
	file_rows.clear();
	file_match_counts.clear();
	matches.clear();
	results_display->clear();
	results_display->create_item();
}

void FindInFilesResultsPanel::start_search() {
	_clear();

	status_label->set_text(TTRC("Searching..."));
	search_text_label->set_text(finder->get_search_text());
	search_text_label->set_tooltip_text(finder->get_search_text());
	// At least one character stays readable when the header is crowded.
	const int minimum_width = search_text_label->get_minimum_size().x + search_text_label->get_character_bounds(0).size.x;
	search_text_label->set_custom_minimum_size(Size2(minimum_width, 0));

	set_frame_enabled(true);
	progress_bar->set_visible(true);

	finder->start();

	// Also after a search that had nothing to do and has already finished.
	_set_search_buttons(true);
}

// Only one of the two is offered at a time.
void FindInFilesResultsPanel::_set_search_buttons(bool p_searching) {
	cancel_button->set_visible(p_searching);
	refresh_button->set_visible(!p_searching);
}

void FindInFilesResultsPanel::stop_search() {
	finder->stop();

	_set_search_buttons(false);
	progress_bar->set_visible(false);
	status_label->set_text("");
}

void FindInFilesResultsPanel::_on_finished() {
	progress_bar->set_visible(false);
	_set_search_buttons(false);
	_update_matches_text();
}

void FindInFilesResultsPanel::_on_result_selected() {
	TreeItem *row = results_display->get_selected();
	const HashMap<TreeItem *, Result>::Iterator found = matches.find(row);
	// The checkbox column only ticks. It does not open the file.
	if (!found || (results_display->get_selected_column() == 0 && with_replace)) {
		return;
	}
	const String path = row->get_parent()->get_metadata(0);
	const Result &result = found->value;
	emit_signal(CACHED_NAME("result_selected"), path, result.line_number, result.match.begin, result.match.end);
}

void FindInFilesResultsPanel::_on_item_edited() {
	TreeItem *row = results_display->get_selected();
	Color color = results_display->get_theme_color(SCENE_NAME(font_color));
	if (!row->is_checked(0)) {
		color.a *= 0.5;
	}
	row->set_custom_color(1, color);
}

void FindInFilesResultsPanel::_notification(int p_what) {
	switch (p_what) {
		case NOTIFICATION_FRAME: {
			progress_bar->set_as_ratio(finder->get_progress());
		} break;
		case NOTIFICATION_THEME_CHANGED: {
			_apply_theme();
		} break;
		case NOTIFICATION_TRANSLATION_CHANGED: {
			_retranslate();
		} break;
	}
}

MethodInfo find_in_files_result_signal() {
	return MethodInfo("result_selected",
			PropertyInfo(Variant::STRING, "path"),
			PropertyInfo(Variant::INT, "line_number"),
			PropertyInfo(Variant::INT, "begin"),
			PropertyInfo(Variant::INT, "end"));
}

void FindInFilesResultsPanel::register_members() {
	ADD_SIGNAL(find_in_files_result_signal());
	ADD_SIGNAL(MethodInfo("files_modified"));
}
