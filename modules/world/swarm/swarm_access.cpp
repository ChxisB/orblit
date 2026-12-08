/**************************************************************************/
/*  swarm_access.cpp                                                      */

#include "swarm_access.h"

namespace {

ComponentSet columns_of(const SwarmQueryTerms &in_terms) {
	LocalVector<ComponentId> ids(in_terms.with.span());
	for (const ComponentId id : in_terms.optional) {
		ids.push_back(id);
	}
	return ComponentSet(ids);
}

bool writes_into(const ComponentSet &in_written, const ComponentSet &in_touched) {
	for (uint32_t i = 0; i < in_written.size(); i++) {
		if (in_touched.has(in_written.get(i))) {
			return true;
		}
	}
	return false;
}

} // namespace

SwarmAccess::SwarmAccess(const SwarmQueryTerms &in_terms, const LocalVector<ComponentId> &in_writes) :
		touched(columns_of(in_terms)), written(in_writes) {
}

ComponentId SwarmAccess::find_stray_write(const SwarmQueryTerms &in_terms, const LocalVector<ComponentId> &in_writes) {
	const ComponentSet columns = columns_of(in_terms);
	for (const ComponentId id : in_writes) {
		if (!columns.has(id)) {
			return id;
		}
	}
	return INVALID_COMPONENT;
}

bool SwarmAccess::conflicts_with(const SwarmAccess &in_other) const {
	return writes_into(written, in_other.touched) || writes_into(in_other.written, touched);
}
