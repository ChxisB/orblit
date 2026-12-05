/**************************************************************************/
/*  attribute_table.h                                                     */

#pragma once

#include "core/containers/hash_map.h"
#include "core/containers/local_vector.h"
#include "core/string/string_name.h"

// The stats of one actor, kept in dense arrays. A stat has a base value and modifiers. Its value is worked out
// when a modifier changes, so a read is one lookup. A pool is a stat with a current amount between its minimum
// and its value, such as health. Changes queue up and the owner drains them, so this class sends no signals.
class AttributeTable final {
public:
	enum ModifierKind : uint8_t {
		MODIFIER_FLAT,
		MODIFIER_PERCENT,
		MODIFIER_SET,
	};

	enum ChangeKind : uint8_t {
		CHANGE_VALUE,
		CHANGE_CURRENT,
		CHANGE_DEPLETED,
	};

	struct Spec {
		StringName name;
		float base = 0.0f;
		float minimum = 0.0f;
		float maximum = 1000000.0f;
		bool is_pool = false;
		// Per second. A negative rate drains the pool.
		float regeneration = 0.0f;
	};

	struct Modifier {
		StringName source;
		ModifierKind kind = MODIFIER_FLAT;
		// A fraction for a percent modifier, so 0.25 adds a quarter.
		float amount = 0.0f;
		// Seconds left. Only read while timed is set.
		float remaining = 0.0f;
		bool timed = false;
	};

	struct Change {
		ChangeKind kind = CHANGE_VALUE;
		int attribute = 0;
		float previous = 0.0f;
		float current = 0.0f;
	};

private:
	struct Slot {
		Spec spec;
		float value = 0.0f;
		float current = 0.0f;
		LocalVector<Modifier> modifiers;
	};

	LocalVector<Slot> slots;
	HashMap<StringName, int> index;
	LocalVector<Change> changes;

	void _recompute(int in_attribute);
	void _move_current(int in_attribute, float in_target);
	void _expire(Slot &in_slot, double in_delta_arg);
	static float _compute_value(const Slot &in_slot);

public:
	// Returns the index, or -1 when the name is empty, taken, or the range is empty.
	int add(const Spec &in_spec);

	[[nodiscard]] int find(const StringName &in_name_arg) const;
	[[nodiscard]] int get_count() const { return slots.size(); }
	[[nodiscard]] StringName get_name(int in_attribute) const { return slots[in_attribute].spec.name; }
	[[nodiscard]] float get_base(int in_attribute) const { return slots[in_attribute].spec.base; }
	[[nodiscard]] float get_value(int in_attribute) const { return slots[in_attribute].value; }
	// A stat has no current amount, so this reads its value.
	[[nodiscard]] float get_current(int in_attribute) const;
	[[nodiscard]] bool has_modifier(int in_attribute, const StringName &in_source, ModifierKind in_kind) const;
	[[nodiscard]] bool needs_tick() const;

	void set_base(int in_attribute, float in_base);
	void set_current(int in_attribute, float in_current);
	// Replaces the modifier with the same source and kind, so applying a piece of gear twice counts once.
	void add_modifier(int in_attribute, const Modifier &in_modifier);
	void remove_source(const StringName &in_source);
	void tick(double in_delta_arg);
	void clear();

	[[nodiscard]] const LocalVector<Change> &get_changes() const { return changes; }
	void clear_changes() { changes.clear(); }
};
