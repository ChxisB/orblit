/**************************************************************************/
/*  code_editor_settings.cpp                                              */

#include "core/object/callable_mp.h"
#include "editor/editor_node.h"
#include "editor/editor_string_names.h"
#include "editor/settings/editor_settings.h"
#include "editor/themes/editor_scale.h"
#include "editor/widgets/code_editor.h"
#include "scene/resources/font.h"
#include "scene/stage/timer.h"
#include "scene/ui/button.h"
#include "scene/ui/menu_button.h"
#include "scene/ui/rich_text_label.h"

namespace {

// A setting that the text edit takes as a plain on or off.
struct SwitchSetting {
	const char *key;
	void (CodeEdit::*setter)(bool);
};

constexpr SwitchSetting SWITCH_SETTINGS[] = {
	{ "text_editor/behavior/navigation/smooth_scrolling", &CodeEdit::set_smooth_scroll_enabled },
	{ "text_editor/appearance/whitespace/draw_tabs", &CodeEdit::set_draw_tabs },
	{ "text_editor/appearance/caret/highlight_all_occurrences", &CodeEdit::set_highlight_all_occurrences },
	{ "text_editor/completion/auto_brace_complete", &CodeEdit::set_auto_brace_completion_enabled },
	{ "text_editor/appearance/gutters/line_numbers_zero_padded", &CodeEdit::set_line_numbers_zero_padded },
	{ "text_editor/behavior/indent/auto_indent", &CodeEdit::set_auto_indent_enabled },
	{ "text_editor/appearance/lines/code_folding", &CodeEdit::set_draw_fold_gutter },
	{ "text_editor/behavior/navigation/use_custom_word_separators", &CodeEdit::set_use_custom_word_separators },
	{ "text_editor/appearance/caret/caret_blink", &CodeEdit::set_caret_blink_enabled },
	{ "text_editor/appearance/minimap/show_minimap", &CodeEdit::set_draw_minimap },
	{ "text_editor/behavior/general/empty_selection_clipboard", &CodeEdit::set_empty_selection_clipboard_enabled },
	{ "text_editor/behavior/navigation/drag_and_drop_selection", &CodeEdit::set_drag_and_drop_selection_enabled },
	{ "text_editor/appearance/lines/code_folding", &CodeEdit::set_line_folding_enabled },
	{ "text_editor/completion/put_callhint_tooltip_below_current_line", &CodeEdit::set_code_hint_draw_below },
	{ "text_editor/appearance/caret/highlight_current_line", &CodeEdit::set_highlight_current_line },
	{ "text_editor/behavior/indent/indent_wrapped_lines", &CodeEdit::set_indent_wrapped_lines },
	{ "text_editor/appearance/gutters/show_line_numbers", &CodeEdit::set_draw_line_numbers },
	{ "text_editor/behavior/navigation/scroll_past_end_of_file", &CodeEdit::set_scroll_past_end_of_file_enabled },
	{ "text_editor/appearance/whitespace/draw_spaces", &CodeEdit::set_draw_spaces },
	{ "text_editor/behavior/navigation/use_default_word_separators", &CodeEdit::set_use_default_word_separators },
};

// The settings with a number, a choice or a text.
void apply_value_settings(CodeEdit *in_edit) {
	in_edit->set_line_wrapping_mode((TextEdit::LineWrappingMode)GET_EDITOR_SETTING("text_editor/appearance/lines/word_wrap").operator int());
	in_edit->set_caret_blink_interval(GET_EDITOR_SETTING("text_editor/appearance/caret/caret_blink_interval"));
	in_edit->set_minimap_width((int)GET_EDITOR_SETTING("text_editor/appearance/minimap/minimap_width") * EDSCALE);
	in_edit->set_indent_size(GET_EDITOR_SETTING("text_editor/behavior/indent/size"));
	in_edit->set_caret_type((TextEdit::CaretType)GET_EDITOR_SETTING("text_editor/appearance/caret/type").operator int());
	in_edit->set_v_scroll_speed(GET_EDITOR_SETTING("text_editor/behavior/navigation/v_scroll_speed"));
	in_edit->set_autowrap_mode((TextSystem::AutowrapMode)GET_EDITOR_SETTING("text_editor/appearance/lines/autowrap_mode").operator int());
	in_edit->add_theme_constant_override("line_spacing", GET_EDITOR_SETTING("text_editor/appearance/whitespace/line_spacing"));
	in_edit->set_custom_word_separators(GET_EDITOR_SETTING("text_editor/behavior/navigation/custom_word_separators"));
}

// The vertical lines at the hard and the soft limit of the line length.
void apply_line_length_guidelines(CodeEdit *in_edit) {
	TypedArray<int> columns;
	if (GET_EDITOR_SETTING("text_editor/appearance/guidelines/show_line_length_guidelines")) {
		columns.append(GET_EDITOR_SETTING("text_editor/appearance/guidelines/line_length_guideline_hard_column"));
		const Variant soft_column = GET_EDITOR_SETTING("text_editor/appearance/guidelines/line_length_guideline_soft_column");
		// One line is enough when both limits are at the same column.
		if (soft_column != columns[0]) {
			columns.append(soft_column);
		}
	}
	in_edit->set_line_length_guidelines(columns);
}

// The status bar shows its text in the font of the source.
void style_status_text(Control *in_control, const Ref<Font> &in_font, int in_font_size) {
	in_control->begin_bulk_theme_override();
	in_control->add_theme_font_override(SCENE_NAME(font), in_font);
	in_control->add_theme_font_size_override(SCENE_NAME(font_size), in_font_size);
	in_control->end_bulk_theme_override();
}

void style_alert_button(Button *in_button, const Ref<Texture2D> &in_icon, const Color &in_color) {
	in_button->set_button_icon(in_icon);
	in_button->add_theme_color_override(SCENE_NAME(font_color), in_color);
}

} //namespace

void CodeTextEditor::fit_narrow_column() {
	narrow_column = true;
	text_editor->set_draw_minimap(false);
	text_editor->set_line_wrapping_mode(TextEdit::LINE_WRAPPING_BOUNDARY);
}

void CodeTextEditor::update_editor_settings() {
	completion_font_color = GET_EDITOR_SETTING("text_editor/theme/highlighting/completion_font_color");
	completion_comment_color = GET_EDITOR_SETTING("text_editor/theme/highlighting/comment_color");
	completion_string_color = GET_EDITOR_SETTING("text_editor/theme/highlighting/string_color");
	completion_doc_comment_color = GET_EDITOR_SETTING("text_editor/theme/highlighting/doc_comment_color");

	for (const SwitchSetting &setting : SWITCH_SETTINGS) {
		(text_editor->*setting.setter)(GET_EDITOR_SETTING(setting.key));
	}
	apply_value_settings(text_editor);
	if (narrow_column) {
		fit_narrow_column();
	}
	apply_line_length_guidelines(text_editor);
	set_indent_using_spaces(GET_EDITOR_SETTING("text_editor/behavior/indent/type"));

	// The delays of the timers in seconds.
	code_complete_enabled = GET_EDITOR_SETTING("text_editor/completion/code_complete_enabled");
	code_complete_timer->set_wait_time(GET_EDITOR_SETTING("text_editor/completion/code_complete_delay"));
	idle_time_with_errors = GET_EDITOR_SETTING("text_editor/completion/idle_parse_delay_with_errors_found");
	idle_time = GET_EDITOR_SETTING("text_editor/completion/idle_parse_delay");

	show_indent_guides = GET_EDITOR_SETTING("text_editor/appearance/guidelines/show_indent_guides");
	text_editor->queue_redraw();
	show_breadcrumbs = GET_EDITOR_SETTING("text_editor/appearance/breadcrumbs/show_breadcrumbs");
	_rebuild_breadcrumbs(breadcrumb_chain);

	set_zoom_factor(zoom_factor);
}

void CodeTextEditor::_update_text_editor_theme() {
	emit_signal(CACHED_NAME("load_theme_settings"));

	const Ref<Font> status_font = get_theme_font(CACHED_NAME("status_source"), EditorStringName(EditorFonts));
	const int status_font_size = get_theme_font_size(CACHED_NAME("status_source_size"), EditorStringName(EditorFonts));
	const Color error_color = get_theme_color(CACHED_NAME("error_color"), EditorStringName(Editor));
	const Color warning_color = get_theme_color(CACHED_NAME("warning_color"), EditorStringName(Editor));
	const Ref<StyleBox> empty_style = get_theme_stylebox(CACHED_NAME("normal"), CACHED_NAME("Label"));

	error->begin_bulk_theme_override();
	error->add_theme_style_override(CACHED_NAME("normal"), empty_style);
	error->add_theme_color_override(CACHED_NAME("default_color"), error_color);
	error->add_theme_font_override(CACHED_NAME("normal_font"), status_font);
	error->add_theme_font_size_override(CACHED_NAME("normal_font_size"), status_font_size);
	error->end_bulk_theme_override();

	style_alert_button(error_button, get_editor_theme_icon(CACHED_NAME("StatusError")), error_color);
	style_alert_button(warning_button, get_editor_theme_icon(CACHED_NAME("NodeWarning")), warning_color);

	for (int i = 0; i < status_bar->get_child_count(); i++) {
		Control *child = Object::cast_to<Control>(status_bar->get_child(i));
		if (child) {
			style_status_text(child, status_font, status_font_size);
		}
	}

	_update_font_ligatures();
	update_editor_settings();
	if (text_editor->get_code_completion_selected_index() != -1) {
		_complete_request();
	}
}

void CodeTextEditor::_update_font_ligatures() {
	const int ligature_mode = GET_EDITOR_SETTING("interface/editor/fonts/code_font_contextual_ligatures");
	const Ref<FontVariation> font = text_editor->get_theme_font(SCENE_NAME(font));
	if (font.is_null()) {
		return;
	}

	Dictionary features;
	switch (ligature_mode) {
		case 1: { // Disable ligatures.
			features[TS->name_to_tag("calt")] = 0;
		} break;
		case 2: { // Custom.
			for (const CodeEditorRules::TagSetting &setting : CodeEditorRules::parse_tag_settings(GET_EDITOR_SETTING("interface/editor/fonts/code_font_custom_opentype_features"))) {
				if (setting.has_value) {
					features[TS->name_to_tag(setting.tag)] = setting.value.to_int();
				} else {
					features[TS->name_to_tag(setting.tag)] = 1;
				}
			}
		} break;
		default: { // Enabled.
			features[TS->name_to_tag("calt")] = 1;
		} break;
	}
	font->set_opentype_features(features);

	Dictionary variations = font->get_variation_opentype();
	for (const CodeEditorRules::TagSetting &setting : CodeEditorRules::parse_tag_settings(GET_EDITOR_SETTING("interface/editor/fonts/code_font_custom_variations"))) {
		if (setting.has_value) {
			variations[TS->name_to_tag(setting.tag)] = setting.value.to_float();
		} else {
			variations[TS->name_to_tag(setting.tag)] = 1;
		}
	}
	font->set_variation_opentype(variations);
}

Color CodeTextEditor::_get_completion_color(const EditorLanguage::CompletionOption &in_option) const {
	if (!in_option.theme_color_name.is_empty() && GET_EDITOR_SETTING("text_editor/completion/colorize_suggestions")) {
		return get_theme_color(in_option.theme_color_name, CACHED_NAME("Editor"));
	}
	switch (CodeEditorRules::classify_completion_text(in_option.insert_text)) {
		case CodeEditorRules::CompletionText::STRING:
			return completion_string_color;
		case CodeEditorRules::CompletionText::DOC_COMMENT:
			return completion_doc_comment_color;
		case CodeEditorRules::CompletionText::COMMENT:
			return completion_comment_color;
		case CodeEditorRules::CompletionText::PLAIN:
			break;
	}
	return completion_font_color;
}

void CodeTextEditor::_complete_request() {
	List<EditorLanguage::CompletionOption> entries;
	bool forced = false;
	if (code_complete_func) {
		code_complete_func(code_complete_ud, text_editor->get_text_for_code_completion(), &entries, forced);
	}

	for (const EditorLanguage::CompletionOption &option : entries) {
		const Color color = _get_completion_color(option);
		text_editor->add_code_completion_option((CodeEdit::CodeCompletionKind)option.kind, option.display, option.insert_text, color, _get_completion_icon(option), option.default_value, option.location);
	}
	text_editor->update_code_completion_options(forced);
}

Ref<Texture2D> CodeTextEditor::_get_completion_icon(const EditorLanguage::CompletionOption &in_option) {
	using Kind = EditorLanguage::CompletionKind;
	if (in_option.kind == Kind::CLASS) {
		const String class_name = in_option.display.unquote();
		if (has_theme_icon(class_name, EditorStringName(EditorIcons))) {
			return get_editor_theme_icon(class_name);
		}
		const Ref<Texture2D> class_icon = EditorNode::get_singleton()->get_class_icon(class_name);
		return class_icon.is_valid() ? class_icon : get_editor_theme_icon(CACHED_NAME("Object"));
	}

	struct IconRow {
		Kind kind;
		StringName icon;
	};
	static const IconRow ICON_ROWS[] = {
		{ Kind::FUNCTION, StringName("MemberMethod", true) },
		{ Kind::KEYWORD, StringName("Keyword", true) },
		{ Kind::ENUM, StringName("Enum", true) },
		{ Kind::SIGNAL, StringName("MemberSignal", true) },
		{ Kind::FILE_PATH, StringName("File", true) },
		{ Kind::CONSTANT, StringName("MemberConstant", true) },
		{ Kind::VARIABLE, StringName("LocalVariable", true) },
		{ Kind::ENTITY_PATH, StringName("EntityPath", true) },
		{ Kind::PLAIN_TEXT, StringName("BoxMesh", true) },
		{ Kind::MEMBER_VARIABLE, StringName("MemberProperty", true) },
	};
	for (const IconRow &row : ICON_ROWS) {
		if (row.kind == in_option.kind) {
			return get_editor_theme_icon(row.icon);
		}
	}
	return get_editor_theme_icon(CACHED_NAME("String"));
}

void CodeTextEditor::_zoom_by_font_step(float in_direction) {
	const int font_size = text_editor->get_theme_font_size(SCENE_NAME(font_size));
	_zoom_to(CodeEditorRules::get_stepped_zoom(zoom_factor, font_size, in_direction * MAX(1.0f, EDSCALE)));
}

void CodeTextEditor::_zoom_to(float in_zoom_factor) {
	if (Math::is_equal_approx(zoom_factor, in_zoom_factor)) {
		return;
	}

	const float old_zoom_factor = zoom_factor;
	set_zoom_factor(in_zoom_factor);
	if (old_zoom_factor != zoom_factor) {
		emit_signal(CACHED_NAME("zoomed"), zoom_factor);
	}
}

void CodeTextEditor::_zoom_popup_id_pressed(int in_idx_arg) {
	_zoom_to(zoom_button->get_popup()->get_item_metadata(in_idx_arg));
}

void CodeTextEditor::set_zoom_factor(float in_zoom_factor) {
	zoom_factor = CodeEditorRules::clamp_zoom(in_zoom_factor);
	zoom_button->set_text(itos(Math::round(zoom_factor * 100)) + " %");

	const int neutral_font_size = int(GET_EDITOR_SETTING("interface/editor/fonts/code_font_size")) * EDSCALE;
	text_editor->add_theme_font_size_override(SCENE_NAME(font_size), CodeEditorRules::get_zoomed_font_size(neutral_font_size, zoom_factor));
}

float CodeTextEditor::get_zoom_factor() {
	return zoom_factor;
}
