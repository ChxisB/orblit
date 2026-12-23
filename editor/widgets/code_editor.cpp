/**************************************************************************/
/*  code_editor.cpp                                                       */

#include "code_editor.h"

#include "core/object/callable_mp.h"
#include "core/object/class_registry.h"
#include "core/os/keyboard.h"
#include "editor/editor_string_names.h"
#include "editor/settings/editor_settings.h"
#include "editor/themes/editor_scale.h"
#include "editor/widgets/code_snippet_tool.h"
#include "editor/widgets/indent_guides.h"
#include "scene/resources/font.h"
#include "scene/stage/timer.h"
#include "scene/ui/button.h"
#include "scene/ui/label.h"
#include "scene/ui/menu_button.h"
#include "scene/ui/rich_text_label.h"

// The shortcuts that move or copy lines are answered here, before the text edit sees the key.
// A shortcut that was handled later would be taken by another action.
void CodeTextEditor::input(const Ref<InputEvent> &event) {
	RETURN_IF(event.is_null());

	const Ref<InputEventKey> key_event = event;
	if (key_event.is_null() || !key_event->is_pressed()) {
		return;
	}
	if (!text_editor->has_focus()) {
		_forward_find_shortcut(key_event);
		return;
	}

	struct LineShortcut {
		const char *name;
		void (*action)(CodeEdit *);
	};
	static constexpr LineShortcut LINE_SHORTCUTS[] = {
		{ "script_text_editor/move_up", [](CodeEdit *in_edit) { in_edit->move_lines_up(); } },
		{ "script_text_editor/move_down", [](CodeEdit *in_edit) { in_edit->move_lines_down(); } },
		{ "script_text_editor/delete_line", [](CodeEdit *in_edit) { in_edit->delete_lines(); } },
		{ "script_text_editor/join_lines", [](CodeEdit *in_edit) { in_edit->join_lines(); } },
		{ "script_text_editor/duplicate_selection", [](CodeEdit *in_edit) { in_edit->duplicate_selection(); } },
		{ "script_text_editor/duplicate_lines", [](CodeEdit *in_edit) { in_edit->duplicate_lines(); } },
	};
	for (const LineShortcut &shortcut : LINE_SHORTCUTS) {
		if (ED_IS_SHORTCUT(shortcut.name, key_event)) {
			shortcut.action(text_editor);
			accept_event();
			return;
		}
	}
}

// The find bar keeps the focus while the user steps through the matches with the keys.
void CodeTextEditor::_forward_find_shortcut(const Ref<InputEventKey> &in_key) {
	if (!find_replace_bar || !find_replace_bar->is_visible()) {
		return;
	}
	if (!find_replace_bar->has_focus()) {
		Control *focus_owner = get_viewport()->gui_get_focus_owner();
		if (!focus_owner || !find_replace_bar->is_ancestor_of(focus_owner)) {
			return;
		}
	}

	if (ED_IS_SHORTCUT("script_text_editor/find_next", in_key)) {
		find_replace_bar->search_next();
		accept_event();
	} else if (ED_IS_SHORTCUT("script_text_editor/find_previous", in_key)) {
		find_replace_bar->search_prev();
		accept_event();
	}
}

// +1 for an event that zooms in, -1 for one that zooms out and 0 for any other.
static float get_zoom_direction(const Ref<InputEvent> &in_event) {
	const Ref<InputEventMouseButton> wheel = in_event;
	if (wheel.is_valid() && wheel->is_pressed() && wheel->is_command_or_control_pressed()) {
		if (wheel->get_button_index() == MouseButton::WHEEL_UP) {
			return 1.0f;
		}
		return wheel->get_button_index() == MouseButton::WHEEL_DOWN ? -1.0f : 0.0f;
	}

	const Ref<InputEventKey> key = in_event;
	if (key.is_null() || !key->is_pressed()) {
		return 0.0f;
	}
	if (ED_IS_SHORTCUT("script_editor/zoom_in", in_event)) {
		return 1.0f;
	}
	return ED_IS_SHORTCUT("script_editor/zoom_out", in_event) ? -1.0f : 0.0f;
}

void CodeTextEditor::_text_editor_gui_input(const Ref<InputEvent> &in_event) {
	const Ref<InputEventKey> key = in_event;
	if (key.is_valid() && snippet_tool->handle_key(key)) {
		accept_event();
		return;
	}

	const float direction = get_zoom_direction(in_event);
	if (direction != 0.0f) {
		_zoom_by_font_step(direction);
		accept_event();
		return;
	}

#ifndef ANDROID_ENABLED
	const Ref<InputEventMagnifyGesture> magnify_gesture = in_event;
	if (magnify_gesture.is_valid()) {
		// A pinch reports a large factor for a small move, the fourth root tames it.
		_zoom_to(zoom_factor * std::pow(magnify_gesture->get_factor(), 0.25f));
		accept_event();
		return;
	}
#endif

	if (key.is_valid() && key->is_pressed() && ED_IS_SHORTCUT("script_editor/reset_zoom", in_event)) {
		_zoom_to(1);
		accept_event();
	}
}

void CodeTextEditor::_line_col_changed() {
	const int caret_line = text_editor->get_caret_line();
	if (!code_complete_timer->is_stopped() && code_complete_timer_line != caret_line) {
		code_complete_timer->stop();
	}

	const Point2i shown = get_pos_for_display(Point2i(caret_line, text_editor->get_caret_column()));
	line_and_col_button->set_text(CodeEditorRules::format_line_column(shown));

	if (!find_replace_bar) {
		return;
	}
	if (!find_replace_bar->line_col_changed_for_result) {
		find_replace_bar->needs_to_count_results = true;
	}
	find_replace_bar->line_col_changed_for_result = false;
}

void CodeTextEditor::_text_changed() {
	if (find_replace_bar) {
		find_replace_bar->needs_to_count_results = true;
	}
	if (code_complete_enabled && text_editor->is_insert_text_operation()) {
		code_complete_timer_line = text_editor->get_caret_line();
		code_complete_timer->start();
	}
	idle->start();
}

void CodeTextEditor::_code_complete_timer_timeout() {
	if (is_visible_in_stage()) {
		text_editor->request_code_completion();
	}
}

void CodeTextEditor::set_find_replace_bar(FindReplaceBar *in_bar) {
	if (find_replace_bar) {
		return;
	}
	find_replace_bar = in_bar;
	find_replace_bar->set_text_edit(this);
}

void CodeTextEditor::remove_find_replace_bar() {
	find_replace_bar = nullptr;
}

void CodeTextEditor::set_error(const String &in_error_arg) {
	error->set_text(in_error_arg);
	_update_error_content_height();
	error->set_default_cursor_shape(in_error_arg.is_empty() ? CURSOR_ARROW : CURSOR_POINTING_HAND);
}

void CodeTextEditor::_update_error_content_height() {
	// The label shows at most three lines, the rest scrolls.
	constexpr int MAX_SHOWN_LINES = 3;
	float margin_height = 0;
	const Ref<StyleBox> style = error->get_theme_stylebox(CoreStringName(normal));
	if (style.is_valid()) {
		margin_height += style->get_content_margin(SIDE_TOP) + style->get_content_margin(SIDE_BOTTOM);
	}

	float max_height = margin_height;
	const int shown_lines = MIN(MAX_SHOWN_LINES, error->get_line_count());
	for (int i = 0; i < shown_lines; i++) {
		max_height += error->get_line_height(i);
	}
	const float content_height = margin_height + error->get_content_height();
	error->set_custom_minimum_size(Size2(0, CLAMP(content_height, 0, max_height)));
}

void CodeTextEditor::set_error_pos(int in_line, int in_column) {
	error_line = in_line;
	error_column = in_column;
}

Point2i CodeTextEditor::get_error_pos() const {
	return Point2i(error_line, error_column);
}

Point2i CodeTextEditor::get_pos_for_display(Point2i in_internal_position) const {
	const String line_text = text_editor->get_line(in_internal_position.x);
	const int column = CodeEditorRules::get_display_column(line_text, in_internal_position.y, text_editor->get_indent_size());
	return Point2i(in_internal_position.x + 1, column + 1);
}

void CodeTextEditor::_text_changed_idle_timeout() {
	emit_signal(CACHED_NAME("validate_script"));
}

void CodeTextEditor::validate_script() {
	idle->start();
}

void CodeTextEditor::_set_show_errors_panel(bool in_show) {
	is_errors_panel_opened = in_show;
	emit_signal(CACHED_NAME("show_errors_panel"), in_show);
}

void CodeTextEditor::_set_show_warnings_panel(bool in_show) {
	is_warnings_panel_opened = in_show;
	emit_signal(CACHED_NAME("show_warnings_panel"), in_show);
}

// The two panels share the space, opening one closes the other.
void CodeTextEditor::_error_button_pressed() {
	_set_show_errors_panel(!is_errors_panel_opened);
	_set_show_warnings_panel(false);
}

void CodeTextEditor::_warning_button_pressed() {
	_set_show_warnings_panel(!is_warnings_panel_opened);
	_set_show_errors_panel(false);
}

void CodeTextEditor::_error_pressed(const Ref<InputEvent> &in_event) {
	const Ref<InputEventMouseButton> click = in_event;
	const bool left_click = click.is_valid() && click->is_pressed() && click->get_button_index() == MouseButton::LEFT;
	if (left_click && !error->get_text().is_empty()) {
		goto_line_centered(error_line, error_column);
	}
}

void CodeTextEditor::set_error_count(int in_error_count) {
	error_button->set_text(itos(in_error_count));
	error_button->set_visible(in_error_count > 0);
	if (in_error_count <= 0) {
		_set_show_errors_panel(false);
		idle->set_wait_time(idle_time);
		return;
	}
	idle->set_wait_time(idle_time_with_errors); // Parsing should happen sooner.
}

void CodeTextEditor::set_warning_count(int in_warning_count) {
	warning_button->set_text(itos(in_warning_count));
	warning_button->set_visible(in_warning_count > 0);
	if (in_warning_count == 0) {
		_set_show_warnings_panel(false);
	}
}

static String get_zoom_tooltip() {
	return TTR("Zoom Factor") + "\n" +
			// TRANSLATORS: The placeholders are keyboard shortcuts. The first one is in the form of "Ctrl+"/"Cmd+".
			vformat(TTR("%s+Mouse Wheel, %s/%s: Finetune\n%s: Reset"), keycode_get_string((Key)KeyModifierMask::CMD_OR_CTRL), ED_GET_SHORTCUT("script_editor/zoom_in")->get_as_text(), ED_GET_SHORTCUT("script_editor/zoom_out")->get_as_text(), ED_GET_SHORTCUT("script_editor/reset_zoom")->get_as_text());
}

void CodeTextEditor::_notification(int in_what) {
	switch (in_what) {
		case NOTIFICATION_START: {
			set_error_count(0);
			set_warning_count(0);
		} break;

		case NOTIFICATION_THEME_CHANGED: {
			_update_text_editor_theme();
		} break;

		case NOTIFICATION_TRANSLATION_CHANGED: {
			set_indent_using_spaces(text_editor->is_indent_using_spaces());
			zoom_button->set_tooltip_text(get_zoom_tooltip());
		} break;

		case NOTIFICATION_VISIBILITY_CHANGED: {
			set_input_enabled(is_visible_in_stage());
		} break;

		case NOTIFICATION_PREDELETE: {
			if (find_replace_bar) {
				find_replace_bar->set_text_edit(nullptr);
			}
		} break;
	}
}

void CodeTextEditor::_show_goto_popup_request() {
	emit_signal("show_goto_popup");
}

void CodeTextEditor::_emit_request_save_new_history() {
	emit_signal(CACHED_NAME("_request_save_new_history"));
}

void CodeTextEditor::register_members() {
	ADD_SIGNAL(MethodInfo("validate_script"));
	ADD_SIGNAL(MethodInfo("load_theme_settings"));
	ADD_SIGNAL(MethodInfo("show_errors_panel"));
	ADD_SIGNAL(MethodInfo("show_warnings_panel"));
	ADD_SIGNAL(MethodInfo("show_goto_popup"));
	ADD_SIGNAL(MethodInfo("navigation_preview_ended"));
	ADD_SIGNAL(MethodInfo("zoomed", PropertyInfo(Variant::FLOAT, "zoom_factor")));
	ADD_SIGNAL(MethodInfo("_request_save_new_history", PropertyInfo(Variant::DICTIONARY, "state")));
}

void CodeTextEditor::set_code_complete_func(CodeTextEditorCodeCompleteFunc in_code_complete_func, void *in_ud) {
	code_complete_func = in_code_complete_func;
	code_complete_ud = in_ud;
}

void CodeTextEditor::_queue_symbols_update() {
	if (is_inside_stage()) {
		symbols_timer->start();
	} else {
		_update_symbols();
	}
}

void CodeTextEditor::_update_symbols() {
	symbols = CodeSymbols::scan(text_editor->get_text());
	_rebuild_breadcrumbs(CodeSymbols::get_chain(symbols, text_editor->get_caret_line()));
}

void CodeTextEditor::_update_breadcrumbs() {
	const Vector<int> chain = CodeSymbols::get_chain(symbols, text_editor->get_caret_line());
	if (chain != breadcrumb_chain) {
		_rebuild_breadcrumbs(chain);
	}
}

void CodeTextEditor::_add_crumb(const String &in_text, int in_line) {
	Button *crumb = heap_new(Button(in_text));
	crumb->set_flat(true);
	crumb->set_focus_mode(FOCUS_NONE);
	crumb->set_auto_translate_mode(AUTO_TRANSLATE_MODE_DISABLED);
	crumb->add_theme_font_size_override(SCENE_NAME(font_size), get_theme_font_size(CACHED_NAME("status_source_size"), EditorStringName(EditorFonts)));
	crumb->connect(SCENE_NAME(pressed), member_callable(this, &CodeTextEditor::goto_line_centered).bind(in_line, 0));
	breadcrumb_bar->add_child(crumb);
}

void CodeTextEditor::_rebuild_breadcrumbs(const Vector<int> &in_chain) {
	breadcrumb_chain = in_chain;
	for (int i = breadcrumb_bar->get_child_count() - 1; i >= 0; i--) {
		Entity *child = breadcrumb_bar->get_child(i);
		breadcrumb_bar->remove_child(child);
		child->queue_destroy();
	}
	breadcrumb_bar->set_visible(show_breadcrumbs && !symbols.is_empty());
	for (int i = 0; i < in_chain.size(); i++) {
		if (i > 0) {
			Label *separator = heap_new(Label(U"\u203A"));
			separator->set_modulate(Color(1, 1, 1, 0.5));
			breadcrumb_bar->add_child(separator);
		}
		_add_crumb(symbols[in_chain[i]].name, symbols[in_chain[i]].line);
	}
}

// Lines past the screen edge that are read so a blank line there still gets its depth.
// shortcut: a blank run longer than this is cut at the edge, so its guides may end early.
static constexpr int INDENT_GUIDE_CONTEXT_LINES = 100;

void CodeTextEditor::_draw_indent_guides() {
	if (!show_indent_guides) {
		return;
	}
	const int first = MAX(0, text_editor->get_first_visible_line() - INDENT_GUIDE_CONTEXT_LINES);
	const int last = MIN(text_editor->get_line_count() - 1, text_editor->get_last_full_visible_line() + INDENT_GUIDE_CONTEXT_LINES);
	Vector<int> indents;
	for (int line = first; line <= last; line++) {
		const bool blank = text_editor->get_first_non_whitespace_column(line) >= text_editor->get_line(line).length();
		indents.push_back(blank ? -1 : text_editor->get_indent_level(line));
	}
	const Vector<int> depths = IndentGuides::get_depths(indents, text_editor->get_indent_size());
	const IndentGuides::Span active = IndentGuides::get_active_span(depths, text_editor->get_caret_line() - first);

	const Ref<Font> font = text_editor->get_theme_font(SCENE_NAME(font));
	const float unit_width = text_editor->get_indent_size() * font->get_char_size(' ', text_editor->get_theme_font_size(SCENE_NAME(font_size))).width;
	const float left = text_editor->get_total_gutter_width();
	const float origin = left + text_editor->get_line_start_margin() - text_editor->get_h_scroll();
	Color color = text_editor->get_theme_color(SCENE_NAME(font_color));
	color.a = 0.15;
	Color active_color = color;
	active_color.a = 0.4;

	for (int i = 0; i < depths.size(); i++) {
		const int line = first + i;
		// A line hidden by a fold or off screen has no position.
		const Rect2i row = text_editor->get_rect_at_line_column(line, text_editor->get_first_non_whitespace_column(line));
		if (row.position.x == -1) {
			continue;
		}
		const float top = row.position.y;
		const float bottom = top + text_editor->get_line_height() * (text_editor->get_line_wrap_count(line) + 1);
		for (int level = 0; level < depths[i]; level++) {
			const float x = origin + level * unit_width;
			const bool is_active = level == active.level && i >= active.first && i <= active.last;
			if (x >= left) {
				text_editor->draw_line(Point2(x, top), Point2(x, bottom), is_active ? active_color : color, (is_active ? 2 : 1) * EDSCALE);
			}
		}
	}
}
