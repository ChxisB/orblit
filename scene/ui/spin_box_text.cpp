/**************************************************************************/
/*  spin_box_text.cpp                                                     */

#include "core/input/input.h"
#include "core/math/expression.h"
#include "core/string/translation_system.h"
#include "scene/ui/spin_box.h"

bool SpinBox::_is_plural_format_mismatched() const {
	return !format.is_empty() && !plural_format.is_empty() && plural_format.contains("%s") != format_uses_string;
}

bool SpinBox::_translates_format() const {
	switch (format_auto_translate_mode) {
		case AUTO_TRANSLATE_MODE_ALWAYS:
			return true;
		case AUTO_TRANSLATE_MODE_INHERIT:
			return can_auto_translate();
		default:
			return false;
	}
}

String SpinBox::_active_format() const {
	if (!_translates_format()) {
		return format;
	}
	return plural_format.is_empty() ? tr(format) : tr_n(format, plural_format, get_value());
}

bool SpinBox::_try_format(const Variant &in_value, String &out_text) const {
	bool error = false;
	out_text = _active_format().sprintf(Span(&in_value, 1), &error);
	return !error;
}

// Some formats cannot show the plain number text, so the field shows the
// formatted value instead and the user sees raw text only while editing.
bool SpinBox::_is_text_fixed_by_format() const {
	if (line_edit->is_editing()) {
		return false;
	}
	return _is_plural_format_mismatched() || (!format.is_empty() && !format_uses_string);
}

String SpinBox::_fixed_text() const {
	String text;
	if (_is_plural_format_mismatched() || !_try_format(Variant(get_value()), text)) {
		return RTR("<Invalid>");
	}
	return text;
}

String SpinBox::_number_text() const {
	const String number = String::num(get_value(), Math::range_step_decimals(get_step()));
	if (is_localizing_numeral_system()) {
		return TranslationSystem::get_singleton()->format_number(number, _get_locale());
	}
	return number;
}

bool SpinBox::_edit_text_has_separator() const {
	return line_edit->get_text().replace_char(',', '.').contains_char('.');
}

// Writes the number into the field, formatted unless the field is being edited.
void SpinBox::_show_number(const String &in_number) {
	last_number_text = in_number;
	String shown = in_number;
	if (!line_edit->is_editing() && !format.is_empty() && !_try_format(in_number, shown)) {
		line_edit->set_text_with_selection(RTR("<Invalid>"));
		return;
	}
	// Live updates of text that is not confirmed yet show a whole number as typed, without decimals.
	if (!text_confirmed && update_on_text_changed && !_edit_text_has_separator()) {
		shown = String::num(get_value(), 0);
	}
	line_edit->set_text_with_selection(shown);
}

void SpinBox::_refresh_text() {
	if (_is_text_fixed_by_format()) {
		line_edit->set_text_with_selection(_fixed_text());
		return;
	}
	_show_number(_number_text());
}

void SpinBox::_refresh_text_if_number_changed() {
	if (_is_text_fixed_by_format()) {
		line_edit->set_text_with_selection(_fixed_text());
		return;
	}
	const String number = _number_text();
	if (number != last_number_text) {
		_show_number(number);
	}
}

// Runs entered text as an expression and returns its value, or NIL when it does not parse or has no value.
// in_text is the entry with commas turned into dots. in_raw_text is the entry as typed, tried second
// because its commas may separate function arguments.
Variant SpinBox::_evaluate_entry(const String &in_text, const String &in_raw_text) const {
	TranslationSystem *translation = TranslationSystem::get_singleton();
	const String locale = _get_locale();

	Ref<Expression> expression;
	expression.instantiate();
	const String semicolons_as_commas = translation->parse_number(in_text.replace_char(';', ','), locale);
	if (expression->parse(semicolons_as_commas) != OK && expression->parse(translation->parse_number(in_raw_text, locale)) != OK) {
		return Variant();
	}
	return expression->execute(Array(), nullptr, false, true);
}

void SpinBox::_text_submitted(const String &in_text) {
	if (in_text.is_empty()) {
		return;
	}

	String text = in_text;
	if (update_on_text_changed) {
		// French and German keyboard layouts type a comma where the number needs a dot.
		text = in_text.replace_char(',', '.');
		if (text.begins_with(".")) {
			line_edit->set_text("0.");
			line_edit->set_caret_column(line_edit->get_text().length());
			return;
		}
		if (in_text.ends_with(".")) {
			return;
		}
	}

	const Variant entered = _evaluate_entry(text, in_text);
	if (entered.get_type() != Variant::NIL) {
		set_value(entered);
	}
	_refresh_text();
}

void SpinBox::_text_changed(const String &in_text) {
	text_confirmed = false;
	const int caret = line_edit->get_caret_column();

	_text_submitted(in_text);

	// Setting the line edit text resets its caret, so put it back.
	if (update_on_text_changed && !in_text.replace_char(',', '.').begins_with(".")) {
		line_edit->set_caret_column(caret);
	}
}

void SpinBox::apply() {
	_text_submitted(line_edit->get_text());
}

void SpinBox::_line_edit_editing_toggled(bool in_editing) {
	if (in_editing) {
		_editing_started();
	} else {
		_editing_finished();
	}
}

void SpinBox::_editing_started() {
	const int caret = line_edit->get_caret_column();
	_refresh_text();
	line_edit->set_caret_column(caret);

	// Replacing the text clears the selection, so select again.
	if (line_edit->is_select_all_on_focus() && !Input::get_singleton()->is_mouse_button_pressed(MouseButton::LEFT)) {
		line_edit->select_all();
	}
}

void SpinBox::_editing_finished() {
	text_confirmed = true;

	// Canceling, or leaving the field empty, goes back to the text of the current value.
	if (Input::get_singleton()->is_action_pressed("ui_cancel") || line_edit->get_text().is_empty()) {
		_refresh_text();
		return;
	}
	// The value may have changed this frame, for example when focus left the field.
	_refresh_text_if_number_changed();
	_text_submitted(line_edit->get_text());
}
