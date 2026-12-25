/**************************************************************************/
/*  audio_bus_drop.cpp                                                    */

#include "audio_bus_drop.h"

#include "core/object/class_registry.h"
#include "editor/editor_string_names.h"
#include "scene/scene_string_names.h"
#include "systems/audio/audio_system.h"

void audio_bus_draw_drop_outline(Control *in_control) {
	Color accent = in_control->get_theme_color(CACHED_NAME("accent_color"), EditorStringName(Editor));
	accent.a *= 0.7;
	in_control->draw_rect(Rect2(Point2(), in_control->get_size()), accent, false);
}

void EditorAudioBusDrop::_set_hovering(bool in_hovering) {
	if (hovering_drop != in_hovering) {
		hovering_drop = in_hovering;
		queue_redraw();
	}
}

void EditorAudioBusDrop::_notification(int in_what) {
	switch (in_what) {
		case NOTIFICATION_DRAW: {
			draw_style_box(get_theme_stylebox(CoreStringName(normal), CACHED_NAME("Button")), Rect2(Vector2(), get_size()));
			if (hovering_drop) {
				audio_bus_draw_drop_outline(this);
			}
		} break;

		case NOTIFICATION_MOUSE_ENTER: {
			_set_hovering(true);
		} break;

		case NOTIFICATION_MOUSE_EXIT:
		case NOTIFICATION_DRAG_END: {
			_set_hovering(false);
		} break;
	}
}

bool EditorAudioBusDrop::can_drop_data(const Point2 &in_point, const Variant &in_data_arg) const {
	const Dictionary drag_data = in_data_arg;
	return drag_data.has("type") && String(drag_data["type"]) == "move_audio_bus";
}

void EditorAudioBusDrop::drop_data(const Point2 &in_point, const Variant &in_data_arg) {
	const Dictionary drag_data = in_data_arg;
	emit_signal(CACHED_NAME("dropped"), drag_data["index"], AudioSystem::get_singleton()->get_bus_count());
}

void EditorAudioBusDrop::register_members() {
	ADD_SIGNAL(MethodInfo("dropped"));
}
