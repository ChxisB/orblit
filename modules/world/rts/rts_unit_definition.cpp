/**************************************************************************/
/*  rts_unit_definition.cpp                                               */

#include "rts_unit_definition.h"

#include "core/object/class_registry.h"

RtsCost RtsUnitDefinition::get_amounts(const Dictionary &in_amounts) {
	RtsCost amounts;
	const Array names = in_amounts.keys();
	for (int i = 0; i < names.size(); i++) {
		const Variant &key = names[i];
		const Variant value = in_amounts[key];
		const bool is_name = key.get_type() == Variant::STRING || key.get_type() == Variant::STRING_NAME;
		const bool is_number = value.get_type() == Variant::FLOAT || value.get_type() == Variant::INT;
		if (is_name && is_number && float(value) > 0.0f) {
			amounts.push_back({ StringName(key), float(value) });
		}
	}
	return amounts;
}

LocalVector<Ref<RtsUnitDefinition>> RtsUnitDefinition::get_products() const {
	LocalVector<Ref<RtsUnitDefinition>> products;
	for (int i = 0; i < produces.size(); i++) {
		const Ref<RtsUnitDefinition> product = produces[i];
		if (product.is_valid()) {
			products.push_back(product);
		}
	}
	return products;
}

void RtsUnitDefinition::register_members() {
	ClassRegistry::bind_method(D_METHOD("is_structure"), &RtsUnitDefinition::is_structure);
	ClassRegistry::bind_method(D_METHOD("can_gather"), &RtsUnitDefinition::can_gather);
	ClassRegistry::bind_method(D_METHOD("can_build"), &RtsUnitDefinition::can_build);
	ClassRegistry::bind_method(D_METHOD("is_drop_off_for", "resource"), &RtsUnitDefinition::is_drop_off_for);

	ClassRegistry::bind_method(D_METHOD("set_unit_name", "unit_name"), &RtsUnitDefinition::set_unit_name);
	ClassRegistry::bind_method(D_METHOD("get_unit_name"), &RtsUnitDefinition::get_unit_name);
	ClassRegistry::bind_method(D_METHOD("set_prefab", "prefab"), &RtsUnitDefinition::set_prefab);
	ClassRegistry::bind_method(D_METHOD("get_prefab"), &RtsUnitDefinition::get_prefab);
	ClassRegistry::bind_method(D_METHOD("set_move_speed", "speed"), &RtsUnitDefinition::set_move_speed);
	ClassRegistry::bind_method(D_METHOD("get_move_speed"), &RtsUnitDefinition::get_move_speed);
	ClassRegistry::bind_method(D_METHOD("set_radius", "radius"), &RtsUnitDefinition::set_radius);
	ClassRegistry::bind_method(D_METHOD("get_radius"), &RtsUnitDefinition::get_radius);
	ClassRegistry::bind_method(D_METHOD("set_max_health", "health"), &RtsUnitDefinition::set_max_health);
	ClassRegistry::bind_method(D_METHOD("get_max_health"), &RtsUnitDefinition::get_max_health);
	ClassRegistry::bind_method(D_METHOD("set_sight_range", "range"), &RtsUnitDefinition::set_sight_range);
	ClassRegistry::bind_method(D_METHOD("get_sight_range"), &RtsUnitDefinition::get_sight_range);
	ClassRegistry::bind_method(D_METHOD("set_attack_range", "range"), &RtsUnitDefinition::set_attack_range);
	ClassRegistry::bind_method(D_METHOD("get_attack_range"), &RtsUnitDefinition::get_attack_range);
	ClassRegistry::bind_method(D_METHOD("set_attack_damage", "damage"), &RtsUnitDefinition::set_attack_damage);
	ClassRegistry::bind_method(D_METHOD("get_attack_damage"), &RtsUnitDefinition::get_attack_damage);
	ClassRegistry::bind_method(D_METHOD("set_attack_cooldown", "cooldown"), &RtsUnitDefinition::set_attack_cooldown);
	ClassRegistry::bind_method(D_METHOD("get_attack_cooldown"), &RtsUnitDefinition::get_attack_cooldown);
	ClassRegistry::bind_method(D_METHOD("set_cost", "cost"), &RtsUnitDefinition::set_cost);
	ClassRegistry::bind_method(D_METHOD("get_cost"), &RtsUnitDefinition::get_cost);
	ClassRegistry::bind_method(D_METHOD("set_build_time", "time"), &RtsUnitDefinition::set_build_time);
	ClassRegistry::bind_method(D_METHOD("get_build_time"), &RtsUnitDefinition::get_build_time);
	ClassRegistry::bind_method(D_METHOD("set_footprint", "footprint"), &RtsUnitDefinition::set_footprint);
	ClassRegistry::bind_method(D_METHOD("get_footprint"), &RtsUnitDefinition::get_footprint);
	ClassRegistry::bind_method(D_METHOD("set_produces", "produces"), &RtsUnitDefinition::set_produces);
	ClassRegistry::bind_method(D_METHOD("get_produces"), &RtsUnitDefinition::get_produces);
	ClassRegistry::bind_method(D_METHOD("set_needs", "needs"), &RtsUnitDefinition::set_needs);
	ClassRegistry::bind_method(D_METHOD("get_needs"), &RtsUnitDefinition::get_needs);
	ClassRegistry::bind_method(D_METHOD("set_gather_rate", "rate"), &RtsUnitDefinition::set_gather_rate);
	ClassRegistry::bind_method(D_METHOD("get_gather_rate"), &RtsUnitDefinition::get_gather_rate);
	ClassRegistry::bind_method(D_METHOD("set_carry_capacity", "capacity"), &RtsUnitDefinition::set_carry_capacity);
	ClassRegistry::bind_method(D_METHOD("get_carry_capacity"), &RtsUnitDefinition::get_carry_capacity);
	ClassRegistry::bind_method(D_METHOD("set_accepts", "accepts"), &RtsUnitDefinition::set_accepts);
	ClassRegistry::bind_method(D_METHOD("get_accepts"), &RtsUnitDefinition::get_accepts);
	ClassRegistry::bind_method(D_METHOD("set_construction_time", "time"), &RtsUnitDefinition::set_construction_time);
	ClassRegistry::bind_method(D_METHOD("get_construction_time"), &RtsUnitDefinition::get_construction_time);
	ClassRegistry::bind_method(D_METHOD("set_build_rate", "rate"), &RtsUnitDefinition::set_build_rate);
	ClassRegistry::bind_method(D_METHOD("get_build_rate"), &RtsUnitDefinition::get_build_rate);
	ClassRegistry::bind_method(D_METHOD("set_repair_rate", "rate"), &RtsUnitDefinition::set_repair_rate);
	ClassRegistry::bind_method(D_METHOD("get_repair_rate"), &RtsUnitDefinition::get_repair_rate);

	ADD_PROPERTY(PropertyInfo(Variant::STRING_NAME, "unit_name"), "set_unit_name", "get_unit_name");
	ADD_PROPERTY(PropertyInfo(Variant::OBJECT, "prefab", PROPERTY_HINT_RESOURCE_TYPE, "Prefab"), "set_prefab", "get_prefab");
	ADD_GROUP("Body", "");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "move_speed", PROPERTY_HINT_RANGE, "0,30,0.1,or_greater,suffix:m/s"), "set_move_speed", "get_move_speed");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "radius", PROPERTY_HINT_RANGE, "0.05,5,0.05,or_greater,suffix:m"), "set_radius", "get_radius");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "max_health", PROPERTY_HINT_RANGE, "1,10000,1,or_greater"), "set_max_health", "get_max_health");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "sight_range", PROPERTY_HINT_RANGE, "0,100,0.5,or_greater,suffix:m"), "set_sight_range", "get_sight_range");
	ADD_GROUP("Attack", "attack_");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "attack_range", PROPERTY_HINT_RANGE, "0,60,0.5,or_greater,suffix:m"), "set_attack_range", "get_attack_range");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "attack_damage", PROPERTY_HINT_RANGE, "0,1000,0.5,or_greater"), "set_attack_damage", "get_attack_damage");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "attack_cooldown", PROPERTY_HINT_RANGE, "0.05,10,0.05,or_greater,suffix:s"), "set_attack_cooldown", "get_attack_cooldown");
	ADD_GROUP("Production", "");
	ADD_PROPERTY(PropertyInfo(Variant::DICTIONARY, "cost"), "set_cost", "get_cost");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "build_time", PROPERTY_HINT_RANGE, "0,300,0.5,or_greater,suffix:s"), "set_build_time", "get_build_time");
	ADD_PROPERTY(PropertyInfo(Variant::VECTOR2I, "footprint"), "set_footprint", "get_footprint");
	ADD_PROPERTY(PropertyInfo(Variant::ARRAY, "produces", PROPERTY_HINT_ARRAY_TYPE, MAKE_RESOURCE_TYPE_HINT("RtsUnitDefinition")), "set_produces", "get_produces");
	ADD_PROPERTY(PropertyInfo(Variant::PACKED_STRING_ARRAY, "needs"), "set_needs", "get_needs");
	ADD_GROUP("Gathering", "");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "gather_rate", PROPERTY_HINT_RANGE, "0,100,0.1,or_greater,suffix:/s"), "set_gather_rate", "get_gather_rate");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "carry_capacity", PROPERTY_HINT_RANGE, "0,1000,1,or_greater"), "set_carry_capacity", "get_carry_capacity");
	ADD_PROPERTY(PropertyInfo(Variant::PACKED_STRING_ARRAY, "accepts"), "set_accepts", "get_accepts");
	ADD_GROUP("Building", "");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "construction_time", PROPERTY_HINT_RANGE, "0,300,0.5,or_greater,suffix:s"), "set_construction_time", "get_construction_time");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "build_rate", PROPERTY_HINT_RANGE, "0,10,0.1,or_greater"), "set_build_rate", "get_build_rate");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "repair_rate", PROPERTY_HINT_RANGE, "0,1000,0.5,or_greater,suffix:/s"), "set_repair_rate", "get_repair_rate");
}
