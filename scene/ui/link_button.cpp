/**************************************************************************/
/*  link_button.cpp                                                       */

#include "link_button.h"

#include "core/object/class_registry.h"
#include "core/os/os.h"
#include "scene/theme/theme_db.h"
#include "systems/display/accessibility_system.h"

void LinkButton::_shape() {
	if (!is_inside_stage()) {
		return;
	}

	Ref<Font> font = theme_cache.font;
	int font_size = theme_cache.font_size;

	text_buf->clear();
	text_buf->set_width(-1);
	if (text_direction == Control::TEXT_DIRECTION_INHERITED) {
		text_buf->set_direction(is_layout_rtl() ? TextSystem::DIRECTION_RTL : TextSystem::DIRECTION_LTR);
	} else {
		text_buf->set_direction((TextSystem::Direction)text_direction);
	}
	TS->shaped_text_set_bidi_override(text_buf->get_rid(), structured_text_parser(st_parser, st_args, xl_text));
	const String &lang = language.is_empty() ? _get_locale() : language;
	text_buf->add_string(xl_text, font, font_size, lang);
	text_buf->set_text_overrun_behavior(overrun_behavior);
	text_buf->set_ellipsis_char(el_char);

	queue_accessibility_update();
}

void LinkButton::set_text(const String &in_text) {
	if (text == in_text) {
		return;
	}
	text = in_text;
	xl_text = atr(text);
	_shape();
	update_configuration_warnings();
	update_minimum_size();
	queue_redraw();
}

String LinkButton::get_text() const {
	return text;
}

void LinkButton::set_text_overrun_behavior(TextSystem::OverrunBehavior in_behavior) {
	if (overrun_behavior != in_behavior) {
		overrun_behavior = in_behavior;
		_shape();
		update_minimum_size();
		queue_redraw();
	}
}

TextSystem::OverrunBehavior LinkButton::get_text_overrun_behavior() const {
	return overrun_behavior;
}

void LinkButton::set_structured_text_bidi_override(TextSystem::StructuredTextParser in_parser) {
	if (st_parser != in_parser) {
		st_parser = in_parser;
		_shape();
		queue_redraw();
	}
}

void LinkButton::set_ellipsis_char(const String &in_char) {
	String c = in_char;
	if (c.length() > 1) {
		PRINT_WARNING("Ellipsis must be exactly one character long (" + itos(c.length()) + " characters given).");
		c = c.left(1);
	}

	if (el_char == c) {
		return;
	}
	el_char = c;

	if (overrun_behavior != TextSystem::OVERRUN_NO_TRIMMING) {
		_shape();
		queue_redraw();
		update_minimum_size();
	}
}

String LinkButton::get_ellipsis_char() const {
	return el_char;
}

TextSystem::StructuredTextParser LinkButton::get_structured_text_bidi_override() const {
	return st_parser;
}

void LinkButton::set_structured_text_bidi_override_options(const Array &in_args) {
	st_args = Array(in_args);
	_shape();
	queue_redraw();
}

Array LinkButton::get_structured_text_bidi_override_options() const {
	return Array(st_args);
}

void LinkButton::set_text_direction(Control::TextDirection in_text_direction) {
	RETURN_IF((int)in_text_direction < -1 || (int)in_text_direction > 3);
	if (text_direction != in_text_direction) {
		text_direction = in_text_direction;
		_shape();
		queue_redraw();
	}
}

Control::TextDirection LinkButton::get_text_direction() const {
	return text_direction;
}

void LinkButton::set_language(const String &in_language) {
	if (language != in_language) {
		language = in_language;
		_shape();
		queue_redraw();
	}
}

String LinkButton::get_language() const {
	return language;
}

void LinkButton::set_uri(const String &in_uri) {
	if (uri != in_uri) {
		uri = in_uri;
		queue_accessibility_update();
	}
}

String LinkButton::get_uri() const {
	return uri;
}

void LinkButton::set_underline_mode(UnderlineMode in_underline_mode) {
	if (underline_mode == in_underline_mode) {
		return;
	}

	underline_mode = in_underline_mode;
	queue_redraw();
}

LinkButton::UnderlineMode LinkButton::get_underline_mode() const {
	return underline_mode;
}

Ref<Font> LinkButton::get_button_font() const {
	return theme_cache.font;
}

int LinkButton::get_button_font_size() const {
	return theme_cache.font_size;
}

void LinkButton::pressed() {
	if (uri.is_empty()) {
		return;
	}

	OS::get_singleton()->shell_open(uri);
}

Size2 LinkButton::get_minimum_size() const {
	Size2 minsize = text_buf->get_size();
	if (overrun_behavior != TextSystem::OVERRUN_NO_TRIMMING) {
		minsize.width = 0;
	}

	return minsize;
}

Control::CursorShape LinkButton::get_cursor_shape(const Point2 &in_pos_arg) const {
	return is_disabled() ? CURSOR_ARROW : get_default_cursor_shape();
}

String LinkButton::_get_accessibility_name() const {
	const String &ac_name = Control::_get_accessibility_name();
	if (!xl_text.is_empty() && ac_name.is_empty()) {
		return xl_text;
	} else if (!xl_text.is_empty() && !ac_name.is_empty() && ac_name != xl_text) {
		return ac_name + ": " + xl_text;
	} else if (xl_text.is_empty() && ac_name.is_empty() && !get_tooltip_text().is_empty()) {
		return get_tooltip_text(); // Fall back to tooltip.
	} else {
		return ac_name;
	}
}

void LinkButton::_notification(int in_what) {
	switch (in_what) {
		case NOTIFICATION_ACCESSIBILITY_UPDATE: {
			RID ae = get_accessibility_element();
			RETURN_IF(ae.is_null());

			AccessibilitySystem::get_singleton()->update_set_role(ae, AccessibilitySystemEnums::AccessibilityRole::ROLE_LINK);

			AccessibilitySystem::get_singleton()->update_set_url(ae, uri);
		} break;

		case NOTIFICATION_TRANSLATION_CHANGED: {
			xl_text = atr(text);
			_shape();
			update_configuration_warnings();
			update_minimum_size();
			queue_redraw();
		} break;

		case NOTIFICATION_LAYOUT_DIRECTION_CHANGED: {
			queue_redraw();
		} break;

		case NOTIFICATION_RESIZED:
		case NOTIFICATION_THEME_CHANGED: {
			_shape();
			update_minimum_size();
			queue_redraw();
		} break;

		case NOTIFICATION_DRAW: {
			RID ci = get_canvas_item();
			Size2 size = get_size();
			Color color;
			bool do_underline = false;

			switch (get_draw_mode()) {
				case DRAW_NORMAL: {
					if (has_focus(true)) {
						color = theme_cache.font_focus_color;
					} else {
						color = theme_cache.font_color;
					}

					do_underline = underline_mode == UNDERLINE_MODE_ALWAYS;
				} break;
				case DRAW_HOVER_PRESSED:
				case DRAW_PRESSED: {
					if (has_theme_color(CACHED_NAME("font_pressed_color"))) {
						color = theme_cache.font_pressed_color;
					} else {
						color = theme_cache.font_color;
					}

					do_underline = underline_mode != UNDERLINE_MODE_NEVER;

				} break;
				case DRAW_HOVER: {
					color = theme_cache.font_hover_color;
					do_underline = underline_mode != UNDERLINE_MODE_NEVER;

				} break;
				case DRAW_DISABLED: {
					color = theme_cache.font_disabled_color;
					do_underline = underline_mode == UNDERLINE_MODE_ALWAYS;

				} break;
			}

			if (has_focus(true)) {
				Ref<StyleBox> style = theme_cache.focus;
				style->draw(ci, Rect2(Point2(), size));
			}

			if (overrun_behavior != TextSystem::OVERRUN_NO_TRIMMING) {
				text_buf->set_width(MAX(1.0f, size.width));
			}
			int width = text_buf->get_line_width();

			Color font_outline_color = theme_cache.font_outline_color;
			int outline_size = theme_cache.outline_size;
			if (is_layout_rtl()) {
				if (outline_size > 0 && font_outline_color.a > 0) {
					text_buf->draw_outline(get_canvas_item(), Vector2(size.width - width, 0), outline_size, font_outline_color);
				}
				text_buf->draw(get_canvas_item(), Vector2(size.width - width, 0), color);
			} else {
				if (outline_size > 0 && font_outline_color.a > 0) {
					text_buf->draw_outline(get_canvas_item(), Vector2(0, 0), outline_size, font_outline_color);
				}
				text_buf->draw(get_canvas_item(), Vector2(0, 0), color);
			}

			if (do_underline) {
				int underline_spacing = theme_cache.underline_spacing + text_buf->get_line_underline_position();
				int y = text_buf->get_line_ascent() + underline_spacing;
				int underline_thickness = MAX(1, text_buf->get_line_underline_thickness());

				if (is_layout_rtl()) {
					draw_line(Vector2(size.width - width, y), Vector2(size.width, y), color, underline_thickness);
				} else {
					draw_line(Vector2(0, y), Vector2(width, y), color, underline_thickness);
				}
			}
		} break;
	}
}

void LinkButton::register_members() {
	ClassRegistry::bind_method(D_METHOD("set_text", "text"), &LinkButton::set_text);
	ClassRegistry::bind_method(D_METHOD("get_text"), &LinkButton::get_text);
	ClassRegistry::bind_method(D_METHOD("set_text_overrun_behavior", "overrun_behavior"), &LinkButton::set_text_overrun_behavior);
	ClassRegistry::bind_method(D_METHOD("get_text_overrun_behavior"), &LinkButton::get_text_overrun_behavior);
	ClassRegistry::bind_method(D_METHOD("set_ellipsis_char", "char"), &LinkButton::set_ellipsis_char);
	ClassRegistry::bind_method(D_METHOD("get_ellipsis_char"), &LinkButton::get_ellipsis_char);
	ClassRegistry::bind_method(D_METHOD("set_text_direction", "direction"), &LinkButton::set_text_direction);
	ClassRegistry::bind_method(D_METHOD("get_text_direction"), &LinkButton::get_text_direction);
	ClassRegistry::bind_method(D_METHOD("set_language", "language"), &LinkButton::set_language);
	ClassRegistry::bind_method(D_METHOD("get_language"), &LinkButton::get_language);
	ClassRegistry::bind_method(D_METHOD("set_uri", "uri"), &LinkButton::set_uri);
	ClassRegistry::bind_method(D_METHOD("get_uri"), &LinkButton::get_uri);
	ClassRegistry::bind_method(D_METHOD("set_underline_mode", "underline_mode"), &LinkButton::set_underline_mode);
	ClassRegistry::bind_method(D_METHOD("get_underline_mode"), &LinkButton::get_underline_mode);
	ClassRegistry::bind_method(D_METHOD("set_structured_text_bidi_override", "parser"), &LinkButton::set_structured_text_bidi_override);
	ClassRegistry::bind_method(D_METHOD("get_structured_text_bidi_override"), &LinkButton::get_structured_text_bidi_override);
	ClassRegistry::bind_method(D_METHOD("set_structured_text_bidi_override_options", "args"), &LinkButton::set_structured_text_bidi_override_options);
	ClassRegistry::bind_method(D_METHOD("get_structured_text_bidi_override_options"), &LinkButton::get_structured_text_bidi_override_options);

	BIND_ENUM_VALUE(UNDERLINE_MODE_ALWAYS);
	BIND_ENUM_VALUE(UNDERLINE_MODE_ON_HOVER);
	BIND_ENUM_VALUE(UNDERLINE_MODE_NEVER);

	ADD_PROPERTY(PropertyInfo(Variant::STRING, "text"), "set_text", "get_text");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "underline", PROPERTY_HINT_ENUM, "Always,On Hover,Never"), "set_underline_mode", "get_underline_mode");
	ADD_PROPERTY(PropertyInfo(Variant::STRING, "uri"), "set_uri", "get_uri");

	ADD_GROUP("Text Behavior", "");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "text_overrun_behavior", PROPERTY_HINT_ENUM, "Trim Nothing,Trim Characters,Trim Words,Ellipsis (6+ Characters),Word Ellipsis (6+ Characters),Ellipsis (Always),Word Ellipsis (Always)"), "set_text_overrun_behavior", "get_text_overrun_behavior");
	ADD_PROPERTY(PropertyInfo(Variant::STRING, "ellipsis_char"), "set_ellipsis_char", "get_ellipsis_char");

	ADD_GROUP("BiDi", "");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "text_direction", PROPERTY_HINT_ENUM, "Auto,Left-to-Right,Right-to-Left,Inherited"), "set_text_direction", "get_text_direction");
	ADD_PROPERTY(PropertyInfo(Variant::STRING, "language", PROPERTY_HINT_LOCALE_ID, ""), "set_language", "get_language");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "structured_text_bidi_override", PROPERTY_HINT_ENUM, "Default,URI,File,Email,List,None,Custom"), "set_structured_text_bidi_override", "get_structured_text_bidi_override");
	ADD_PROPERTY(PropertyInfo(Variant::ARRAY, "structured_text_bidi_override_options"), "set_structured_text_bidi_override_options", "get_structured_text_bidi_override_options");

	BIND_THEME_ITEM(Theme::DATA_TYPE_STYLEBOX, LinkButton, focus);

	BIND_THEME_ITEM(Theme::DATA_TYPE_COLOR, LinkButton, font_color);
	BIND_THEME_ITEM(Theme::DATA_TYPE_COLOR, LinkButton, font_focus_color);
	BIND_THEME_ITEM(Theme::DATA_TYPE_COLOR, LinkButton, font_pressed_color);
	BIND_THEME_ITEM(Theme::DATA_TYPE_COLOR, LinkButton, font_hover_color);
	BIND_THEME_ITEM(Theme::DATA_TYPE_COLOR, LinkButton, font_hover_pressed_color);
	BIND_THEME_ITEM(Theme::DATA_TYPE_COLOR, LinkButton, font_disabled_color);

	BIND_THEME_ITEM(Theme::DATA_TYPE_FONT, LinkButton, font);
	BIND_THEME_ITEM(Theme::DATA_TYPE_FONT_SIZE, LinkButton, font_size);
	BIND_THEME_ITEM(Theme::DATA_TYPE_CONSTANT, LinkButton, outline_size);
	BIND_THEME_ITEM(Theme::DATA_TYPE_COLOR, LinkButton, font_outline_color);

	BIND_THEME_ITEM(Theme::DATA_TYPE_CONSTANT, LinkButton, underline_spacing);
}

LinkButton::LinkButton(const String &in_text) {
	text_buf.instantiate();
	set_focus_mode(FOCUS_ACCESSIBILITY);
	set_default_cursor_shape(CURSOR_POINTING_HAND);

	set_text(in_text);
}
