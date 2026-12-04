/**************************************************************************/
/*  world_pass.cpp                                                        */

#include "world_pass.h"

#include "core/containers/hashfuncs.h"
#include "core/object/class_registry.h"

void WorldPass::run(WorldGrid &, int) const {
}

float WorldPass::hash_unit(int in_seed, const Vector3i &in_key) {
	uint32_t hash = hash_murmur3_one_32(uint32_t(in_seed));
	hash = hash_murmur3_one_32(uint32_t(in_key.x), hash);
	hash = hash_murmur3_one_32(uint32_t(in_key.y), hash);
	hash = hash_murmur3_one_32(uint32_t(in_key.z), hash);
	// 24 bits fit a float exactly, so the result never rounds up to 1.
	return float(hash_fmix32(hash) >> 8) / float(1 << 24);
}

void WorldPass::apply(const Ref<WorldGrid> &in_grid, int in_seed) {
	RETURN_IF_MSG(in_grid.is_null(), "A pass needs a grid.");
	if (!enabled) {
		return;
	}
	if (ORBLIT_VIRTUAL_CALL(_apply, in_grid, in_seed)) {
		return;
	}
	run(*in_grid.ptr(), in_seed);
}

void WorldPass::register_members() {
	ClassRegistry::bind_method(D_METHOD("apply", "grid", "seed"), &WorldPass::apply);
	ClassRegistry::bind_method(D_METHOD("set_enabled", "enabled"), &WorldPass::set_enabled);
	ClassRegistry::bind_method(D_METHOD("is_enabled"), &WorldPass::is_enabled);

	ORBLIT_VIRTUAL_BIND(_apply, "grid", "seed");

	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "enabled"), "set_enabled", "is_enabled");
}
