/**************************************************************************/
/*  curve_editor_plugin.cpp                                               */

#include "curve_editor_plugin.h"

#include "core/input/input.h"
#include "core/math/geometry_planar.h"
#include "core/object/callable_mp.h"
#include "core/object/class_registry.h"
#include "core/os/keyboard.h"
#include "editor/editor_interface.h"
#include "editor/editor_string_names.h"
#include "editor/editor_undo_redo_manager.h"
#include "editor/settings/editor_settings.h"
#include "editor/themes/editor_scale.h"
#include "editor/widgets/editor_spin_slider.h"
#include "scene/resources/image_texture.h"
#include "scene/ui/flow_container.h"
#include "scene/ui/menu_button.h"
#include "scene/ui/popup_menu.h"
#include "scene/ui/separator.h"

const CurveEdit::Side CurveEdit::SIDES[2] = {
	{ &Curve::Point::left_tangent, &Curve::Point::left_mode, &Curve::set_point_left_tangent, &Curve::set_point_left_mode, "set_point_left_tangent", "set_point_left_mode" },
	{ &Curve::Point::right_tangent, &Curve::Point::right_mode, &Curve::set_point_right_tangent, &Curve::set_point_right_mode, "set_point_right_tangent", "set_point_right_mode" },
};

CurveEdit::CurveEdit() {
	set_focus_mode(FOCUS_ALL);
	set_clip_contents(true);
}

void CurveEdit::register_members() {
	ClassRegistry::bind_method(D_METHOD("set_selected_index", "index"), &CurveEdit::set_selected_index);
}

void CurveEdit::set_curve(Ref<Curve> in_curve) {
	if (in_curve == curve) {
		return;
	}
	// A drag in progress belongs to the old curve.
	_cancel_grab();

	const Callable on_change = member_callable(this, &CurveEdit::_curve_changed);
	if (curve.is_valid()) {
		curve->disconnect_changed(on_change);
		curve->disconnect(Curve::SIGNAL_RANGE_CHANGED, on_change);
		curve->disconnect(Curve::SIGNAL_DOMAIN_CHANGED, on_change);
	}
	curve = in_curve;
	if (curve.is_valid()) {
		curve->connect_changed(on_change);
		curve->connect(Curve::SIGNAL_RANGE_CHANGED, on_change);
		curve->connect(Curve::SIGNAL_DOMAIN_CHANGED, on_change);
	}

	set_selected_index(-1);
	hovered_index = -1;
	hovered_tangent_index = TANGENT_NONE;
	queue_redraw();
}

void CurveEdit::_curve_changed() {
	queue_redraw();
	// Undo can take the selected point away.
	if (selected_index >= curve->get_point_count()) {
		set_selected_index(-1);
	}
}

void CurveEdit::set_selected_index(int in_index) {
	if (in_index == selected_index) {
		return;
	}
	selected_index = in_index;
	// A handle belongs to the point it was picked on.
	selected_tangent_index = TANGENT_NONE;
	if (selected_index < 0) {
		grabbing = GRAB_NONE;
	}
	queue_redraw();
}

void CurveEdit::set_snap_enabled(bool in_enabled) {
	snap_enabled = in_enabled;
	queue_redraw();
	_save_setting(CACHED_NAME("_snap_enabled"), true, !in_enabled);
}

void CurveEdit::set_snap_count(int in_snap_count) {
	snap_count = in_snap_count;
	queue_redraw();
	_save_setting(CACHED_NAME("_snap_count"), in_snap_count, in_snap_count == CurveEditor::DEFAULT_SNAP);
}

// Only settings that differ from the default are saved with the curve.
void CurveEdit::_save_setting(const StringName &in_name, const Variant &in_value, bool in_is_default) {
	if (curve.is_null()) {
		return;
	}
	if (in_is_default) {
		curve->remove_meta(in_name);
	} else {
		curve->set_meta(in_name, in_value);
	}
}

Size2 CurveEdit::get_minimum_size() const {
	return Vector2(64, MAX(135, get_size().x * ASPECT_RATIO)) * EDSCALE;
}

void CurveEdit::_notification(int in_what) {
	switch (in_what) {
		case NOTIFICATION_DRAW: {
			_redraw();
		} break;
		case NOTIFICATION_THEME_CHANGED: {
			_scale_to_theme();
		} break;
		case NOTIFICATION_MOUSE_EXIT: {
			if (hovered_index != -1 || hovered_tangent_index != TANGENT_NONE) {
				hovered_index = -1;
				hovered_tangent_index = TANGENT_NONE;
				queue_redraw();
			}
		} break;
		case NOTIFICATION_VISIBILITY_CHANGED: {
			if (!is_visible_in_stage()) {
				_cancel_grab();
			}
		} break;
	}
}

void CurveEdit::_scale_to_theme() {
	const float base = get_theme_default_base_scale();
	const float gizmo = GET_EDITOR_SETTING("interface/touchscreen/scale_gizmo_handles");
	point_radius = Math::round(BASE_POINT_RADIUS * base * gizmo);
	hover_radius = Math::round(BASE_HOVER_RADIUS * base * gizmo);
	tangent_radius = Math::round(BASE_TANGENT_RADIUS * base * gizmo);
	tangent_hover_radius = Math::round(BASE_TANGENT_HOVER_RADIUS * base * gizmo);
	tangent_length = Math::round(BASE_TANGENT_LENGTH * base);
}

void CurveEdit::gui_input(const Ref<InputEvent> &in_event) {
	RETURN_IF(in_event.is_null());
	if (curve.is_null()) {
		return;
	}

	const Ref<InputEventKey> key = in_event;
	const Ref<InputEventMouseButton> button = in_event;
	const Ref<InputEventMouseMotion> motion = in_event;
	if (key.is_valid()) {
		_key_input(**key);
	} else if (button.is_valid()) {
		_button_input(**button);
	} else if (motion.is_valid()) {
		_motion_input(**motion);
	}
}

void CurveEdit::_key_input(const InputEventKey &in_key) {
	const Key code = in_key.get_keycode();
	if (code == Key::KEY_DELETE && in_key.is_pressed()) {
		_delete_selected();
		accept_event();
	}
	// Shift and Alt show the drag guides.
	if (code == Key::SHIFT || code == Key::ALT) {
		queue_redraw();
	}
}

void CurveEdit::_button_input(const InputEventMouseButton &in_button) {
	const Vector2 at = in_button.get_position();
	const MouseButton which = in_button.get_button_index();

	if (which == MouseButton::LEFT) {
		if (in_button.is_pressed()) {
			_start_grab(at, in_button.is_command_or_control_pressed());
		} else {
			_finish_grab();
		}
		return;
	}
	if (!in_button.is_pressed() || (which != MouseButton::RIGHT && which != MouseButton::MIDDLE)) {
		return;
	}
	// A right click backs out of any drag, and either button backs out of adding a point.
	if (grabbing == GRAB_ADD || (grabbing == GRAB_MOVE && which == MouseButton::RIGHT)) {
		_cancel_grab();
		hovered_index = get_point_at(at);
	} else {
		_alter_at(at);
	}
}

void CurveEdit::_motion_input(const InputEventMouseMotion &in_motion) {
	const Vector2 at = in_motion.get_position();
	if (grabbing == GRAB_NONE) {
		hovered_index = get_point_at(at);
		hovered_tangent_index = get_tangent_at(at);
		queue_redraw();
	} else if (selected_tangent_index == TANGENT_NONE) {
		_drag_point(in_motion);
	} else {
		_drag_tangent(at, in_motion.is_shift_pressed());
	}
}

void CurveEdit::_delete_selected() {
	if (selected_tangent_index != TANGENT_NONE) {
		_toggle_linear(selected_index, selected_tangent_index);
		return;
	}
	if (selected_index == -1) {
		return;
	}
	if (grabbing == GRAB_ADD) {
		_cancel_grab();
	} else {
		_remove_point(selected_index);
	}
	grabbing = GRAB_NONE;
	hovered_index = -1;
	hovered_tangent_index = TANGENT_NONE;
}

// Picks up the handle or point under the cursor, or else adds a point there.
void CurveEdit::_start_grab(const Vector2 &in_at, bool in_snap) {
	if (grabbing != GRAB_NONE) {
		return;
	}
	selected_tangent_index = get_tangent_at(in_at);
	if (selected_tangent_index == TANGENT_NONE) {
		set_selected_index(get_point_at(in_at));
	}
	queue_redraw();

	if (selected_index == -1) {
		_start_add(in_at, in_snap);
		return;
	}
	grabbing = GRAB_MOVE;
	grab_start = curve->get_point(selected_index);
	grab_start_index = selected_index;
}

// The new point gets no undo step until the button is let go, so it can be dragged first.
void CurveEdit::_start_add(const Vector2 &in_at, bool in_snap) {
	Vector2 position = _world_pos_in_range(in_at, in_snap);
	position.x = _free_offset(-1, position.x, in_at.x >= get_view_pos(position).x);

	set_selected_index(curve->add_point_no_update(position));
	grabbing = GRAB_ADD;
	grab_start = Curve::Point(position);
}

void CurveEdit::_finish_grab() {
	if (grabbing == GRAB_ADD) {
		_commit_add();
	} else if (grabbing == GRAB_MOVE) {
		if (selected_tangent_index == TANGENT_NONE) {
			_commit_move();
		} else {
			_commit_tangents(selected_index);
		}
	}
	grabbing = GRAB_NONE;
	queue_redraw();
}

// Puts the curve back as the drag found it.
void CurveEdit::_cancel_grab() {
	if (grabbing == GRAB_ADD) {
		curve->remove_point(selected_index);
		set_selected_index(-1);
	} else if (grabbing == GRAB_MOVE) {
		curve->set_point_value(selected_index, grab_start.position.y);
		set_selected_index(curve->set_point_offset(selected_index, grab_start.position.x));
		_restore_side(selected_index, TANGENT_LEFT);
		_restore_side(selected_index, TANGENT_RIGHT);
	}
	grabbing = GRAB_NONE;
}

// A click on a tangent handle makes it linear or free. A click on a point removes it.
void CurveEdit::_alter_at(const Vector2 &in_at) {
	selected_tangent_index = get_tangent_at(in_at);
	if (selected_tangent_index != TANGENT_NONE) {
		_toggle_linear(selected_index, selected_tangent_index);
		return;
	}
	const int point = get_point_at(in_at);
	// In the middle of a drag only the dragged point can go.
	if (grabbing != GRAB_NONE && point != selected_index) {
		return;
	}
	if (point == -1) {
		set_selected_index(-1);
		return;
	}
	_remove_point(point);
	grabbing = GRAB_NONE;
	hovered_index = get_point_at(in_at);
}

void CurveEdit::_drag_point(const InputEventMouseMotion &in_motion) {
	const Vector2 at = in_motion.get_position();
	Vector2 position = _world_pos_in_range(at, in_motion.is_command_or_control_pressed());
	if (in_motion.is_shift_pressed()) {
		position = _on_grab_axis(at, position);
	}
	if (in_motion.is_alt_pressed()) {
		const Vector2 neighbors = _neighbor_offsets(0.00001);
		position.x = CLAMP(position.x, neighbors.x, neighbors.y);
	}
	position.x = _free_offset(selected_index, position.x, at.x >= get_view_pos(position).x);

	// Dragging past another point changes the index.
	const int index = curve->set_point_offset(selected_index, position.x);
	hovered_index = index;
	set_selected_index(index);
	curve->set_point_value(index, CLAMP(position.y, curve->get_min_value(), curve->get_max_value()));
}

void CurveEdit::_drag_tangent(const Vector2 &in_at, bool in_keep_other) {
	const Vector2 toward = (get_world_pos(in_at) - curve->get_point_position(selected_index)).normalized();
	const real_t tangent = toward.y / (toward.x > 0 ? MAX(toward.x, 0.00001) : MIN(toward.x, -0.00001));

	// The cursor can leave the plot, so the hovered handle does not follow it.
	hovered_tangent_index = selected_tangent_index;
	const Side &dragged = SIDES[selected_tangent_index];
	(curve.ptr()->*dragged.set_tangent)(selected_index, tangent);

	// The other side follows unless it is linear. Shift gives it back its old angle.
	const TangentIndex other = selected_tangent_index == TANGENT_LEFT ? TANGENT_RIGHT : TANGENT_LEFT;
	const Side &side = SIDES[other];
	if (_has_side(selected_index, other) && curve->get_point(selected_index).*side.mode != Curve::TANGENT_LINEAR) {
		(curve.ptr()->*side.set_tangent)(selected_index, in_keep_other ? grab_start.*side.tangent : tangent);
	}
}

void CurveEdit::_commit_add() {
	const int index = selected_index;
	const Vector2 position = curve->get_point_position(index);
	// The temporary point makes way for one that has an undo step.
	curve->remove_point(index);

	EditorUndoRedoManager *undo_redo = EditorUndoRedoManager::get_singleton();
	undo_redo->create_action(TTR("Add Curve Point"));
	undo_redo->add_do_method(*curve, "add_point", position);
	undo_redo->add_do_method(this, "set_selected_index", index);
	undo_redo->add_undo_method(*curve, "remove_point", index);
	undo_redo->add_undo_method(this, "set_selected_index", -1);
	undo_redo->commit_action();
}

void CurveEdit::_commit_move() {
	const int index = selected_index;
	const Vector2 position = curve->get_point_position(index);
	if (position == grab_start.position) {
		return;
	}
	// Put the point back, so that committing is what moves it. Its index can change with its offset.
	curve->set_point_value(index, grab_start.position.y);
	curve->set_point_offset(index, grab_start.position.x);

	EditorUndoRedoManager *undo_redo = EditorUndoRedoManager::get_singleton();
	undo_redo->create_action(TTR("Modify Curve Point"));
	undo_redo->add_do_method(*curve, "set_point_value", grab_start_index, position.y);
	undo_redo->add_do_method(*curve, "set_point_offset", grab_start_index, position.x);
	undo_redo->add_do_method(this, "set_selected_index", index);
	undo_redo->add_undo_method(*curve, "set_point_value", index, grab_start.position.y);
	undo_redo->add_undo_method(*curve, "set_point_offset", index, grab_start.position.x);
	undo_redo->add_undo_method(this, "set_selected_index", grab_start_index);
	undo_redo->commit_action();
}

void CurveEdit::_commit_tangents(int in_index) {
	const Curve::Point now = curve->get_point(in_index);
	bool changed[2] = {};
	for (int i = 0; i < 2; i++) {
		changed[i] = _has_side(in_index, TangentIndex(i)) && (now.*SIDES[i].tangent != grab_start.*SIDES[i].tangent || now.*SIDES[i].mode != grab_start.*SIDES[i].mode);
	}
	if (!changed[TANGENT_LEFT] && !changed[TANGENT_RIGHT]) {
		return;
	}
	String name = TTR("Modify Curve Point's Tangents");
	if (!changed[TANGENT_RIGHT]) {
		name = TTR("Modify Curve Point's Left Tangent");
	} else if (!changed[TANGENT_LEFT]) {
		name = TTR("Modify Curve Point's Right Tangent");
	}

	EditorUndoRedoManager *undo_redo = EditorUndoRedoManager::get_singleton();
	undo_redo->create_action(name);
	for (int i = 0; i < 2; i++) {
		if (!changed[i]) {
			continue;
		}
		const Side &side = SIDES[i];
		undo_redo->add_do_method(*curve, side.tangent_setter, in_index, now.*side.tangent);
		// Setting a tangent frees its mode, so the mode is restored after it.
		undo_redo->add_undo_method(*curve, side.tangent_setter, in_index, grab_start.*side.tangent);
		undo_redo->add_undo_method(*curve, side.mode_setter, in_index, grab_start.*side.mode);
		// Put the side back, so that committing is what changes it.
		_restore_side(in_index, TangentIndex(i));
	}
	undo_redo->add_do_method(this, "set_selected_index", in_index);
	undo_redo->add_undo_method(this, "set_selected_index", in_index);
	undo_redo->commit_action();
}

void CurveEdit::_restore_side(int in_index, TangentIndex in_side) {
	const Side &side = SIDES[in_side];
	(curve.ptr()->*side.set_tangent)(in_index, grab_start.*side.tangent);
	(curve.ptr()->*side.set_mode)(in_index, grab_start.*side.mode);
}

void CurveEdit::_remove_point(int in_index) {
	RETURN_IF_BAD_INDEX_MSG(in_index, curve->get_point_count(), "Curve point is out of bounds.");

	Curve::Point point = curve->get_point(in_index);
	if (grabbing == GRAB_MOVE) {
		// Undo brings it back to where it was before the drag.
		point.position = grab_start.position;
	}
	// The selection stays on the same point, if that is not the one going.
	int selection = selected_index;
	if (selection == in_index) {
		selection = -1;
	} else if (selection > in_index) {
		selection--;
	}

	EditorUndoRedoManager *undo_redo = EditorUndoRedoManager::get_singleton();
	undo_redo->create_action(TTR("Remove Curve Point"));
	undo_redo->add_do_method(*curve, "remove_point", in_index);
	undo_redo->add_do_method(this, "set_selected_index", selection);
	undo_redo->add_undo_method(*curve, "add_point", point.position, point.left_tangent, point.right_tangent, point.left_mode, point.right_mode);
	undo_redo->add_undo_method(this, "set_selected_index", selected_index);
	undo_redo->commit_action();
}

void CurveEdit::_toggle_linear(int in_index, TangentIndex in_side) {
	RETURN_IF_BAD_INDEX_MSG(in_index, curve->get_point_count(), "Curve point is out of bounds.");

	const Side &side = SIDES[in_side];
	const Curve::Point point = curve->get_point(in_index);
	const Curve::TangentMode toggled = point.*side.mode == Curve::TANGENT_LINEAR ? Curve::TANGENT_FREE : Curve::TANGENT_LINEAR;

	EditorUndoRedoManager *undo_redo = EditorUndoRedoManager::get_singleton();
	undo_redo->create_action(TTR("Toggle Linear Curve Point's Tangent"));
	undo_redo->add_do_method(*curve, side.mode_setter, in_index, toggled);
	// Setting a tangent frees its mode, so the mode is restored after it.
	undo_redo->add_undo_method(*curve, side.tangent_setter, in_index, point.*side.tangent);
	undo_redo->add_undo_method(*curve, side.mode_setter, in_index, point.*side.mode);
	undo_redo->commit_action();
}

void CurveEdit::use_preset(int in_preset_id) {
	RETURN_IF(in_preset_id < 0 || in_preset_id >= PRESET_COUNT);
	RETURN_IF(curve.is_null());

	// Values are shares of the value range. Slopes are in value ranges per domain range.
	struct Preset {
		real_t start_value;
		real_t end_value;
		double start_slope;
		double end_slope;
		bool linear;
	};
	static const Preset presets[PRESET_COUNT] = {
		{ 0.5, 0.5, 0, 0, true }, // Constant.
		{ 0, 1, 0, 0, true }, // Linear.
		{ 0, 1, 0, 1.4, false }, // Ease in.
		{ 0, 1, 1.4, 0, false }, // Ease out.
		{ 0, 1, 0, 0, false }, // Smoothstep.
	};
	const Preset &preset = presets[in_preset_id];

	const int previous_selection = selected_index;
	const Array previous_data = curve->get_data();
	const real_t low = curve->get_min_value();
	const real_t high = curve->get_max_value();
	const real_t slope = curve->get_value_range() / curve->get_domain_range();

	curve->clear_points();
	curve->add_point(Vector2(curve->get_min_domain(), low * (1 - preset.start_value) + high * preset.start_value), 0, slope * preset.start_slope);
	curve->add_point(Vector2(curve->get_max_domain(), low * (1 - preset.end_value) + high * preset.end_value), slope * preset.end_slope, 0);
	if (preset.linear) {
		curve->set_point_right_mode(0, Curve::TANGENT_LINEAR);
		curve->set_point_left_mode(1, Curve::TANGENT_LINEAR);
	}

	EditorUndoRedoManager *undo_redo = EditorUndoRedoManager::get_singleton();
	undo_redo->create_action(TTR("Load Curve Preset"));
	undo_redo->add_do_method(*curve, "_set_data", curve->get_data());
	undo_redo->add_do_method(this, "set_selected_index", -1);
	undo_redo->add_undo_method(*curve, "_set_data", previous_data);
	undo_redo->add_undo_method(this, "set_selected_index", previous_selection);
	undo_redo->commit_action();
}

// The nearest point in a square around the cursor.
int CurveEdit::get_point_at(const Vector2 &in_at) const {
	if (curve.is_null()) {
		return -1;
	}
	const Rect2 reach = Rect2(in_at, Vector2()).grow(hover_radius);
	int nearest = -1;
	float nearest_distance = hover_radius * hover_radius * 2;

	for (int i = 0; i < curve->get_point_count(); i++) {
		const Vector2 point = get_view_pos(curve->get_point_position(i));
		const float distance = point.distance_squared_to(in_at);
		if (reach.has_point(point) && distance < nearest_distance) {
			nearest_distance = distance;
			nearest = i;
		}
	}
	return nearest;
}

CurveEdit::TangentIndex CurveEdit::get_tangent_at(const Vector2 &in_at) const {
	if (selected_index < 0) {
		return TANGENT_NONE;
	}
	const Rect2 reach = Rect2(in_at, Vector2()).grow(tangent_hover_radius);
	for (int i = 0; i < 2; i++) {
		const TangentIndex side = TangentIndex(i);
		if (_has_side(selected_index, side) && reach.has_point(get_tangent_view_pos(selected_index, side))) {
			return side;
		}
	}
	return TANGENT_NONE;
}

Vector2 CurveEdit::get_tangent_view_pos(int in_index, TangentIndex in_side) const {
	const Curve::Point point = curve->get_point(in_index);
	const Vector2 along = Vector2(1, point.*SIDES[in_side].tangent);
	const Vector2 origin = get_view_pos(point.position);
	const Vector2 tip = get_view_pos(point.position + (in_side == TANGENT_LEFT ? -along : along));
	const Vector2 reach = tangent_length * (tip - origin).normalized();

	// Near an edge the handle shrinks, by half at most, to stay inside the plot.
	const Size2 size = get_rect().size;
	float fraction = 1.0;
	for (int axis = 0; axis < 2; axis++) {
		if (reach[axis] != 0.0) {
			fraction = MIN(fraction, ((reach[axis] > 0 ? size[axis] : 0) - origin[axis]) / reach[axis]);
		}
	}
	return fraction > 0.5 ? origin + reach * fraction : origin + reach;
}

// The first point has no left side and the last has no right side.
bool CurveEdit::_has_side(int in_index, TangentIndex in_side) const {
	return in_side == TANGENT_LEFT ? in_index > 0 : in_index < curve->get_point_count() - 1;
}

bool CurveEdit::_is_offset_taken(float in_offset, int in_ignored_index) const {
	for (int i = 0; i < curve->get_point_count(); i++) {
		if (i != in_ignored_index && curve->get_point_position(i).x == in_offset) {
			return true;
		}
	}
	return false;
}

// Two points cannot share an offset, so a taken one is nudged aside within the domain.
float CurveEdit::_free_offset(int in_ignored_index, float in_offset, bool in_prefer_right) const {
	float offset = in_offset;
	float direction = in_prefer_right ? 1 : -1;
	while (_is_offset_taken(offset, in_ignored_index)) {
		// The step grows with the offset, or a large float would not move at all.
		offset += direction * MAX(0.00001, Math::abs(offset) * 0.0000003);
		if (offset < curve->get_min_domain() || offset > curve->get_max_domain()) {
			offset = CLAMP(offset, curve->get_min_domain(), curve->get_max_domain());
			direction = -direction;
		}
	}
	return offset;
}

Vector2 CurveEdit::_world_pos_in_range(const Vector2 &in_at, bool in_snap) const {
	const Vector2 low(curve->get_min_domain(), curve->get_min_value());
	const Vector2 high(curve->get_max_domain(), curve->get_max_value());
	Vector2 position = get_world_pos(in_at).clamp(low, high);
	if (snap_enabled || in_snap) {
		const Vector2 step(curve->get_domain_range() / snap_count, curve->get_value_range() / snap_count);
		position = (position - low).snapped(step) + low;
	}
	return position;
}

// Shift holds a drag to whichever axis the cursor has moved further along.
Vector2 CurveEdit::_on_grab_axis(const Vector2 &in_at, const Vector2 &in_position) const {
	const Vector2 moved = (in_at - get_view_pos(grab_start.position)).abs();
	return moved.x > moved.y ? Vector2(in_position.x, grab_start.position.y) : Vector2(grab_start.position.x, in_position.y);
}

// The offsets either side of the selected point, or the ends of the domain.
Vector2 CurveEdit::_neighbor_offsets(double in_margin) const {
	float low = curve->get_min_domain();
	float high = curve->get_max_domain();
	if (_has_side(selected_index, TANGENT_LEFT)) {
		low = curve->get_point_position(selected_index - 1).x + in_margin;
	}
	if (_has_side(selected_index, TANGENT_RIGHT)) {
		high = curve->get_point_position(selected_index + 1).x - in_margin;
	}
	return Vector2(low, high);
}

float CurveEdit::_grid_offset(int in_column) const {
	return curve->get_min_domain() + in_column * (curve->get_domain_range() / GRID_COLUMNS);
}

float CurveEdit::_grid_value(int in_row) const {
	return curve->get_min_value() + in_row * (curve->get_value_range() / GRID_ROWS);
}

// Leaves a margin of one line of text around the curve's domain and value range.
void CurveEdit::_update_view_transform() {
	const Ref<Font> font = get_theme_font(SCENE_NAME(font), CACHED_NAME("Label"));
	const int font_size = get_theme_font_size(SCENE_NAME(font_size), CACHED_NAME("Label"));
	const real_t margin = font->get_height(font_size) + 2 * EDSCALE;

	const Vector2 low(curve->get_min_domain(), curve->get_min_value());
	const Vector2 span(curve->get_domain_range(), curve->get_value_range());
	const Vector2 scale = (get_size() - Size2(margin, margin) * 2) / span;

	Transform2D world;
	world.translate_local(-low - Vector2(0, span.y));
	world.scale(Vector2(scale.x, -scale.y));
	Transform2D view;
	view.translate_local(Vector2(margin, margin));
	_world_to_view = view * world;
}

void CurveEdit::_redraw() {
	if (curve.is_null()) {
		return;
	}
	_update_view_transform();

	draw_style_box(get_theme_stylebox(SCENE_NAME(panel), CACHED_NAME("Tree")), Rect2(Point2(), get_rect().size));
	draw_set_transform_matrix(_world_to_view);
	_draw_grid();
	draw_set_transform_matrix(Transform2D());
	_draw_grid_labels();

	const Color color = get_theme_color(SCENE_NAME(font_color), EditorStringName(Editor));
	_draw_curve(color);
	_draw_points(color);
	if (selected_index >= 0) {
		_draw_selection(color);
		_draw_readout();
	}

	draw_set_transform_matrix(_world_to_view);
	_draw_drag_guides(color);
}

void CurveEdit::_draw_grid() {
	const Color mono = get_theme_color(CACHED_NAME("mono_color"), EditorStringName(Editor));
	const Color frame = mono * Color(1, 1, 1, 0.25);
	const Color inner = mono * Color(1, 1, 1, 0.1);
	const Vector2 low = get_world_pos(Vector2(0, get_rect().size.y));
	const Vector2 high = get_world_pos(Vector2(get_rect().size.x, 0));

	// A frame around the curve's range, then the lines that divide it.
	draw_line(Vector2(low.x, curve->get_min_value()), Vector2(high.x, curve->get_min_value()), frame);
	draw_line(Vector2(high.x, curve->get_max_value()), Vector2(low.x, curve->get_max_value()), frame);
	draw_line(Vector2(curve->get_min_domain(), low.y), Vector2(curve->get_min_domain(), high.y), frame);
	draw_line(Vector2(curve->get_max_domain(), high.y), Vector2(curve->get_max_domain(), low.y), frame);

	for (int i = 1; i < GRID_COLUMNS; i++) {
		draw_line(Vector2(_grid_offset(i), low.y), Vector2(_grid_offset(i), high.y), inner);
	}
	for (int i = 1; i < GRID_ROWS; i++) {
		draw_line(Vector2(low.x, _grid_value(i)), Vector2(high.x, _grid_value(i)), inner);
	}
}

// Numbers are drawn untransformed, or they would be stretched.
void CurveEdit::_draw_grid_labels() {
	const Ref<Font> font = get_theme_font(SCENE_NAME(font), CACHED_NAME("Label"));
	const int font_size = get_theme_font_size(SCENE_NAME(font_size), CACHED_NAME("Label"));
	const float font_height = font->get_height(font_size);
	const Color color = get_theme_color(SCENE_NAME(font_color), EditorStringName(Editor));
	const int pad = Math::round(2 * EDSCALE);

	for (int i = 0; i <= GRID_COLUMNS; i++) {
		const real_t x = _grid_offset(i);
		const Vector2 at = get_view_pos(Vector2(x, curve->get_min_value())) + Vector2(pad, font_height - pad);
		draw_string(font, at, String::num(x, 2), HORIZONTAL_ALIGNMENT_CENTER, -1, font_size, color);
	}
	for (int i = 0; i <= GRID_ROWS; i++) {
		const real_t y = _grid_value(i);
		const Vector2 at = get_view_pos(Vector2(curve->get_min_domain(), y)) + Vector2(pad, -pad);
		draw_string(font, at, String::num(y, 2), HORIZONTAL_ALIGNMENT_LEFT, -1, font_size, color);
	}
}

void CurveEdit::_draw_curve(const Color &in_color) {
	const real_t min_x = curve->get_min_domain();
	const real_t max_x = curve->get_max_domain();
	const int count = curve->get_point_count();
	if (count <= 1) {
		const real_t y = curve->sample(0);
		draw_line(get_view_pos(Vector2(min_x, y)) + Vector2(0.5, 0), get_view_pos(Vector2(max_x, y)) - Vector2(1.5, 0), in_color, LINE_WIDTH, true);
		return;
	}
	// Fainter flat runs join the ends of the domain to the first and last points.
	const Color edge_color = in_color * Color(1, 1, 1, 0.75);
	const Vector2 first = curve->get_point_position(0);
	const Vector2 last = curve->get_point_position(count - 1);
	draw_line(get_view_pos(Vector2(min_x, first.y)) + Vector2(0.5, 0), get_view_pos(first), edge_color, LINE_WIDTH, true);
	draw_line(get_view_pos(last), get_view_pos(Vector2(max_x, last.y)) - Vector2(1.5, 0), edge_color, LINE_WIDTH, true);

	for (int i = 0; i < count - 1; i++) {
		_draw_section(i, in_color);
	}
}

// Samples the section itself, not the baked curve, to stay exact near its points.
void CurveEdit::_draw_section(int in_index, const Color &in_color) {
	const Vector2 start = curve->get_point_position(in_index);
	const Vector2 end = curve->get_point_position(in_index + 1);
	// Right only while the view is not rotated.
	const float step = PIXELS_PER_SAMPLE / _world_to_view.get_scale().x;
	const float samples = (end.x - start.x) / step;

	Vector2 previous = start;
	for (int i = 1; i < samples; i++) {
		const float along = i * step;
		const Vector2 next(start.x + along, curve->sample_local_nocheck(in_index, along));
		draw_line(get_view_pos(previous), get_view_pos(next), in_color, LINE_WIDTH, true);
		previous = next;
	}
	draw_line(get_view_pos(previous), get_view_pos(end), in_color, LINE_WIDTH, true);
}

// The selected point is drawn later, over its tangent lines.
void CurveEdit::_draw_points(const Color &in_color) {
	for (int i = 0; i < curve->get_point_count(); i++) {
		const Vector2 at = get_view_pos(curve->get_point_position(i));
		if (i != selected_index) {
			draw_rect(Rect2(at, Vector2()).grow(point_radius), in_color);
		}
		if (i == hovered_index && hovered_tangent_index == TANGENT_NONE) {
			_draw_hover_box(at, hover_radius, in_color);
		}
	}
}

void CurveEdit::_draw_hover_box(const Vector2 &in_at, int in_radius, const Color &in_color) {
	draw_rect(Rect2(in_at, Vector2()).grow(in_radius - Math::round(3 * EDSCALE)), in_color, false, Math::round(1 * EDSCALE));
}

void CurveEdit::_draw_selection(const Color &in_color) {
	const Vector2 point = curve->get_point_position(selected_index);
	const Color accent = get_theme_color(CACHED_NAME("accent_color"), EditorStringName(Editor));

	// A dragged point hides its handles once it has moved.
	if (grabbing == GRAB_NONE || grab_start.position == point || selected_tangent_index != TANGENT_NONE) {
		for (int i = 0; i < 2; i++) {
			if (_has_side(selected_index, TangentIndex(i))) {
				_draw_handle(TangentIndex(i), in_color.darkened(0.25), accent.darkened(0.25));
			}
		}
	}
	draw_rect(Rect2(get_view_pos(point), Vector2()).grow(point_radius), accent);
}

void CurveEdit::_draw_handle(TangentIndex in_side, const Color &in_idle, const Color &in_active) {
	const Curve::Point point = curve->get_point(selected_index);
	const Curve::TangentMode mode = point.*SIDES[in_side].mode;
	const Vector2 handle = get_tangent_view_pos(selected_index, in_side);
	const Color color = selected_tangent_index == in_side ? in_active : in_idle;

	draw_line(get_view_pos(point.position), handle, color, 0.5 * EDSCALE, true);
	// Round for free, square for linear.
	if (mode == Curve::TANGENT_FREE) {
		draw_circle(handle, tangent_radius, color);
	} else {
		draw_rect(Rect2(handle, Vector2()).grow(tangent_radius), color);
	}
	// Hovering one handle marks the other too when they move together.
	const bool follows = hovered_tangent_index != TANGENT_NONE && mode != Curve::TANGENT_LINEAR && !Input::get_singleton()->is_key_pressed(Key::SHIFT);
	if (hovered_tangent_index == in_side || follows) {
		_draw_hover_box(handle, tangent_hover_radius, in_idle);
	}
}

// The line along the top: the handle's angle, a hint, or the point's position.
void CurveEdit::_draw_readout() {
	const Ref<Font> font = get_theme_font(SCENE_NAME(font), CACHED_NAME("Label"));
	const int font_size = get_theme_font_size(SCENE_NAME(font_size), CACHED_NAME("Label"));
	const Vector2 at(25 * EDSCALE, font->get_height(font_size) - Math::round(2 * EDSCALE));
	const float width = get_rect().size.x - 50 * EDSCALE;
	Color color = get_theme_color(SCENE_NAME(font_color), EditorStringName(Editor));
	const Curve::Point point = curve->get_point(selected_index);

	if (selected_tangent_index != TANGENT_NONE) {
		color.a *= 0.8;
		const real_t slope = point.*SIDES[selected_tangent_index].tangent;
		const real_t angle = Math::rad_to_deg(Math::atan(selected_tangent_index == TANGENT_LEFT ? -slope : slope));
		draw_string(font, at, String::num(angle, 1) + String::utf8(" °"), HORIZONTAL_ALIGNMENT_CENTER, width, font_size, color);
		return;
	}
	const bool two_sided = _has_side(selected_index, TANGENT_LEFT) && _has_side(selected_index, TANGENT_RIGHT);
	if (two_sided && hovered_tangent_index != TANGENT_NONE && !Input::get_singleton()->is_key_pressed(Key::SHIFT)) {
		color.a *= 0.4;
		draw_multiline_string(font, at, TTR("Hold Shift to edit tangents individually"), HORIZONTAL_ALIGNMENT_CENTER, width, font_size, -1, color);
	} else {
		color.a *= 0.8;
		draw_string(font, at, vformat("(%.2f, %.2f)", point.position.x, point.position.y), HORIZONTAL_ALIGNMENT_CENTER, width, font_size, color);
	}
}

// Shows what Alt and Shift hold a dragged point to.
void CurveEdit::_draw_drag_guides(const Color &in_color) {
	if (grabbing == GRAB_NONE || selected_tangent_index != TANGENT_NONE) {
		return;
	}
	const real_t bottom = curve->get_min_value();
	const real_t top = curve->get_max_value();

	if (Input::get_singleton()->is_key_pressed(Key::ALT)) {
		const Vector2 neighbors = _neighbor_offsets(0);
		draw_line(Vector2(neighbors.x, bottom), Vector2(neighbors.x, top), Color(in_color, 0.6));
		draw_line(Vector2(neighbors.y, bottom), Vector2(neighbors.y, top), Color(in_color, 0.6));
	}
	if (Input::get_singleton()->is_key_pressed(Key::SHIFT)) {
		const Vector2 from = grab_start.position;
		draw_line(Vector2(from.x, bottom), Vector2(from.x, top), get_theme_color(CACHED_NAME("axis_x_color"), EditorStringName(Editor)).darkened(0.4));
		draw_line(Vector2(curve->get_min_domain(), from.y), Vector2(curve->get_max_domain(), from.y), get_theme_color(CACHED_NAME("axis_y_color"), EditorStringName(Editor)).darkened(0.4));
	}
}

const int CurveEditor::DEFAULT_SNAP = 10;

CurveEditor::CurveEditor() {
	_build_toolbar();

	plot = heap_new(CurveEdit);
	add_child(plot);

	// Room below the plot that it cannot draw into.
	bottom_gap = heap_new(Control);
	bottom_gap->set_custom_minimum_size(Vector2(0, BASE_SPACING));
	add_child(bottom_gap);

	set_mouse_filter(MOUSE_FILTER_STOP);
	_on_snap_toggled(false);
	plot->set_snap_count(DEFAULT_SNAP);
}

void CurveEditor::_build_toolbar() {
	HFlowContainer *toolbar = heap_new(HFlowContainer);
	add_child(toolbar);

	snap_toggle = heap_new(Button);
	snap_toggle->set_toggle_mode(true);
	snap_toggle->set_tooltip_text(TTR("Toggle Grid Snap"));
	snap_toggle->connect(SCENE_NAME(toggled), member_callable(this, &CurveEditor::_on_snap_toggled));
	toolbar->add_child(snap_toggle);
	toolbar->add_child(heap_new(VSeparator));

	snap_steps = heap_new(EditorSpinSlider);
	snap_steps->set_accessibility_name(TTRC("Snap Step"));
	snap_steps->set_custom_minimum_size(Size2(65 * EDSCALE, 0));
	snap_steps->set_min(2);
	snap_steps->set_max(100);
	snap_steps->set_value(DEFAULT_SNAP);
	snap_steps->connect(SCENE_NAME(value_changed), member_callable(this, &CurveEditor::_on_snap_steps_changed));
	toolbar->add_child(snap_steps);

	preset_menu = heap_new(MenuButton);
	preset_menu->set_text(TTR("Presets"));
	preset_menu->set_switch_on_hover(true);
	preset_menu->set_h_size_flags(SIZE_EXPAND | SIZE_SHRINK_END);
	preset_menu->get_popup()->connect(SCENE_NAME(id_pressed), member_callable(this, &CurveEditor::_on_preset_chosen));
	toolbar->add_child(preset_menu);
}

void CurveEditor::set_curve(const Ref<Curve> &in_curve) {
	plot->set_curve(in_curve);
	if (is_ready()) {
		_load_snap_settings();
	}
}

void CurveEditor::_notification(int in_what) {
	switch (in_what) {
		case NOTIFICATION_START: {
			_load_snap_settings();
		} break;
		case NOTIFICATION_THEME_CHANGED: {
			_apply_theme();
		} break;
		case NOTIFICATION_RESIZED: {
			plot->update_minimum_size();
		} break;
	}
}

void CurveEditor::_apply_theme() {
	bottom_gap->set_custom_minimum_size(Vector2(0, Math::round(BASE_SPACING * get_theme_default_base_scale())));
	snap_toggle->set_button_icon(get_editor_theme_icon(CACHED_NAME("SnapGrid")));

	// The icon and name of each preset, in the order of their ids.
	static const char *const presets[CurveEdit::PRESET_COUNT][2] = {
		{ "CurveConstant", TTRC("Constant") },
		{ "CurveLinear", TTRC("Linear") },
		{ "CurveIn", TTRC("Ease In") },
		{ "CurveOut", TTRC("Ease Out") },
		{ "CurveInOut", TTRC("Smoothstep") },
	};
	PopupMenu *popup = preset_menu->get_popup();
	popup->clear();
	for (int i = 0; i < CurveEdit::PRESET_COUNT; i++) {
		popup->add_icon_item(get_editor_theme_icon(presets[i][0]), TTR(presets[i][1]), i);
	}
}

// The curve remembers how it was last edited.
void CurveEditor::_load_snap_settings() {
	const Ref<Curve> curve = plot->get_curve();
	if (curve.is_null()) {
		return;
	}
	snap_toggle->set_pressed(curve->get_meta("_snap_enabled", false));
	snap_steps->set_value(curve->get_meta("_snap_count", DEFAULT_SNAP));
}

void CurveEditor::_on_snap_toggled(bool in_enabled) {
	plot->set_snap_enabled(in_enabled);
	snap_steps->set_visible(in_enabled);
}

void CurveEditor::_on_snap_steps_changed(int in_steps) {
	plot->set_snap_count(CLAMP(in_steps, 2, 100));
}

void CurveEditor::_on_preset_chosen(int in_preset_id) {
	plot->use_preset(in_preset_id);
}

bool EditorInspectorPluginCurve::can_handle(Object *in_object) {
	return Object::cast_to<Curve>(in_object) != nullptr;
}

void EditorInspectorPluginCurve::parse_begin(Object *in_object) {
	const Ref<Curve> curve = Object::cast_to<Curve>(in_object);
	RETURN_IF(curve.is_null());

	CurveEditor *editor = heap_new(CurveEditor);
	editor->set_curve(curve);
	add_custom_control(editor);
}

CurveEditorPlugin::CurveEditorPlugin() {
	Ref<EditorInspectorPluginCurve> inspector;
	inspector.instantiate();
	add_inspector_plugin(inspector);
	EditorInterface::get_singleton()->get_resource_previewer()->add_preview_generator(heap_new(CurvePreviewGenerator));
}

bool CurvePreviewGenerator::handles(const String &in_type_arg) const {
	return in_type_arg == "Curve";
}

// The pixel row of the curve at an offset, counted down from the top.
static int _curve_preview_row(Curve &in_curve, float in_offset, int in_height) {
	const float share = (in_curve.sample_baked(in_offset) - in_curve.get_min_value()) / in_curve.get_value_range();
	return CLAMP(in_height - share * in_height, 0, in_height - 1);
}

Ref<Texture2D> CurvePreviewGenerator::generate(const Ref<Resource> &in_from, const Size2 &in_size_arg, Dictionary &in_metadata) const {
	const Ref<Curve> curve = in_from;
	if (curve.is_null()) {
		return Ref<Texture2D>();
	}
	const Ref<Image> image = Image::create_empty(in_size_arg.x, in_size_arg.y, false, Image::FORMAT_RGBA8);
	const Color color = EditorInterface::get_singleton()->get_editor_theme()->get_color(SCENE_NAME(font_color), EditorStringName(Editor));
	const int width = image->get_width();
	const int height = image->get_height();

	Point2i previous(0, _curve_preview_row(**curve, curve->get_min_domain(), height));
	image->set_pixelv(previous, color);
	for (int x = 1; x < width; x++) {
		const float offset = static_cast<float>(x) / width * curve->get_domain_range() + curve->get_min_domain();
		const Point2i next(x, _curve_preview_row(**curve, offset, height));
		const Vector<Point2i> line = Geometry2D::bresenham_line(previous, next);
		for (const Point2i &pixel : line) {
			image->set_pixelv(pixel, color);
		}
		previous = next;
	}
	return ImageTexture::create_from_image(image);
}
