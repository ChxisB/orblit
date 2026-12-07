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
	[[nodiscard]] bool is_drop_off_for(const StringName &p_resource) const { return is_structure() && accepts.has(String(p_resource)); }
	// One entry per resource in a dictionary of names mapped to amounts. A key that is not a name, or an amount that
	// is not a number above zero, is left out.
	[[nodiscard]] static RtsCost get_amounts(const Dictionary &p_amounts);
	[[nodiscard]] RtsCost get_cost_amounts() const { return get_amounts(cost); }
	// The produced definitions that are set. An empty slot in the inspector is skipped.
	[[nodiscard]] LocalVector<Ref<RtsUnitDefinition>> get_products() const;

	void set_unit_name(const StringName &p_name) { unit_name = p_name; }
	StringName get_unit_name() const { return unit_name; }
	void set_prefab(const Ref<Prefab> &p_prefab) { prefab = p_prefab; }
	Ref<Prefab> get_prefab() const { return prefab; }
	void set_move_speed(float p_speed) { move_speed = MAX(p_speed, 0.0f); }
	float get_move_speed() const { return move_speed; }
	void set_radius(float p_radius) { radius = MAX(p_radius, 0.05f); }
	float get_radius() const { return radius; }
	void set_max_health(float p_health) { max_health = MAX(p_health, 1.0f); }
	float get_max_health() const { return max_health; }
	void set_sight_range(float p_range) { sight_range = MAX(p_range, 0.0f); }
	float get_sight_range() const { return sight_range; }
	void set_attack_range(float p_range) { attack_range = MAX(p_range, 0.0f); }
	float get_attack_range() const { return attack_range; }
	void set_attack_damage(float p_damage) { attack_damage = MAX(p_damage, 0.0f); }
	float get_attack_damage() const { return attack_damage; }
	void set_attack_cooldown(float p_cooldown) { attack_cooldown = MAX(p_cooldown, 0.05f); }
	float get_attack_cooldown() const { return attack_cooldown; }
	void set_cost(const Dictionary &p_cost) { cost = p_cost; }
	Dictionary get_cost() const { return cost; }
	void set_build_time(float p_time) { build_time = MAX(p_time, 0.0f); }
	float get_build_time() const { return build_time; }
	void set_footprint(const Vector2i &p_footprint) { footprint = p_footprint.clamp(Vector2i(), Vector2i(16, 16)); }
	Vector2i get_footprint() const { return footprint; }
	void set_produces(const TypedArray<RtsUnitDefinition> &p_produces) { produces = p_produces; }
	TypedArray<RtsUnitDefinition> get_produces() const { return produces; }
	void set_needs(const PackedStringArray &p_needs) { needs = p_needs; }
	PackedStringArray get_needs() const { return needs; }
	void set_gather_rate(float p_rate) { gather_rate = Math::is_finite(p_rate) ? MAX(p_rate, 0.0f) : 0.0f; }
	float get_gather_rate() const { return gather_rate; }
	void set_carry_capacity(float p_capacity) { carry_capacity = Math::is_finite(p_capacity) ? MAX(p_capacity, 0.0f) : 0.0f; }
	float get_carry_capacity() const { return carry_capacity; }
	void set_accepts(const PackedStringArray &p_accepts) { accepts = p_accepts; }
	PackedStringArray get_accepts() const { return accepts; }
	void set_construction_time(float p_time) { construction_time = Math::is_finite(p_time) ? MAX(p_time, 0.0f) : 0.0f; }
	float get_construction_time() const { return construction_time; }
	void set_build_rate(float p_rate) { build_rate = Math::is_finite(p_rate) ? MAX(p_rate, 0.0f) : 0.0f; }
	float get_build_rate() const { return build_rate; }
	void set_repair_rate(float p_rate) { repair_rate = Math::is_finite(p_rate) ? MAX(p_rate, 0.0f) : 0.0f; }
	float get_repair_rate() const { return repair_rate; }
};
