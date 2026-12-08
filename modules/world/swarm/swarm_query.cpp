/**************************************************************************/
/*  swarm_query.cpp                                                       */

#include "swarm_query.h"

SwarmQuery::SwarmQuery(const Ref<SwarmWorld> &in_world, const SwarmQueryTerms &in_terms) :
		world(in_world), terms(in_terms) {
	const String problem = _find_problem();
	valid = problem.is_empty();
	RETURN_IF_MSG(!valid, problem);
}

String SwarmQuery::_find_problem() const {
	if (world.is_null()) {
		return "A query needs a world.";
	}
	if (get_column_count() > SwarmSpan::MAX_COLUMNS) {
		return vformat("A query reads at most %d components.", SwarmSpan::MAX_COLUMNS);
	}
	LocalVector<ComponentId> all(terms.with.span());
	for (ComponentId id : terms.without) {
		all.push_back(id);
	}
	for (ComponentId id : terms.optional) {
		all.push_back(id);
	}
	for (ComponentId id : all) {
		if (id >= world->get_component_count()) {
			return vformat("A query names a component that does not exist (id %d).", id);
		}
	}
	// The set drops repeats, so a smaller size means a component was named twice.
	if (ComponentSet(all).size() != all.size()) {
		return "A component can be named only once in a query.";
	}
	return String();
}

bool SwarmQuery::_matches(const Archetype &in_table_arg) const {
	const ComponentSet &set = in_table_arg.get_set();
	for (ComponentId id : terms.with) {
		if (!set.has(id)) {
			return false;
		}
	}
	for (ComponentId id : terms.without) {
		if (set.has(id)) {
			return false;
		}
	}
	return true;
}

void SwarmQuery::_add_match(uint32_t in_archetype) {
	const Archetype &table = world->get_archetype(in_archetype);
	matched.push_back(in_archetype);
	for (ComponentId id : terms.with) {
		match_columns.push_back(table.find_column(id));
	}
	for (ComponentId id : terms.optional) {
		match_columns.push_back(table.find_column(id));
	}
}

void SwarmQuery::refresh() {
	if (!valid) {
		return;
	}
	const uint32_t count = world->get_archetype_count();
	for (uint32_t i = checked; i < count; i++) {
		if (_matches(world->get_archetype(i))) {
			_add_match(i);
		}
	}
	checked = count;
}

SwarmSpan SwarmQuery::get_span(uint32_t in_match) const {
	RETURN_VALUE_IF_BAD_UNSIGNED_INDEX(in_match, matched.size(), SwarmSpan());
	Archetype &table = world->get_archetype(matched[in_match]);
	SwarmSpan span;
	span.query = this;
	span.count = table.get_count();
	span.motes = table.get_motes();
	const uint32_t column_count = get_column_count();
	const int32_t *columns = match_columns.ptr() + size_t(in_match) * column_count;
	for (uint32_t i = 0; i < column_count; i++) {
		span.columns[i] = columns[i] < 0 ? nullptr : table.get_column_data(columns[i]);
	}
	return span;
}

SwarmSpan SwarmQuery::slice(const SwarmSpan &in_span, uint32_t in_first, uint32_t in_count) const {
	SwarmSpan part = in_span;
	part.count = in_count;
	part.motes += in_first;
	const uint32_t with_count = terms.with.size();
	for (uint32_t i = 0; i < get_column_count(); i++) {
		if (part.columns[i] != nullptr) {
			const ComponentId id = i < with_count ? terms.with[i] : terms.optional[i - with_count];
			part.columns[i] += size_t(in_first) * world->get_component_info(id).size;
		}
	}
	return part;
}
