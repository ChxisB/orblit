/**************************************************************************/
/*  canvas_modulate.cpp                                                   */

#include "canvas_modulate.h"

#include "core/object/class_registry.h"
#include "scene/stage/stage.h"
#include "systems/rendering/rendering_system.h"

void CanvasModulate::_on_in_canvas_visibility_changed(bool in_new_visibility) {
	RID canvas = get_canvas();
	StringName group_name = "_canvas_modulate_" + itos(canvas.get_id());

	RETURN_IF_MSG(in_new_visibility == is_in_group(group_name), vformat("CanvasModulate becoming %s in the canvas already %s in the modulate group. Buggy logic, please report.", in_new_visibility ? "visible" : "invisible", in_new_visibility ? "was" : "was not"));

	if (in_new_visibility) {
		bool has_active_canvas_modulate = get_stage()->has_group(group_name); // Group would be removed if empty; otherwise one CanvasModulate within must be active.
		add_to_group(group_name);
		if (!has_active_canvas_modulate) {
			is_active = true;
			RS::get_singleton()->canvas_set_modulate(canvas, color);
		}
	} else {
		remove_from_group(group_name);
		if (is_active) {
			is_active = false;
			CanvasModulate *new_active = Object::cast_to<CanvasModulate>(get_stage()->get_first_entity_in_group(group_name));
			if (new_active) {
				new_active->is_active = true;
				RS::get_singleton()->canvas_set_modulate(canvas, new_active->color);
			} else {
				RS::get_singleton()->canvas_set_modulate(canvas, Color(1, 1, 1, 1));
			}
		}
	}

	update_configuration_warnings();
}

void CanvasModulate::_notification(int in_what) {
	switch (in_what) {
		case NOTIFICATION_ENTER_CANVAS: {
			is_in_canvas = true;
			bool visible_in_tree = is_visible_in_stage();
			if (visible_in_tree) {
				_on_in_canvas_visibility_changed(true);
			}
			was_visible_in_tree = visible_in_tree;
		} break;

		case NOTIFICATION_EXIT_CANVAS: {
			is_in_canvas = false;
			if (was_visible_in_tree) {
				_on_in_canvas_visibility_changed(false);
			}
		} break;

		case NOTIFICATION_VISIBILITY_CHANGED: {
			if (!is_in_canvas) {
				return;
			}

			bool visible_in_tree = is_visible_in_stage();
			if (visible_in_tree == was_visible_in_tree) {
				return;
			}

			_on_in_canvas_visibility_changed(visible_in_tree);

			was_visible_in_tree = visible_in_tree;
		} break;
	}
}

void CanvasModulate::register_members() {
	ClassRegistry::bind_method(D_METHOD("set_color", "color"), &CanvasModulate::set_color);
	ClassRegistry::bind_method(D_METHOD("get_color"), &CanvasModulate::get_color);

	ADD_PROPERTY(PropertyInfo(Variant::COLOR, "color"), "set_color", "get_color");
}

void CanvasModulate::set_color(const Color &in_color) {
	color = in_color;
	if (is_active) {
		RS::get_singleton()->canvas_set_modulate(get_canvas(), color);
	}
}

Color CanvasModulate::get_color() const {
	return color;
}

PackedStringArray CanvasModulate::get_configuration_warnings() const {
	PackedStringArray warnings = Entity2D::get_configuration_warnings();

	if (is_in_canvas && is_visible_in_stage()) {
		Vector<Entity *> nodes = get_stage()->get_entities_in_group("_canvas_modulate_" + itos(get_canvas().get_id()));

		if (nodes.size() > 1) {
			warnings.push_back(RTR("Only one visible CanvasModulate is allowed per canvas.\nWhen there are more than one, only one of them will be active. Which one is undefined."));
		}
	}

	return warnings;
}

CanvasModulate::CanvasModulate() {
}

CanvasModulate::~CanvasModulate() {
}
