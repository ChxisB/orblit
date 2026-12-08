/**************************************************************************/
/*  swarm_access.cpp                                                      */

#include "swarm_access.h"

namespace {

ComponentSet columns_of(const SwarmQueryTerms &p_terms) {
	LocalVector<ComponentId> ids(p_terms.with.span());
	for (const ComponentId id : p_terms.optional) {
		ids.push_back(id);
	}
	return ComponentSet(ids);
}

bool writes_into(const ComponentSet &p_written, const ComponentSet &p_touched) {
	for (uint32_t i = 0; i < p_written.size(); i++) {
		if (p_touched.has(p_written.get(i))) {
			return true;
		}
	}
	return false;
}

} // namespace

SwarmAccess::SwarmAccess(const SwarmQueryTerms &p_terms, const LocalVector<ComponentId> &p_writes) :
		touched(columns_of(p_terms)), written(p_writes) {
}

ComponentId SwarmAccess::find_stray_write(const SwarmQueryTerms &p_terms, const LocalVector<ComponentId> &p_writes) {
	const ComponentSet columns = columns_of(p_terms);
	for (const ComponentId id : p_writes) {
		if (!columns.has(id)) {
			return id;
		}
	}
	return INVALID_COMPONENT;
}

bool SwarmAccess::conflicts_with(const SwarmAccess &p_other) const {
	return writes_into(written, p_other.touched) || writes_into(p_other.written, touched);
}
