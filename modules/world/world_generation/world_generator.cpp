/**************************************************************************/
/*  world_generator.cpp                                                   */

#include "world_generator.h"

#include "core/containers/hashfuncs.h"
#include "core/object/class_registry.h"

namespace {
// Keyed by the index, so adding a pass after another leaves the seed of the first alone.
int pass_seed(int in_seed, int in_index) {
	return int(hash_fmix32(hash_murmur3_one_32(uint32_t(in_index), uint32_t(in_seed))));
}
} //namespace

Ref<WorldGrid> WorldGenerator::generate() const {
	return generate_area(Vector3i(), world_size);
}

Ref<WorldGrid> WorldGenerator::generate_area(const Vector3i &in_origin, const Vector3i &in_size_arg) const {
	Ref<WorldGrid> grid = WorldGrid::create(in_origin, in_size_arg, world_size, layer_count);
	if (grid.is_null()) {
		return grid;
	}
	for (int i = 0; i < passes.size(); i++) {
		const Ref<WorldPass> pass = passes[i];
		if (pass.is_valid()) {
			pass->apply(grid, pass_seed(seed, i));
		}
	}
	return grid;
}

void WorldGenerator::register_members() {
	ClassRegistry::bind_method(D_METHOD("generate"), &WorldGenerator::generate);
	ClassRegistry::bind_method(D_METHOD("generate_area", "origin", "size"), &WorldGenerator::generate_area);

	ClassRegistry::bind_method(D_METHOD("set_seed", "seed"), &WorldGenerator::set_seed);
	ClassRegistry::bind_method(D_METHOD("get_seed"), &WorldGenerator::get_seed);
	ClassRegistry::bind_method(D_METHOD("set_world_size", "size"), &WorldGenerator::set_world_size);
	ClassRegistry::bind_method(D_METHOD("get_world_size"), &WorldGenerator::get_world_size);
	ClassRegistry::bind_method(D_METHOD("set_layer_count", "count"), &WorldGenerator::set_layer_count);
	ClassRegistry::bind_method(D_METHOD("get_layer_count"), &WorldGenerator::get_layer_count);
	ClassRegistry::bind_method(D_METHOD("set_passes", "passes"), &WorldGenerator::set_passes);
	ClassRegistry::bind_method(D_METHOD("get_passes"), &WorldGenerator::get_passes);

	ADD_PROPERTY(PropertyInfo(Variant::INT, "seed"), "set_seed", "get_seed");
	ADD_PROPERTY(PropertyInfo(Variant::VECTOR3I, "world_size"), "set_world_size", "get_world_size");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "layer_count", PROPERTY_HINT_RANGE, "1,8,1"), "set_layer_count", "get_layer_count");
	ADD_PROPERTY(PropertyInfo(Variant::ARRAY, "passes", PROPERTY_HINT_ARRAY_TYPE, MAKE_RESOURCE_TYPE_HINT("WorldPass")), "set_passes", "get_passes");
}
