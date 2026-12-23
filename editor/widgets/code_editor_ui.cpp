/**************************************************************************/
/*  code_editor_ui.cpp                                                    */

#include "core/object/callable_mp.h"
#include "core/os/keyboard.h"
#include "editor/settings/editor_settings.h"
#include "editor/themes/editor_scale.h"
#include "editor/widgets/code_editor.h"
#include "editor/widgets/code_snippet_tool.h"
#include "scene/stage/timer.h"
#include "scene/ui/button.h"
#include "scene/ui/label.h"
#include "scene/ui/menu_button.h"
#include "scene/ui/rich_text_label.h"
#include "scene/ui/separator.h"

// The zoom steps of the menu in the status bar.
static constexpr float ZOOM_FACTOR_PRESETS[8] = { 0.5f, 0.75f, 0.9f, 1.0f, 1.1f, 1.25f, 1.5f, 2.0f };

// A flat button of the status bar that opens the panel of the errors or of the warnings.
static Button *make_panel_button(HBoxContainer *in_bar, const char *in_tooltip, const Callable &in_pressed) {
	Button *button = heap_new(Button);
	button->set_flat(true);
	in_bar->add_child(button);
	button->set_v_size_flags(Control::SIZE_EXPAND | Control::SIZE_SHRINK_CENTER);
	button->set_default_cursor_shape(Control::CURSOR_POINTING_HAND);
	button->connect(SCENE_NAME(pressed), in_pressed);
	button->set_tooltip_text(in_tooltip);
	return button;
}

void CodeTextEditor::_build_zoom_menu() {
	zoom_button = heap_new(MenuButton);
	status_bar->add_child(zoom_button);
	zoom_button->set_flat(false);
	zoom_button->set_theme_type_variation("FlatMenuButton");
	zoom_button->set_v_size_flags(SIZE_EXPAND | SIZE_SHRINK_CENTER);
	zoom_button->set_text("100 %");
	zoom_button->set_accessibility_name(TTRC("Zoom Factor"));

	PopupMenu *menu = zoom_button->get_popup();
	for (int i = 0; i < (int)std_size(ZOOM_FACTOR_PRESETS); i++) {
		menu->add_item(itos(Math::round(ZOOM_FACTOR_PRESETS[i] * 100)) + " %");
		menu->set_item_metadata(i, ZOOM_FACTOR_PRESETS[i]);
	}
	menu->connect(SCENE_NAME(id_pressed), member_callable(this, &CodeTextEditor::_zoom_popup_id_pressed));
}

void CodeTextEditor::_build_status_bar() {
	error = heap_new(RichTextLabel);
	error->set_use_bbcode(true);
	error->set_selection_enabled(true);
	error->set_context_menu_enabled(true);
	error->set_auto_translate_mode(AUTO_TRANSLATE_MODE_DISABLED);
	error->set_h_size_flags(SIZE_EXPAND_FILL);
	error->set_v_size_flags(SIZE_SHRINK_CENTER);
	error->connect(SCENE_NAME(gui_input), member_callable(this, &CodeTextEditor::_error_pressed));
	error->connect(SCENE_NAME(resized), member_callable(this, &CodeTextEditor::_update_error_content_height));
	status_bar->add_child(error);

	error_button = make_panel_button(status_bar, TTRC("Errors"), member_callable(this, &CodeTextEditor::_error_button_pressed));
	warning_button = make_panel_button(status_bar, TTRC("Warnings"), member_callable(this, &CodeTextEditor::_warning_button_pressed));

	status_bar->add_child(heap_new(VSeparator));
	_build_zoom_menu();
	status_bar->add_child(heap_new(VSeparator));

	line_and_col_button = heap_new(Button);
	line_and_col_button->set_theme_type_variation("FlatMenuButton");
	line_and_col_button->set_v_size_flags(SIZE_EXPAND | SIZE_SHRINK_CENTER);
	line_and_col_button->set_auto_translate_mode(AUTO_TRANSLATE_MODE_DISABLED);
	line_and_col_button->set_tooltip_auto_translate_mode(AUTO_TRANSLATE_MODE_ALWAYS);
	line_and_col_button->set_tooltip_text(TTRC("Line and column numbers."));
	line_and_col_button->set_accessibility_name(TTRC("Line and column numbers."));
	line_and_col_button->connect(SCENE_NAME(pressed), member_callable(this, &CodeTextEditor::_show_goto_popup_request));
	line_and_col_button->set_shortcut(ED_GET_SHORTCUT("script_text_editor/goto_line"));
	line_and_col_button->set_shortcut_context(this);
	status_bar->add_child(line_and_col_button);

	status_bar->add_child(heap_new(VSeparator));

	indentation_txt = heap_new(Label);
	status_bar->add_child(indentation_txt);
	indentation_txt->set_v_size_flags(SIZE_EXPAND | SIZE_SHRINK_CENTER);
	indentation_txt->set_auto_translate_mode(AUTO_TRANSLATE_MODE_DISABLED);
	indentation_txt->set_tooltip_auto_translate_mode(AUTO_TRANSLATE_MODE_ALWAYS);
	indentation_txt->set_tooltip_text(TTRC("Indentation"));
	indentation_txt->set_accessibility_name(TTRC("Indentation"));
	indentation_txt->set_focus_mode(FOCUS_ACCESSIBILITY);
	indentation_txt->set_mouse_filter(MOUSE_FILTER_STOP);
}

void CodeTextEditor::_connect_text_signals() {
	// The order inside one signal is the order the slots run in.
	struct Link {
		Object *source;
		StringName signal;
		Callable target;
	};
	const Link links[] = {
		{ text_editor, SCENE_NAME(gui_input), member_callable(this, &CodeTextEditor::_text_editor_gui_input) },
		{ text_editor, SCENE_NAME(draw), member_callable(this, &CodeTextEditor::_draw_indent_guides) },
		{ text_editor, "caret_changed", member_callable(this, &CodeTextEditor::_line_col_changed) },
		{ text_editor, "caret_changed", member_callable(this, &CodeTextEditor::_update_breadcrumbs) },
		{ text_editor, "text_set", member_callable(this, &CodeTextEditor::_queue_symbols_update) },
		{ text_editor, SCENE_NAME(text_changed), member_callable(this, &CodeTextEditor::_queue_symbols_update) },
		{ symbols_timer, "timeout", member_callable(this, &CodeTextEditor::_update_symbols) },
		{ text_editor, SCENE_NAME(text_changed), member_callable(this, &CodeTextEditor::_text_changed) },
		{ text_editor, "code_completion_requested", member_callable(this, &CodeTextEditor::_complete_request) },
		{ idle, "timeout", member_callable(this, &CodeTextEditor::_text_changed_idle_timeout) },
		{ code_complete_timer, "timeout", member_callable(this, &CodeTextEditor::_code_complete_timer_timeout) },
	};
	for (const Link &link : links) {
		link.source->connect(link.signal, link.target);
	}

	const TypedArray<String> prefixes = { ".", ",", "(", "=", "$", "@", "\"", "\'" };
	text_editor->set_code_completion_prefixes(prefixes);
}

CodeTextEditor::CodeTextEditor() {
	code_complete_func = nullptr;
	ED_SHORTCUT("script_editor/zoom_in", TTRC("Zoom In"), KeyModifierMask::CMD_OR_CTRL | Key::EQUAL);
	ED_SHORTCUT("script_editor/zoom_out", TTRC("Zoom Out"), KeyModifierMask::CMD_OR_CTRL | Key::MINUS);
	ED_SHORTCUT_ARRAY("script_editor/reset_zoom", TTRC("Reset Zoom"),
			{ int32_t(KeyModifierMask::CMD_OR_CTRL | Key::KEY_0), int32_t(KeyModifierMask::CMD_OR_CTRL | Key::KP_0) });

	breadcrumb_bar = heap_new(HBoxContainer);
	breadcrumb_bar->set_clip_contents(true);
	breadcrumb_bar->hide();
	add_child(breadcrumb_bar);

	symbols_timer = heap_new(Timer);
	symbols_timer->set_one_shot(true);
	symbols_timer->set_wait_time(0.3);
	add_child(symbols_timer);

	text_editor = heap_new(CodeEdit);
	add_child(text_editor);
	snippet_tool = heap_new(CodeSnippetTool(text_editor));
	add_child(snippet_tool);
	text_editor->set_v_size_flags(SIZE_EXPAND_FILL);
	text_editor->set_structured_text_bidi_override(TextSystem::STRUCTURED_TEXT_SOURCE_CODE);
	text_editor->set_draw_bookmarks_gutter(true);
	text_editor->set_virtual_keyboard_show_on_focus(false);
	text_editor->set_draw_line_numbers(true);
	text_editor->set_highlight_matching_braces_enabled(true);
	text_editor->set_auto_indent_enabled(true);
	text_editor->set_deselect_on_focus_loss_enabled(false);

	status_bar = heap_new(HBoxContainer);
	add_child(status_bar);
	status_bar->set_h_size_flags(SIZE_EXPAND_FILL);
	status_bar->set_custom_minimum_size(Size2(0, 24 * EDSCALE)); // Adjust for the height of the warning icon.

	// One shot timers: the first parses the text when the typing stops, the second asks for completion.
	idle = heap_new(Timer);
	idle->set_one_shot(true);
	add_child(idle);
	code_complete_enabled = GET_EDITOR_SETTING("text_editor/completion/code_complete_enabled");
	code_complete_timer = heap_new(Timer);
	code_complete_timer->set_one_shot(true);
	add_child(code_complete_timer);

	error_line = 0;
	error_column = 0;
	_build_status_bar();
	_connect_text_signals();
}
