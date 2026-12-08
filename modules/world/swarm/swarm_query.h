/**************************************************************************/
/*  swarm_query.h                                                         */

#pragma once

#include "swarm_world.h"

// The components a query asks for. `with` and `optional` keep the caller's order, and that order is the
// order of the columns in each span. A mote matches when it has every `with` component and none of the
// `without` ones. `optional` components are read when a mote has them and do not change what matches.
struct SwarmQueryTerms {
	LocalVector<ComponentId> with;
	LocalVector<ComponentId> without;
	LocalVector<ComponentId> optional;
};

class SwarmQuery;

// The motes of one table, laid out for a loop. `columns[i]` is the first value of the i-th `with` or
// `optional` component, so a loop over `count` rows reads each one in order. It is nullptr for a tag and
// for an optional component the table lacks. The pointers are good until a mote is created, destroyed or
// changed in structure.
struct SwarmSpan {
	static constexpr uint32_t MAX_COLUMNS = 16;

	// The query that made the span, which says what each column holds. Good until the schedule that owns
	// the query adds a system.
	const SwarmQuery *query = nullptr;
	uint32_t count = 0;
	const MoteId *motes = nullptr;
	uint8_t *columns[MAX_COLUMNS] = {};
};

// Finds the tables that match a set of terms and hands them out one span at a time. The list of tables is
// kept between passes. It grows only when the world has made a new table, so a pass costs the loop alone.
class SwarmQuery final {
	Ref<SwarmWorld> world;
	SwarmQueryTerms terms;
	bool valid = false;
	// How many of the world's tables have been checked. Tables are never removed, so new ones come last.
	uint32_t checked = 0;
	LocalVector<uint32_t> matched;
	// For each match, the column of every `with` and `optional` component, or -1 for an absent one.
	LocalVector<int32_t> match_columns;

	// What is wrong with the terms, or an empty string.
	[[nodiscard]] String _find_problem() const;
	[[nodiscard]] bool _matches(const Archetype &in_table_arg) const;
	void _add_match(uint32_t in_archetype);

public:
	// A query that has a problem prints it and matches nothing.
	SwarmQuery(const Ref<SwarmWorld> &in_world, const SwarmQueryTerms &in_terms);

	[[nodiscard]] bool is_valid() const { return valid; }
	[[nodiscard]] const Ref<SwarmWorld> &get_world() const { return world; }
	[[nodiscard]] const SwarmQueryTerms &get_terms() const { return terms; }
	// How many columns each span carries.
	[[nodiscard]] uint32_t get_column_count() const { return terms.with.size() + terms.optional.size(); }

	// Checks the tables the world has made since the last call.
	void refresh();
	[[nodiscard]] uint32_t get_match_count() const { return matched.size(); }
	// The span of one match. Tables with no rows give a span with a count of zero.
	[[nodiscard]] SwarmSpan get_span(uint32_t in_match) const;
	// The `in_count` rows of `in_span` from row `in_first`, as a span of their own.
	[[nodiscard]] SwarmSpan slice(const SwarmSpan &in_span, uint32_t in_first, uint32_t in_count) const;

	// Calls `in_fn(const SwarmSpan &)` for every table that has rows.
	template <class F>
	void each(F &&in_fn) {
		refresh();
		const uint32_t count = matched.size();
		for (uint32_t i = 0; i < count; i++) {
			const SwarmSpan span = get_span(i);
			if (span.count > 0) {
				in_fn(span);
			}
		}
	}
};
