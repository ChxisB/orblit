/**************************************************************************/
/*  animation_bezier_editor_input.cpp                                     */

#include "core/object/callable_mp.h"
#include "editor/animation/animation_bezier_editor.h"
#include "editor/settings/editor_settings.h"
#include "scene/ui/view_panner.h"

void AnimationBezierTrackEdit::gui_input(const Ref<InputEvent> &in_event) {
	RETURN_IF(in_event.is_null());

	if (panner->gui_input(in_event)) {
		accept_event();
		return;
	}

	if (in_event->is_pressed()) {
		_handle_edit_shortcuts(in_event);
	}

	const Ref<InputEventKey> key_event = in_event;
	if (key_event.is_valid() && key_event->is_pressed() && _handle_view_shortcuts(in_event)) {
		return;
	}

	const Ref<InputEventMouseButton> button = in_event;
	if (button.is_valid() && button->is_pressed()) {
		if (button->get_button_index() == MouseButton::RIGHT) {
			_show_context_menu(button);
		}
		if (button->get_button_index() == MouseButton::LEFT) {
			_press_left(button);
		}
	}
	if (button.is_valid() && !button->is_pressed()) {
		_release_left(button);
	}

	const Ref<InputEventMouseMotion> motion = in_event;
	if (motion.is_valid() && key_drag.pending) {
		_drag_keys(motion);
	}
	if (motion.is_valid() && box_drag.pending) {
		_drag_box(motion);
	}
	if (motion.is_valid() && scale_drag.active && !read_only) {
		_drag_scale(motion);
	}
	if (motion.is_valid() && handle_drag.side != 0) {
		_drag_handle(motion);
	}
}

void AnimationBezierTrackEdit::_handle_edit_shortcuts(const Ref<InputEvent> &in_event) {
	enum class Edit {
		DUPLICATE,
		CUT,
		COPY,
		PASTE,
		REMOVE,
	};
	struct EditShortcut {
		const char *name;
		Edit edit;
	};
	static const EditShortcut shortcuts[] = {
		{ "animation_editor/duplicate_selected_keys", Edit::DUPLICATE },
		{ "animation_editor/cut_selected_keys", Edit::CUT },
		{ "animation_editor/copy_selected_keys", Edit::COPY },
		{ "animation_editor/paste_keys", Edit::PASTE },
		{ "animation_editor/delete_selection", Edit::REMOVE },
	};

	for (const EditShortcut &shortcut : shortcuts) {
		if (!ED_IS_SHORTCUT(shortcut.name, in_event)) {
			continue;
		}

		// A read only animation still swallows the key, so it does not reach another editor.
		if (!read_only) {
			switch (shortcut.edit) {
				case Edit::DUPLICATE:
					duplicate_selected_keys(-1.0, false);
					break;
				case Edit::CUT:
					copy_selected_keys(true);
					break;
				case Edit::COPY:
					copy_selected_keys(false);
					break;
				case Edit::PASTE:
					paste_keys(-1.0, false);
					break;
				case Edit::REMOVE:
					delete_selection();
					break;
			}
		}
		accept_event();
	}
}

bool AnimationBezierTrackEdit::_handle_view_shortcuts(const Ref<InputEvent> &in_event) {
	if (ED_IS_SHORTCUT("animation_bezier_editor/focus", in_event)) {
		_focus_keys();
	} else if (ED_IS_SHORTCUT("animation_bezier_editor/select_all_keys", in_event)) {
		_select_all_keys();
		queue_redraw();
	} else if (ED_IS_SHORTCUT("animation_bezier_editor/deselect_all_keys", in_event)) {
		selection.clear();
		emit_signal(CACHED_NAME("clear_selection"));
		queue_redraw();
	} else {
		return false;
	}

	accept_event();
	return true;
}

void AnimationBezierTrackEdit::_select_all_keys() {
	for (int i = 0; i < edit_points.size(); i++) {
		const EditPoint &point = edit_points[i];
		_select_at_anim(animation, point.track, animation->track_get_key_time(point.track, point.key), i == 0);
	}
}

void AnimationBezierTrackEdit::_focus_keys() {
	// Without a selection every key in view counts. With one, its keys and their direct neighbors do.
	SelectionSet focused;
	if (selection.is_empty()) {
		for (const EditPoint &point : edit_points) {
			focused.insert(IntPair(point.track, point.key));
		}
	}
	for (const IntPair &key : selection) {
		focused.insert(key);
		if (key.second > 0) {
			focused.insert(IntPair(key.first, key.second - 1));
		}
		if (key.second < animation->track_get_key_count(key.first) - 1) {
			focused.insert(IntPair(key.first, key.second + 1));
		}
	}
	if (focused.is_empty()) {
		return;
	}

	AnimationBezierRules::KeyExtents extents;
	for (const IntPair &key : focused) {
		extents.include(animation->track_get_key_time(key.first, key.second), animation->bezier_track_get_key_value(key.first, key.second));
	}

	const float width = get_size().width - timeline->get_name_limit() - timeline->get_buttons_width();
	const AnimationBezierRules::FocusRange range = AnimationBezierRules::get_focus_range(extents.min_time, extents.max_time, width);

	const bool has_time_span = Math::is_finite(range.start_time) && Math::is_finite(extents.max_time) && extents.max_time - range.start_time > CMP_EPSILON;
	if (has_time_span) {
		timeline->get_zoom()->set_value(timeline->get_zoom()->get_max() - range.zoom_step);
		member_callable((Range *)timeline, &Range::set_value).call_deferred(range.start_time);
	}
	if (Math::is_finite(extents.min_value) && Math::is_finite(extents.max_value)) {
		_zoom_vertically(extents.min_value, extents.max_value);
	}
	queue_redraw();
}
