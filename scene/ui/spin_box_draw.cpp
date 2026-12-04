/**************************************************************************/
/*  spin_box_draw.cpp                                                     */

#include "scene/ui/spin_box.h"

SpinBox::ArrowHit SpinBox::ButtonLayout::arrow_at(const Point2 &in_point) const {
	if (up_rect().has_point(in_point)) {
		return UP_ARROW;
	}
	if (down_rect().has_point(in_point)) {
		return DOWN_ARROW;
	}
	return NO_ARROW;
}

// The icon size after the theme's width limit, rounded to whole pixels. Taller icons shrink with it.
Size2 SpinBox::_icon_extent(const Ref<Texture2D> &in_icon) const {
	Size2 extent = in_icon->get_size();
	const int max_width = theme_cache.icon_max_width;
	if (max_width > 0 && extent.width > max_width) {
		extent.height = extent.height * max_width / extent.width;
		extent.width = max_width;
	}
	return extent.round();
}

int SpinBox::_widest_icon_width() const {
	const Ref<Texture2D> *const icons[] = {
		&theme_cache.up_icon,
		&theme_cache.up_hover_icon,
		&theme_cache.up_pressed_icon,
		&theme_cache.up_disabled_icon,
		&theme_cache.down_icon,
		&theme_cache.down_hover_icon,
		&theme_cache.down_pressed_icon,
		&theme_cache.down_disabled_icon,
	};

	int widest = 0;
	for (const Ref<Texture2D> *icon : icons) {
		widest = MAX(widest, (*icon)->get_width());
	}
	if (theme_cache.icon_max_width > 0) {
		widest = MIN(widest, theme_cache.icon_max_width);
	}
	return widest;
}

SpinBox::Appearance SpinBox::_appearance_of(const ButtonState &in_state) const {
	if (in_state.disabled || !is_editable()) {
		return LOOK_DISABLED;
	}
	// While a drag scrubs the value, the pointer is not aimed at a button.
	if (drag.active) {
		return LOOK_IDLE;
	}
	if (in_state.pressed) {
		return LOOK_PRESSED;
	}
	return in_state.hovered ? LOOK_HOVERED : LOOK_IDLE;
}

SpinBox::ButtonLook SpinBox::_up_look(Appearance in_appearance) const {
	switch (in_appearance) {
		case LOOK_DISABLED:
			return { theme_cache.up_disabled_stylebox, theme_cache.up_disabled_icon };
		case LOOK_PRESSED:
			return { theme_cache.up_pressed_stylebox, theme_cache.up_pressed_icon };
		case LOOK_HOVERED:
			return { theme_cache.up_hover_stylebox, theme_cache.up_hover_icon };
		default:
			return { theme_cache.up_base_stylebox, theme_cache.up_icon };
	}
}

SpinBox::ButtonLook SpinBox::_down_look(Appearance in_appearance) const {
	switch (in_appearance) {
		case LOOK_DISABLED:
			return { theme_cache.down_disabled_stylebox, theme_cache.down_disabled_icon };
		case LOOK_PRESSED:
			return { theme_cache.down_pressed_stylebox, theme_cache.down_pressed_icon };
		case LOOK_HOVERED:
			return { theme_cache.down_hover_stylebox, theme_cache.down_hover_icon };
		default:
			return { theme_cache.down_base_stylebox, theme_cache.down_icon };
	}
}

SpinBox::ButtonLook SpinBox::_look_of(ArrowHit in_arrow) const {
	if (in_arrow == UP_ARROW) {
		return _up_look(_appearance_of(up_state));
	}
	return _down_look(_appearance_of(down_state));
}

// Sizes the arrow block from the theme and the node size, and shrinks the text field to make room for it.
void SpinBox::_update_layout() {
	const int gap = theme_cache.field_and_buttons_separation;
	const int wanted_block = theme_cache.buttons_width + gap;
	// A negative button width asks for the widest icon.
	const int block = theme_cache.buttons_width < 0 ? MAX(_widest_icon_width() + gap, wanted_block) : wanted_block;

	if (block != arrow_layout.block_width) {
		line_edit->set_offset(SIDE_LEFT, 0);
		line_edit->set_offset(SIDE_RIGHT, -block);
		arrow_layout.block_width = block;
	}

	const Size2i size = get_size();
	const bool rtl = is_layout_rtl();
	ButtonLayout &layout = arrow_layout;

	layout.button_width = block - gap;
	layout.gap_height = CLAMP(theme_cache.buttons_vertical_separation, 0, size.height);
	layout.left = rtl ? 0 : size.width - layout.button_width;
	layout.up_height = (size.height - layout.gap_height) / 2;
	layout.down_height = size.height - layout.up_height - layout.gap_height;
	layout.down_top = size.height - layout.down_height;
	layout.field_gap_left = rtl ? layout.button_width : size.width - block;
}

void SpinBox::_draw_icon(const ButtonLook &in_look, const Rect2 &in_button) {
	const Size2 extent = _icon_extent(in_look.icon);
	const int left = in_button.position.x + (in_button.size.width - extent.width) / 2;
	const int top = in_button.position.y + (in_button.size.height - extent.height) / 2;
	draw_texture_rect(in_look.icon, Rect2(Point2i(left, top), extent));
}

void SpinBox::_draw_buttons() {
	const Size2i size = get_size();
	const ButtonLayout &layout = arrow_layout;
	const ButtonLook up = _look_of(UP_ARROW);
	const ButtonLook down = _look_of(DOWN_ARROW);

	draw_style_box(theme_cache.up_down_buttons_separator, Rect2(layout.left, layout.up_height, layout.button_width, layout.gap_height));
	draw_style_box(theme_cache.field_and_buttons_separator, Rect2(layout.field_gap_left, 0, theme_cache.field_and_buttons_separation, size.height));

	draw_style_box(up.box, layout.up_rect());
	draw_style_box(down.box, layout.down_rect());

	_draw_icon(up, layout.up_rect());
	_draw_icon(down, layout.down_rect());
}
