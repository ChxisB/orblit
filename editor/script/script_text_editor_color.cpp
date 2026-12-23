/**************************************************************************/
/*  script_text_editor_color.cpp                                          */

#include "core/object/callable_mp.h"
#include "editor/editor_node.h"
#include "editor/script/script_text_editor.h"
#include "editor/script/script_text_editor_color_rules.h"
#include "editor/settings/editor_settings.h"
#include "scene/ui/color_picker.h"
#include "scene/ui/grid_container.h"
#include "scene/ui/option_button.h"
#include "systems/rendering/rendering_system.h"

bool ScriptTextEditor::_is_valid_color_info(const Dictionary &in_info) {
	if (in_info.get_valid("color").get_type() != Variant::COLOR) {
		return false;
	}
	return in_info.get_valid("color_end").is_num() && in_info.get_valid("color_mode").is_num();
}

Array ScriptTextEditor::_inline_object_parse(const String &in_text) {
	Array infos;
	const Ref<Script> script = edited_res;
	if (script.is_null()) {
		return infos;
	}
	for (const ScriptColorRules::Literal &literal : ScriptColorRules::find_literals(in_text)) {
		Dictionary info;
		info["column"] = literal.column;
		info["width_ratio"] = 1.0;
		info["color"] = literal.color;
		info["color_mode"] = int(literal.form);
		info["color_end"] = literal.last_column;
		infos.push_back(info);
	}
	return infos;
}

void ScriptTextEditor::_inline_object_draw(const Dictionary &in_info, const Rect2 &in_rect_arg) {
	if (!_is_valid_color_info(in_info)) {
		return;
	}
	if (inline_color.checker.is_null()) {
		inline_color.checker = inline_color.picker->get_theme_icon("sample_bg", "ColorPicker");
	}
	const Rect2 swatch = in_rect_arg.grow(-4);
	const RID canvas = _edit()->get_text_canvas_item();
	RS::get_singleton()->canvas_item_add_rect(canvas, in_rect_arg.grow(-3), Color(1, 1, 1));
	inline_color.checker->draw_rect(canvas, swatch);
	RS::get_singleton()->canvas_item_add_rect(canvas, swatch, Color(in_info["color"]));
}

// The picker opens below the text. It moves above the line when it would leave the window at the
// bottom, and beside the text when that pushes it out at the top.
Point2i ScriptTextEditor::_picker_position_for(const Rect2 &in_text_rect) const {
	const float window_height = get_viewport_rect().size.y;
	const float picker_height = inline_color.popup->get_contents_minimum_size().y;
	Point2i position;
	position.x = in_text_rect.position.x;
	position.y = in_text_rect.get_end().y;
	if (position.y + picker_height > window_height) {
		position.y = in_text_rect.position.y - picker_height;
	}
	if (position.y < 0) {
		position.x = in_text_rect.get_end().x;
	}
	return position;
}

void ScriptTextEditor::_inline_object_handle_click(const Dictionary &in_info, const Rect2 &in_rect_arg) {
	if (!_is_valid_color_info(in_info)) {
		return;
	}
	inline_color.picker->set_pick_color(in_info["color"]);
	inline_color.line = in_info["line"];
	inline_color.start = in_info["column"];
	inline_color.end = in_info["color_end"];

	hover_tooltip_timer->stop();

	_update_color_constructor_options();
	inline_color.forms->select(in_info["color_mode"]);
	inline_color.popup->set_position(_picker_position_for(in_rect_arg));
	_open_picker();
}

void ScriptTextEditor::_open_picker() {
	// Switching the symbol tooltip off and on drops a tooltip that is still waiting to show.
	CodeEdit *edit = _edit();
	edit->set_symbol_tooltip_on_hover_enabled(false);
	edit->set_symbol_tooltip_on_hover_enabled(true);

	EditorNode::get_singleton()->setup_color_picker(inline_color.picker);
	inline_color.popup->popup();
}

void ScriptTextEditor::_picker_color_changed(const Color &) {
	_update_color_constructor_options();
	_update_color_text();
}

void ScriptTextEditor::_update_color_constructor_options() {
	OptionButton *forms = inline_color.forms;
	const Vector<String> texts = ScriptColorRules::constructor_texts(inline_color.picker->get_pick_color());
	for (int i = 0; i < texts.size(); i++) {
		if (i < forms->get_item_count()) {
			forms->set_item_text(i, texts[i]);
		} else {
			forms->add_item(texts[i]);
		}
	}
}

void ScriptTextEditor::_update_color_text() {
	if (inline_color.line < 0) {
		return;
	}
	const String text = inline_color.forms->get_item_text(inline_color.forms->get_selected_id());
	CodeEdit *edit = _edit();
	edit->begin_complex_operation();
	edit->remove_text(inline_color.line, inline_color.start, inline_color.line, inline_color.end + 1);
	inline_color.end = inline_color.start + text.length() - 1;
	edit->insert_text(text, inline_color.line, inline_color.start);
	edit->end_complex_operation();
}

void ScriptTextEditor::update_settings() {
	CodeEdit *edit = _edit();
	edit->set_gutter_draw(connection_gutter, GET_EDITOR_SETTING("text_editor/appearance/gutters/show_info_gutter"));

	if (!GET_EDITOR_SETTING("text_editor/appearance/enable_inline_color_picker")) {
		edit->set_inline_object_handlers(Callable(), Callable(), Callable());
	} else {
		edit->set_inline_object_handlers(
				member_callable(this, &ScriptTextEditor::_inline_object_parse),
				member_callable(this, &ScriptTextEditor::_inline_object_draw),
				member_callable(this, &ScriptTextEditor::_inline_object_handle_click));
	}
	TextEditorBase::update_settings();
}

void ScriptTextEditor::_build_inline_color_picker() {
	inline_color.popup = heap_new(PopupPanel);
	add_child(inline_color.popup);

	ColorPicker *picker = heap_new(ColorPicker);
	picker->set_mouse_filter(MOUSE_FILTER_STOP);
	picker->set_deferred_mode(true);
	picker->set_hex_visible(false);
	picker->connect("color_changed", member_callable(this, &ScriptTextEditor::_picker_color_changed));
	inline_color.popup->add_child(picker);
	inline_color.picker = picker;

	OptionButton *forms = heap_new(OptionButton);
	forms->set_h_size_flags(SIZE_FILL);
	forms->set_text_overrun_behavior(TextSystem::OVERRUN_TRIM_ELLIPSIS);
	forms->set_fit_to_longest_item(false);
	forms->connect("item_selected", member_callable(this, &ScriptTextEditor::_update_color_text).unbind(1));
	picker->get_slider_container()->add_sibling(forms);
	inline_color.forms = forms;
}

void ScriptTextEditor::_refresh_code_font() {
	CodeEdit *edit = _edit();
	edit->set_gutter_width(connection_gutter, edit->get_line_height());
	const Ref<Font> font = get_theme_font("font", "CodeEdit");
	inline_color.forms->add_theme_font_override("font", font);
	inline_color.forms->get_popup()->add_theme_font_override("font", font);
}
