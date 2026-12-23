/**************************************************************************/
/*  style_box_depth.cpp                                                   */
/**************************************************************************/
/*                         This file is part of:                          */
/*                             ORBLIT ENGINE                              */
/*                        https://orblitengine.com                        */
/**************************************************************************/
/* Copyright (c) 2026-present Orblit Engine contributors (see AUTHORS.md). */
/*                                                                        */
/* PolyForm Shield License 1.0.0                                          */
/*                                                                        */
/* You may use this software for any purpose except to provide a product  */
/* that competes with it. The full terms are in LICENSE.txt, or at:       */
/* https://polyformproject.org/licenses/shield/1.0.0                      */
/*                                                                        */
/* Making games, apps, tools or services with this software is not        */
/* competition with it.                                                   */
/*                                                                        */
/* As far as the law allows, the software comes as is, without any        */
/* warranty or condition.                                                 */
/**************************************************************************/

#include "style_box_depth.h"

#include "core/object/callable_mp.h"
#include "core/object/class_registry.h"

// The same shape as this box, drawing nothing but the tight shadow.
Ref<StyleBoxFlat> StyleBoxDepth::_get_contact_layer() const {
	if (contact_layer.is_valid()) {
		return contact_layer;
	}
	Ref<StyleBoxFlat> &layer = contact_layer;
	layer.instantiate();
	layer->set_draw_center(false);
	for (int i = 0; i < 4; i++) {
		layer->set_corner_radius(Corner(i), get_corner_radius(Corner(i)));
		layer->set_expand_margin(Side(i), get_expand_margin(Side(i)));
	}
	layer->set_shadow_color(contact_color);
	layer->set_shadow_size(contact_size);
	layer->set_shadow_offset(contact_offset);
	return layer;
}

void StyleBoxDepth::_drop_contact_layer() {
	contact_layer.unref();
}

StyleBoxDepth::StyleBoxDepth() {
	// Every setter here and in the base reports the change.
	connect_changed(member_callable(this, &StyleBoxDepth::_drop_contact_layer));
}

void StyleBoxDepth::set_contact_shadow(const Color &in_color, int in_size_arg, const Point2 &in_offset_arg) {
	contact_color = in_color;
	contact_size = in_size_arg;
	contact_offset = in_offset_arg;
	emit_changed();
}

void StyleBoxDepth::set_contact_shadow_color(const Color &in_color) {
	set_contact_shadow(in_color, contact_size, contact_offset);
}

Color StyleBoxDepth::get_contact_shadow_color() const {
	return contact_color;
}

void StyleBoxDepth::set_contact_shadow_size(int in_size_arg) {
	set_contact_shadow(contact_color, in_size_arg, contact_offset);
}

int StyleBoxDepth::get_contact_shadow_size() const {
	return contact_size;
}

void StyleBoxDepth::set_contact_shadow_offset(const Point2 &in_offset_arg) {
	set_contact_shadow(contact_color, contact_size, in_offset_arg);
}

Point2 StyleBoxDepth::get_contact_shadow_offset() const {
	return contact_offset;
}

Rect2 StyleBoxDepth::get_draw_rect(const Rect2 &in_rect_arg) const {
	const Rect2 base = StyleBoxFlat::get_draw_rect(in_rect_arg);
	return base.merge(_get_contact_layer()->get_draw_rect(in_rect_arg));
}

void StyleBoxDepth::draw(RID in_canvas_item, const Rect2 &in_rect_arg) const {
	_get_contact_layer()->draw(in_canvas_item, in_rect_arg);
	StyleBoxFlat::draw(in_canvas_item, in_rect_arg);
}

void StyleBoxDepth::register_members() {
	ClassRegistry::bind_method(D_METHOD("set_contact_shadow_color", "color"), &StyleBoxDepth::set_contact_shadow_color);
	ClassRegistry::bind_method(D_METHOD("get_contact_shadow_color"), &StyleBoxDepth::get_contact_shadow_color);
	ClassRegistry::bind_method(D_METHOD("set_contact_shadow_size", "size"), &StyleBoxDepth::set_contact_shadow_size);
	ClassRegistry::bind_method(D_METHOD("get_contact_shadow_size"), &StyleBoxDepth::get_contact_shadow_size);
	ClassRegistry::bind_method(D_METHOD("set_contact_shadow_offset", "offset"), &StyleBoxDepth::set_contact_shadow_offset);
	ClassRegistry::bind_method(D_METHOD("get_contact_shadow_offset"), &StyleBoxDepth::get_contact_shadow_offset);

	ADD_GROUP("Contact Shadow", "contact_shadow_");
	ADD_PROPERTY(PropertyInfo(Variant::COLOR, "contact_shadow_color"), "set_contact_shadow_color", "get_contact_shadow_color");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "contact_shadow_size", PROPERTY_HINT_RANGE, "0,100,1,or_greater,suffix:px"), "set_contact_shadow_size", "get_contact_shadow_size");
	ADD_PROPERTY(PropertyInfo(Variant::VECTOR2, "contact_shadow_offset", PROPERTY_HINT_NONE, "suffix:px"), "set_contact_shadow_offset", "get_contact_shadow_offset");
}
