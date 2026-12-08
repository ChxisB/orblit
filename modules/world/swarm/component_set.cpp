/**************************************************************************/
/*  component_set.cpp                                                     */

#include "component_set.h"

#include "core/containers/hashfuncs.h"

ComponentSet::ComponentSet(const LocalVector<ComponentId> &in_ids) :
		ids(in_ids) {
	ids.sort();
	uint32_t kept = 0;
	for (uint32_t i = 0; i < ids.size(); i++) {
		if (kept == 0 || ids[kept - 1] != ids[i]) {
			ids[kept++] = ids[i];
		}
	}
	ids.resize(kept);
	hash_value = kept == 0 ? 0 : hash_murmur3_buffer(ids.ptr(), int(kept * sizeof(ComponentId)));
}

int ComponentSet::find(ComponentId in_component) const {
	int low = 0;
	int high = int(ids.size()) - 1;
	while (low <= high) {
		const int middle = low + (high - low) / 2;
		if (ids[middle] == in_component) {
			return middle;
		}
		if (ids[middle] < in_component) {
			low = middle + 1;
		} else {
			high = middle - 1;
		}
	}
	return -1;
}

ComponentSet ComponentSet::with(ComponentId in_component) const {
	if (has(in_component)) {
		return *this;
	}
	LocalVector<ComponentId> next(ids);
	next.push_back(in_component);
	return ComponentSet(next);
}

ComponentSet ComponentSet::without(ComponentId in_component) const {
	if (!has(in_component)) {
		return *this;
	}
	LocalVector<ComponentId> next(ids);
	next.erase(in_component);
	return ComponentSet(next);
}

bool ComponentSet::operator==(const ComponentSet &in_other) const {
	if (hash_value != in_other.hash_value || ids.size() != in_other.ids.size()) {
		return false;
	}
	for (uint32_t i = 0; i < ids.size(); i++) {
		if (ids[i] != in_other.ids[i]) {
			return false;
		}
	}
	return true;
}
