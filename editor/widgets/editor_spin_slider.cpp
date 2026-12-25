/**************************************************************************/
/*  editor_spin_slider.cpp                                                */

#include "editor_spin_slider.h"

#include "core/config/engine.h"
#include "core/input/input.h"
#include "core/math/expression.h"
#include "core/object/callable_mp.h"
#include "core/object/class_registry.h"
#include "core/os/keyboard.h"
#include "core/string/translation_system.h"
#include "editor/settings/editor_settings.h"
#include "editor/themes/editor_scale.h"
#include "scene/theme/theme_db.h"

// The axis chip is a disc this wide.
static constexpr int LABEL_CHIP_SIZE = 20;

String EditorSpinSlider::get_tooltip(const Point2 &in_position) const {
	const String value = get_text_value() + suffix;
	if (read_only || !grabber->is_visible()) {
		return value;
	}

	const String base = Range::get_tooltip(in_position);
	String tooltip = value;
	if (!base.is_empty()) {
		tooltip += "\n" + TTR(base);
	}
	if (!editing_integer) {
		tooltip += "\n\n" + vformat(TTR("Hold %s to round to integers."), keycode_get_string(Key::CMD_OR_CTRL));
	}
	return tooltip + "\n" + TTR("Hold Shift for more precise changes.");
}

Size2 EditorSpinSlider::get_minimum_size() const {
	const Ref<Texture2D> updown = read_only ? theme_cache.updown_disabled_icon : theme_cache.updown_icon;
	Size2 size = theme_cache.normal->get_minimum_size();
	size.width += updown->get_width();
	size.height = MAX(size.height + theme_cache.font->get_height(theme_cache.font_size), theme_cache.inspector_property_height);
	return size;
}

String EditorSpinSlider::get_text_value() const {
	const String plain = editing_integer ? itos(get_value()) : String::num(get_value(), Math::range_step_decimals(get_step()));
	return TranslationSystem::get_singleton()->format_number(plain, _get_locale());
}

void EditorSpinSlider::gui_input(const Ref<InputEvent> &in_event) {
	RETURN_IF(in_event.is_null());

	if (read_only) {
		return;
	}

	Ref<InputEventMouseButton> button = in_event;
	if (button.is_valid()) {
		_mouse_button_input(button);
	}
	Ref<InputEventMouseMotion> motion = in_event;
	if (motion.is_valid()) {
		_mouse_motion_input(motion);
	}
	Ref<InputEventKey> key = in_event;
	if (key.is_valid() && key->is_pressed()) {
		_key_input(key);
	}
}

void EditorSpinSlider::_mouse_button_input(const Ref<InputEventMouseButton> &in_event) {
	switch (in_event->get_button_index()) {
		case MouseButton::LEFT: {
			if (in_event->is_pressed()) {
				_press_left(in_event->get_position());
			} else {
				_release_left();
			}
		} break;
		case MouseButton::RIGHT: {
			if (in_event->is_pressed() && is_grabbing()) {
				_cancel_grab();
			}
		} break;
		case MouseButton::WHEEL_UP:
		case MouseButton::WHEEL_DOWN: {
			// Scrolling may move the slider, and drawing records where it is on screen.
			if (grabber->is_visible()) {
				member_callable((CanvasItem *)this, &CanvasItem::queue_redraw).call_deferred();
			}
		} break;
		default:
			break;
	}
}

void EditorSpinSlider::_mouse_motion_input(const Ref<InputEventMouseMotion> &in_event) {
	if (drag_armed) {
		_drag_value(in_event);
		return;
	}
	const bool over_updown = _is_over_updown(in_event->get_position());
	if (over_updown != updown_hovered) {
		updown_hovered = over_updown;
		queue_redraw();
	}
}

void EditorSpinSlider::_key_input(const Ref<InputEventKey> &in_event) {
	if (in_event->is_action("ui_accept", true)) {
		_focus_entered();
		return;
	}
	if (!is_grabbing()) {
		return;
	}
	if (in_event->is_action("ui_cancel", true)) {
		_cancel_grab();
	}
	accept_event();
}

bool EditorSpinSlider::_is_over_updown(const Point2 &in_position) const {
	if (updown_offset == -1) {
		return false;
	}
	return is_layout_rtl() ? in_position.x < updown_offset : in_position.x > updown_offset;
}

void EditorSpinSlider::_press_left(const Point2 &in_position) {
	if (_is_over_updown(in_position)) {
		const int direction = in_position.y < get_size().height / 2 ? 1 : -1;
		set_value(get_value() + direction * get_step());
		emit_signal("updown_pressed");
		return;
	}
	_grab_start();
}

void EditorSpinSlider::_release_left() {
	const bool dragged = dragging;
	_grab_end();
	// Dragging set the value without telling anyone, so it is announced once here.
	if (deferred_drag_mode && dragged) {
		_notify_shared_value_changed();
	}
}

void EditorSpinSlider::_grab_start() {
	drag_armed = true;
	dragging = false;
	drag_distance = 0;
	value_before_grab = get_value();
	drag_return_point = get_global_mouse_position();
	emit_signal("grabbed");
}

void EditorSpinSlider::_grab_end() {
	if (drag_armed) {
		if (dragging) {
			_release_pointer();
			dragging = false;
			grabber_hovered = true;
			queue_redraw();
			emit_signal("ungrabbed");
		} else {
			// A click that never became a drag opens the text field.
			_focus_entered(true);
		}
		drag_armed = false;
	}
	_release_grabber();
}

void EditorSpinSlider::_cancel_grab() {
	_grab_end();
	set_value(value_before_grab);
}

void EditorSpinSlider::_drag_value(const Ref<InputEventMouseMotion> &in_event) {
	double travel = in_event->get_relative().x;
	if (dragging && in_event->is_shift_pressed()) {
		travel *= 0.1;
	}
	drag_distance += travel * drag_speed;

	if (!dragging && Math::abs(drag_distance) > 4 * drag_speed * EDSCALE) {
		Input::get_singleton()->set_mouse_mode(Input::MouseMode::MOUSE_MODE_CAPTURED);
		dragging = true;
	}
	if (dragging) {
		_set_dragged_value(in_event->is_command_or_control_pressed() && !editing_integer);
	}
}

void EditorSpinSlider::_set_dragged_value(bool in_round) {
	// A value that started out of range is pulled in, so the pointer need not travel back to it.
	if (!is_lesser_allowed()) {
		value_before_grab = MAX(value_before_grab, get_min());
	}
	if (!is_greater_allowed()) {
		value_before_grab = MIN(value_before_grab, get_max());
	}

	// Very fine steps would make dragging agonizingly slow.
	const double min_drag_step = GET_EDITOR_SETTING("interface/inspector/default_float_step");
	const double value = value_before_grab + MAX(get_step(), min_drag_step) * drag_distance;
	const double target = in_round ? Math::round(value) : value;
	if (deferred_drag_mode) {
		set_value_no_signal(target);
	} else {
		set_value(target);
	}
}

// The window lost the pointer or the slider left it, so no release will come.
void EditorSpinSlider::_drop_drag() {
	if (!dragging) {
		return;
	}
	grabber->hide();
	_release_pointer();
	dragging = false;
	drag_armed = false;
}

// Nothing that was under way may change a read only value.
void EditorSpinSlider::_drop_input() {
	_drop_drag();
	drag_armed = false;
	grabber_held = false;
	grabber_wheeled = false;
	if (value_input) {
		value_input->hide();
	}
}

void EditorSpinSlider::_release_pointer() {
	Input::get_singleton()->set_mouse_mode(Input::MouseMode::MOUSE_MODE_VISIBLE);
	Input::get_singleton()->warp_mouse(drag_return_point);
}

void EditorSpinSlider::_read_drag_speed() {
	drag_speed = editing_integer ? GET_EDITOR_SETTING("interface/inspector/integer_drag_speed") : GET_EDITOR_SETTING("interface/inspector/float_drag_speed");
}

void EditorSpinSlider::_grabber_gui_input(const Ref<InputEvent> &in_event) {
	if (read_only) {
		return;
	}

	Ref<InputEventMouseButton> button = in_event;
	if (button.is_valid()) {
		_grabber_button_input(button);
	}
	Ref<InputEventMouseMotion> motion = in_event;
	if (motion.is_valid() && grabber_held && !grabber_wheeled) {
		_drag_grabber(motion);
	}
}

void EditorSpinSlider::_grabber_button_input(const Ref<InputEventMouseButton> &in_event) {
	const MouseButton index = in_event->get_button_index();
	switch (index) {
		case MouseButton::LEFT: {
			if (in_event->is_pressed()) {
				_hold_grabber(in_event->get_position());
			} else {
				_release_grabber();
			}
		} break;
		case MouseButton::RIGHT: {
			if (in_event->is_pressed() && grabber_held) {
				// Listeners must not see a grab while the old value comes back.
				grabber_held = false;
				grabber_wheeled = false;
				set_value(value_before_grab);
				emit_signal("ungrabbed");
			}
		} break;
		case MouseButton::WHEEL_UP:
		case MouseButton::WHEEL_DOWN: {
			// A wheel notch arrives as a press and a release. Only one of them steps.
			if (in_event->is_pressed() && grabber_held) {
				const int direction = index == MouseButton::WHEEL_UP ? 1 : -1;
				set_value(get_value() + direction * get_step());
				grabber_wheeled = true;
				accept_event();
			}
		} break;
		default:
			break;
	}
}

void EditorSpinSlider::_hold_grabber(const Point2 &in_position) {
	grabber_held = true;
	value_before_grab = get_value();
	grab_ratio = get_as_ratio();
	grab_x = grabber->get_transform().xform(in_position).x;
	grab_focus(true);
	emit_signal("grabbed");
}

void EditorSpinSlider::_drag_grabber(const Ref<InputEventMouseMotion> &in_event) {
	const float scale_x = get_global_transform_with_canvas().get_scale().x;
	RETURN_IF(Math::is_zero_approx(scale_x));
	const float offset = (grabber->get_transform().xform(in_event->get_position()).x - grab_x) / float(grabber_range) / scale_x;
	set_as_ratio(grab_ratio + offset);
	queue_redraw();
}

void EditorSpinSlider::_release_grabber() {
	if (!grabber_held) {
		return;
	}
	grabber_held = false;
	grabber_wheeled = false;
	if (!grabber_hovered) {
		queue_redraw();
	}
	emit_signal("ungrabbed");
}

void EditorSpinSlider::_value_input_gui_input(const Ref<InputEvent> &in_event) {
	Ref<InputEventKey> key = in_event;
	if (key.is_null() || !key->is_pressed() || read_only) {
		return;
	}

	switch (key->get_keycode()) {
		case Key::UP: {
			_nudge_value(_arrow_step(key));
		} break;
		case Key::DOWN: {
			_nudge_value(-_arrow_step(key));
		} break;
		case Key::ESCAPE: {
			value_input_canceled = true;
			_close_value_input();
		} break;
		default:
			break;
	}
}

double EditorSpinSlider::_arrow_step(const Ref<InputEventKey> &in_event) const {
	double step = get_step();
	// A step such as 0.25 divides one evenly, so the arrows move by whole numbers.
	if (step < 1 && std::trunc(1.0 / step) == 1.0 / step) {
		step = 1.0;
	}

	if (in_event->is_command_or_control_pressed()) {
		return step * 100.0;
	}
	if (in_event->is_shift_pressed()) {
		return step * 10.0;
	}
	if (in_event->is_alt_pressed()) {
		return step * 0.1;
	}
	return step;
}

void EditorSpinSlider::_nudge_value(double in_delta) {
	_evaluate_input_text();
	set_value(get_value() + in_delta);
	// The field shows the new number on the next frame.
	value_input_stale = true;
	set_internal_frame_enabled(true);
}

void EditorSpinSlider::_close_value_input() {
	value_input_closed_frame = Engine::get_singleton()->get_frames_drawn();
	value_input_focus_visible = value_input->has_focus(true);
	value_input->hide();
}

// Lines the typed number up with where the label ends. The focus box of a
// LineEdit takes its margins from the normal one.
void EditorSpinSlider::_update_value_input_stylebox() {
	if (!value_input) {
		return;
	}

	Ref<StyleBox> box = theme_cache.normal->duplicate();
	int margin = label.is_empty() ? theme_cache.line_edit_margin_empty : theme_cache.line_edit_margin;
	if (label_chip) {
		// The typed text starts where the drawn number does, past the chip.
		margin = box->get_offset().x * 2 + _get_label_width() + int(4 * EDSCALE);
	}
	box->set_content_margin(is_layout_rtl() ? SIDE_RIGHT : SIDE_LEFT, margin);
	value_input->add_theme_style_override(CoreStringName(normal), box);
}

int EditorSpinSlider::_get_label_width() const {
	const int width = theme_cache.font->get_string_size(label, HORIZONTAL_ALIGNMENT_LEFT, -1, theme_cache.font_size).width;
	return label_chip ? MAX(width, EDSCALE_RND(LABEL_CHIP_SIZE)) : width;
}

void EditorSpinSlider::_refresh_value_input() {
	if (value_input_stale) {
		value_input_stale = false;
		value_input->set_text(get_text_value());
	}
	set_internal_frame_enabled(false);
}

EditorSpinSlider::DrawLayout EditorSpinSlider::_draw_layout() const {
	DrawLayout layout;
	layout.box = read_only ? theme_cache.read_only : theme_cache.normal;
	layout.size = get_size();
	layout.rtl = is_layout_rtl();
	layout.text_color = read_only ? theme_cache.font_uneditable_color : theme_cache.font_color;

	const Ref<Font> &font = theme_cache.font;
	const int font_size = theme_cache.font_size;
	const float margin = layout.box->get_offset().x;
	// The gap after the label matches the margin before it.
	const int gap = int(4 * EDSCALE) + margin;
	layout.label_width = _get_label_width();
	layout.number_left = Math::round(layout.rtl ? margin : margin + layout.label_width + gap);
	layout.number_width = layout.size.width - layout.box->get_minimum_size().width - layout.label_width - gap;
	layout.baseline = (layout.size.height - font->get_height(font_size)) / 2 + font->get_ascent(font_size);
	return layout;
}

void EditorSpinSlider::_draw_spin_slider() {
	updown_offset = -1;
	const DrawLayout layout = _draw_layout();
	_draw_background(layout);
	_draw_label(layout);
	_draw_number(layout);

	if (control_state == CONTROL_STATE_HIDE) {
		grabber->hide();
	} else if (editing_integer && control_state == CONTROL_STATE_DEFAULT) {
		_draw_updown(layout);
		grabber->hide();
	} else {
		_draw_slider(layout);
	}
}

void EditorSpinSlider::_draw_background(const DrawLayout &in_layout) {
	const Rect2 area(Vector2(), in_layout.size);
	draw_style_box(flat ? theme_cache.flat_bg : in_layout.box, area);
	if (flat && !label.is_empty()) {
		const float width = in_layout.box->get_offset().x * 2 + in_layout.label_width;
		const float left = in_layout.rtl ? in_layout.size.width - width : 0;
		draw_style_box(theme_cache.label_bg, Rect2(left, 0, width, in_layout.size.height));
	}
	if (has_focus(true)) {
		draw_style_box(theme_cache.focus, area);
	}
}

// An axis letter on its chip reads at a glance which field of a vector is which.
void EditorSpinSlider::_draw_label(const DrawLayout &in_layout) {
	const Color color = read_only ? theme_cache.read_only_label_color : theme_cache.label_color;
	const int width = in_layout.label_width;
	const float margin = in_layout.box->get_offset().x;
	const Point2 at(Math::round(in_layout.rtl ? in_layout.size.width - margin - width : margin), in_layout.baseline);
	if (!label_chip) {
		draw_string(theme_cache.font, at, label, HORIZONTAL_ALIGNMENT_LEFT, -1, theme_cache.font_size, color * Color(1, 1, 1, 0.5));
		return;
	}
	const Point2 center(at.x + width / 2.0, in_layout.size.height / 2);
	draw_circle(center, width / 2.0, color * Color(1, 1, 1, 0.16), true, -1.0, true);
	draw_string(theme_cache.font, at, label.to_upper(), HORIZONTAL_ALIGNMENT_CENTER, width, theme_cache.font_size, color);
}

// The suffix is drawn faded, and a glyph that does not fit is left out whole.
void EditorSpinSlider::_draw_number(const DrawLayout &in_layout) {
	const String number = get_text_value();
	const Ref<Font> &font = theme_cache.font;
	const RID shaped = TS->create_shaped_text();
	TS->shaped_text_add_string(shaped, number + U"\u2009" + suffix, font->get_rids(), theme_cache.font_size, font->get_opentype_features());

	Vector2 pen(in_layout.number_left, in_layout.baseline);
	if (in_layout.rtl) {
		pen.x += in_layout.number_width - TS->shaped_text_get_width(shaped);
	}
	const float right = in_layout.number_left + in_layout.number_width;

	const int count = TS->shaped_text_get_glyph_count(shaped);
	const Glyph *glyphs = TS->shaped_text_get_glyphs(shaped);
	for (int i = 0; i < count; i++) {
		Color color = in_layout.text_color;
		if (glyphs[i].start >= number.length()) {
			color.a *= 0.4;
		}
		for (int j = 0; j < glyphs[i].repeat; j++) {
			if (pen.x >= in_layout.number_left && pen.x + glyphs[i].advance <= right) {
				_draw_glyph(glyphs[i], pen, color);
			}
			pen.x += glyphs[i].advance;
		}
	}
	TS->free_rid(shaped);
}

void EditorSpinSlider::_draw_glyph(const Glyph &in_glyph, const Vector2 &in_pen, const Color &in_color) {
	const Vector2 position = in_pen + Vector2(in_glyph.x_off, in_glyph.y_off);
	if (in_glyph.font_rid.is_valid()) {
		TS->font_draw_glyph(in_glyph.font_rid, get_canvas_item(), in_glyph.font_size, position, in_glyph.index, in_color);
	} else if (!(in_glyph.flags & (TextSystem::GRAPHEME_IS_VIRTUAL | TextSystem::GRAPHEME_IS_EMBEDDED_OBJECT))) {
		TS->draw_hex_code_box(get_canvas_item(), in_glyph.font_size, position, in_glyph.index, in_color);
	}
}

void EditorSpinSlider::_draw_updown(const DrawLayout &in_layout) {
	const Ref<Texture2D> icon = read_only ? theme_cache.updown_disabled_icon : theme_cache.updown_icon;
	const Ref<StyleBox> &box = in_layout.box;
	const int top = (in_layout.size.height - icon->get_height()) / 2;
	const int left = in_layout.rtl ? box->get_margin(SIDE_LEFT) : in_layout.size.width - box->get_margin(SIDE_RIGHT) - icon->get_width();
	const float tint = updown_hovered ? 1.2f : 1.0f;
	draw_texture(icon, Vector2(left, top), Color(tint, tint, tint));
	// Presses beyond this edge go to the arrows.
	updown_offset = in_layout.rtl ? left + icon->get_width() : left;
}

void EditorSpinSlider::_draw_slider(const DrawLayout &in_layout) {
	const int handle_width = 4 * EDSCALE;
	const int width = in_layout.size.width - in_layout.box->get_minimum_size().width - handle_width;
	const int left = in_layout.box->get_offset().x;
	const int top = (in_layout.size.height + in_layout.baseline) / 2 - 1;
	const int filled = get_as_ratio() * width;

	Color color = in_layout.text_color;
	color.a = 0.2;
	draw_rect(Rect2(left, top + 1, width, 2 * EDSCALE), color);
	color.a = 0.45;
	draw_rect(Rect2(left, top + 1, filled, 2 * EDSCALE), color);
	color.a = 0.9;
	const Rect2 handle(left + filled, top, handle_width, 4 * EDSCALE);
	draw_rect(handle, color);

	drag_return_point = get_global_position() + handle.get_center();
	_update_grabber(handle, width);
}

// The grabber is a child control over the handle, so it takes its own presses.
void EditorSpinSlider::_update_grabber(const Rect2 &in_handle, int in_range) {
	const bool typing = value_input && value_input->is_visible();
	const bool shown = !read_only && (grabber_held || hovered || grabber_hovered) && !dragging && !typing;
	grabber->set_visible(shown);
	if (!shown) {
		return;
	}

	grabber->set_texture(grabber_hovered || grabber_held ? theme_cache.grabber_highlight : theme_cache.grabber);
	grabber->reset_size();
	grabber->set_position(in_handle.get_center() - grabber->get_size() * 0.5);
	// Stepping with the wheel moves the handle, so the pointer follows it.
	if (grabber_wheeled) {
		Input::get_singleton()->warp_mouse(grabber->get_global_position() + in_handle.size);
	}
	grabber_range = MAX(in_range, 1);
}

void EditorSpinSlider::_notification(int in_what) {
	switch (in_what) {
		case NOTIFICATION_ENTER_STAGE: {
			_read_drag_speed();
		} break;

		case NOTIFICATION_LAYOUT_DIRECTION_CHANGED:
		case NOTIFICATION_TRANSLATION_CHANGED:
		case NOTIFICATION_THEME_CHANGED: {
			_update_value_input_stylebox();
		} break;

		case NOTIFICATION_INTERNAL_FRAME: {
			_refresh_value_input();
		} break;

		case NOTIFICATION_DRAW: {
			_draw_spin_slider();
		} break;

		case NOTIFICATION_WM_WINDOW_FOCUS_IN:
		case NOTIFICATION_WM_WINDOW_FOCUS_OUT:
		case NOTIFICATION_WM_CLOSE_REQUEST:
		case NOTIFICATION_EXIT_STAGE: {
			_drop_drag();
		} break;

		case NOTIFICATION_MOUSE_ENTER: {
			hovered = true;
			queue_redraw();
		} break;

		case NOTIFICATION_MOUSE_EXIT: {
			hovered = false;
			updown_hovered = false;
			queue_redraw();
		} break;

		case NOTIFICATION_FOCUS_ENTER: {
			_open_on_focus_step();
		} break;
	}
}

// Reaching the slider with Tab opens the text field, unless it has just closed.
void EditorSpinSlider::_open_on_focus_step() {
	const Input *input = Input::get_singleton();
	const bool stepped = input->is_action_pressed("ui_focus_next") || input->is_action_pressed("ui_focus_prev");
	if (stepped && value_input_closed_frame != Engine::get_singleton()->get_frames_drawn()) {
		_focus_entered();
	}
	value_input_closed_frame = 0;
}

LineEdit *EditorSpinSlider::get_line_edit() {
	_ensure_value_input();
	return value_input;
}

void EditorSpinSlider::set_control_state(ControlState in_state) {
	control_state = in_state;
	queue_redraw();
}

EditorSpinSlider::ControlState EditorSpinSlider::get_control_state() const {
	return control_state;
}

void EditorSpinSlider::set_editing_integer(bool in_editing_integer) {
	if (in_editing_integer == editing_integer) {
		return;
	}

	editing_integer = in_editing_integer;
	if (is_inside_stage()) {
		_read_drag_speed();
		queue_redraw();
	}
}

bool EditorSpinSlider::is_editing_integer() const {
	return editing_integer;
}

void EditorSpinSlider::set_label(const String &in_label) {
	if (label == in_label) {
		return;
	}
	label = in_label;
	_update_value_input_stylebox();
	queue_redraw();
}

String EditorSpinSlider::get_label() const {
	return label;
}

void EditorSpinSlider::set_label_chip(bool in_label_chip) {
	label_chip = in_label_chip;
	queue_redraw();
}

bool EditorSpinSlider::has_label_chip() const {
	return label_chip;
}

void EditorSpinSlider::set_suffix(const String &in_suffix) {
	suffix = in_suffix;
	queue_redraw();
}

String EditorSpinSlider::get_suffix() const {
	return suffix;
}

void EditorSpinSlider::_evaluate_input_text() {
	const String typed = value_input->get_text();
	if (typed.is_empty()) {
		set_value(0);
		return;
	}

	const TranslationSystem *translation = TranslationSystem::get_singleton();
	Ref<Expression> expression;
	expression.instantiate();
	// Some keyboard layouts type a comma as the decimal point, with ; between
	// arguments. Text that fails that way is read as it was typed.
	const String swapped = typed.replace_char(',', '.').replace_char(';', ',');
	if (expression->parse(translation->parse_number(swapped, _get_locale())) != OK && expression->parse(translation->parse_number(typed, _get_locale())) != OK) {
		return;
	}

	const Variant result = expression->execute(Array(), nullptr, false, true);
	if (result.get_type() != Variant::NIL) {
		set_value(result);
	}
}

void EditorSpinSlider::_apply_input_text() {
	if (!read_only && !value_input_canceled) {
		_evaluate_input_text();
	}
}

void EditorSpinSlider::_value_input_submitted(const String &) {
	_close_value_input();
}

void EditorSpinSlider::_value_input_hidden() {
	_apply_input_text();
	value_input_canceled = false;
	value_input_closed_frame = Engine::get_singleton()->get_frames_drawn();
}

void EditorSpinSlider::_value_focus_exited() {
	// The context menu takes focus while the text is still being edited. A read only
	// slider keeps the value it has.
	if (value_input->is_menu_visible() || read_only) {
		return;
	}

	_apply_input_text();
	// Enter and Escape close the field in the frame they are pressed, so focus comes
	// back here. Anything else that took focus keeps it, such as the next control on Tab.
	if (is_visible_in_stage() && value_input_closed_frame == Engine::get_singleton()->get_frames_drawn()) {
		grab_focus(!value_input_focus_visible);
	} else {
		value_input->hide();
	}
	value_input_focus_visible = false;

	emit_signal("value_focus_exited");
}

void EditorSpinSlider::_grabber_mouse_entered() {
	grabber_hovered = true;
	queue_redraw();
}

void EditorSpinSlider::_grabber_mouse_exited() {
	grabber_hovered = false;
	queue_redraw();
}

void EditorSpinSlider::set_read_only(bool in_enable) {
	read_only = in_enable;
	if (read_only) {
		_drop_input();
	}
	queue_redraw();
}

bool EditorSpinSlider::is_read_only() const {
	return read_only;
}

void EditorSpinSlider::set_flat(bool in_enable) {
	flat = in_enable;
	queue_redraw();
}

bool EditorSpinSlider::is_flat() const {
	return flat;
}

bool EditorSpinSlider::is_grabbing() const {
	return grabber_held || dragging;
}

void EditorSpinSlider::set_deferred_drag_mode_enabled(bool in_enabled) {
	deferred_drag_mode = in_enabled;
}

bool EditorSpinSlider::is_deferred_drag_mode_enabled() const {
	return deferred_drag_mode;
}

void EditorSpinSlider::_focus_entered(bool in_hide_focus) {
	if (read_only) {
		return;
	}

	_ensure_value_input();
	value_input_canceled = false;
	value_input->set_text(get_text_value());
	const Control *next = find_next_valid_focus();
	const Control *previous = find_prev_valid_focus();
	value_input->set_focus_next(next ? next->get_path() : EntityPath());
	value_input->set_focus_previous(previous ? previous->get_path() : EntityPath());
	member_callable((CanvasItem *)value_input, &CanvasItem::show).call_deferred();
	member_callable((Control *)value_input, &Control::grab_focus).call_deferred(in_hide_focus);
	member_callable(value_input, &LineEdit::select_all).call_deferred();
	emit_signal("value_focus_entered");
}

void EditorSpinSlider::register_members() {
	ClassRegistry::bind_method(D_METHOD("set_label", "label"), &EditorSpinSlider::set_label);
	ClassRegistry::bind_method(D_METHOD("get_label"), &EditorSpinSlider::get_label);

	ClassRegistry::bind_method(D_METHOD("set_suffix", "suffix"), &EditorSpinSlider::set_suffix);
	ClassRegistry::bind_method(D_METHOD("get_suffix"), &EditorSpinSlider::get_suffix);

	ClassRegistry::bind_method(D_METHOD("set_read_only", "read_only"), &EditorSpinSlider::set_read_only);
	ClassRegistry::bind_method(D_METHOD("is_read_only"), &EditorSpinSlider::is_read_only);

	ClassRegistry::bind_method(D_METHOD("set_flat", "flat"), &EditorSpinSlider::set_flat);
	ClassRegistry::bind_method(D_METHOD("is_flat"), &EditorSpinSlider::is_flat);

	ClassRegistry::bind_method(D_METHOD("set_control_state", "state"), &EditorSpinSlider::set_control_state);
	ClassRegistry::bind_method(D_METHOD("get_control_state"), &EditorSpinSlider::get_control_state);

	ClassRegistry::bind_method(D_METHOD("set_editing_integer", "editing_integer"), &EditorSpinSlider::set_editing_integer);
	ClassRegistry::bind_method(D_METHOD("is_editing_integer"), &EditorSpinSlider::is_editing_integer);

	ClassRegistry::bind_method(D_METHOD("set_deferred_drag_mode_enabled", "enabled"), &EditorSpinSlider::set_deferred_drag_mode_enabled, DEFVAL(true));
	ClassRegistry::bind_method(D_METHOD("is_deferred_drag_mode_enabled"), &EditorSpinSlider::is_deferred_drag_mode_enabled);

	ADD_PROPERTY(PropertyInfo(Variant::STRING, "label"), "set_label", "get_label");
	ADD_PROPERTY(PropertyInfo(Variant::STRING, "suffix"), "set_suffix", "get_suffix");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "read_only"), "set_read_only", "is_read_only");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "flat"), "set_flat", "is_flat");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "control_state", PROPERTY_HINT_ENUM, "Default,Prefer Slider,Hide"), "set_control_state", "get_control_state");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "editing_integer"), "set_editing_integer", "is_editing_integer");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "deferred_drag_mode"), "set_deferred_drag_mode_enabled", "is_deferred_drag_mode_enabled");

	BIND_ENUM_VALUE(CONTROL_STATE_DEFAULT);
	BIND_ENUM_VALUE(CONTROL_STATE_PREFER_SLIDER);
	BIND_ENUM_VALUE(CONTROL_STATE_HIDE);

	ADD_SIGNAL(MethodInfo("grabbed"));
	ADD_SIGNAL(MethodInfo("ungrabbed"));
	ADD_SIGNAL(MethodInfo("updown_pressed"));
	ADD_SIGNAL(MethodInfo("value_focus_entered"));
	ADD_SIGNAL(MethodInfo("value_focus_exited"));

	BIND_THEME_ITEM_EXT(Theme::DATA_TYPE_CONSTANT, EditorSpinSlider, inspector_property_height, "inspector_property_height", "Editor");
	BIND_THEME_ITEM(Theme::DATA_TYPE_CONSTANT, EditorSpinSlider, line_edit_margin);
	BIND_THEME_ITEM(Theme::DATA_TYPE_CONSTANT, EditorSpinSlider, line_edit_margin_empty);

	BIND_THEME_ITEM_EXT(Theme::DATA_TYPE_COLOR, EditorSpinSlider, font_color, "font_color", "LineEdit");
	BIND_THEME_ITEM_EXT(Theme::DATA_TYPE_COLOR, EditorSpinSlider, font_uneditable_color, "font_uneditable_color", "LineEdit");
	BIND_THEME_ITEM(Theme::DATA_TYPE_COLOR, EditorSpinSlider, label_color);
	BIND_THEME_ITEM(Theme::DATA_TYPE_COLOR, EditorSpinSlider, read_only_label_color);

	BIND_THEME_ITEM_EXT(Theme::DATA_TYPE_FONT, EditorSpinSlider, font, "font", "LineEdit");
	BIND_THEME_ITEM_EXT(Theme::DATA_TYPE_FONT_SIZE, EditorSpinSlider, font_size, "font_size", "LineEdit");

	BIND_THEME_ITEM_EXT(Theme::DATA_TYPE_STYLEBOX, EditorSpinSlider, normal, "normal", "LineEdit");
	BIND_THEME_ITEM_EXT(Theme::DATA_TYPE_STYLEBOX, EditorSpinSlider, read_only, "read_only", "LineEdit");
	BIND_THEME_ITEM_EXT(Theme::DATA_TYPE_STYLEBOX, EditorSpinSlider, focus, "focus", "LineEdit");
	BIND_THEME_ITEM(Theme::DATA_TYPE_STYLEBOX, EditorSpinSlider, label_bg);
	BIND_THEME_ITEM(Theme::DATA_TYPE_STYLEBOX, EditorSpinSlider, flat_bg);

	BIND_THEME_ITEM_CUSTOM(Theme::DATA_TYPE_ICON, EditorSpinSlider, updown_icon, "updown");
	BIND_THEME_ITEM_CUSTOM(Theme::DATA_TYPE_ICON, EditorSpinSlider, updown_disabled_icon, "updown_disabled");
	BIND_THEME_ITEM_EXT(Theme::DATA_TYPE_ICON, EditorSpinSlider, grabber_highlight, "grabber_highlight", "HSlider");
	BIND_THEME_ITEM_EXT(Theme::DATA_TYPE_ICON, EditorSpinSlider, grabber, "grabber", "HSlider");
}

void EditorSpinSlider::_ensure_value_input() {
	if (value_input) {
		return;
	}

	value_input = heap_new(LineEdit);
	value_input->set_emoji_menu_enabled(false);
	value_input->set_focus_mode(FOCUS_CLICK);
	value_input->add_theme_constant_override(CACHED_NAME("minimum_character_width"), 0);
	add_child(value_input);
	value_input->set_anchors_and_offsets_preset(PRESET_FULL_RECT);
	value_input->connect(SCENE_NAME(hidden), member_callable(this, &EditorSpinSlider::_value_input_hidden));
	value_input->connect(SCENE_NAME(text_submitted), member_callable(this, &EditorSpinSlider::_value_input_submitted));
	value_input->connect(SCENE_NAME(focus_exited), member_callable(this, &EditorSpinSlider::_value_focus_exited));
	value_input->connect(SCENE_NAME(gui_input), member_callable(this, &EditorSpinSlider::_value_input_gui_input));

	if (is_inside_stage()) {
		_update_value_input_stylebox();
	}
}

EditorSpinSlider::EditorSpinSlider() {
	set_focus_mode(FOCUS_ALL);
	grabber = heap_new(TextureRect);
	add_child(grabber);
	grabber->hide();
	grabber->set_z_index(1);
	grabber->set_mouse_filter(MOUSE_FILTER_STOP);
	grabber->connect(SCENE_NAME(mouse_entered), member_callable(this, &EditorSpinSlider::_grabber_mouse_entered));
	grabber->connect(SCENE_NAME(mouse_exited), member_callable(this, &EditorSpinSlider::_grabber_mouse_exited));
	grabber->connect(SCENE_NAME(gui_input), member_callable(this, &EditorSpinSlider::_grabber_gui_input));
}
