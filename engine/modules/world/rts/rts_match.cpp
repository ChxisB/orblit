/**************************************************************************/
/*  rts_match.cpp                                                         */

#include "rts_match.h"

#include "rts_steering.h"
#include "rts_unit_3d.h"

#include "core/config/engine.h"
#include "core/object/class_registry.h"
#include "scene/stage/stage.h"

namespace {
uint8_t with_bit(uint8_t p_mask, int p_bit, bool p_on) {
	const uint8_t bit = uint8_t(1u << p_bit);
	return p_on ? uint8_t(p_mask | bit) : uint8_t(p_mask & ~bit);
}
} // namespace

RtsMatch::RtsMatch() {
	add_to_group(RtsGroups::matches());
	economies.resize(team_count);
	has_fielded.resize_initialized(team_count);
	allies.resize_initialized(team_count);
	rosters.resize(RtsFogGrid::MAX_TEAMS);
	_rebuild_grids();
}

void RtsMatch::_notification(int p_what) {
	switch (p_what) {
		case NOTIFICATION_ENTER_STAGE: {
			_start();
			if (!Engine::get_singleton()->is_editor_hint()) {
				set_step_enabled(true);
			}
		} break;
		case NOTIFICATION_EXIT_STAGE: {
			set_step_enabled(false);
		} break;
		case NOTIFICATION_STEP: {
			step_vision(float(get_step_delta()));
		} break;
	}
}

// The fog and the placement grid share one cell size, so a cell of one is a cell of the other. A grid side is capped,
// so a map too big for the cell size gets bigger cells and no part of the map falls off the grid.
void RtsMatch::_rebuild_grids() {
	cell_size = MAX(cell_size, MAX(map_rect.size.x, map_rect.size.y) / RtsFogGrid::MAX_SIDE);
	const int width = int(Math::ceil(map_rect.size.x / cell_size));
	const int height = int(Math::ceil(map_rect.size.y / cell_size));
	fog = RtsFogGrid(width, height);
	placement = RtsPlacement(width, height, cell_size, map_rect.position);
	_occupy_footprints();
	_rebuild_unit_grid();
}

// The units go back in roster order, team by team, so units of equal reach on two enemy teams may swap places in a
// tie after a resize.
void RtsMatch::_rebuild_unit_grid() {
	unit_grid = RtsUnitGrid(map_rect, cell_size * BUCKET_CELLS);
	for (const RtsRoster &roster : rosters) {
		for (const ObjectID &id : roster) {
			if (const RtsUnit3D *unit = _get_unit(id)) {
				unit_grid.add(id, unit->get_global_position(), unit->get_extent(), unit->get_team());
			}
		}
	}
}

// A new grid starts empty, so the structures that stand are put back on it where they stand now.
void RtsMatch::_occupy_footprints() {
	for (KeyValue<ObjectID, Footprint> &entry : footprints) {
		if (const RtsUnit3D *structure = _get_unit(entry.key)) {
			entry.value.cell = placement.get_origin_cell(structure->get_global_position(), entry.value.size);
			placement.occupy(entry.value.cell, entry.value.size);
		}
	}
}

void RtsMatch::_start() {
	if (has_started) {
		return;
	}
	has_started = true;
	_fund(0);
}

// Caps first, so a start above a cap is clipped the same way later income is.
void RtsMatch::_fund(int p_first_team) {
	_apply_caps();
	const RtsCost start = RtsUnitDefinition::get_amounts(starting_resources);
	for (int team = p_first_team; team < economies.size(); team++) {
		for (const RtsAmount &entry : start) {
			economies[team].deposit(entry.resource, entry.amount);
		}
	}
}

void RtsMatch::_apply_caps() {
	const RtsCost caps = RtsUnitDefinition::get_amounts(resource_caps);
	for (RtsEconomy &economy : economies) {
		for (const RtsAmount &cap : caps) {
			economy.set_cap(cap.resource, cap.amount);
		}
	}
}

Vector2i RtsMatch::_get_cell(const Vector3 &p_point) const {
	if (!p_point.is_finite()) {
		return Vector2i(-1, -1);
	}
	return Vector2i(int(Math::floor((p_point.x - map_rect.position.x) / cell_size)), int(Math::floor((p_point.z - map_rect.position.y) / cell_size)));
}

RtsUnit3D *RtsMatch::_get_unit(const ObjectID &p_id) const {
	return Object::cast_to<RtsUnit3D>(ObjectRegistry::get_instance(p_id));
}

void RtsMatch::_release_footprint(const ObjectID &p_id) {
	if (const Footprint *footprint = footprints.getptr(p_id)) {
		placement.release(footprint->cell, footprint->size);
		footprints.erase(p_id);
	}
}

RtsMatch *RtsMatch::find_for(const Entity *p_from) {
	for (Entity *ancestor = p_from->get_parent(); ancestor != nullptr; ancestor = ancestor->get_parent()) {
		if (RtsMatch *match = Object::cast_to<RtsMatch>(ancestor)) {
			return match;
		}
	}
	if (!p_from->is_inside_stage()) {
		return nullptr;
	}
	for (Entity *member : p_from->get_stage()->get_entities_in_group(RtsGroups::matches())) {
		if (RtsMatch *match = Object::cast_to<RtsMatch>(member)) {
			return match;
		}
	}
	return nullptr;
}

RtsUnit3D *RtsMatch::spawn_unit(const Ref<RtsUnitDefinition> &p_definition, int p_team, const Vector3 &p_position) {
	ERR_FAIL_COND_V_MSG(p_definition.is_null(), nullptr, "A unit needs a definition.");
	ERR_FAIL_COND_V_MSG(!_is_team(p_team), nullptr, vformat("Team %d does not exist in a match of %d teams.", p_team, team_count));
	RtsUnit3D *unit = memnew(RtsUnit3D);
	unit->set_team(p_team);
	unit->set_definition(p_definition);
	unit->set_position(p_position);
	const Ref<Prefab> prefab = p_definition->get_prefab();
	if (prefab.is_valid() && prefab->can_instantiate()) {
		unit->add_child(prefab->instantiate());
	}
	add_child(unit);
	return unit;
}

bool RtsMatch::can_place(const Ref<RtsUnitDefinition> &p_definition, int p_team, const Vector3 &p_point) const {
	if (p_definition.is_null() || !p_definition->is_structure() || !_is_team(p_team)) {
		return false;
	}
	const Vector2i size = p_definition->get_footprint();
	return has_requirements(p_team, p_definition) && can_afford(p_team, p_definition->get_cost()) && placement.fits(placement.get_origin_cell(p_point, size), size);
}

Vector3 RtsMatch::get_structure_center(const Ref<RtsUnitDefinition> &p_definition, const Vector3 &p_point) const {
	const Vector2i size = p_definition.is_valid() ? p_definition->get_footprint() : Vector2i();
	Vector3 center = placement.get_center(placement.get_origin_cell(p_point, size), size);
	center.y = p_point.y;
	return center;
}

RtsUnit3D *RtsMatch::place_structure(const Ref<RtsUnitDefinition> &p_definition, int p_team, const Vector3 &p_point) {
	if (!can_place(p_definition, p_team, p_point)) {
		return nullptr;
	}
	const Vector2i size = p_definition->get_footprint();
	const Vector2i cell = placement.get_origin_cell(p_point, size);
	spend(p_team, p_definition->get_cost());
	placement.occupy(cell, size);
	RtsUnit3D *structure = spawn_unit(p_definition, p_team, get_structure_center(p_definition, p_point));
	structure->begin_construction();
	footprints[structure->get_instance_id()] = { cell, size };
	return structure;
}

void RtsMatch::register_unit(RtsUnit3D *p_unit) {
	ERR_FAIL_COND_MSG(!_is_team(p_unit->get_team()), vformat("A unit of team %d cannot join a match of %d teams.", p_unit->get_team(), team_count));
	if (unit_grid.has(p_unit->get_instance_id())) {
		return;
	}
	index_unit(p_unit);
	has_fielded[p_unit->get_team()] = 1;
	emit_signal(SNAME("unit_spawned"), p_unit);
}

void RtsMatch::unregister_unit(RtsUnit3D *p_unit) {
	unindex_unit(p_unit);
	_release_footprint(p_unit->get_instance_id());
}

void RtsMatch::index_unit(const RtsUnit3D *p_unit) {
	if (p_unit->is_alive() && _is_team(p_unit->get_team())) {
		rosters[p_unit->get_team()].add(p_unit->get_instance_id());
		unit_grid.add(p_unit->get_instance_id(), p_unit->get_global_position(), p_unit->get_extent(), p_unit->get_team());
	}
}

void RtsMatch::unindex_unit(const RtsUnit3D *p_unit) {
	const int team = unit_grid.get_team(p_unit->get_instance_id());
	if (_has_roster(team)) {
		rosters[team].remove(p_unit->get_instance_id());
	}
	unit_grid.remove(p_unit->get_instance_id());
}

void RtsMatch::move_unit(const RtsUnit3D *p_unit) {
	unit_grid.move(p_unit->get_instance_id(), p_unit->get_global_position());
}

// The team loses with its last unit. A game that wants a different rule listens to unit_died instead.
void RtsMatch::report_death(RtsUnit3D *p_unit) {
	const int team = p_unit->get_team();
	emit_signal(SNAME("unit_died"), p_unit);
	if (_is_team(team) && is_team_defeated(team)) {
		emit_signal(SNAME("team_defeated"), team);
	}
}

Array RtsMatch::get_units(int p_team) const {
	Array units;
	if (!_has_roster(p_team)) {
		return units;
	}
	for (const ObjectID &id : rosters[p_team]) {
		if (RtsUnit3D *unit = _get_unit(id)) {
			units.push_back(unit);
		}
	}
	return units;
}

int RtsMatch::get_unit_count(int p_team, const StringName &p_unit_name) const {
	if (!_has_roster(p_team)) {
		return 0;
	}
	if (p_unit_name.is_empty()) {
		return rosters[p_team].size();
	}
	int count = 0;
	for (const ObjectID &id : rosters[p_team]) {
		const RtsUnit3D *unit = _get_unit(id);
		if (unit == nullptr) {
			continue;
		}
		const Ref<RtsUnitDefinition> definition = unit->get_definition();
		count += definition.is_valid() && definition->get_unit_name() == p_unit_name ? 1 : 0;
	}
	return count;
}

uint32_t RtsMatch::_get_enemy_mask(int p_team) const {
	uint32_t mask = 0;
	for (int team = 0; team < team_count; team++) {
		mask |= is_enemy(p_team, team) ? 1u << team : 0u;
	}
	return mask;
}

RtsUnit3D *RtsMatch::get_nearest_enemy(int p_team, const Vector3 &p_from, float p_range) const {
	const ObjectID nearest = unit_grid.find_nearest(p_from, p_range, _get_enemy_mask(p_team), [&](const ObjectID &, const Vector3 &p_at) {
		return is_visible(p_team, p_at);
	});
	return _get_unit(nearest);
}

RtsUnit3D *RtsMatch::get_nearest_drop_off(int p_team, const StringName &p_resource, const Vector3 &p_from) const {
	RtsUnit3D *nearest = nullptr;
	float best = Math::INF;
	if (!_has_roster(p_team)) {
		return nearest;
	}
	for (const ObjectID &id : rosters[p_team]) {
		RtsUnit3D *unit = _get_unit(id);
		if (unit == nullptr || !unit->is_complete()) {
			continue;
		}
		const Ref<RtsUnitDefinition> definition = unit->get_definition();
		const float distance = RtsSteering::get_flat_distance(p_from, unit->get_global_position());
		if (definition.is_valid() && definition->is_drop_off_for(p_resource) && distance < best) {
			best = distance;
			nearest = unit;
		}
	}
	return nearest;
}

// A team that never fielded a unit has not lost anything yet.
bool RtsMatch::is_team_defeated(int p_team) const {
	return _is_team(p_team) && has_fielded[p_team] != 0 && get_unit_count(p_team) == 0;
}

// A structure that is still going up does not meet a need.
bool RtsMatch::_has_finished(int p_team, const StringName &p_unit_name) const {
	if (!_has_roster(p_team)) {
		return false;
	}
	for (const ObjectID &id : rosters[p_team]) {
		const RtsUnit3D *unit = _get_unit(id);
		if (unit == nullptr || !unit->is_complete()) {
			continue;
		}
		const Ref<RtsUnitDefinition> definition = unit->get_definition();
		if (definition.is_valid() && definition->get_unit_name() == p_unit_name) {
			return true;
		}
	}
	return false;
}

bool RtsMatch::has_requirements(int p_team, const Ref<RtsUnitDefinition> &p_definition) const {
	if (!_is_team(p_team) || p_definition.is_null()) {
		return false;
	}
	for (const String &name : p_definition->get_needs()) {
		if (!_has_finished(p_team, StringName(name))) {
			return false;
		}
	}
	return true;
}

void RtsMatch::set_allied(int p_team, int p_other, bool p_allied) {
	if (!_is_team(p_team) || !_is_team(p_other) || p_team == p_other) {
		return;
	}
	allies[p_team] = with_bit(allies[p_team], p_other, p_allied);
	allies[p_other] = with_bit(allies[p_other], p_team, p_allied);
}

bool RtsMatch::are_allied(int p_team, int p_other) const {
	if (!_is_team(p_team) || !_is_team(p_other)) {
		return false;
	}
	return p_team == p_other || ((allies[p_team] >> p_other) & 1) != 0;
}

bool RtsMatch::is_enemy(int p_team, int p_other) const {
	return _is_team(p_team) && _is_team(p_other) && !are_allied(p_team, p_other);
}

void RtsMatch::set_alliances(const Array &p_pairs) {
	for (uint8_t &mask : allies) {
		mask = 0;
	}
	for (int i = 0; i < p_pairs.size(); i++) {
		if (p_pairs[i].get_type() == Variant::VECTOR2I) {
			const Vector2i pair = p_pairs[i];
			set_allied(pair.x, pair.y, true);
		}
	}
}

Array RtsMatch::get_alliances() const {
	Array pairs;
	for (int team = 0; team < team_count; team++) {
		for (int other = team + 1; other < team_count; other++) {
			if (are_allied(team, other)) {
				pairs.push_back(Vector2i(team, other));
			}
		}
	}
	return pairs;
}

RtsEconomy *RtsMatch::get_economy(int p_team) {
	return _is_team(p_team) ? &economies[p_team] : nullptr;
}

float RtsMatch::get_amount(int p_team, const StringName &p_resource) const {
	return _is_team(p_team) ? economies[p_team].get_amount(p_resource) : 0.0f;
}

void RtsMatch::deposit(int p_team, const StringName &p_resource, float p_amount) {
	if (RtsEconomy *economy = get_economy(p_team)) {
		economy->deposit(p_resource, p_amount);
	}
}

bool RtsMatch::can_afford(int p_team, const Dictionary &p_cost) const {
	const RtsCost cost = RtsUnitDefinition::get_amounts(p_cost);
	return _is_team(p_team) && economies[p_team].can_afford(cost);
}

void RtsMatch::spend(int p_team, const Dictionary &p_cost) {
	const RtsCost cost = RtsUnitDefinition::get_amounts(p_cost);
	if (RtsEconomy *economy = get_economy(p_team)) {
		economy->spend(cost);
	}
}

// A unit lights the disc it sees for its own team and for every team allied with it.
void RtsMatch::_reveal(const RtsUnit3D *p_unit) {
	const Vector2i cell = _get_cell(p_unit->get_global_position());
	const float range = p_unit->get_sight_range() / cell_size;
	for (int team = 0; team < team_count; team++) {
		if (are_allied(p_unit->get_team(), team)) {
			fog.reveal(team, cell, range);
		}
	}
}

void RtsMatch::step_vision(float p_delta) {
	vision_clock += p_delta;
	if (vision_clock >= VISION_INTERVAL) {
		vision_clock = 0.0f;
		refresh_vision();
	}
}

void RtsMatch::refresh_vision() {
	fog.clear_visible();
	for (const RtsRoster &roster : rosters) {
		for (const ObjectID &id : roster) {
			if (const RtsUnit3D *unit = _get_unit(id)) {
				_reveal(unit);
			}
		}
	}
}

bool RtsMatch::is_visible(int p_team, const Vector3 &p_point) const {
	const Vector2i cell = _get_cell(p_point);
	return fog.is_visible(p_team, cell.x, cell.y);
}

bool RtsMatch::is_explored(int p_team, const Vector3 &p_point) const {
	const Vector2i cell = _get_cell(p_point);
	return fog.is_explored(p_team, cell.x, cell.y);
}

void RtsMatch::set_team_count(int p_count) {
	const int before = economies.size();
	team_count = CLAMP(p_count, 1, RtsFogGrid::MAX_TEAMS);
	economies.resize(team_count);
	has_fielded.resize_initialized(team_count);
	allies.resize_initialized(team_count);
	// A team that is gone takes its alliances with it, so it is not an ally again if the count grows back.
	for (uint8_t &mask : allies) {
		mask &= uint8_t((1u << team_count) - 1);
	}
	if (has_started) {
		_fund(before);
	}
}

// Before the match starts the caps wait for _start. After it, a new cap takes effect at once.
// shortcut: a resource dropped from the dictionary keeps its old cap, set its cap to -1 to lift it.
void RtsMatch::set_resource_caps(const Dictionary &p_caps) {
	resource_caps = p_caps;
	if (has_started) {
		_apply_caps();
	}
}

void RtsMatch::set_map_rect(const Rect2 &p_rect) {
	if (!p_rect.has_area() || !p_rect.position.is_finite() || !p_rect.size.is_finite()) {
		return;
	}
	map_rect = p_rect;
	_rebuild_grids();
}

void RtsMatch::set_cell_size(float p_size) {
	if (!Math::is_finite(p_size)) {
		return;
	}
	cell_size = MAX(p_size, 0.25f);
	_rebuild_grids();
}

void RtsMatch::register_members() {
	ClassRegistry::bind_method(D_METHOD("spawn_unit", "definition", "team", "position"), &RtsMatch::spawn_unit);
	ClassRegistry::bind_method(D_METHOD("place_structure", "definition", "team", "point"), &RtsMatch::place_structure);
	ClassRegistry::bind_method(D_METHOD("can_place", "definition", "team", "point"), &RtsMatch::can_place);
	ClassRegistry::bind_method(D_METHOD("get_structure_center", "definition", "point"), &RtsMatch::get_structure_center);
	ClassRegistry::bind_method(D_METHOD("get_units", "team"), &RtsMatch::get_units);
	ClassRegistry::bind_method(D_METHOD("get_unit_count", "team", "unit_name"), &RtsMatch::get_unit_count, DEFVAL(StringName()));
	ClassRegistry::bind_method(D_METHOD("set_allied", "team", "other", "allied"), &RtsMatch::set_allied);
	ClassRegistry::bind_method(D_METHOD("are_allied", "team", "other"), &RtsMatch::are_allied);
	ClassRegistry::bind_method(D_METHOD("is_enemy", "team", "other"), &RtsMatch::is_enemy);
	ClassRegistry::bind_method(D_METHOD("get_nearest_enemy", "team", "from", "range"), &RtsMatch::get_nearest_enemy);
	ClassRegistry::bind_method(D_METHOD("get_nearest_drop_off", "team", "resource", "from"), &RtsMatch::get_nearest_drop_off);
	ClassRegistry::bind_method(D_METHOD("is_team_defeated", "team"), &RtsMatch::is_team_defeated);
	ClassRegistry::bind_method(D_METHOD("has_requirements", "team", "definition"), &RtsMatch::has_requirements);
	ClassRegistry::bind_method(D_METHOD("get_amount", "team", "resource"), &RtsMatch::get_amount);
	ClassRegistry::bind_method(D_METHOD("deposit", "team", "resource", "amount"), &RtsMatch::deposit);
	ClassRegistry::bind_method(D_METHOD("can_afford", "team", "cost"), &RtsMatch::can_afford);
	ClassRegistry::bind_method(D_METHOD("spend", "team", "cost"), &RtsMatch::spend);
	ClassRegistry::bind_method(D_METHOD("refresh_vision"), &RtsMatch::refresh_vision);
	ClassRegistry::bind_method(D_METHOD("is_visible", "team", "point"), &RtsMatch::is_visible);
	ClassRegistry::bind_method(D_METHOD("is_explored", "team", "point"), &RtsMatch::is_explored);
	ClassRegistry::bind_method(D_METHOD("get_fog_image", "team"), &RtsMatch::get_fog_image);

	ClassRegistry::bind_method(D_METHOD("set_team_count", "count"), &RtsMatch::set_team_count);
	ClassRegistry::bind_method(D_METHOD("get_team_count"), &RtsMatch::get_team_count);
	ClassRegistry::bind_method(D_METHOD("set_alliances", "pairs"), &RtsMatch::set_alliances);
	ClassRegistry::bind_method(D_METHOD("get_alliances"), &RtsMatch::get_alliances);
	ClassRegistry::bind_method(D_METHOD("set_map_rect", "rect"), &RtsMatch::set_map_rect);
	ClassRegistry::bind_method(D_METHOD("get_map_rect"), &RtsMatch::get_map_rect);
	ClassRegistry::bind_method(D_METHOD("set_cell_size", "size"), &RtsMatch::set_cell_size);
	ClassRegistry::bind_method(D_METHOD("get_cell_size"), &RtsMatch::get_cell_size);
	ClassRegistry::bind_method(D_METHOD("set_starting_resources", "resources"), &RtsMatch::set_starting_resources);
	ClassRegistry::bind_method(D_METHOD("get_starting_resources"), &RtsMatch::get_starting_resources);
	ClassRegistry::bind_method(D_METHOD("set_resource_caps", "caps"), &RtsMatch::set_resource_caps);
	ClassRegistry::bind_method(D_METHOD("get_resource_caps"), &RtsMatch::get_resource_caps);

	ADD_PROPERTY(PropertyInfo(Variant::INT, "team_count", PROPERTY_HINT_RANGE, "1,8,1"), "set_team_count", "get_team_count");
	ADD_PROPERTY(PropertyInfo(Variant::ARRAY, "alliances"), "set_alliances", "get_alliances");
	ADD_PROPERTY(PropertyInfo(Variant::RECT2, "map_rect", PROPERTY_HINT_NONE, "suffix:m"), "set_map_rect", "get_map_rect");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "cell_size", PROPERTY_HINT_RANGE, "0.25,16,0.25,or_greater,suffix:m"), "set_cell_size", "get_cell_size");
	ADD_PROPERTY(PropertyInfo(Variant::DICTIONARY, "starting_resources"), "set_starting_resources", "get_starting_resources");
	ADD_PROPERTY(PropertyInfo(Variant::DICTIONARY, "resource_caps"), "set_resource_caps", "get_resource_caps");

	ADD_SIGNAL(MethodInfo("unit_spawned", PropertyInfo(Variant::OBJECT, "unit", PROPERTY_HINT_RESOURCE_TYPE, RtsUnit3D::get_static_class_name())));
	ADD_SIGNAL(MethodInfo("unit_died", PropertyInfo(Variant::OBJECT, "unit", PROPERTY_HINT_RESOURCE_TYPE, RtsUnit3D::get_static_class_name())));
	ADD_SIGNAL(MethodInfo("team_defeated", PropertyInfo(Variant::INT, "team")));
}
