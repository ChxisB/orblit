/**************************************************************************/
/*  rts_match.cpp                                                         */

#include "rts_match.h"

#include "rts_steering.h"
#include "rts_unit_3d.h"

#include "core/config/engine.h"
#include "core/object/class_registry.h"
#include "scene/stage/stage.h"

namespace {
uint8_t with_bit(uint8_t in_mask_arg, int in_bit, bool in_on) {
	const uint8_t bit = uint8_t(1u << in_bit);
	return in_on ? uint8_t(in_mask_arg | bit) : uint8_t(in_mask_arg & ~bit);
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

void RtsMatch::_notification(int in_what) {
	switch (in_what) {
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
void RtsMatch::_fund(int in_first_team) {
	_apply_caps();
	const RtsCost start = RtsUnitDefinition::get_amounts(starting_resources);
	for (int team = in_first_team; team < economies.size(); team++) {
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

Vector2i RtsMatch::_get_cell(const Vector3 &in_point) const {
	if (!in_point.is_finite()) {
		return Vector2i(-1, -1);
	}
	return Vector2i(int(Math::floor((in_point.x - map_rect.position.x) / cell_size)), int(Math::floor((in_point.z - map_rect.position.y) / cell_size)));
}

RtsUnit3D *RtsMatch::_get_unit(const ObjectID &in_id_arg) const {
	return Object::cast_to<RtsUnit3D>(ObjectRegistry::get_instance(in_id_arg));
}

void RtsMatch::_release_footprint(const ObjectID &in_id_arg) {
	if (const Footprint *footprint = footprints.getptr(in_id_arg)) {
		placement.release(footprint->cell, footprint->size);
		footprints.erase(in_id_arg);
	}
}

RtsMatch *RtsMatch::find_for(const Entity *in_from) {
	for (Entity *ancestor = in_from->get_parent(); ancestor != nullptr; ancestor = ancestor->get_parent()) {
		if (RtsMatch *match = Object::cast_to<RtsMatch>(ancestor)) {
			return match;
		}
	}
	if (!in_from->is_inside_stage()) {
		return nullptr;
	}
	for (Entity *member : in_from->get_stage()->get_entities_in_group(RtsGroups::matches())) {
		if (RtsMatch *match = Object::cast_to<RtsMatch>(member)) {
			return match;
		}
	}
	return nullptr;
}

RtsUnit3D *RtsMatch::spawn_unit(const Ref<RtsUnitDefinition> &in_definition, int in_team, const Vector3 &in_position) {
	RETURN_VALUE_IF_MSG(in_definition.is_null(), nullptr, "A unit needs a definition.");
	RETURN_VALUE_IF_MSG(!_is_team(in_team), nullptr, vformat("Team %d does not exist in a match of %d teams.", in_team, team_count));
	RtsUnit3D *unit = heap_new(RtsUnit3D);
	unit->set_team(in_team);
	unit->set_definition(in_definition);
	unit->set_position(in_position);
	const Ref<Prefab> prefab = in_definition->get_prefab();
	if (prefab.is_valid() && prefab->can_instantiate()) {
		unit->add_child(prefab->instantiate());
	}
	add_child(unit);
	return unit;
}

bool RtsMatch::can_place(const Ref<RtsUnitDefinition> &in_definition, int in_team, const Vector3 &in_point) const {
	if (in_definition.is_null() || !in_definition->is_structure() || !_is_team(in_team)) {
		return false;
	}
	const Vector2i size = in_definition->get_footprint();
	return has_requirements(in_team, in_definition) && can_afford(in_team, in_definition->get_cost()) && placement.fits(placement.get_origin_cell(in_point, size), size);
}

Vector3 RtsMatch::get_structure_center(const Ref<RtsUnitDefinition> &in_definition, const Vector3 &in_point) const {
	const Vector2i size = in_definition.is_valid() ? in_definition->get_footprint() : Vector2i();
	Vector3 center = placement.get_center(placement.get_origin_cell(in_point, size), size);
	center.y = in_point.y;
	return center;
}

RtsUnit3D *RtsMatch::place_structure(const Ref<RtsUnitDefinition> &in_definition, int in_team, const Vector3 &in_point) {
	if (!can_place(in_definition, in_team, in_point)) {
		return nullptr;
	}
	const Vector2i size = in_definition->get_footprint();
	const Vector2i cell = placement.get_origin_cell(in_point, size);
	spend(in_team, in_definition->get_cost());
	placement.occupy(cell, size);
	RtsUnit3D *structure = spawn_unit(in_definition, in_team, get_structure_center(in_definition, in_point));
	structure->begin_construction();
	footprints[structure->get_instance_id()] = { cell, size };
	return structure;
}

void RtsMatch::register_unit(RtsUnit3D *in_unit) {
	RETURN_IF_MSG(!_is_team(in_unit->get_team()), vformat("A unit of team %d cannot join a match of %d teams.", in_unit->get_team(), team_count));
	if (unit_grid.has(in_unit->get_instance_id())) {
		return;
	}
	index_unit(in_unit);
	has_fielded[in_unit->get_team()] = 1;
	emit_signal(CACHED_NAME("unit_spawned"), in_unit);
}

void RtsMatch::unregister_unit(RtsUnit3D *in_unit) {
	unindex_unit(in_unit);
	_release_footprint(in_unit->get_instance_id());
}

void RtsMatch::index_unit(const RtsUnit3D *in_unit) {
	if (in_unit->is_alive() && _is_team(in_unit->get_team())) {
		rosters[in_unit->get_team()].add(in_unit->get_instance_id());
		unit_grid.add(in_unit->get_instance_id(), in_unit->get_global_position(), in_unit->get_extent(), in_unit->get_team());
	}
}

void RtsMatch::unindex_unit(const RtsUnit3D *in_unit) {
	const int team = unit_grid.get_team(in_unit->get_instance_id());
	if (_has_roster(team)) {
		rosters[team].remove(in_unit->get_instance_id());
	}
	unit_grid.remove(in_unit->get_instance_id());
}

void RtsMatch::move_unit(const RtsUnit3D *in_unit) {
	unit_grid.move(in_unit->get_instance_id(), in_unit->get_global_position());
}

// The team loses with its last unit. A game that wants a different rule listens to unit_died instead.
void RtsMatch::report_death(RtsUnit3D *in_unit) {
	const int team = in_unit->get_team();
	emit_signal(CACHED_NAME("unit_died"), in_unit);
	if (_is_team(team) && is_team_defeated(team)) {
		emit_signal(CACHED_NAME("team_defeated"), team);
	}
}

Array RtsMatch::get_units(int in_team) const {
	Array units;
	if (!_has_roster(in_team)) {
		return units;
	}
	for (const ObjectID &id : rosters[in_team]) {
		if (RtsUnit3D *unit = _get_unit(id)) {
			units.push_back(unit);
		}
	}
	return units;
}

int RtsMatch::get_unit_count(int in_team, const StringName &in_unit_name) const {
	if (!_has_roster(in_team)) {
		return 0;
	}
	if (in_unit_name.is_empty()) {
		return rosters[in_team].size();
	}
	int count = 0;
	for (const ObjectID &id : rosters[in_team]) {
		const RtsUnit3D *unit = _get_unit(id);
		if (unit == nullptr) {
			continue;
		}
		const Ref<RtsUnitDefinition> definition = unit->get_definition();
		count += definition.is_valid() && definition->get_unit_name() == in_unit_name ? 1 : 0;
	}
	return count;
}

uint32_t RtsMatch::_get_enemy_mask(int in_team) const {
	uint32_t mask = 0;
	for (int team = 0; team < team_count; team++) {
		mask |= is_enemy(in_team, team) ? 1u << team : 0u;
	}
	return mask;
}

RtsUnit3D *RtsMatch::get_nearest_enemy(int in_team, const Vector3 &in_from, float in_range_arg) const {
	const ObjectID nearest = unit_grid.find_nearest(in_from, in_range_arg, _get_enemy_mask(in_team), [&](const ObjectID &, const Vector3 &in_at) {
		return is_visible(in_team, in_at);
	});
	return _get_unit(nearest);
}

RtsUnit3D *RtsMatch::get_nearest_drop_off(int in_team, const StringName &in_resource, const Vector3 &in_from) const {
	RtsUnit3D *nearest = nullptr;
	float best = Math::INF;
	if (!_has_roster(in_team)) {
		return nearest;
	}
	for (const ObjectID &id : rosters[in_team]) {
		RtsUnit3D *unit = _get_unit(id);
		if (unit == nullptr || !unit->is_complete()) {
			continue;
		}
		const Ref<RtsUnitDefinition> definition = unit->get_definition();
		const float distance = RtsSteering::get_flat_distance(in_from, unit->get_global_position());
		if (definition.is_valid() && definition->is_drop_off_for(in_resource) && distance < best) {
			best = distance;
			nearest = unit;
		}
	}
	return nearest;
}

// A team that never fielded a unit has not lost anything yet.
bool RtsMatch::is_team_defeated(int in_team) const {
	return _is_team(in_team) && has_fielded[in_team] != 0 && get_unit_count(in_team) == 0;
}

// A structure that is still going up does not meet a need.
bool RtsMatch::_has_finished(int in_team, const StringName &in_unit_name) const {
	if (!_has_roster(in_team)) {
		return false;
	}
	for (const ObjectID &id : rosters[in_team]) {
		const RtsUnit3D *unit = _get_unit(id);
		if (unit == nullptr || !unit->is_complete()) {
			continue;
		}
		const Ref<RtsUnitDefinition> definition = unit->get_definition();
		if (definition.is_valid() && definition->get_unit_name() == in_unit_name) {
			return true;
		}
	}
	return false;
}

bool RtsMatch::has_requirements(int in_team, const Ref<RtsUnitDefinition> &in_definition) const {
	if (!_is_team(in_team) || in_definition.is_null()) {
		return false;
	}
	for (const String &name : in_definition->get_needs()) {
		if (!_has_finished(in_team, StringName(name))) {
			return false;
		}
	}
	return true;
}

void RtsMatch::set_allied(int in_team, int in_other, bool in_allied) {
	if (!_is_team(in_team) || !_is_team(in_other) || in_team == in_other) {
		return;
	}
	allies[in_team] = with_bit(allies[in_team], in_other, in_allied);
	allies[in_other] = with_bit(allies[in_other], in_team, in_allied);
}

bool RtsMatch::are_allied(int in_team, int in_other) const {
	if (!_is_team(in_team) || !_is_team(in_other)) {
		return false;
	}
	return in_team == in_other || ((allies[in_team] >> in_other) & 1) != 0;
}

bool RtsMatch::is_enemy(int in_team, int in_other) const {
	return _is_team(in_team) && _is_team(in_other) && !are_allied(in_team, in_other);
}

void RtsMatch::set_alliances(const Array &in_pairs) {
	for (uint8_t &mask : allies) {
		mask = 0;
	}
	for (int i = 0; i < in_pairs.size(); i++) {
		if (in_pairs[i].get_type() == Variant::VECTOR2I) {
			const Vector2i pair = in_pairs[i];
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

RtsEconomy *RtsMatch::get_economy(int in_team) {
	return _is_team(in_team) ? &economies[in_team] : nullptr;
}

float RtsMatch::get_amount(int in_team, const StringName &in_resource) const {
	return _is_team(in_team) ? economies[in_team].get_amount(in_resource) : 0.0f;
}

void RtsMatch::deposit(int in_team, const StringName &in_resource, float in_amount) {
	if (RtsEconomy *economy = get_economy(in_team)) {
		economy->deposit(in_resource, in_amount);
	}
}

bool RtsMatch::can_afford(int in_team, const Dictionary &in_cost) const {
	const RtsCost cost = RtsUnitDefinition::get_amounts(in_cost);
	return _is_team(in_team) && economies[in_team].can_afford(cost);
}

void RtsMatch::spend(int in_team, const Dictionary &in_cost) {
	const RtsCost cost = RtsUnitDefinition::get_amounts(in_cost);
	if (RtsEconomy *economy = get_economy(in_team)) {
		economy->spend(cost);
	}
}

// A unit lights the disc it sees for its own team and for every team allied with it.
void RtsMatch::_reveal(const RtsUnit3D *in_unit) {
	const Vector2i cell = _get_cell(in_unit->get_global_position());
	const float range = in_unit->get_sight_range() / cell_size;
	for (int team = 0; team < team_count; team++) {
		if (are_allied(in_unit->get_team(), team)) {
			fog.reveal(team, cell, range);
		}
	}
}

void RtsMatch::step_vision(float in_delta_arg) {
	vision_clock += in_delta_arg;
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

bool RtsMatch::is_visible(int in_team, const Vector3 &in_point) const {
	const Vector2i cell = _get_cell(in_point);
	return fog.is_visible(in_team, cell.x, cell.y);
}

bool RtsMatch::is_explored(int in_team, const Vector3 &in_point) const {
	const Vector2i cell = _get_cell(in_point);
	return fog.is_explored(in_team, cell.x, cell.y);
}

void RtsMatch::set_team_count(int in_count) {
	const int before = economies.size();
	team_count = CLAMP(in_count, 1, RtsFogGrid::MAX_TEAMS);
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
void RtsMatch::set_resource_caps(const Dictionary &in_caps) {
	resource_caps = in_caps;
	if (has_started) {
		_apply_caps();
	}
}

void RtsMatch::set_map_rect(const Rect2 &in_rect_arg) {
	if (!in_rect_arg.has_area() || !in_rect_arg.position.is_finite() || !in_rect_arg.size.is_finite()) {
		return;
	}
	map_rect = in_rect_arg;
	_rebuild_grids();
}

void RtsMatch::set_cell_size(float in_size_arg) {
	if (!Math::is_finite(in_size_arg)) {
		return;
	}
	cell_size = MAX(in_size_arg, 0.25f);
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
