/**************************************************************************/
/*  spacer.cpp                                                            */

#include "spacer.h"

#include "core/object/class_registry.h"

void Spacer::set_space(const Size2 &in_space) {
	const Size2 clamped = in_space.max(Size2());
	if (space == clamped) {
		return;
	}
	space = clamped;
	update_minimum_size();
}

Size2 Spacer::get_space() const {
	return space;
}

Size2 Spacer::get_minimum_size() const {
	return space;
}

Spacer::Spacer() {
	// A gap in a menu must not swallow clicks meant for what is behind it.
	set_mouse_filter(MOUSE_FILTER_IGNORE);
}

void Spacer::register_members() {
	ClassRegistry::bind_method(D_METHOD("set_space", "space"), &Spacer::set_space);
	ClassRegistry::bind_method(D_METHOD("get_space"), &Spacer::get_space);

	ADD_PROPERTY(PropertyInfo(Variant::VECTOR2, "space", PROPERTY_HINT_NONE, "suffix:px"), "set_space", "get_space");
}
