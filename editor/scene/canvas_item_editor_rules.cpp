/**************************************************************************/
/*  canvas_item_editor_rules.cpp                                          */

#include "canvas_item_editor_rules.h"

namespace CanvasItemEditorRules {

real_t ruler_base_step(real_t in_zoom, real_t in_tick_scale) {
	real_t step = 100;
	// Alternate between halving and fifths so the labels land on round numbers.
	for (int i = 0; step * in_zoom > 100 * in_tick_scale; i++) {
		step /= (i % 2) ? 5.0 : 2.0;
	}
	for (int i = 0; step * in_zoom < 60 * in_tick_scale; i++) {
		step *= (i % 2) ? 2.0 : 5.0;
	}
	return step;
}

Vector2 label_offset_for_side(Side in_side, const Size2 &in_text_size) {
	switch (in_side) {
		case SIDE_LEFT:
			return Vector2(-in_text_size.x - 5, in_text_size.y / 2);
		case SIDE_TOP:
			return Vector2(-in_text_size.x / 2, -5);
		case SIDE_RIGHT:
			return Vector2(5, in_text_size.y / 2);
		case SIDE_BOTTOM:
			return Vector2(-in_text_size.x / 2, in_text_size.y + 5);
	}
	return Vector2();
}

bool is_primary_grid_line(int in_cell, int in_primary_step) {
	return in_primary_step > 1 && in_cell % in_primary_step == 0;
}

Vector<Point2> line_through_view(const Point2 &in_from, const Point2 &in_to, const Size2 &in_view_size) {
	Vector<Point2> hits;
	if (in_to.x == in_from.x) {
		hits.push_back(Point2(in_to.x, 0));
		hits.push_back(Point2(in_to.x, in_view_size.y));
		return hits;
	}
	if (in_to.y == in_from.y) {
		hits.push_back(Point2(0, in_to.y));
		hits.push_back(Point2(in_view_size.x, in_to.y));
		return hits;
	}

	const real_t y_at_left = (in_to.y * in_from.x - in_from.y * in_to.x) / (in_from.x - in_to.x);
	const real_t x_at_top = (in_to.x * in_from.y - in_from.x * in_to.y) / (in_from.y - in_to.y);
	const real_t y_at_right = ((in_to.y - in_from.y) * (in_view_size.x - in_from.x)) / (in_to.x - in_from.x) + in_from.y;
	const real_t x_at_bottom = ((in_to.x - in_from.x) * (in_view_size.y - in_from.y)) / (in_to.y - in_from.y) + in_from.x;

	if (y_at_left >= 0 && y_at_left <= in_view_size.y) {
		hits.push_back(Point2(0, y_at_left));
	}
	if (x_at_top >= 0 && x_at_top <= in_view_size.x) {
		hits.push_back(Point2(x_at_top, 0));
	}
	if (y_at_right >= 0 && y_at_right <= in_view_size.y) {
		hits.push_back(Point2(in_view_size.x, y_at_right));
	}
	if (x_at_bottom >= 0 && x_at_bottom <= in_view_size.x) {
		hits.push_back(Point2(x_at_bottom, in_view_size.y));
	}
	return hits;
}

int dragged_anchor_corner(CanvasItemManipulator::DragType in_drag) {
	switch (in_drag) {
		case CanvasItemManipulator::DRAG_ANCHOR_ALL:
		case CanvasItemManipulator::DRAG_ANCHOR_TOP_LEFT:
			return 0;
		case CanvasItemManipulator::DRAG_ANCHOR_TOP_RIGHT:
			return 1;
		case CanvasItemManipulator::DRAG_ANCHOR_BOTTOM_RIGHT:
			return 2;
		case CanvasItemManipulator::DRAG_ANCHOR_BOTTOM_LEFT:
			return 3;
		default:
			return -1;
	}
}

Rect2 anchor_handle_rect(int in_corner, bool in_rtl, const Point2 &in_anchor, const Size2 &in_size) {
	switch (in_rtl ? (in_corner ^ 1) : in_corner) {
		case 0:
			return Rect2(in_anchor - in_size, in_size);
		case 1:
			return Rect2(in_anchor - Vector2(0.0, in_size.y), Point2(-in_size.x, in_size.y));
		case 2:
			return Rect2(in_anchor, -in_size);
		default:
			return Rect2(in_anchor - Vector2(in_size.x, 0.0), Point2(in_size.x, -in_size.y));
	}
}

bool drag_changes_side(CanvasItemManipulator::DragType in_drag, Side in_side) {
	switch (in_side) {
		case SIDE_LEFT:
			return in_drag == CanvasItemManipulator::DRAG_LEFT || in_drag == CanvasItemManipulator::DRAG_TOP_LEFT || in_drag == CanvasItemManipulator::DRAG_BOTTOM_LEFT;
		case SIDE_RIGHT:
			return in_drag == CanvasItemManipulator::DRAG_RIGHT || in_drag == CanvasItemManipulator::DRAG_TOP_RIGHT || in_drag == CanvasItemManipulator::DRAG_BOTTOM_RIGHT;
		case SIDE_TOP:
			return in_drag == CanvasItemManipulator::DRAG_TOP || in_drag == CanvasItemManipulator::DRAG_TOP_LEFT || in_drag == CanvasItemManipulator::DRAG_TOP_RIGHT;
		case SIDE_BOTTOM:
			return in_drag == CanvasItemManipulator::DRAG_BOTTOM || in_drag == CanvasItemManipulator::DRAG_BOTTOM_LEFT || in_drag == CanvasItemManipulator::DRAG_BOTTOM_RIGHT;
	}
	return false;
}

bool drag_moves_or_resizes(CanvasItemManipulator::DragType in_drag) {
	return in_drag == CanvasItemManipulator::DRAG_MOVE || drag_changes_side(in_drag, SIDE_LEFT) || drag_changes_side(in_drag, SIDE_RIGHT) || drag_changes_side(in_drag, SIDE_TOP) || drag_changes_side(in_drag, SIDE_BOTTOM);
}

bool drag_moves_resizes_or_rotates(CanvasItemManipulator::DragType in_drag) {
	return in_drag == CanvasItemManipulator::DRAG_ROTATE || drag_moves_or_resizes(in_drag);
}

AngleArcs angle_arcs(const Vector2 &in_end_to_begin, real_t in_horizontal_angle, real_t in_ruler_length) {
	constexpr real_t MAX_RADIUS = 50.0;
	constexpr real_t RADIUS_PER_LENGTH = 0.1;
	const real_t vertical_angle = Math::PI / 2.0 - in_horizontal_angle;
	const bool toward_left = in_end_to_begin.x < 0;
	const bool toward_top = in_end_to_begin.y < 0;

	AngleArcs arcs;
	if (toward_left) {
		arcs.first_start = toward_top ? 3.0 * Math::PI / 2.0 - vertical_angle : Math::PI / 2.0;
		arcs.second_start = toward_top ? 0.0 : -in_horizontal_angle;
	} else {
		arcs.first_start = toward_top ? 3.0 * Math::PI / 2.0 : Math::PI / 2.0 - vertical_angle;
		arcs.second_start = toward_top ? Math::PI - in_horizontal_angle : Math::PI;
	}
	arcs.first_end = arcs.first_start + vertical_angle;
	arcs.second_end = arcs.second_start + in_horizontal_angle;

	// Each arc must fit inside its side of the triangle.
	const real_t reach = RADIUS_PER_LENGTH * in_ruler_length;
	arcs.first_radius = MIN(MIN(reach, Math::abs(in_end_to_begin.y)), MAX_RADIUS);
	arcs.second_radius = MIN(MIN(reach, Math::abs(in_end_to_begin.x)), MAX_RADIUS);
	return arcs;
}

DropHeading drop_heading(int in_kinds, int in_file_count) {
	if (in_file_count > 1) {
		return DropHeading::MULTIPLE;
	}
	// A scene beats audio, audio beats texture, so a mixed drop reads as its strongest part.
	static constexpr struct {
		int kind;
		DropHeading heading;
	} ORDER[] = {
		{ DROP_SCENE, DropHeading::SCENE },
		{ DROP_AUDIO, DropHeading::AUDIO },
		{ DROP_TEXTURE, DropHeading::TEXTURE },
		{ DROP_MESH, DropHeading::MESH },
		{ DROP_SCRIPT, DropHeading::SCRIPT },
	};
	for (const auto &entry : ORDER) {
		if (in_kinds & entry.kind) {
			return entry.heading;
		}
	}
	return DropHeading::NONE;
}

double push_and_average(double *io_history, int in_count, int &io_index, double in_sample) {
	io_history[io_index] = in_sample;
	io_index = (io_index + 1) % in_count;
	double total = 0.0;
	for (int i = 0; i < in_count; i++) {
		total += io_history[i];
	}
	return total / in_count;
}

ScrollRange scroll_range(const ScrollAxis &in_axis, real_t in_zoom) {
	const real_t visible = in_axis.view_size / in_zoom;
	ScrollRange range;
	range.needed = in_axis.area_size > visible;
	const real_t last_start = in_axis.area_start + in_axis.area_size - visible;
	range.min = MIN(in_axis.view_offset, in_axis.area_start);
	range.max = MAX(in_axis.view_offset, last_start) + in_axis.page;
	range.page = in_axis.page;
	return range;
}

KeyChannels key_channels_for_drag(CanvasItemManipulator::DragType in_drag) {
	using Drag = CanvasItemManipulator;
	KeyChannels channels;
	switch (in_drag) {
		case Drag::DRAG_ROTATE:
			channels.rotation = true;
			break;
		case Drag::DRAG_LEFT:
		case Drag::DRAG_RIGHT:
		case Drag::DRAG_TOP:
		case Drag::DRAG_BOTTOM:
		case Drag::DRAG_TOP_LEFT:
		case Drag::DRAG_TOP_RIGHT:
		case Drag::DRAG_BOTTOM_LEFT:
		case Drag::DRAG_BOTTOM_RIGHT:
		case Drag::DRAG_SCALE_BOTH:
		case Drag::DRAG_SCALE_X:
		case Drag::DRAG_SCALE_Y:
			channels.scale = true;
			break;
		case Drag::DRAG_MOVE:
		case Drag::DRAG_MOVE_X:
		case Drag::DRAG_MOVE_Y:
			channels.location = true;
			break;
		default:
			break;
	}
	return channels;
}

Vector<StringName> keyable_changes(CanvasItem *in_item, const Dictionary &in_before) {
	const StringName properties[] = { "position", "rotation", "scale", "size" };
	const Dictionary after = in_item->_edit_get_state();
	// The old values are read off the item itself, so it is put back for a moment.
	in_item->_edit_set_state(in_before);
	Vector<Variant> before;
	for (const StringName &property : properties) {
		before.push_back(in_item->get(property));
	}
	in_item->_edit_set_state(after);

	Vector<StringName> changed;
	for (int i = 0; i < before.size(); i++) {
		if (in_item->get(properties[i]) != before[i]) {
			changed.push_back(properties[i]);
		}
	}
	return changed;
}

real_t zoom_to_frame(const Size2 &in_view_size, const Size2 &in_rect_size) {
	const real_t scale_x = in_view_size.x / in_rect_size.x;
	const real_t scale_y = in_view_size.y / in_rect_size.y;
	real_t fitted = scale_x < scale_y ? scale_x : scale_y;
	fitted *= 0.90;
	return fitted;
}

Vector2 pixel_aligned_offset(const Vector2 &in_offset, real_t in_zoom) {
	const real_t factor = Math::round(in_zoom);
	if (!Math::is_zero_approx(in_zoom - factor)) {
		return in_offset;
	}
	const Vector2 whole = in_offset.floor();
	const Vector2 fraction = in_offset - whole;
	return whole + (fraction * factor).round() / factor;
}

LockSummary summarize_lock_state(const Vector<ItemMarks> &in_items) {
	LockSummary summary;
	summary.has_item = !in_items.is_empty();
	summary.all_locked = summary.has_item;
	summary.all_grouped = summary.has_item;
	for (const ItemMarks &marks : in_items) {
		summary.all_locked = summary.all_locked && marks.locked;
		summary.all_grouped = summary.all_grouped && marks.grouped;
	}
	return summary;
}

} // namespace CanvasItemEditorRules
