/**************************************************************************/
/*  slider.cpp                                                            */

#include "slider.h"

#include "core/config/engine.h"
#include "core/object/class_registry.h"
#include "scene/theme/theme_db.h"
#include "systems/display/accessibility_system.h"

Slider::Slider(Orientation in_orientation) :
		orientation(in_orientation) {
	set_focus_mode(FOCUS_ALL);
}

Size2 Slider::get_minimum_size() const {
	const int cross_axis = 1 - orientation;
	const Size2i track = theme_cache.slider_style->get_minimum_size();
	const Size2i grabber = theme_cache.grabber_icon->get_size();

	// The track sets the length. Across the slider, the grabber can be wider
	// than the track.
	Size2i minimum = track;
	minimum[cross_axis] = MAX(track[cross_axis], grabber[cross_axis]);
	return minimum;
}

bool Slider::is_highlighted() const {
	return editable && (mouse_inside || has_focus(true));
}

const Ref<Texture2D> &Slider::get_grabber_icon() const {
	if (!editable) {
		return theme_cache.grabber_disabled_icon;
	}
	return is_highlighted() ? theme_cache.grabber_hl_icon : theme_cache.grabber_icon;
}

void Slider::set_ticks(int in_count) {
	if (ticks == in_count) {
		return;
	}
	ticks = in_count;
	queue_redraw();
}

void Slider::set_ticks_on_borders(bool in_on_borders) {
	if (ticks_on_borders == in_on_borders) {
		return;
	}
	ticks_on_borders = in_on_borders;
	queue_redraw();
}

void Slider::set_ticks_position(TickPosition in_ticks_position) {
	if (ticks_position == in_ticks_position) {
		return;
	}
	ticks_position = in_ticks_position;
	queue_redraw();
}

void Slider::set_editable(bool in_editable) {
	if (editable == in_editable) {
		return;
	}
	// A drag cannot outlive the right to edit.
	drag.active = false;
	editable = in_editable;
	queue_redraw();
}

void Slider::_notification(int in_what) {
	switch (in_what) {
		case NOTIFICATION_INTERNAL_FRAME: {
			repeat_held_directions();
		} break;

		case NOTIFICATION_ACCESSIBILITY_UPDATE: {
			const RID element = get_accessibility_element();
			RETURN_IF(element.is_null());

			AccessibilitySystem::get_singleton()->update_set_role(element, AccessibilitySystemEnums::AccessibilityRole::ROLE_SLIDER);
		} break;

		case NOTIFICATION_THEME_CHANGED: {
			update_minimum_size();
			queue_redraw();
		} break;

		case NOTIFICATION_MOUSE_ENTER: {
			mouse_inside = true;
			queue_redraw();
		} break;

		case NOTIFICATION_MOUSE_EXIT: {
			mouse_inside = false;
			queue_redraw();
		} break;

		case NOTIFICATION_VISIBILITY_CHANGED:
		case NOTIFICATION_EXIT_STAGE: {
			mouse_inside = false;
			drag.active = false;
		} break;

		case NOTIFICATION_DRAW: {
			draw_slider();
		} break;
	}
}

void Slider::_validate_property(PropertyInfo &in_property) const {
	if (!Engine::get_singleton()->is_editor_hint()) {
		return;
	}
	// The same four positions read differently on each axis.
	if (in_property.name == "ticks_position") {
		in_property.hint_string = orientation == VERTICAL ? "Right,Left,Both,Center" : "Bottom,Top,Both,Center";
	}
}

void Slider::register_members() {
	// The order of these calls is the order of the methods in the API dump.
	ClassRegistry::bind_method(D_METHOD("set_ticks", "count"), &Slider::set_ticks);
	ClassRegistry::bind_method(D_METHOD("get_ticks"), &Slider::get_ticks);

	ClassRegistry::bind_method(D_METHOD("get_ticks_on_borders"), &Slider::get_ticks_on_borders);
	ClassRegistry::bind_method(D_METHOD("set_ticks_on_borders", "ticks_on_border"), &Slider::set_ticks_on_borders);

	ClassRegistry::bind_method(D_METHOD("get_ticks_position"), &Slider::get_ticks_position);
	// The argument name is part of the published API.
	ClassRegistry::bind_method(D_METHOD("set_ticks_position", "ticks_on_border"), &Slider::set_ticks_position);

	ClassRegistry::bind_method(D_METHOD("set_editable", "editable"), &Slider::set_editable);
	ClassRegistry::bind_method(D_METHOD("is_editable"), &Slider::is_editable);
	ClassRegistry::bind_method(D_METHOD("set_scrollable", "scrollable"), &Slider::set_scrollable);
	ClassRegistry::bind_method(D_METHOD("is_scrollable"), &Slider::is_scrollable);

	ADD_SIGNAL(MethodInfo("drag_started"));
	ADD_SIGNAL(MethodInfo("drag_ended", PropertyInfo(Variant::BOOL, "value_changed")));

	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "editable"), "set_editable", "is_editable");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "scrollable"), "set_scrollable", "is_scrollable");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "tick_count", PROPERTY_HINT_RANGE, "0,4096,1"), "set_ticks", "get_ticks");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "ticks_on_borders"), "set_ticks_on_borders", "get_ticks_on_borders");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "ticks_position", PROPERTY_HINT_ENUM), "set_ticks_position", "get_ticks_position");

	BIND_ENUM_VALUE(TICK_POSITION_BOTTOM_RIGHT);
	BIND_ENUM_VALUE(TICK_POSITION_TOP_LEFT);
	BIND_ENUM_VALUE(TICK_POSITION_BOTH);
	BIND_ENUM_VALUE(TICK_POSITION_CENTER);

	BIND_THEME_ITEM_CUSTOM(Theme::DATA_TYPE_STYLEBOX, Slider, slider_style, "slider");
	BIND_THEME_ITEM_CUSTOM(Theme::DATA_TYPE_STYLEBOX, Slider, grabber_area_style, "grabber_area");
	BIND_THEME_ITEM_CUSTOM(Theme::DATA_TYPE_STYLEBOX, Slider, grabber_area_hl_style, "grabber_area_highlight");

	BIND_THEME_ITEM_CUSTOM(Theme::DATA_TYPE_ICON, Slider, grabber_icon, "grabber");
	BIND_THEME_ITEM_CUSTOM(Theme::DATA_TYPE_ICON, Slider, grabber_hl_icon, "grabber_highlight");
	BIND_THEME_ITEM_CUSTOM(Theme::DATA_TYPE_ICON, Slider, grabber_disabled_icon, "grabber_disabled");
	BIND_THEME_ITEM_CUSTOM(Theme::DATA_TYPE_ICON, Slider, tick_icon, "tick");

	BIND_THEME_ITEM(Theme::DATA_TYPE_CONSTANT, Slider, center_grabber);
	BIND_THEME_ITEM(Theme::DATA_TYPE_CONSTANT, Slider, grabber_offset);
	BIND_THEME_ITEM(Theme::DATA_TYPE_CONSTANT, Slider, grabber_max_size);
	BIND_THEME_ITEM(Theme::DATA_TYPE_CONSTANT, Slider, tick_offset);
	BIND_THEME_ITEM(Theme::DATA_TYPE_CONSTANT, Slider, tick_max_size);

	BIND_THEME_ITEM(Theme::DATA_TYPE_SOUND, Slider, focus_sound);
	BIND_THEME_ITEM(Theme::DATA_TYPE_SOUND, Slider, drag_started_sound);
	BIND_THEME_ITEM(Theme::DATA_TYPE_SOUND, Slider, drag_ended_sound);
	BIND_THEME_ITEM(Theme::DATA_TYPE_SOUND, Slider, value_changed_sound);
	BIND_THEME_ITEM(Theme::DATA_TYPE_SOUND, Slider, value_change_rejected_sound);
}
