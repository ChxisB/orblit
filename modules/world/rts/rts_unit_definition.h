/**************************************************************************/
/*  rts_unit_definition.h                                                 */

#pragma once

#include "rts_economy.h"

#include "core/io/resource.h"
#include "core/variant/dictionary.h"
#include "core/variant/typed_array.h"
#include "scene/resources/prefab.h"

// One kind of unit or structure, written in the inspector. A match spawns it by definition, and a structure lists the
// definitions it can produce. A footprint of zero means a mobile unit.
// shortcut: weapons are three numbers on the unit, split them into a weapon resource when a unit needs two.
class RtsUnitDefinition final : public Resource {
	ORBLIT_CLASS(RtsUnitDefinition, Resource);

	StringName unit_name;
	Ref<Prefab> prefab;
	float move_speed = 4.0f;
	float radius = 0.5f;
	float max_health = 100.0f;
	float sight_range = 12.0f;
	float attack_range = 0.0f;
	float attack_damage = 0.0f;
	float attack_cooldown = 1.0f;
	Dictionary cost;
	float build_time = 10.0f;
	Vector2i footprint;
	TypedArray<RtsUnitDefinition> produces;
	PackedStringArray needs;
	float gather_rate = 0.0f;
	float carry_capacity = 10.0f;
	PackedStringArray accepts;
	float construction_time = 0.0f;
	float build_rate = 0.0f;
	float repair_rate = 0.0f;

protected:
	static void register_members();

public:
	// True for a building, which has a footprint on the placement grid.
	[[nodiscard]] bool is_structure() const { return footprint.x > 0 && footprint.y > 0; }
	// True for a unit that walks and has a gather rate and room to carry.
	[[nodiscard]] bool can_gather() const { return move_speed > 0.0f && gather_rate > 0.0f && carry_capacity > 0.0f; }
	// True for a unit that walks and has a build rate or a repair rate.
	[[nodiscard]] bool can_build() const { return move_speed > 0.0f && (build_rate > 0.0f || repair_rate > 0.0f); }
	// True for a structure that takes the resource as a drop off.
	[[nodiscard]] bool is_drop_off_for(const StringName &in_resource) const { return is_structure() && accepts.has(String(in_resource)); }
	// One entry per resource in a dictionary of names mapped to amounts. A key that is not a name, or an amount that
	// is not a number above zero, is left out.
	[[nodiscard]] static RtsCost get_amounts(const Dictionary &in_amounts);
	[[nodiscard]] RtsCost get_cost_amounts() const { return get_amounts(cost); }
	// The produced definitions that are set. An empty slot in the inspector is skipped.
	[[nodiscard]] LocalVector<Ref<RtsUnitDefinition>> get_products() const;

	void set_unit_name(const StringName &in_name_arg) { unit_name = in_name_arg; }
	StringName get_unit_name() const { return unit_name; }
	void set_prefab(const Ref<Prefab> &in_prefab) { prefab = in_prefab; }
	Ref<Prefab> get_prefab() const { return prefab; }
	void set_move_speed(float in_speed) { move_speed = MAX(in_speed, 0.0f); }
	float get_move_speed() const { return move_speed; }
	void set_radius(float in_radius) { radius = MAX(in_radius, 0.05f); }
	float get_radius() const { return radius; }
	void set_max_health(float in_health) { max_health = MAX(in_health, 1.0f); }
	float get_max_health() const { return max_health; }
	void set_sight_range(float in_range_arg) { sight_range = MAX(in_range_arg, 0.0f); }
	float get_sight_range() const { return sight_range; }
	void set_attack_range(float in_range_arg) { attack_range = MAX(in_range_arg, 0.0f); }
	float get_attack_range() const { return attack_range; }
	void set_attack_damage(float in_damage) { attack_damage = MAX(in_damage, 0.0f); }
	float get_attack_damage() const { return attack_damage; }
	void set_attack_cooldown(float in_cooldown) { attack_cooldown = MAX(in_cooldown, 0.05f); }
	float get_attack_cooldown() const { return attack_cooldown; }
	void set_cost(const Dictionary &in_cost) { cost = in_cost; }
	Dictionary get_cost() const { return cost; }
	void set_build_time(float in_time) { build_time = MAX(in_time, 0.0f); }
	float get_build_time() const { return build_time; }
	void set_footprint(const Vector2i &in_footprint) { footprint = in_footprint.clamp(Vector2i(), Vector2i(16, 16)); }
	Vector2i get_footprint() const { return footprint; }
	void set_produces(const TypedArray<RtsUnitDefinition> &in_produces) { produces = in_produces; }
	TypedArray<RtsUnitDefinition> get_produces() const { return produces; }
	void set_needs(const PackedStringArray &in_needs) { needs = in_needs; }
	PackedStringArray get_needs() const { return needs; }
	void set_gather_rate(float in_rate) { gather_rate = Math::is_finite(in_rate) ? MAX(in_rate, 0.0f) : 0.0f; }
	float get_gather_rate() const { return gather_rate; }
	void set_carry_capacity(float in_capacity) { carry_capacity = Math::is_finite(in_capacity) ? MAX(in_capacity, 0.0f) : 0.0f; }
	float get_carry_capacity() const { return carry_capacity; }
	void set_accepts(const PackedStringArray &in_accepts) { accepts = in_accepts; }
	PackedStringArray get_accepts() const { return accepts; }
	void set_construction_time(float in_time) { construction_time = Math::is_finite(in_time) ? MAX(in_time, 0.0f) : 0.0f; }
	float get_construction_time() const { return construction_time; }
	void set_build_rate(float in_rate) { build_rate = Math::is_finite(in_rate) ? MAX(in_rate, 0.0f) : 0.0f; }
	float get_build_rate() const { return build_rate; }
	void set_repair_rate(float in_rate) { repair_rate = Math::is_finite(in_rate) ? MAX(in_rate, 0.0f) : 0.0f; }
	float get_repair_rate() const { return repair_rate; }
};
