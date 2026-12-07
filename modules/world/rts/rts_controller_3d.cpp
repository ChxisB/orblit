/**************************************************************************/
/*  rts_controller_3d.cpp                                                 */

#include "rts_controller_3d.h"

#include "rts_camera_3d.h"
#include "rts_match.h"
#include "rts_resource_node_3d.h"
#include "rts_steering.h"
#include "rts_unit_3d.h"

#include "core/config/engine.h"
#include "core/input/input.h"
#include "core/object/class_registry.h"
#include "scene/stage/viewport.h"

void RtsController3D::_notification(int in_what) {
	switch (in_what) {
		case NOTIFICATION_ENTER_STAGE: {
			if (!Engine::get_singleton()->is_editor_hint()) {
				set_frame_enabled(true);
				set_unhandled_input_enabled(true);
			}
		} break;
		case NOTIFICATION_FRAME: {
			_prune_dead();
			if (use_default_input) {
				_scroll_camera(float(get_frame_delta()));
			}
		} break;
	}
}

RtsCamera3D *RtsController3D::_get_camera() const {
	return camera_path.is_empty() ? nullptr : Object::cast_to<RtsCamera3D>(get_entity_or_null(camera_path));
}

RtsMatch *RtsController3D::_get_match() const {
	return RtsMatch::find_for(this);
}

bool RtsController3D::_get_ground(const Vector2 &in_screen, Vector3 &out_point) const {
	const RtsCamera3D *camera = _get_camera();
	if (camera == nullptr) {
		return false;
	}
	out_point = camera->get_ground_point(in_screen);
	return true;
}

LocalVector<RtsUnit3D *> RtsController3D::_get_selected() const {
	LocalVector<RtsUnit3D *> units;
	for (const ObjectID &id : selection.get_ids()) {
		RtsUnit3D *unit = ObjectRegistry::get_instance<RtsUnit3D>(id);
		if (unit != nullptr && unit->is_alive()) {
			units.push_back(unit);
		}
	}
	return units;
}

Array RtsController3D::get_selected() const {
	Array units;
	for (RtsUnit3D *unit : _get_selected()) {
		units.push_back(unit);
	}
	return units;
}

// The unit with the smallest gap between the point and its edge, among units the click reaches. Of the units that are
// not of this team, only enemies can be picked, and not when they are hidden in the fog.
RtsUnit3D *RtsController3D::_pick(const Vector3 &in_point, bool in_enemy) const {
	const RtsMatch *match = _get_match();
	RtsUnit3D *best = nullptr;
	float best_gap = pick_slack;
	for (int other = 0; match != nullptr && other < match->get_team_count(); other++) {
		if (in_enemy ? !match->is_enemy(team, other) : other != team) {
			continue;
		}
		const Array units = match->get_units(other);
		for (int i = 0; i < units.size(); i++) {
			RtsUnit3D *unit = Object::cast_to<RtsUnit3D>(units[i]);
			const Vector3 at = unit->get_global_position();
			const float gap = RtsSteering::get_flat_distance(at, in_point) - unit->get_extent();
			if (gap <= best_gap && (!in_enemy || match->is_visible(team, at))) {
				best_gap = gap;
				best = unit;
			}
		}
	}
	return best;
}

// An own structure under the point that a builder could work on.
RtsUnit3D *RtsController3D::_pick_site(const Vector3 &in_point) const {
	RtsUnit3D *own = _pick(in_point, false);
	return own != nullptr && own->needs_work() ? own : nullptr;
}

// A node counts once the team has seen its ground, so the fog hides what is under it.
RtsResourceNode3D *RtsController3D::_pick_node(const Vector3 &in_point) const {
	const RtsMatch *match = _get_match();
	RtsResourceNode3D *node = RtsResourceNode3D::find_near(this, in_point, pick_slack);
	const bool is_known = node != nullptr && match != nullptr && match->is_explored(team, node->get_global_position());
	return is_known ? node : nullptr;
}

void RtsController3D::_selection_changed() {
	const RtsMatch *match = _get_match();
	const Array units = match != nullptr ? match->get_units(team) : Array();
	for (int i = 0; i < units.size(); i++) {
		RtsUnit3D *unit = Object::cast_to<RtsUnit3D>(units[i]);
		unit->set_selected(selection.has(unit->get_instance_id()));
	}
	emit_signal(CACHED_NAME("selection_changed"));
}

static bool is_living(ObjectID in_id_arg) {
	const RtsUnit3D *unit = ObjectRegistry::get_instance<RtsUnit3D>(in_id_arg);
	return unit != nullptr && unit->is_alive();
}

void RtsController3D::_prune_dead() {
	const int before = selection.size();
	selection.prune(is_living);
	if (selection.size() != before) {
		_selection_changed();
	}
}

// A box over a base and an army is meant for the army.
void RtsController3D::_prefer_movers() {
	const LocalVector<RtsUnit3D *> units = _get_selected();
	bool any_mover = false;
	for (const RtsUnit3D *unit : units) {
		any_mover = any_mover || unit->can_move();
	}
	for (const RtsUnit3D *unit : units) {
		if (any_mover && !unit->can_move()) {
			selection.remove(unit->get_instance_id());
		}
	}
}

void RtsController3D::select_at(const Vector2 &in_screen, bool in_additive) {
	Vector3 ground;
	if (!_get_ground(in_screen, ground)) {
		return;
	}
	const RtsUnit3D *unit = _pick(ground, false);
	if (unit == nullptr) {
		if (!in_additive) {
			selection.clear();
		}
	} else if (in_additive) {
		selection.toggle(unit->get_instance_id());
	} else {
		selection.clear();
		selection.add(unit->get_instance_id());
	}
	_selection_changed();
}

void RtsController3D::select_in_rect(const Rect2 &in_screen_rect, bool in_additive) {
	const RtsCamera3D *camera = _get_camera();
	const RtsMatch *match = _get_match();
	if (camera == nullptr || match == nullptr) {
		return;
	}
	if (!in_additive) {
		selection.clear();
	}
	const Array units = match->get_units(team);
	for (int i = 0; i < units.size(); i++) {
		const RtsUnit3D *unit = Object::cast_to<RtsUnit3D>(units[i]);
		Vector2 at;
		if (camera->get_screen_point(unit->get_global_position(), at) && in_screen_rect.has_point(at)) {
			selection.add(unit->get_instance_id());
		}
	}
	_prefer_movers();
	_selection_changed();
}

static StringName get_kind(const RtsUnit3D *in_unit) {
	const Ref<RtsUnitDefinition> definition = in_unit->get_definition();
	return definition.is_valid() ? StringName(definition->get_unit_name()) : StringName();
}

bool RtsController3D::_is_on_screen(const RtsUnit3D *in_unit) const {
	const RtsCamera3D *camera = _get_camera();
	const Viewport *viewport = get_viewport();
	Vector2 at;
	return camera != nullptr && viewport != nullptr && camera->get_screen_point(in_unit->get_global_position(), at) && viewport->get_visible_rect().has_point(at);
}

void RtsController3D::select_same_kind(const Vector2 &in_screen) {
	Vector3 ground;
	const RtsMatch *match = _get_match();
	if (match == nullptr || !_get_ground(in_screen, ground)) {
		return;
	}
	const RtsUnit3D *picked = _pick(ground, false);
	if (picked == nullptr || get_kind(picked).is_empty()) {
		return;
	}
	const StringName kind = get_kind(picked);
	selection.clear();
	const Array units = match->get_units(team);
	for (int i = 0; i < units.size(); i++) {
		const RtsUnit3D *unit = Object::cast_to<RtsUnit3D>(units[i]);
		if (get_kind(unit) == kind && _is_on_screen(unit)) {
			selection.add(unit->get_instance_id());
		}
	}
	_selection_changed();
}

void RtsController3D::clear_selection() {
	selection.clear();
	_selection_changed();
}

void RtsController3D::focus_selection() {
	RtsCamera3D *camera = _get_camera();
	const LocalVector<RtsUnit3D *> units = _get_selected();
	if (camera == nullptr || units.is_empty()) {
		return;
	}
	Vector3 sum;
	for (const RtsUnit3D *unit : units) {
		sum += unit->get_global_position();
	}
	camera->focus_on(sum / float(units.size()));
}

void RtsController3D::assign_group(int in_group_arg) {
	selection.assign_group(in_group_arg);
}

void RtsController3D::recall_group(int in_group_arg) {
	if (!selection.has_group(in_group_arg)) {
		return;
	}
	selection.recall_group(in_group_arg);
	selection.prune(is_living);
	_selection_changed();
}

// Units that walk take slots of the formation, matched so the paths do not cross. A structure that makes units takes the
// point as its rally point.
void RtsController3D::_order_move(const Vector3 &in_point, bool in_queued, bool in_attack_move) {
	LocalVector<RtsUnit3D *> movers;
	LocalVector<Vector3> positions;
	for (RtsUnit3D *unit : _get_selected()) {
		if (unit->can_move()) {
			movers.push_back(unit);
			positions.push_back(unit->get_global_position());
		} else if (unit->get_product_count() > 0) {
			unit->set_rally_point(in_point);
		}
	}
	if (movers.is_empty()) {
		return;
	}
	Vector3 sum;
	for (const Vector3 &position : positions) {
		sum += position;
	}
	RtsFormationOptions options;
	options.shape = formation_shape;
	options.spacing = formation_spacing;
	options.facing = in_point - sum / float(positions.size());
	const LocalVector<Vector3> slots = RtsFormation::get_slots(in_point, int(movers.size()), options);
	const LocalVector<int> assignment = RtsFormation::get_assignment(positions, slots, options.facing);
	for (uint32_t i = 0; i < movers.size(); i++) {
		const Vector3 slot = assignment[i] >= 0 ? slots[assignment[i]] : in_point;
		if (in_attack_move) {
			movers[i]->attack_move_to(slot, in_queued);
		} else {
			movers[i]->move_to(slot, in_queued);
		}
	}
}

void RtsController3D::command_at(const Vector2 &in_screen, bool in_queued) {
	Vector3 ground;
	if (!_get_ground(in_screen, ground)) {
		return;
	}
	if (RtsUnit3D *target = _pick(ground, true)) {
		for (RtsUnit3D *unit : _get_selected()) {
			unit->attack(target, in_queued);
		}
	} else if (RtsUnit3D *site = _pick_site(ground)) {
		for (RtsUnit3D *unit : _get_selected()) {
			unit->work_on(site, in_queued);
		}
	} else if (RtsResourceNode3D *node = _pick_node(ground)) {
		for (RtsUnit3D *unit : _get_selected()) {
			unit->gather(node, in_queued);
		}
	} else {
		_order_move(ground, in_queued, false);
	}
}

void RtsController3D::attack_move_at(const Vector2 &in_screen, bool in_queued) {
	Vector3 ground;
	if (_get_ground(in_screen, ground)) {
		_order_move(ground, in_queued, true);
	}
}

void RtsController3D::stop() {
	for (RtsUnit3D *unit : _get_selected()) {
		unit->stop();
	}
}

void RtsController3D::hold() {
	for (RtsUnit3D *unit : _get_selected()) {
		unit->hold_position();
	}
}

void RtsController3D::begin_placement(const Ref<RtsUnitDefinition> &in_definition) {
	RETURN_IF_MSG(in_definition.is_null() || !in_definition->is_structure(), "Placement needs a structure definition, one with a footprint.");
	placement = in_definition;
	placement_valid = false;
	attack_move_armed = false;
}

void RtsController3D::cancel_placement() {
	placement.unref();
	placement_valid = false;
	attack_move_armed = false;
	chain_builds = false;
}

void RtsController3D::update_placement(const Vector2 &in_screen) {
	const RtsMatch *match = _get_match();
	Vector3 ground;
	if (placement.is_null() || match == nullptr || !_get_ground(in_screen, ground)) {
		return;
	}
	placement_point = match->get_structure_center(placement, ground);
	placement_valid = match->can_place(placement, team, ground);
}

RtsUnit3D *RtsController3D::confirm_placement(const Vector2 &in_screen, bool in_keep_placing) {
	RtsMatch *match = _get_match();
	if (placement.is_null() || match == nullptr || _get_camera() == nullptr) {
		return nullptr;
	}
	update_placement(in_screen);
	RtsUnit3D *unit = match->place_structure(placement, team, placement_point);
	if (unit == nullptr) {
		return nullptr;
	}
	for (RtsUnit3D *builder : _get_selected()) {
		builder->work_on(unit, chain_builds);
	}
	emit_signal(CACHED_NAME("structure_placed"), unit);
	if (in_keep_placing) {
		chain_builds = true;
		update_placement(in_screen);
	} else {
		cancel_placement();
	}
	return unit;
}

Rect2 RtsController3D::get_drag_rect() const {
	Rect2 rect(drag_start, Vector2());
	rect.expand_to(drag_current);
	return rect;
}

void RtsController3D::set_formation(int in_shape) {
	formation_shape = RtsFormationShape(CLAMP(in_shape, int(RtsFormationShape::LINE), int(RtsFormationShape::RING)));
}

void RtsController3D::_scroll_camera(float in_delta_arg) {
	RtsCamera3D *camera = _get_camera();
	const Viewport *viewport = get_viewport();
	if (camera == nullptr || viewport == nullptr) {
		return;
	}
	const Input *device_input = Input::get_singleton();
	Vector2 intent(
			float(device_input->is_physical_key_pressed(Key::RIGHT)) - float(device_input->is_physical_key_pressed(Key::LEFT)),
			float(device_input->is_physical_key_pressed(Key::UP)) - float(device_input->is_physical_key_pressed(Key::DOWN)));
	const Vector2 mouse = viewport->get_mouse_position();
	// A mouse outside the window or a window with no display has no edge to push against.
	if (edge_scroll && viewport->get_visible_rect().has_point(mouse)) {
		intent += camera->get_edge_intent(mouse, viewport->get_visible_rect().size);
	}
	camera->pan(intent.limit_length(1.0f), in_delta_arg);
}

void RtsController3D::unhandled_input(const Ref<InputEvent> &in_event) {
	if (use_default_input) {
		handle_input(in_event);
	}
}

void RtsController3D::handle_input(const Ref<InputEvent> &in_event) {
	const Ref<InputEventMouseButton> button = in_event;
	if (button.is_valid()) {
		_handle_button(button);
		return;
	}
	const Ref<InputEventMouseMotion> motion = in_event;
	if (motion.is_valid()) {
		_handle_motion(motion);
		return;
	}
	const Ref<InputEventKey> key = in_event;
	if (key.is_valid() && key->is_pressed() && !key->is_echo()) {
		_handle_key(key);
	}
}

void RtsController3D::_press_left(const Ref<InputEventMouseButton> &in_event) {
	const Vector2 at = in_event->get_position();
	if (placement.is_valid()) {
		confirm_placement(at, in_event->is_shift_pressed());
	} else if (attack_move_armed) {
		attack_move_at(at, in_event->is_shift_pressed());
		attack_move_armed = false;
	} else {
		dragging = true;
		drag_start = at;
		drag_current = at;
	}
}

void RtsController3D::_release_left(const Ref<InputEventMouseButton> &in_event) {
	if (!dragging) {
		return;
	}
	dragging = false;
	drag_current = in_event->get_position();
	const bool additive = in_event->is_shift_pressed();
	if (drag_start.distance_to(drag_current) >= CLICK_PIXELS) {
		select_in_rect(get_drag_rect(), additive);
	} else if (in_event->is_double_click()) {
		select_same_kind(drag_current);
	} else {
		select_at(drag_current, additive);
	}
}

void RtsController3D::_press_right(const Ref<InputEventMouseButton> &in_event) {
	if (placement.is_valid() || attack_move_armed) {
		cancel_placement();
	} else {
		command_at(in_event->get_position(), in_event->is_shift_pressed());
	}
}

void RtsController3D::_handle_button(const Ref<InputEventMouseButton> &in_event) {
	RtsCamera3D *camera = _get_camera();
	switch (in_event->get_button_index()) {
		case MouseButton::LEFT: {
			if (in_event->is_pressed()) {
				_press_left(in_event);
			} else {
				_release_left(in_event);
			}
		} break;
		case MouseButton::RIGHT: {
			if (in_event->is_pressed()) {
				_press_right(in_event);
			}
		} break;
		case MouseButton::WHEEL_UP:
		case MouseButton::WHEEL_DOWN: {
			if (camera != nullptr && in_event->is_pressed()) {
				camera->zoom_by(in_event->get_button_index() == MouseButton::WHEEL_UP ? 1.0f : -1.0f);
			}
		} break;
		default:
			break;
	}
}

void RtsController3D::_handle_motion(const Ref<InputEventMouseMotion> &in_event) {
	drag_current = in_event->get_position();
	update_placement(drag_current);
	RtsCamera3D *camera = _get_camera();
	if (camera != nullptr && in_event->get_button_mask().has_flag(MouseButtonMask::MIDDLE)) {
		camera->rotate_view(in_event->get_relative().x * TURN_PER_PIXEL);
	}
}

void RtsController3D::_handle_key(const Ref<InputEventKey> &in_event) {
	const Key code = in_event->get_keycode();
	if (code >= Key::KEY_0 && code <= Key::KEY_9) {
		const int group = int(code) - int(Key::KEY_0);
		if (in_event->is_command_or_control_pressed()) {
			assign_group(group);
		} else {
			recall_group(group);
		}
		return;
	}
	switch (code) {
		case Key::ESCAPE:
			cancel_placement();
			break;
		case Key::S:
			stop();
			break;
		case Key::H:
			hold();
			break;
		case Key::A:
			attack_move_armed = !selection.is_empty();
			break;
		default:
			break;
	}
}

PackedStringArray RtsController3D::get_configuration_warnings() const {
	PackedStringArray warnings = Entity::get_configuration_warnings();
	if (_get_camera() == nullptr) {
		warnings.push_back(RTR("Set Camera to an RtsCamera3D."));
	}
	if (_get_match() == nullptr) {
		warnings.push_back(RTR("Add an RtsMatch above this controller or elsewhere in the stage."));
	}
	return warnings;
}

void RtsController3D::register_members() {
	ClassRegistry::bind_method(D_METHOD("handle_input", "event"), &RtsController3D::handle_input);
	ClassRegistry::bind_method(D_METHOD("select_at", "screen_point", "additive"), &RtsController3D::select_at, DEFVAL(false));
	ClassRegistry::bind_method(D_METHOD("select_in_rect", "screen_rect", "additive"), &RtsController3D::select_in_rect, DEFVAL(false));
	ClassRegistry::bind_method(D_METHOD("select_same_kind", "screen_point"), &RtsController3D::select_same_kind);
	ClassRegistry::bind_method(D_METHOD("clear_selection"), &RtsController3D::clear_selection);
	ClassRegistry::bind_method(D_METHOD("focus_selection"), &RtsController3D::focus_selection);
	ClassRegistry::bind_method(D_METHOD("assign_group", "group"), &RtsController3D::assign_group);
	ClassRegistry::bind_method(D_METHOD("recall_group", "group"), &RtsController3D::recall_group);
	ClassRegistry::bind_method(D_METHOD("command_at", "screen_point", "queued"), &RtsController3D::command_at, DEFVAL(false));
	ClassRegistry::bind_method(D_METHOD("attack_move_at", "screen_point", "queued"), &RtsController3D::attack_move_at, DEFVAL(false));
	ClassRegistry::bind_method(D_METHOD("stop"), &RtsController3D::stop);
	ClassRegistry::bind_method(D_METHOD("hold"), &RtsController3D::hold);
	ClassRegistry::bind_method(D_METHOD("begin_placement", "definition"), &RtsController3D::begin_placement);
	ClassRegistry::bind_method(D_METHOD("cancel_placement"), &RtsController3D::cancel_placement);
	ClassRegistry::bind_method(D_METHOD("update_placement", "screen_point"), &RtsController3D::update_placement);
	ClassRegistry::bind_method(D_METHOD("confirm_placement", "screen_point", "keep_placing"), &RtsController3D::confirm_placement, DEFVAL(false));
	ClassRegistry::bind_method(D_METHOD("is_placing"), &RtsController3D::is_placing);
	ClassRegistry::bind_method(D_METHOD("get_placement_point"), &RtsController3D::get_placement_point);
	ClassRegistry::bind_method(D_METHOD("is_placement_valid"), &RtsController3D::is_placement_valid);
	ClassRegistry::bind_method(D_METHOD("is_attack_move_armed"), &RtsController3D::is_attack_move_armed);
	ClassRegistry::bind_method(D_METHOD("get_selected"), &RtsController3D::get_selected);
	ClassRegistry::bind_method(D_METHOD("get_selection_count"), &RtsController3D::get_selection_count);
	ClassRegistry::bind_method(D_METHOD("is_dragging"), &RtsController3D::is_dragging);
	ClassRegistry::bind_method(D_METHOD("get_drag_rect"), &RtsController3D::get_drag_rect);

	ClassRegistry::bind_method(D_METHOD("set_camera", "path"), &RtsController3D::set_camera);
	ClassRegistry::bind_method(D_METHOD("get_camera"), &RtsController3D::get_camera);
	ClassRegistry::bind_method(D_METHOD("set_team", "team"), &RtsController3D::set_team);
	ClassRegistry::bind_method(D_METHOD("get_team"), &RtsController3D::get_team);
	ClassRegistry::bind_method(D_METHOD("set_formation", "shape"), &RtsController3D::set_formation);
	ClassRegistry::bind_method(D_METHOD("get_formation"), &RtsController3D::get_formation);
	ClassRegistry::bind_method(D_METHOD("set_formation_spacing", "spacing"), &RtsController3D::set_formation_spacing);
	ClassRegistry::bind_method(D_METHOD("get_formation_spacing"), &RtsController3D::get_formation_spacing);
	ClassRegistry::bind_method(D_METHOD("set_pick_slack", "slack"), &RtsController3D::set_pick_slack);
	ClassRegistry::bind_method(D_METHOD("get_pick_slack"), &RtsController3D::get_pick_slack);
	ClassRegistry::bind_method(D_METHOD("set_use_default_input", "use"), &RtsController3D::set_use_default_input);
	ClassRegistry::bind_method(D_METHOD("get_use_default_input"), &RtsController3D::get_use_default_input);
	ClassRegistry::bind_method(D_METHOD("set_edge_scroll", "scroll"), &RtsController3D::set_edge_scroll);
	ClassRegistry::bind_method(D_METHOD("get_edge_scroll"), &RtsController3D::get_edge_scroll);

	ADD_PROPERTY(PropertyInfo(Variant::ENTITY_PATH, "camera", PROPERTY_HINT_ENTITY_PATH_VALID_TYPES, "RtsCamera3D"), "set_camera", "get_camera");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "team", PROPERTY_HINT_RANGE, "0,7,1"), "set_team", "get_team");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "formation", PROPERTY_HINT_ENUM, "Line,Block,Wedge,Ring"), "set_formation", "get_formation");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "formation_spacing", PROPERTY_HINT_RANGE, "0,10,0.1,or_greater,suffix:m"), "set_formation_spacing", "get_formation_spacing");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "pick_slack", PROPERTY_HINT_RANGE, "0,5,0.1,or_greater,suffix:m"), "set_pick_slack", "get_pick_slack");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "use_default_input"), "set_use_default_input", "get_use_default_input");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "edge_scroll"), "set_edge_scroll", "get_edge_scroll");

	ADD_SIGNAL(MethodInfo("selection_changed"));
	ADD_SIGNAL(MethodInfo("structure_placed", PropertyInfo(Variant::OBJECT, "unit", PROPERTY_HINT_RESOURCE_TYPE, RtsUnit3D::get_static_class_name())));
}
