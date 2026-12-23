/**************************************************************************/
/*  script_text_editor_theme.cpp                                          */

#include "editor/editor_node.h"
#include "editor/editor_string_names.h"
#include "editor/script/script_text_editor.h"
#include "editor/script/script_text_editor_rules.h"
#include "editor/settings/editor_settings.h"
#include "scene/resources/style_box_flat.h"

static void recolor_background(CodeEdit *in_edit, int in_line, const Color &in_old, const Color &in_new) {
	if (in_edit->get_line_background_color(in_line) == in_old) {
		in_edit->set_line_background_color(in_line, in_new);
	}
}

// Closing a delimiter by itself needs a pair for the auto completion of brackets, unless a pair
// for the same opening text exists already.
static void complete_brace_pair(CodeEdit *in_edit, const ScriptTextRules::Delimiter &in_delimiter) {
	if (in_delimiter.close.is_empty() || in_edit->has_auto_brace_completion_open_key(in_delimiter.open)) {
		return;
	}
	in_edit->add_auto_brace_completion_pair(in_delimiter.open, in_delimiter.close);
}

static void add_comment_delimiters(CodeEdit *in_edit, const Vector<String> &in_texts) {
	for (const String &text : in_texts) {
		const ScriptTextRules::Delimiter delimiter = ScriptTextRules::split_delimiter(text);
		in_edit->add_comment_delimiter(delimiter.open, delimiter.close, delimiter.close.is_empty());
		complete_brace_pair(in_edit, delimiter);
	}
}

void ScriptTextEditor::_adopt_line_colors() {
	const Color warning = GET_EDITOR_SETTING("text_editor/theme/highlighting/warning_color");
	const Color marked = GET_EDITOR_SETTING("text_editor/theme/highlighting/mark_color");
	const Color safe = GET_EDITOR_SETTING("text_editor/theme/highlighting/safe_line_number_color");
	const Color folded = GET_EDITOR_SETTING("text_editor/theme/highlighting/folded_code_region_color");

	const bool safe_changed = safe != palette.safe_number;
	if (!safe_changed && warning == palette.warning_line && marked == palette.marked_line && folded == palette.folded_region) {
		return;
	}

	CodeEdit *edit = _edit();
	palette.safe_number = safe;
	for (int line = 0; line < edit->get_line_count(); line++) {
		recolor_background(edit, line, palette.warning_line, warning);
		recolor_background(edit, line, palette.marked_line, marked);
		if (safe_changed && edit->get_line_gutter_item_color(line, line_number_gutter) != palette.number) {
			edit->set_line_gutter_item_color(line, line_number_gutter, palette.safe_number);
		}
		recolor_background(edit, line, palette.folded_region, folded);
	}
	palette.warning_line = warning;
	palette.marked_line = marked;
	palette.folded_region = folded;
}

void ScriptTextEditor::_adopt_underline_colors() {
	CodeEdit *edit = _edit();
	const Color warning = GET_EDITOR_SETTING("text_editor/theme/highlighting/warning_underline_color");
	const Color error = GET_EDITOR_SETTING("text_editor/theme/highlighting/error_underline_color");

	if (warning != palette.warning_underline) {
		edit->update_underline_color(palette.warning_underline, warning);
		palette.warning_underline = warning;
	}
	if (error != palette.error_underline) {
		edit->update_underline_color(palette.error_underline, error);
		palette.error_underline = error;
	}
}

void ScriptTextEditor::_style_drag_info() {
	Ref<StyleBoxFlat> box = drag_info_label->get_theme_stylebox(CoreStringName(normal));
	box->set_bg_color(GET_EDITOR_SETTING("text_editor/theme/highlighting/completion_background_color"));
	Color text_color = GET_EDITOR_SETTING("text_editor/theme/highlighting/text_color");
	text_color.a = 0.5f;
	box->set_border_color(text_color);
	text_color.a = 0.7f;
	drag_info_label->add_theme_color_override(SCENE_NAME(font_color), text_color);
}

void ScriptTextEditor::_load_theme_settings() {
	if (!editor_enabled) {
		return;
	}
	_adopt_line_colors();
	_adopt_underline_colors();
	_style_drag_info();

	theme_loaded = true;
	const Ref<Script> script = edited_res;
	if (script.is_valid()) {
		_set_theme_for_script();
	}
}

void ScriptTextEditor::_set_theme_for_script() {
	if (!theme_loaded) {
		return;
	}
	CodeEdit *edit = _edit();
	edit->get_syntax_highlighter()->update_cache();

	const Ref<Script> script = edited_res;
	ScriptLanguage *language = script->get_language();
	edit->clear_string_delimiters();
	for (const String &text : language->get_string_delimiters()) {
		const ScriptTextRules::Delimiter delimiter = ScriptTextRules::split_delimiter(text);
		if (!edit->has_string_delimiter(delimiter.open)) {
			edit->add_string_delimiter(delimiter.open, delimiter.close, delimiter.close.is_empty());
		}
		complete_brace_pair(edit, delimiter);
	}

	edit->clear_comment_delimiters();
	add_comment_delimiters(edit, language->get_comment_delimiters());
	add_comment_delimiters(edit, language->get_doc_comment_delimiters());
}

Ref<Texture2D> ScriptTextEditor::get_theme_icon() {
	const Ref<Script> script = edited_res;
	const String class_name = script->get_class();
	const bool built_in = script->is_built_in();

	if (Control *parent = get_parent_control()) {
		const String specific = built_in ? class_name + "Internal" : class_name;
		if (parent->has_theme_icon(specific, EditorStringName(EditorIcons))) {
			return parent->get_editor_theme_icon(specific);
		}
		if (parent->has_theme_icon(class_name, EditorStringName(EditorIcons))) {
			return parent->get_editor_theme_icon(class_name);
		}
	}

	EditorData &editor_data = EditorNode::get_editor_data();
	if (built_in) {
		const Ref<Texture2D> internal_icon = editor_data.extension_class_get_icon(class_name + "Internal");
		if (internal_icon.is_valid()) {
			return internal_icon;
		}
	}
	return editor_data.extension_class_get_icon(class_name);
}
