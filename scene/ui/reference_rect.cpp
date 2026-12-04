/**************************************************************************/
/*  reference_rect.cpp                                                    */

#include "reference_rect.h"

#include "core/config/engine.h"
#include "core/object/class_registry.h"

void ReferenceRect::_notification(int in_what) {
	switch (in_what) {
		case NOTIFICATION_DRAW: {
			if (!is_inside_stage()) {
				return;
			}
			if (Engine::get_singleton()->is_editor_hint() || !editor_only) {
				draw_rect(Rect2(Point2(), get_size()), border_color, false, border_width);
			}
		} break;
	}
}

void ReferenceRect::set_border_color(const Color &in_color) {
	if (border_color == in_color) {
		return;
	}

	border_color = in_color;
	queue_redraw();
}

Color ReferenceRect::get_border_color() const {
	return border_color;
}

void ReferenceRect::set_border_width(float in_width_arg) {
	float width_max = MAX(0.0, in_width_arg);
	if (border_width == width_max) {
		return;
	}

	border_width = width_max;
	queue_redraw();
}

float ReferenceRect::get_border_width() const {
	return border_width;
}

void ReferenceRect::set_editor_only(const bool &in_enabled) {
	if (editor_only == in_enabled) {
		return;
	}

	editor_only = in_enabled;
	queue_redraw();
}

bool ReferenceRect::get_editor_only() const {
	return editor_only;
}

void ReferenceRect::register_members() {
	ClassRegistry::bind_method(D_METHOD("get_border_color"), &ReferenceRect::get_border_color);
	ClassRegistry::bind_method(D_METHOD("set_border_color", "color"), &ReferenceRect::set_border_color);

	ClassRegistry::bind_method(D_METHOD("get_border_width"), &ReferenceRect::get_border_width);
	ClassRegistry::bind_method(D_METHOD("set_border_width", "width"), &ReferenceRect::set_border_width);

	ClassRegistry::bind_method(D_METHOD("get_editor_only"), &ReferenceRect::get_editor_only);
	ClassRegistry::bind_method(D_METHOD("set_editor_only", "enabled"), &ReferenceRect::set_editor_only);

	ADD_PROPERTY(PropertyInfo(Variant::COLOR, "border_color"), "set_border_color", "get_border_color");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "border_width", PROPERTY_HINT_RANGE, "0.0,5.0,0.1,or_greater,suffix:px"), "set_border_width", "get_border_width");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "editor_only"), "set_editor_only", "get_editor_only");
}
