/**************************************************************************/
/*  texture_region_editor_input.cpp                                       */

#include "core/input/input.h"
#include "core/os/keyboard.h"
#include "editor/editor_undo_redo_manager.h"
#include "editor/scene/texture/texture_region_editor_plugin.h"
#include "editor/themes/editor_scale.h"
#include "scene/ui/scroll_bar.h"
#include "scene/ui/view_panner.h"

using TextureRegionGeometry::MARGIN_SIDES;

Point2 TextureRegionEditor::_snap(const Point2 &p_point) const {
	if (snap_mode == SNAP_PIXEL) {
		return p_point.snappedf(1);
	}
	return snap_mode == SNAP_GRID ? grid.snap(p_point) : p_point;
}

int TextureRegionEditor::_find_handle(const Point2 &p_position) const {
	// Sizes are in screen pixels, so they shrink in texture space as the view zooms in.
	const Point2 point = _get_view_transform().affine_inverse().xform(p_position);
	return TextureRegionGeometry::find_handle(region, point, (8 * EDSCALE) / zoom, (16 * EDSCALE) / zoom);
}

int TextureRegionEditor::_find_margin(const Point2 &p_position) const {
	float widths[TextureRegionGeometry::MARGIN_COUNT] = {};
	for (int i = 0; i < TextureRegionGeometry::MARGIN_COUNT; i++) {
		widths[i] = target.get_margin(MARGIN_SIDES[i]);
	}
	const Point2 point = _get_view_transform().affine_inverse().xform(p_position);
	return TextureRegionGeometry::find_margin(region, widths, point, (8 * EDSCALE) / zoom);
}

bool TextureRegionEditor::_asks_to_cancel(const Ref<InputEvent> &p_event) const {
	const Ref<InputEventMouseButton> button = p_event;
	if (button.is_valid() && button->get_button_index() == MouseButton::RIGHT) {
		return button->is_pressed();
	}
	return p_event.is_valid() && p_event->is_action_pressed(CACHED_NAME("ui_cancel"), false, true);
}

void TextureRegionEditor::_on_overlay_input(const Ref<InputEvent> &p_event) {
	if (panner->gui_input(p_event, overlay->get_global_rect())) {
		return;
	}

	const Ref<InputEventMouseButton> button = p_event;
	if (button.is_valid() && button->get_button_index() == MouseButton::LEFT) {
		if (button->is_pressed() && !panner->is_panning()) {
			_press(button->get_position());
		} else if (!button->is_pressed() && dragging) {
			_commit_drag();
		}
	}

	if (dragging && _asks_to_cancel(p_event)) {
		_cancel_drag();
	}

	const Ref<InputEventMouseMotion> motion = p_event;
	if (dragging && motion.is_valid()) {
		_drag(motion);
	}
	_handle_gesture(p_event);
}

// Handles win over margins, and margins over whatever the region or texture offers.
void TextureRegionEditor::_press(const Point2 &p_position) {
	const Point2 point = _get_view_transform().affine_inverse().xform(p_position);
	drag_origin = _snap(point);
	dragging = true;
	dragged_handle = _find_handle(p_position);
	region_before = target.get_region();
	if (dragged_handle >= 0) {
		return;
	}

	if (target.has_margins()) {
		_press_margin(p_position);
	}
	if (dragged_margin >= 0) {
		return;
	}

	if (snap_mode == SNAP_AUTOSLICE) {
		_pick_island(point);
	} else {
		_press_inside(point);
	}
}

void TextureRegionEditor::_press_margin(const Point2 &p_position) {
	dragged_margin = _find_margin(p_position);
	if (dragged_margin >= 0) {
		margin_before = target.get_margin(MARGIN_SIDES[dragged_margin]);
		// Margins are dragged by screen distance.
		drag_origin = p_position;
	}
}

// Pressing inside moves the region. Pressing outside starts a new one.
void TextureRegionEditor::_press_inside(const Point2 &p_point) {
	if (region.has_point(p_point)) {
		drag_origin = p_point;
		moving = true;
	} else {
		creating = true;
		region = Rect2(drag_origin, Size2());
	}
}

// Clicking a sliced island selects it. Ctrl or Cmd adds it to the current region.
void TextureRegionEditor::_pick_island(const Point2 &p_point) {
	for (const Rect2 &island : islands) {
		if (!island.has_point(p_point)) {
			continue;
		}
		region = island;
		const Input *input = Input::get_singleton();
		if (input->is_key_pressed(Key::CMD_OR_CTRL) && !input->is_key_pressed(Key(Key::SHIFT | Key::ALT))) {
			const Rect2 current = target.get_region();
			region.expand_to(current.position);
			region.expand_to(current.get_end());
		}

		EditorUndoRedoManager *undo_redo = EditorUndoRedoManager::get_singleton();
		undo_redo->create_action(TTR("Set Region Rect"));
		target.add_region_change(undo_redo, region, target.get_stored_region());
		_commit_action(undo_redo);
		return;
	}
}

void TextureRegionEditor::_drag(const Ref<InputEventMouseMotion> &p_motion) {
	if (!p_motion->get_button_mask().has_flag(MouseButtonMask::LEFT)) {
		// The button came up somewhere this control never saw it.
		_commit_drag();
		return;
	}

	if (dragged_margin >= 0) {
		_drag_margin(p_motion->get_position());
	} else if (moving) {
		_drag_move(p_motion->get_position());
	} else {
		_drag_corner(p_motion->get_position());
	}
	_queue_redraws();
}

void TextureRegionEditor::_drag_margin(const Point2 &p_position) {
	const int axis = TextureRegionGeometry::margin_axis(dragged_margin);
	float width = 0;
	if (snap_mode == SNAP_GRID) {
		// Measured from whole pixels, so the margin line lands on the grid.
		const Rect2 rounded(region.position.round(), region.size.round());
		const Point2 snapped = _snap(_get_view_transform().affine_inverse().xform(p_position));
		width = TextureRegionGeometry::margin_width_at(rounded, dragged_margin, snapped);
	} else {
		width = margin_before + TextureRegionGeometry::margin_sign(dragged_margin) * (p_position[axis] - drag_origin[axis]) / zoom;
		if (snap_mode == SNAP_PIXEL) {
			width = Math::round(width);
		}
	}
	target.set_margin(MARGIN_SIDES[dragged_margin], MAX(0.0f, width));
}

void TextureRegionEditor::_drag_move(const Point2 &p_position) {
	const Vector2 travel = _get_view_transform().affine_inverse().xform(p_position) - drag_origin;
	region.position = _snap(region_before.position + travel);
	_set_region(region);
}

// Stretches a new region out from where it started, or an old one by a handle.
void TextureRegionEditor::_drag_corner(const Point2 &p_position) {
	const Point2 cursor = _snap(_get_view_transform().affine_inverse().xform(p_position));
	if (creating) {
		region = Rect2(drag_origin, Size2());
		region.expand_to(cursor);
	} else if (dragged_handle >= 0) {
		const Input *input = Input::get_singleton();
		const TextureRegionGeometry::HandleDrag drag = { region_before, dragged_handle, input->is_key_pressed(Key::SHIFT), input->is_key_pressed(Key::ALT) };
		region = TextureRegionGeometry::resize_by_handle(drag, cursor, [this](const Point2 &p_point) { return _snap(p_point); });
	} else {
		return;
	}
	_set_region(region);
}

void TextureRegionEditor::_commit_drag() {
	EditorUndoRedoManager *undo_redo = EditorUndoRedoManager::get_singleton();
	if (dragged_margin >= 0) {
		undo_redo->create_action(TTR("Set Margin"));
		target.add_margin_change(undo_redo, MARGIN_SIDES[dragged_margin], margin_before);
		dragged_margin = -1;
	} else {
		undo_redo->create_action(TTR("Set Region Rect"));
		target.add_region_change(undo_redo, target.get_stored_region(), region_before);
		dragged_handle = -1;
	}
	_commit_action(undo_redo);
	dragging = false;
	creating = false;
	moving = false;
}

// The view reads the region back from the target after both do and undo.
void TextureRegionEditor::_commit_action(EditorUndoRedoManager *p_undo_redo) {
	p_undo_redo->add_do_method(this, "_update_rect");
	p_undo_redo->add_undo_method(this, "_update_rect");
	p_undo_redo->add_do_method(overlay, "queue_redraw");
	p_undo_redo->add_undo_method(overlay, "queue_redraw");
	p_undo_redo->commit_action();
}

void TextureRegionEditor::_cancel_drag() {
	dragging = false;
	if (dragged_margin >= 0) {
		target.set_margin(MARGIN_SIDES[dragged_margin], margin_before);
		dragged_margin = -1;
		return;
	}

	_set_region(region_before);
	region = region_before;
	_queue_redraws();
	if (moving) {
		moving = false;
	} else {
		dragged_handle = -1;
	}
}

void TextureRegionEditor::_handle_gesture(const Ref<InputEvent> &p_event) {
	const Ref<InputEventMagnifyGesture> magnify = p_event;
	if (magnify.is_valid()) {
		_zoom_on_position(zoom * magnify->get_factor(), magnify->get_position());
	}

	const Ref<InputEventPanGesture> pan = p_event;
	if (pan.is_valid()) {
		_scroll_by(pan->get_delta());
	}
}

void TextureRegionEditor::_input_from_window(const Ref<InputEvent> &p_event) {
	// While dragging, Escape belongs to the drag.
	if (!dragging && p_event.is_valid() && p_event->is_action_pressed(CACHED_NAME("ui_cancel"), false, true)) {
		hide();
	}
}

void TextureRegionEditor::_scroll_by(const Vector2 &p_delta) {
	for (int axis = 0; axis < 2; axis++) {
		scroll_bars[axis]->set_value(scroll_bars[axis]->get_value() + p_delta[axis]);
	}
}

void TextureRegionEditor::_scroll_changed(float p_value) {
	if (updating_scroll) {
		return;
	}
	view_offset = Vector2(scroll_bars[Vector2::AXIS_X]->get_value(), scroll_bars[Vector2::AXIS_Y]->get_value());
	_queue_redraws();
}

void TextureRegionEditor::_pan(Vector2 p_scroll, Ref<InputEvent> p_event) {
	_scroll_by(-p_scroll / zoom);
}

void TextureRegionEditor::_zoom_gesture(float p_factor, Vector2 p_origin, Ref<InputEvent> p_event) {
	_zoom_on_position(zoom * p_factor, p_origin);
}

void TextureRegionEditor::_zoom_on_position(float p_zoom, const Point2 &p_anchor) {
	if (p_zoom < min_zoom || p_zoom > max_zoom) {
		return;
	}
	// Keeps the texture point under the anchor where it is.
	view_offset = (view_offset + (p_anchor / zoom - p_anchor / p_zoom)).round();
	zoom = p_zoom;
	_queue_redraws();
}

void TextureRegionEditor::_zoom_step(int p_direction) {
	float next = 1.0;
	if (p_direction > 0) {
		next = zoom * 1.5;
	} else if (p_direction < 0) {
		next = zoom / 1.5;
	}
	_zoom_on_position(next, overlay->get_size() / 2.0);
}
