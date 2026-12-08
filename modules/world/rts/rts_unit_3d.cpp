/**************************************************************************/
/*  rts_unit_3d.cpp                                                       */

#include "rts_unit_3d.h"

#include "rts_match.h"
#include "rts_resource_node_3d.h"
#include "rts_steering.h"

#include "core/config/engine.h"
#include "core/object/class_registry.h"
#include "scene/spatial/navigation/navigation_agent_spatial.h"
#include "scene/stage/stage.h"

namespace {
constexpr float DEFAULT_HEALTH = 100.0f;
constexpr float DEFAULT_RADIUS = 0.5f;
// A chasing unit stops a little inside its range, so a small shuffle of the target does not put it out of reach.
constexpr float CHASE_STOP_FRACTION = 0.9f;
constexpr float ARRIVE_DISTANCE = 0.1f;
// Space between the edge of a structure and a unit that has just come out of it.
constexpr float EXIT_GAP = 0.5f;
// A worker harvests or empties its hands when the gap to the edge is this small. It stops walking at half of it.
constexpr float GATHER_REACH = 0.5f;
constexpr float GATHER_STOP_FRACTION = 0.5f;
} // namespace

void RtsUnit3D::_notification(int in_what) {
	switch (in_what) {
		case NOTIFICATION_ENTER_STAGE: {
			if (RtsMatch *match = RtsMatch::find_for(this)) {
				match_id = match->get_instance_id();
				match->register_unit(this);
			}
			// The match keeps the place of every unit, so a move by any other hand tells it too.
			set_notify_transform(true);
			if (!Engine::get_singleton()->is_editor_hint()) {
				set_step_enabled(true);
			}
		} break;
		case NOTIFICATION_TRANSFORM_CHANGED: {
			if (RtsMatch *match = get_match()) {
				match->move_unit(this);
			}
		} break;
		case NOTIFICATION_EXIT_STAGE: {
			set_step_enabled(false);
			if (RtsMatch *match = get_match()) {
				match->unregister_unit(this);
			}
			match_id = ObjectID();
		} break;
		case NOTIFICATION_STEP: {
			step_orders(get_step_delta());
		} break;
	}
}

RtsMatch *RtsUnit3D::get_match() const {
	return Object::cast_to<RtsMatch>(ObjectRegistry::get_instance(match_id));
}

float RtsUnit3D::get_radius() const {
	return definition.is_valid() ? definition->get_radius() : DEFAULT_RADIUS;
}

float RtsUnit3D::get_max_health() const {
	return definition.is_valid() ? definition->get_max_health() : DEFAULT_HEALTH;
}

float RtsUnit3D::get_sight_range() const {
	return definition.is_valid() ? definition->get_sight_range() : 0.0f;
}

bool RtsUnit3D::needs_work() const {
	const bool is_site = alive && definition.is_valid() && definition->is_structure();
	return is_site && (!is_complete() || health < get_max_health());
}

void RtsUnit3D::begin_construction() {
	if (definition.is_valid() && definition->get_construction_time() > 0.0f) {
		construction = 0.0f;
	}
}

void RtsUnit3D::add_work(float in_seconds) {
	if (!alive || is_complete() || definition.is_null()) {
		return;
	}
	construction = MIN(construction + RtsConstruction::get_progress_gain(in_seconds, definition->get_construction_time()), 1.0f);
	if (is_complete()) {
		emit_signal(CACHED_NAME("construction_finished"));
	}
}

void RtsUnit3D::repair(float in_amount) {
	if (!alive || !Math::is_finite(in_amount) || in_amount <= 0.0f || health >= get_max_health()) {
		return;
	}
	health = MIN(health + in_amount, get_max_health());
	emit_signal(CACHED_NAME("health_changed"), health, get_max_health());
}

void RtsUnit3D::take_damage(float in_amount) {
	if (!alive || !Math::is_finite(in_amount) || in_amount <= 0.0f) {
		return;
	}
	health = MAX(health - in_amount, 0.0f);
	emit_signal(CACHED_NAME("health_changed"), health, get_max_health());
	if (health <= 0.0f) {
		_die();
	}
}

// The unit leaves the match first, so a handler that counts or searches never sees it. The match hears of the death
// while the unit is still whole, so a handler can read its team and place.
void RtsUnit3D::_die() {
	alive = false;
	RtsMatch *match = get_match();
	if (match != nullptr) {
		match->unregister_unit(this);
	}
	orders.clear();
	if (RtsEconomy *economy = _get_economy()) {
		while (!production.is_empty()) {
			production.cancel(0, *economy);
		}
	}
	emit_signal(CACHED_NAME("died"));
	if (match != nullptr) {
		match->report_death(this);
	}
	if (is_inside_stage()) {
		get_stage()->queue_delete(this);
	}
}

void RtsUnit3D::set_team(int in_team) {
	RtsMatch *match = get_match();
	if (match != nullptr) {
		match->unindex_unit(this);
	}
	team = MAX(in_team, 0);
	if (match != nullptr) {
		match->index_unit(this);
	}
}

void RtsUnit3D::set_definition(const Ref<RtsUnitDefinition> &in_definition) {
	RtsMatch *match = get_match();
	if (match != nullptr) {
		match->unindex_unit(this);
	}
	definition = in_definition;
	if (match != nullptr) {
		match->index_unit(this);
	}
	health = get_max_health();
	weapon = definition.is_valid() ? RtsWeapon(definition->get_attack_range(), definition->get_attack_damage(), definition->get_attack_cooldown()) : RtsWeapon();
}

bool RtsUnit3D::can_move() const {
	return definition.is_valid() && definition->get_move_speed() > 0.0f;
}

float RtsUnit3D::get_extent() const {
	if (definition.is_null() || !definition->is_structure()) {
		return get_radius();
	}
	const Vector2i footprint = definition->get_footprint();
	const RtsMatch *match = get_match();
	const float cell = match != nullptr ? match->get_cell_size() : 1.0f;
	return MAX(footprint.x, footprint.y) * cell * 0.5f;
}

void RtsUnit3D::set_selected(bool in_selected) {
	if (selected != in_selected) {
		selected = in_selected;
		emit_signal(CACHED_NAME("selection_changed"), selected);
	}
}

NavigationAgent3D *RtsUnit3D::_get_agent() const {
	for (int i = 0; i < get_child_count(); i++) {
		if (NavigationAgent3D *agent = Object::cast_to<NavigationAgent3D>(get_child(i))) {
			return agent;
		}
	}
	return nullptr;
}

// The target of an attack order, or null when it is gone, dead or no longer an enemy.
RtsUnit3D *RtsUnit3D::_get_target(const RtsCommand &in_order_arg) const {
	RtsUnit3D *target = Object::cast_to<RtsUnit3D>(ObjectRegistry::get_instance(in_order_arg.get_target()));
	const bool usable = target != nullptr && target->is_alive() && _is_enemy(target);
	return usable ? target : nullptr;
}

bool RtsUnit3D::_is_enemy(const RtsUnit3D *in_other) const {
	const RtsMatch *match = get_match();
	return match != nullptr ? match->is_enemy(team, in_other->get_team()) : team != in_other->get_team();
}

// What an order that roams, such as attack move, goes after: the nearest enemy the team can see within sight.
RtsUnit3D *RtsUnit3D::_find_target() const {
	RtsMatch *match = get_match();
	if (match == nullptr || !weapon.is_armed()) {
		return nullptr;
	}
	return match->get_nearest_enemy(team, get_global_position(), get_sight_range());
}

float RtsUnit3D::_get_reach(const RtsUnit3D *in_target) const {
	return RtsSteering::get_flat_distance(get_global_position(), in_target->get_global_position()) - in_target->get_extent();
}

bool RtsUnit3D::_is_at(const Vector3 &in_point) const {
	return RtsSteering::get_flat_distance(get_global_position(), in_point) <= ARRIVE_DISTANCE;
}

// A unit that cannot walk only fights what is already in reach.
bool RtsUnit3D::_can_engage(const RtsUnit3D *in_target) const {
	return weapon.is_armed() && (can_move() || weapon.can_reach(_get_reach(in_target)));
}

void RtsUnit3D::_face(const Vector3 &in_point) {
	const Vector3 offset = in_point - get_global_position();
	if (Vector2(offset.x, offset.z).length_squared() > CMP_EPSILON) {
		set_rotation(Vector3(0, Math::atan2(-offset.x, -offset.z), 0));
	}
}

// With a navigation agent below the unit it follows the path of the agent. With none, or when the agent has no
// path to follow, it walks straight at the point.
void RtsUnit3D::_walk_to(const Vector3 &in_point, float in_stop_distance, float in_delta_arg) {
	const Vector3 from = get_global_position();
	if (!can_move() || RtsSteering::get_flat_distance(from, in_point) <= in_stop_distance) {
		return;
	}
	NavigationAgent3D *agent = _get_agent();
	if (agent != nullptr && agent->get_target_position() != in_point) {
		agent->set_target_position(in_point);
	}
	Vector3 goal = in_point;
	if (agent != nullptr && !agent->is_navigation_finished()) {
		const Vector3 next = agent->get_next_path_position();
		goal = RtsSteering::get_flat_distance(from, next) > ARRIVE_DISTANCE ? next : in_point;
	}
	_face(goal);
	set_global_position(RtsSteering::get_step(from, goal, definition->get_move_speed() * in_delta_arg, 0.0f));
	if (RtsMatch *match = get_match()) {
		match->move_unit(this);
	}
}

void RtsUnit3D::_shoot(RtsUnit3D *in_target) {
	_face(in_target->get_global_position());
	if (!weapon.is_ready()) {
		return;
	}
	weapon.fire();
	emit_signal(CACHED_NAME("attacked"), in_target);
	in_target->take_damage(weapon.get_damage());
}

void RtsUnit3D::_shoot_nearest() {
	RtsMatch *match = get_match();
	if (match == nullptr || !weapon.is_armed()) {
		return;
	}
	if (RtsUnit3D *target = match->get_nearest_enemy(team, get_global_position(), weapon.get_range())) {
		_shoot(target);
	}
}

void RtsUnit3D::_engage(RtsUnit3D *in_target, float in_delta_arg) {
	if (weapon.can_reach(_get_reach(in_target))) {
		_shoot(in_target);
	} else if (can_move()) {
		_walk_to(in_target->get_global_position(), (weapon.get_range() + in_target->get_extent()) * CHASE_STOP_FRACTION, in_delta_arg);
	}
}

void RtsUnit3D::_run_move(const RtsCommand &in_order_arg, float in_delta_arg) {
	_walk_to(in_order_arg.get_point(), 0.0f, in_delta_arg);
	if (_is_at(in_order_arg.get_point())) {
		orders.drop_front();
	}
}

void RtsUnit3D::_run_attack_move(const RtsCommand &in_order_arg, float in_delta_arg) {
	if (RtsUnit3D *target = _find_target()) {
		_engage(target, in_delta_arg);
		return;
	}
	_run_move(in_order_arg, in_delta_arg);
}

void RtsUnit3D::_run_attack(const RtsCommand &in_order_arg, float in_delta_arg) {
	RtsUnit3D *target = _get_target(in_order_arg);
	if (target == nullptr || !_can_engage(target)) {
		orders.drop_front();
		return;
	}
	_engage(target, in_delta_arg);
}

// At each end the order turns around by joining the back of the line with the other end as its point.
void RtsUnit3D::_run_patrol(const RtsCommand &in_order_arg, float in_delta_arg) {
	if (RtsUnit3D *target = _find_target()) {
		_engage(target, in_delta_arg);
		return;
	}
	_walk_to(in_order_arg.get_point(), 0.0f, in_delta_arg);
	if (_is_at(in_order_arg.get_point())) {
		orders.drop_front();
		orders.issue(RtsCommand(RtsCommandKind::PATROL, patrol_home), true);
		patrol_home = in_order_arg.get_point();
	}
}

// How close the edge of this unit is to a point that has the given clearance around it.
bool RtsUnit3D::_is_beside(const Vector3 &in_point, float in_clearance) const {
	return RtsSteering::get_flat_distance(get_global_position(), in_point) <= in_clearance + get_radius() + GATHER_REACH;
}

void RtsUnit3D::_walk_beside(const Vector3 &in_point, float in_clearance, float in_delta_arg) {
	_walk_to(in_point, in_clearance + get_radius() + GATHER_REACH * GATHER_STOP_FRACTION, in_delta_arg);
}

RtsGather::View RtsUnit3D::_get_gather_view(const RtsResourceNode3D *in_node_arg, const RtsUnit3D *in_drop_off) const {
	RtsGather::View view;
	view.capacity = definition->get_carry_capacity();
	view.node_has_stock = in_node_arg != nullptr && !in_node_arg->is_depleted();
	if (view.node_has_stock) {
		view.carried = carrying.resource == in_node_arg->get_resource() ? carrying.amount : 0.0f;
		view.node_in_reach = _is_beside(in_node_arg->get_global_position(), in_node_arg->get_radius());
	} else {
		view.carried = carrying.amount;
	}
	view.has_drop_off = in_drop_off != nullptr;
	view.drop_off_in_reach = view.has_drop_off && _is_beside(in_drop_off->get_global_position(), in_drop_off->get_extent());
	return view;
}

void RtsUnit3D::_harvest(RtsResourceNode3D *in_node_arg, float in_delta_arg) {
	if (carrying.resource != in_node_arg->get_resource()) {
		carrying = RtsAmount{ in_node_arg->get_resource(), 0.0f };
	}
	_face(in_node_arg->get_global_position());
	const float taken = RtsGather::get_harvest_amount(definition->get_gather_rate(), in_delta_arg, definition->get_carry_capacity() - carrying.amount, in_node_arg->get_amount());
	in_node_arg->remove(taken);
	carrying.amount += taken;
}

void RtsUnit3D::_deposit() {
	if (RtsEconomy *economy = _get_economy()) {
		economy->deposit(carrying.resource, carrying.amount);
	}
	carrying.amount = 0.0f;
}

void RtsUnit3D::_run_gather(const RtsCommand &in_order_arg, float in_delta_arg) {
	if (!_can_do(RtsCommandKind::GATHER)) {
		orders.drop_front();
		return;
	}
	RtsResourceNode3D *node = Object::cast_to<RtsResourceNode3D>(ObjectRegistry::get_instance(in_order_arg.get_target()));
	const bool has_stock = node != nullptr && !node->is_depleted();
	RtsMatch *match = get_match();
	const StringName resource = has_stock ? node->get_resource() : carrying.resource;
	const RtsUnit3D *drop_off = match != nullptr ? match->get_nearest_drop_off(team, resource, get_global_position()) : nullptr;
	switch (RtsGather::decide(_get_gather_view(node, drop_off))) {
		case RtsGather::Action::GO_TO_NODE:
			_walk_beside(node->get_global_position(), node->get_radius(), in_delta_arg);
			break;
		case RtsGather::Action::HARVEST:
			_harvest(node, in_delta_arg);
			break;
		case RtsGather::Action::GO_TO_DROP_OFF:
			_walk_beside(drop_off->get_global_position(), drop_off->get_extent(), in_delta_arg);
			break;
		case RtsGather::Action::DEPOSIT:
			_deposit();
			break;
		case RtsGather::Action::BLOCKED:
			emit_signal(CACHED_NAME("gather_blocked"));
			[[fallthrough]];
		case RtsGather::Action::FINISH:
			orders.drop_front();
			break;
	}
}

RtsEconomy *RtsUnit3D::_get_economy() const {
	RtsMatch *match = get_match();
	return match != nullptr ? match->get_economy(team) : nullptr;
}

RtsConstruction::View RtsUnit3D::_get_build_view(const RtsUnit3D *in_site) const {
	RtsConstruction::View view;
	if (in_site == nullptr || in_site->get_team() != team || !in_site->needs_work()) {
		return view;
	}
	view.needs_building = !in_site->is_complete() && definition->get_build_rate() > 0.0f;
	view.needs_repair = in_site->is_complete() && definition->get_repair_rate() > 0.0f;
	view.in_reach = _is_beside(in_site->get_global_position(), in_site->get_extent());
	return view;
}

void RtsUnit3D::_run_build(const RtsCommand &in_order_arg, float in_delta_arg) {
	if (!_can_do(RtsCommandKind::BUILD)) {
		orders.drop_front();
		return;
	}
	RtsUnit3D *site = Object::cast_to<RtsUnit3D>(ObjectRegistry::get_instance(in_order_arg.get_target()));
	switch (RtsConstruction::decide(_get_build_view(site))) {
		case RtsConstruction::Action::GO_TO_SITE:
			_walk_beside(site->get_global_position(), site->get_extent(), in_delta_arg);
			break;
		case RtsConstruction::Action::BUILD:
			_face(site->get_global_position());
			site->add_work(definition->get_build_rate() * in_delta_arg);
			break;
		case RtsConstruction::Action::REPAIR:
			_face(site->get_global_position());
			site->repair(definition->get_repair_rate() * in_delta_arg);
			break;
		case RtsConstruction::Action::FINISH:
			orders.drop_front();
			break;
	}
}

void RtsUnit3D::_step_production(float in_delta_arg) {
	RtsEconomy *economy = _get_economy();
	if (economy == nullptr || production.is_empty()) {
		return;
	}
	production.advance(*economy, in_delta_arg);
	if (production.get_finished() >= 0) {
		_spawn_product(production.get_finished());
	}
}

// The unit comes out on the side of the rally point, or on the +z side without one.
Vector3 RtsUnit3D::_get_exit_point(float in_radius) const {
	const Vector3 origin = get_global_position();
	Vector3 direction(0, 0, 1);
	const Vector3 to_rally(rally_point.x - origin.x, 0, rally_point.z - origin.z);
	if (has_rally && to_rally.length_squared() > CMP_EPSILON) {
		direction = to_rally.normalized();
	}
	return origin + direction * (get_extent() + in_radius + EXIT_GAP);
}

void RtsUnit3D::_spawn_product(int in_index) {
	RtsMatch *match = get_match();
	const Ref<RtsUnitDefinition> product = get_product(in_index);
	if (match == nullptr || product.is_null()) {
		return;
	}
	RtsUnit3D *unit = match->spawn_unit(product, team, _get_exit_point(product->get_radius()));
	if (unit == nullptr) {
		return;
	}
	if (has_rally) {
		unit->move_to(rally_point);
	}
	emit_signal(CACHED_NAME("produced"), unit);
}

int RtsUnit3D::get_product_count() const {
	return definition.is_valid() ? int(definition->get_products().size()) : 0;
}

Ref<RtsUnitDefinition> RtsUnit3D::get_product(int in_index) const {
	if (definition.is_null()) {
		return Ref<RtsUnitDefinition>();
	}
	const LocalVector<Ref<RtsUnitDefinition>> products = definition->get_products();
	return in_index >= 0 && in_index < int(products.size()) ? products[in_index] : Ref<RtsUnitDefinition>();
}

bool RtsUnit3D::can_queue(int in_index) const {
	const Ref<RtsUnitDefinition> product = get_product(in_index);
	const RtsMatch *match = get_match();
	if (!alive || !is_complete() || match == nullptr || product.is_null() || product->is_structure() || production.is_full()) {
		return false;
	}
	return match->has_requirements(team, product);
}

void RtsUnit3D::queue_unit(int in_index) {
	if (can_queue(in_index)) {
		const Ref<RtsUnitDefinition> product = get_product(in_index);
		production.enqueue(in_index, product->get_build_time(), product->get_cost_amounts());
	}
}

void RtsUnit3D::cancel_queued(int in_index) {
	if (RtsEconomy *economy = _get_economy()) {
		production.cancel(in_index, *economy);
	}
}

void RtsUnit3D::set_rally_point(const Vector3 &in_point) {
	if (in_point.is_finite()) {
		rally_point = in_point;
		has_rally = true;
	}
}

void RtsUnit3D::step_orders(float in_delta_arg) {
	if (!alive || !is_complete()) {
		return;
	}
	weapon.tick(in_delta_arg);
	_step_production(in_delta_arg);
	const RtsCommand *front = orders.get_front();
	if (front == nullptr) {
		_shoot_nearest();
		return;
	}
	// A copy, because finishing the order drops it from the line.
	const RtsCommand order = *front;
	switch (order.get_kind()) {
		case RtsCommandKind::MOVE:
			_run_move(order, in_delta_arg);
			break;
		case RtsCommandKind::ATTACK_MOVE:
			_run_attack_move(order, in_delta_arg);
			break;
		case RtsCommandKind::ATTACK:
			_run_attack(order, in_delta_arg);
			break;
		case RtsCommandKind::HOLD:
			_shoot_nearest();
			break;
		case RtsCommandKind::PATROL:
			_run_patrol(order, in_delta_arg);
			break;
		case RtsCommandKind::GATHER:
			_run_gather(order, in_delta_arg);
			break;
		case RtsCommandKind::BUILD:
			_run_build(order, in_delta_arg);
			break;
	}
}

// A structure cannot walk, a unit with no weapon cannot attack and only a worker can gather.
bool RtsUnit3D::_can_do(RtsCommandKind in_kind) const {
	switch (in_kind) {
		case RtsCommandKind::MOVE:
		case RtsCommandKind::ATTACK_MOVE:
		case RtsCommandKind::PATROL:
			return can_move();
		case RtsCommandKind::ATTACK:
			return weapon.is_armed();
		case RtsCommandKind::GATHER:
			return definition.is_valid() && definition->can_gather();
		case RtsCommandKind::BUILD:
			return definition.is_valid() && definition->can_build();
		case RtsCommandKind::HOLD:
			return true;
	}
	return false;
}

void RtsUnit3D::issue(const RtsCommand &in_command, bool in_queued) {
	if (alive && _can_do(in_command.get_kind())) {
		orders.issue(in_command, in_queued);
	}
}

void RtsUnit3D::move_to(const Vector3 &in_point, bool in_queued) {
	issue(RtsCommand(RtsCommandKind::MOVE, in_point), in_queued);
}

void RtsUnit3D::attack_move_to(const Vector3 &in_point, bool in_queued) {
	issue(RtsCommand(RtsCommandKind::ATTACK_MOVE, in_point), in_queued);
}

void RtsUnit3D::attack(RtsUnit3D *in_target, bool in_queued) {
	RETURN_IF_NULL_MSG(in_target, "An attack order needs a target.");
	if (!in_target->is_alive() || !_is_enemy(in_target)) {
		return;
	}
	issue(RtsCommand(RtsCommandKind::ATTACK, in_target->get_global_position(), in_target->get_instance_id()), in_queued);
}

void RtsUnit3D::patrol_to(const Vector3 &in_point, bool in_queued) {
	patrol_home = get_global_position();
	issue(RtsCommand(RtsCommandKind::PATROL, in_point), in_queued);
}

void RtsUnit3D::gather(RtsResourceNode3D *in_node_arg, bool in_queued) {
	RETURN_IF_NULL_MSG(in_node_arg, "A gather order needs a resource node.");
	if (!in_node_arg->is_depleted()) {
		issue(RtsCommand(RtsCommandKind::GATHER, in_node_arg->get_global_position(), in_node_arg->get_instance_id()), in_queued);
	}
}

void RtsUnit3D::work_on(RtsUnit3D *in_site, bool in_queued) {
	RETURN_IF_NULL_MSG(in_site, "A build order needs a structure.");
	if (in_site->get_team() == team && in_site->needs_work()) {
		issue(RtsCommand(RtsCommandKind::BUILD, in_site->get_global_position(), in_site->get_instance_id()), in_queued);
	}
}

bool RtsUnit3D::is_working_on(const RtsUnit3D *in_site) const {
	const RtsCommand *front = orders.get_front();
	return front != nullptr && front->get_kind() == RtsCommandKind::BUILD && front->get_target() == in_site->get_instance_id();
}

void RtsUnit3D::hold_position() {
	issue(RtsCommand(RtsCommandKind::HOLD, get_global_position()), false);
}

void RtsUnit3D::register_members() {
	ClassRegistry::bind_method(D_METHOD("get_match"), &RtsUnit3D::get_match);
	ClassRegistry::bind_method(D_METHOD("get_radius"), &RtsUnit3D::get_radius);
	ClassRegistry::bind_method(D_METHOD("get_max_health"), &RtsUnit3D::get_max_health);
	ClassRegistry::bind_method(D_METHOD("get_sight_range"), &RtsUnit3D::get_sight_range);
	ClassRegistry::bind_method(D_METHOD("get_extent"), &RtsUnit3D::get_extent);
	ClassRegistry::bind_method(D_METHOD("can_move"), &RtsUnit3D::can_move);
	ClassRegistry::bind_method(D_METHOD("set_selected", "selected"), &RtsUnit3D::set_selected);
	ClassRegistry::bind_method(D_METHOD("is_selected"), &RtsUnit3D::is_selected);
	ClassRegistry::bind_method(D_METHOD("get_health"), &RtsUnit3D::get_health);
	ClassRegistry::bind_method(D_METHOD("is_alive"), &RtsUnit3D::is_alive);
	ClassRegistry::bind_method(D_METHOD("take_damage", "amount"), &RtsUnit3D::take_damage);

	ClassRegistry::bind_method(D_METHOD("move_to", "point", "queued"), &RtsUnit3D::move_to, DEFVAL(false));
	ClassRegistry::bind_method(D_METHOD("attack_move_to", "point", "queued"), &RtsUnit3D::attack_move_to, DEFVAL(false));
	ClassRegistry::bind_method(D_METHOD("attack", "target", "queued"), &RtsUnit3D::attack, DEFVAL(false));
	ClassRegistry::bind_method(D_METHOD("patrol_to", "point", "queued"), &RtsUnit3D::patrol_to, DEFVAL(false));
	ClassRegistry::bind_method(D_METHOD("hold_position"), &RtsUnit3D::hold_position);
	ClassRegistry::bind_method(D_METHOD("gather", "node", "queued"), &RtsUnit3D::gather, DEFVAL(false));
	ClassRegistry::bind_method(D_METHOD("work_on", "site", "queued"), &RtsUnit3D::work_on, DEFVAL(false));
	ClassRegistry::bind_method(D_METHOD("is_complete"), &RtsUnit3D::is_complete);
	ClassRegistry::bind_method(D_METHOD("get_construction_progress"), &RtsUnit3D::get_construction_progress);
	ClassRegistry::bind_method(D_METHOD("needs_work"), &RtsUnit3D::needs_work);
	ClassRegistry::bind_method(D_METHOD("get_carried_resource"), &RtsUnit3D::get_carried_resource);
	ClassRegistry::bind_method(D_METHOD("get_carried_amount"), &RtsUnit3D::get_carried_amount);
	ClassRegistry::bind_method(D_METHOD("stop"), &RtsUnit3D::stop);
	ClassRegistry::bind_method(D_METHOD("get_order_count"), &RtsUnit3D::get_order_count);

	ClassRegistry::bind_method(D_METHOD("get_product_count"), &RtsUnit3D::get_product_count);
	ClassRegistry::bind_method(D_METHOD("get_product", "index"), &RtsUnit3D::get_product);
	ClassRegistry::bind_method(D_METHOD("can_queue", "index"), &RtsUnit3D::can_queue);
	ClassRegistry::bind_method(D_METHOD("queue_unit", "index"), &RtsUnit3D::queue_unit);
	ClassRegistry::bind_method(D_METHOD("cancel_queued", "index"), &RtsUnit3D::cancel_queued);
	ClassRegistry::bind_method(D_METHOD("get_queue_size"), &RtsUnit3D::get_queue_size);
	ClassRegistry::bind_method(D_METHOD("get_production_progress"), &RtsUnit3D::get_production_progress);
	ClassRegistry::bind_method(D_METHOD("is_production_stalled"), &RtsUnit3D::is_production_stalled);
	ClassRegistry::bind_method(D_METHOD("set_rally_point", "point"), &RtsUnit3D::set_rally_point);
	ClassRegistry::bind_method(D_METHOD("clear_rally_point"), &RtsUnit3D::clear_rally_point);
	ClassRegistry::bind_method(D_METHOD("has_rally_point"), &RtsUnit3D::has_rally_point);
	ClassRegistry::bind_method(D_METHOD("get_rally_point"), &RtsUnit3D::get_rally_point);

	ClassRegistry::bind_method(D_METHOD("set_team", "team"), &RtsUnit3D::set_team);
	ClassRegistry::bind_method(D_METHOD("get_team"), &RtsUnit3D::get_team);
	ClassRegistry::bind_method(D_METHOD("set_definition", "definition"), &RtsUnit3D::set_definition);
	ClassRegistry::bind_method(D_METHOD("get_definition"), &RtsUnit3D::get_definition);

	ADD_PROPERTY(PropertyInfo(Variant::INT, "team", PROPERTY_HINT_RANGE, "0,7,1"), "set_team", "get_team");
	ADD_PROPERTY(PropertyInfo(Variant::OBJECT, "definition", PROPERTY_HINT_RESOURCE_TYPE, "RtsUnitDefinition"), "set_definition", "get_definition");

	ADD_SIGNAL(MethodInfo("health_changed", PropertyInfo(Variant::FLOAT, "health"), PropertyInfo(Variant::FLOAT, "max_health")));
	ADD_SIGNAL(MethodInfo("attacked", PropertyInfo(Variant::OBJECT, "target", PROPERTY_HINT_RESOURCE_TYPE, RtsUnit3D::get_static_class_name())));
	ADD_SIGNAL(MethodInfo("selection_changed", PropertyInfo(Variant::BOOL, "selected")));
	ADD_SIGNAL(MethodInfo("produced", PropertyInfo(Variant::OBJECT, "unit", PROPERTY_HINT_RESOURCE_TYPE, RtsUnit3D::get_static_class_name())));
	ADD_SIGNAL(MethodInfo("gather_blocked"));
	ADD_SIGNAL(MethodInfo("construction_finished"));
	ADD_SIGNAL(MethodInfo("died"));
}
