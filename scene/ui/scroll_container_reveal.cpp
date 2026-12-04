/**************************************************************************/
/*  scroll_container_reveal.cpp                                           */

#include "core/math/math_funcs.h"
#include "scene/ui/scroll_container.h"

namespace scroll_container_reveal {

// How far one span must move to meet another. The begin and end offsets are
// the moving span's start and end measured from the other span's. A moving
// span that fits inside the other is pulled inside, starting with the edge
// that sticks out at the start. A larger one is moved just far enough to
// cover the other span.
real_t pan_to_fit(bool in_moving_fits_inside, real_t in_begin_offset, real_t in_end_offset) {
	if (in_moving_fits_inside) {
		return in_begin_offset <= 0.0f ? in_begin_offset : (in_end_offset <= 0.0f ? 0.0f : in_end_offset);
	}
	return in_begin_offset >= 0.0f ? in_begin_offset : (in_end_offset >= 0.0f ? 0.0f : in_end_offset);
}

// True when a row or a column of the transform is zero. Such a transform
// flattens a rectangle into a line or a point.
bool is_flattened(const Transform2D &in_transform) {
	const bool off_diagonal_zero = Math::is_zero_approx(in_transform.columns[0][1]) || Math::is_zero_approx(in_transform.columns[1][0]);
	const bool diagonal_zero = Math::is_zero_approx(in_transform.columns[0][0]) || Math::is_zero_approx(in_transform.columns[1][1]);
	return off_diagonal_zero && diagonal_zero;
}

} // namespace scroll_container_reveal

// The control seen from this container, with the parts that inner scroll
// containers clip away already cut off.
struct ScrollContainer::RevealTarget {
	// Maps the control's own space into this container's space.
	Transform2D to_container;
	// The part of the control that stays visible, in the control's own space.
	Rect2 local_rect;
	// Set when an inner container clips away the whole control.
	bool obscured = false;
};

ScrollContainer::RevealTarget ScrollContainer::locate_in_view(Control *in_control) const {
	RevealTarget located;
	located.local_rect = Rect2(Point2(), in_control->get_size());

	Control *current = in_control;
	CanvasItem *parent_item = in_control->get_parent_item();
	while (parent_item) {
		ScrollContainer *container = Object::cast_to<ScrollContainer>(parent_item);
		parent_item = parent_item->get_parent_item();
		if (!container) {
			continue;
		}

		located.to_container = (container->get_global_transform().affine_inverse() * current->get_global_transform()) * located.to_container;
		if (container == this) {
			break;
		}
		current = container;

		// An inner container scrolls when it reveals the focused control, but
		// its content only moves with the next layout. Apply that shift here.
		if (revealing_for_focus) {
			located.to_container = located.to_container.translated(-container->reveal_shift);
		}

		located.local_rect = located.local_rect.intersection_transformed(located.to_container.affine_inverse(), container->get_local_visible_rect());
		if (!located.local_rect.has_area()) {
			located.obscured = true;
			break;
		}
	}
	return located;
}

// The scroll distance that brings the control into the window, using the
// least movement. Only the part of the control that is not clipped counts.
Vector2 ScrollContainer::compute_reveal_shift(const RevealTarget &in_target) const {
	using namespace scroll_container_reveal;

	const Rect2 host_window = get_local_visible_rect();
	const Rect2 target_rect = in_target.to_container.xform(in_target.local_rect);

	Vector2 begin_offset = target_rect.position - host_window.position;
	Vector2 end_offset = target_rect.get_end() - host_window.get_end();
	Vector2 shift;
	for (int axis = AXIS_X; axis <= AXIS_Y; axis++) {
		shift[axis] = pan_to_fit(host_window.size[axis] > target_rect.size[axis], begin_offset[axis], end_offset[axis]);
	}

	if (!is_flattened(in_target.to_container)) {
		return shift;
	}

	// A flattened control can still be out of reach after that shift. Look
	// at the window from the control's side and move again if so.
	Transform2D view_to_control = in_target.to_container.translated(-shift).affine_inverse();
	const Rect2 view_in_control = view_to_control.xform(host_window);
	if (in_target.local_rect.intersects(view_in_control)) {
		return shift;
	}

	begin_offset = view_in_control.position - in_target.local_rect.position;
	end_offset = view_in_control.get_end() - in_target.local_rect.get_end();
	for (int axis = AXIS_X; axis <= AXIS_Y; axis++) {
		shift[axis] = pan_to_fit(in_target.local_rect.size[axis] > view_in_control.size[axis], begin_offset[axis], end_offset[axis]);
	}
	view_to_control = view_to_control.translated(-shift).affine_inverse();
	return target_rect.position - view_to_control.xform(in_target.local_rect).position;
}

void ScrollContainer::ensure_control_visible(Control *in_control) {
	RETURN_IF_MSG(!is_ancestor_of(in_control), "Must be an ancestor of the control.");

	// Cleared before the search so an outer container never reads a stale shift.
	reveal_shift = Vector2();

	const RevealTarget located = locate_in_view(in_control);
	if (located.obscured) {
		RETURN_AFTER_ERROR_MSG("Unable to make the control visible because it is obscured by the inner ScrollContainer.");
	}

	reveal_shift = compute_reveal_shift(located);
	set_h_scroll(get_h_scroll() + reveal_shift.x);
	set_v_scroll(get_v_scroll() + reveal_shift.y);
}
