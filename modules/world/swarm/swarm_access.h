/**************************************************************************/
/*  swarm_access.h                                                        */

#pragma once

#include "swarm_query.h"

// The columns a parallel system touches. A system reads every column of its query and writes the ones it
// declares. Two systems may run at the same time when neither writes a column the other reads or writes.
class SwarmAccess final {
	ComponentSet touched;
	ComponentSet written;

public:
	SwarmAccess() = default;
	SwarmAccess(const SwarmQueryTerms &in_terms, const LocalVector<ComponentId> &in_writes);

	// The first of `in_writes` that is not a `with` or `optional` component of the query, or
	// `INVALID_COMPONENT` when every one is a column the system has.
	[[nodiscard]] static ComponentId find_stray_write(const SwarmQueryTerms &in_terms, const LocalVector<ComponentId> &in_writes);

	[[nodiscard]] bool conflicts_with(const SwarmAccess &in_other) const;
};
