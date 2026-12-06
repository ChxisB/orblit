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

	void _recompute(int p_attribute);
	void _move_current(int p_attribute, float p_target);
	void _expire(Slot &p_slot, double p_delta);
	static float _compute_value(const Slot &p_slot);

public:
	// Returns the index, or -1 when the name is empty, taken, or the range is empty.
	int add(const Spec &p_spec);

	[[nodiscard]] int find(const StringName &p_name) const;
	[[nodiscard]] int get_count() const { return slots.size(); }
	[[nodiscard]] StringName get_name(int p_attribute) const { return slots[p_attribute].spec.name; }
	[[nodiscard]] float get_base(int p_attribute) const { return slots[p_attribute].spec.base; }
	[[nodiscard]] float get_value(int p_attribute) const { return slots[p_attribute].value; }
	// A stat has no current amount, so this reads its value.
	[[nodiscard]] float get_current(int p_attribute) const;
	[[nodiscard]] bool has_modifier(int p_attribute, const StringName &p_source, ModifierKind p_kind) const;
	[[nodiscard]] bool needs_tick() const;

	void set_base(int p_attribute, float p_base);
	void set_current(int p_attribute, float p_current);
	// Replaces the modifier with the same source and kind, so applying a piece of gear twice counts once.
	void add_modifier(int p_attribute, const Modifier &p_modifier);
	void remove_source(const StringName &p_source);
	void tick(double p_delta);
	void clear();

	[[nodiscard]] const LocalVector<Change> &get_changes() const { return changes; }
	void clear_changes() { changes.clear(); }
};
