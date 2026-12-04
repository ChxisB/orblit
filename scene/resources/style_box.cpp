/**************************************************************************/
/*  style_box.cpp                                                         */

#include "style_box.h"

#include "core/object/class_registry.h"
#include "scene/stage/canvas_item.h"

Size2 StyleBox::get_minimum_size() const {
	Size2 min_size = Size2(get_margin(SIDE_LEFT) + get_margin(SIDE_RIGHT), get_margin(SIDE_TOP) + get_margin(SIDE_BOTTOM));
	Size2 custom_size;
	ORBLIT_VIRTUAL_CALL(_get_minimum_size, custom_size);

	if (min_size.x < custom_size.x) {
		min_size.x = custom_size.x;
	}
	if (min_size.y < custom_size.y) {
		min_size.y = custom_size.y;
	}

	return min_size;
}

void StyleBox::set_content_margin(Side in_side, float in_value) {
	RETURN_IF_BAD_INDEX((int)in_side, 4);

	content_margin[in_side] = in_value;
	emit_changed();
}

void StyleBox::set_content_margin_all(float in_value) {
	for (int i = 0; i < 4; i++) {
		content_margin[i] = in_value;
	}
	emit_changed();
}

void StyleBox::set_content_margin_individual(float in_left_arg, float in_top, float in_right_arg, float in_bottom) {
	content_margin[SIDE_LEFT] = in_left_arg;
	content_margin[SIDE_TOP] = in_top;
	content_margin[SIDE_RIGHT] = in_right_arg;
	content_margin[SIDE_BOTTOM] = in_bottom;
	emit_changed();
}

float StyleBox::get_content_margin(Side in_side) const {
	RETURN_VALUE_IF_BAD_INDEX((int)in_side, 4, 0.0);

	return content_margin[in_side];
}

float StyleBox::get_margin(Side in_side) const {
	RETURN_VALUE_IF_BAD_INDEX((int)in_side, 4, 0.0);

	if (content_margin[in_side] < 0) {
		return get_style_margin(in_side);
	} else {
		return content_margin[in_side];
	}
}

Point2 StyleBox::get_offset() const {
	return Point2(get_margin(SIDE_LEFT), get_margin(SIDE_TOP));
}

void StyleBox::draw(RID in_canvas_item, const Rect2 &in_rect_arg) const {
	ORBLIT_VIRTUAL_CALL(_draw, in_canvas_item, in_rect_arg);
}

Rect2 StyleBox::get_draw_rect(const Rect2 &in_rect_arg) const {
	Rect2 ret;
	if (ORBLIT_VIRTUAL_CALL(_get_draw_rect, in_rect_arg, ret)) {
		return ret;
	}
	return in_rect_arg;
}

CanvasItem *StyleBox::get_current_item_drawn() const {
	return CanvasItem::get_current_item_drawn();
}

bool StyleBox::test_mask(const Point2 &in_point, const Rect2 &in_rect_arg) const {
	bool ret = true;
	ORBLIT_VIRTUAL_CALL(_test_mask, in_point, in_rect_arg, ret);
	return ret;
}

void StyleBox::register_members() {
	ClassRegistry::bind_method(D_METHOD("get_minimum_size"), &StyleBox::get_minimum_size);

	ClassRegistry::bind_method(D_METHOD("set_content_margin", "margin", "offset"), &StyleBox::set_content_margin);
	ClassRegistry::bind_method(D_METHOD("set_content_margin_all", "offset"), &StyleBox::set_content_margin_all);
	ClassRegistry::bind_method(D_METHOD("get_content_margin", "margin"), &StyleBox::get_content_margin);

	ClassRegistry::bind_method(D_METHOD("get_margin", "margin"), &StyleBox::get_margin);
	ClassRegistry::bind_method(D_METHOD("get_offset"), &StyleBox::get_offset);

	ClassRegistry::bind_method(D_METHOD("draw", "canvas_item", "rect"), &StyleBox::draw);
	ClassRegistry::bind_method(D_METHOD("get_current_item_drawn"), &StyleBox::get_current_item_drawn);

	ClassRegistry::bind_method(D_METHOD("test_mask", "point", "rect"), &StyleBox::test_mask);

	ADD_GROUP("Content Margins", "content_margin_");
	ADD_PROPERTYI(PropertyInfo(Variant::FLOAT, "content_margin_left", PROPERTY_HINT_RANGE, "-1,2048,1,suffix:px"), "set_content_margin", "get_content_margin", SIDE_LEFT);
	ADD_PROPERTYI(PropertyInfo(Variant::FLOAT, "content_margin_top", PROPERTY_HINT_RANGE, "-1,2048,1,suffix:px"), "set_content_margin", "get_content_margin", SIDE_TOP);
	ADD_PROPERTYI(PropertyInfo(Variant::FLOAT, "content_margin_right", PROPERTY_HINT_RANGE, "-1,2048,1,suffix:px"), "set_content_margin", "get_content_margin", SIDE_RIGHT);
	ADD_PROPERTYI(PropertyInfo(Variant::FLOAT, "content_margin_bottom", PROPERTY_HINT_RANGE, "-1,2048,1,suffix:px"), "set_content_margin", "get_content_margin", SIDE_BOTTOM);

	ORBLIT_VIRTUAL_BIND(_draw, "to_canvas_item", "rect")
	ORBLIT_VIRTUAL_BIND(_get_draw_rect, "rect")
	ORBLIT_VIRTUAL_BIND(_get_minimum_size)
	ORBLIT_VIRTUAL_BIND(_test_mask, "point", "rect")
}

StyleBox::StyleBox() {
	for (int i = 0; i < 4; i++) {
		content_margin[i] = -1;
	}
}
