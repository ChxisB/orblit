/**************************************************************************/
/*  rts_ai_controller.cpp                                                 */

#include "rts_ai_controller.h"

#include "rts_ai.h"
#include "rts_match.h"
#include "rts_resource_node_3d.h"
#include "rts_unit_3d.h"

#include "core/config/engine.h"
#include "core/containers/hash_map.h"
#include "core/object/class_registry.h"

static bool is_worker(const RtsUnitDefinition &in_definition) {
	return in_definition.can_gather() || in_definition.can_build();
}

static bool is_soldier(const RtsUnitDefinition &in_definition) {
	return !is_worker(in_definition) && in_definition.get_move_speed() > 0.0f && in_definition.get_attack_damage() > 0.0f;
}

void RtsAiController::_notification(int in_what) {
	switch (in_what) {
		case NOTIFICATION_ENTER_STAGE: {
			if (!Engine::get_singleton()->is_editor_hint()) {
				set_step_enabled(true);
			}
		} break;
		case NOTIFICATION_EXIT_STAGE: {
			set_step_enabled(false);
		} break;
		case NOTIFICATION_STEP: {
			elapsed += float(get_step_delta());
			if (elapsed >= think_interval) {
				elapsed = 0.0f;
				think();
			}
		} break;
	}
}

RtsAiController::Roster RtsAiController::_read_roster(const RtsMatch *in_match) const {
	Roster roster;
	const Array units = in_match->get_units(team);
	for (int i = 0; i < units.size(); i++) {
		RtsUnit3D *unit = Object::cast_to<RtsUnit3D>(units[i]);
		if (unit == nullptr) {
			continue;
		}
		const Ref<RtsUnitDefinition> held = unit->get_definition();
		if (held.is_null()) {
			continue;
		}
		const RtsUnitDefinition &definition = *held.ptr();
		if (definition.is_structure()) {
			roster.structures.push_back(unit);
		} else if (is_worker(definition)) {
			roster.workers.push_back(unit);
		} else if (is_soldier(definition)) {
			roster.soldiers.push_back(unit);
		}
	}
	return roster;
}

// A worker with nothing to do is best, since taking one off a resource wastes its walk.
RtsUnit3D *RtsAiController::_find_builder(const Roster &in_roster) const {
	RtsUnit3D *fallback = nullptr;
	for (RtsUnit3D *worker : in_roster.workers) {
		if (!worker->get_definition()->can_build()) {
			continue;
		}
		if (worker->get_order_count() == 0) {
			return worker;
		}
		if (fallback == nullptr) {
			fallback = worker;
		}
	}
	return fallback;
}

bool RtsAiController::_is_staffed(const Roster &in_roster, const RtsUnit3D *in_site) const {
	for (const RtsUnit3D *worker : in_roster.workers) {
		if (worker->is_working_on(in_site)) {
			return true;
		}
	}
	return false;
}

RtsUnit3D *RtsAiController::_get_anchor(const Roster &in_roster) const {
	if (!in_roster.structures.is_empty()) {
		return in_roster.structures[0];
	}
	return in_roster.workers.is_empty() ? nullptr : in_roster.workers[0];
}

// A structure counts toward an entry of the build order when the team has as many of its name as entries up to there.
Ref<RtsUnitDefinition> RtsAiController::_get_next_structure(const RtsMatch *in_match) const {
	HashMap<StringName, int> wanted;
	for (int i = 0; i < build_order.size(); i++) {
		const Ref<RtsUnitDefinition> definition = build_order[i];
		if (definition.is_null() || !definition->is_structure()) {
			continue;
		}
		const int count = ++wanted[definition->get_unit_name()];
		if (in_match->get_unit_count(team, definition->get_unit_name()) < count) {
			return definition;
		}
	}
	return Ref<RtsUnitDefinition>();
}

int RtsAiController::_find_product(const RtsMatch *in_match, const RtsUnit3D *in_structure, bool (*in_wants)(const RtsUnitDefinition &)) const {
	for (int i = 0; i < in_structure->get_product_count(); i++) {
		const Ref<RtsUnitDefinition> product = in_structure->get_product(i);
		if (product.is_valid() && in_wants(**product) && in_structure->can_queue(i) && in_match->can_afford(team, product->get_cost())) {
			return i;
		}
	}
	return -1;
}

// A site that lost its builder gets a new one, so one death does not leave a half built structure for good.
void RtsAiController::_assign_builders(const Roster &in_roster) {
	for (RtsUnit3D *site : in_roster.structures) {
		if (site->is_complete() || _is_staffed(in_roster, site)) {
			continue;
		}
		RtsUnit3D *builder = _find_builder(in_roster);
		if (builder != nullptr) {
			builder->work_on(site);
		}
	}
}

void RtsAiController::_start_next_structure(RtsMatch *in_match, const Roster &in_roster) {
	for (const RtsUnit3D *structure : in_roster.structures) {
		if (!structure->is_complete()) {
			return;
		}
	}
	const Ref<RtsUnitDefinition> definition = _get_next_structure(in_match);
	const RtsUnit3D *anchor = _get_anchor(in_roster);
	if (definition.is_null() || anchor == nullptr) {
		return;
	}
	const Vector2i size = definition->get_footprint();
	const float spacing = float(MAX(size.x, size.y) + 1) * in_match->get_cell_size();
	for (int i = 0; i < SITE_TRIES; i++) {
		if (in_match->place_structure(definition, team, anchor->get_global_position() + RtsAi::get_site_offset(i, spacing)) != nullptr) {
			return;
		}
	}
}

void RtsAiController::_queue_units(RtsMatch *in_match, const Roster &in_roster) {
	int workers = in_roster.workers.size();
	for (RtsUnit3D *structure : in_roster.structures) {
		if (!structure->is_complete() || structure->get_queue_size() > 0) {
			continue;
		}
		const bool want_worker = workers < worker_target;
		int index = want_worker ? _find_product(in_match, structure, is_worker) : -1;
		if (index < 0) {
			index = _find_product(in_match, structure, is_soldier);
		} else {
			workers++;
		}
		if (index >= 0) {
			structure->queue_unit(index);
		}
	}
}

void RtsAiController::_send_workers(const Roster &in_roster) {
	for (RtsUnit3D *worker : in_roster.workers) {
		if (worker->get_order_count() > 0 || !worker->get_definition()->can_gather()) {
			continue;
		}
		RtsResourceNode3D *node = RtsResourceNode3D::find_near(this, worker->get_global_position(), UNBOUNDED_RANGE);
		if (node != nullptr) {
			worker->gather(node);
		}
	}
}

void RtsAiController::_send_wave(const Roster &in_roster) {
	LocalVector<RtsUnit3D *> idle;
	for (RtsUnit3D *soldier : in_roster.soldiers) {
		if (soldier->get_order_count() == 0) {
			idle.push_back(soldier);
		}
	}
	if (int(idle.size()) < wave_size) {
		return;
	}
	for (RtsUnit3D *soldier : idle) {
		soldier->attack_move_to(attack_point);
	}
}

void RtsAiController::think() {
	RtsMatch *match = RtsMatch::find_for(this);
	if (match == nullptr) {
		return;
	}
	_start_next_structure(match, _read_roster(match));
	// Read again so a structure placed just now has a builder sent in the same round.
	const Roster roster = _read_roster(match);
	_assign_builders(roster);
	_queue_units(match, roster);
	_send_workers(roster);
	_send_wave(roster);
}

void RtsAiController::register_members() {
	ClassRegistry::bind_method(D_METHOD("think"), &RtsAiController::think);

	ClassRegistry::bind_method(D_METHOD("set_team", "team"), &RtsAiController::set_team);
	ClassRegistry::bind_method(D_METHOD("get_team"), &RtsAiController::get_team);
	ClassRegistry::bind_method(D_METHOD("set_build_order", "order"), &RtsAiController::set_build_order);
	ClassRegistry::bind_method(D_METHOD("get_build_order"), &RtsAiController::get_build_order);
	ClassRegistry::bind_method(D_METHOD("set_worker_target", "target"), &RtsAiController::set_worker_target);
	ClassRegistry::bind_method(D_METHOD("get_worker_target"), &RtsAiController::get_worker_target);
	ClassRegistry::bind_method(D_METHOD("set_wave_size", "size"), &RtsAiController::set_wave_size);
	ClassRegistry::bind_method(D_METHOD("get_wave_size"), &RtsAiController::get_wave_size);
	ClassRegistry::bind_method(D_METHOD("set_attack_point", "point"), &RtsAiController::set_attack_point);
	ClassRegistry::bind_method(D_METHOD("get_attack_point"), &RtsAiController::get_attack_point);
	ClassRegistry::bind_method(D_METHOD("set_think_interval", "interval"), &RtsAiController::set_think_interval);
	ClassRegistry::bind_method(D_METHOD("get_think_interval"), &RtsAiController::get_think_interval);

	ADD_PROPERTY(PropertyInfo(Variant::INT, "team", PROPERTY_HINT_RANGE, "0,7,1"), "set_team", "get_team");
	ADD_PROPERTY(PropertyInfo(Variant::ARRAY, "build_order", PROPERTY_HINT_ARRAY_TYPE, MAKE_RESOURCE_TYPE_HINT("RtsUnitDefinition")), "set_build_order", "get_build_order");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "worker_target", PROPERTY_HINT_RANGE, "0,100,1,or_greater"), "set_worker_target", "get_worker_target");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "wave_size", PROPERTY_HINT_RANGE, "1,100,1,or_greater"), "set_wave_size", "get_wave_size");
	ADD_PROPERTY(PropertyInfo(Variant::VECTOR3, "attack_point", PROPERTY_HINT_NONE, "suffix:m"), "set_attack_point", "get_attack_point");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "think_interval", PROPERTY_HINT_RANGE, "0.1,10,0.1,or_greater,suffix:s"), "set_think_interval", "get_think_interval");
}
