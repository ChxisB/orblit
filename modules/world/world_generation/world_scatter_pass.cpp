/**************************************************************************/
/*  world_scatter_pass.cpp                                                */

#include "world_scatter_pass.h"

#include "core/object/class_registry.h"

void WorldScatterPass::run(WorldGrid &in_grid, int in_seed) const {
	RETURN_IF_BAD_INDEX_MSG(source_layer, in_grid.get_layer_count(), "The source layer is not in the grid.");
	RETURN_IF_BAD_INDEX_MSG(layer, in_grid.get_layer_count(), "The layer is not in the grid.");
	// The write pointer comes first. It may copy the ids, and the read pointer must see the copy.
	int *target = in_grid.get_layer_ptrw(layer);
	const int *source = in_grid.get_layer_ptr(source_layer);
	in_grid.for_each_cell([&](int in_index, const Vector3i &in_position) {
		if (source[in_index] == source_id && hash_unit(in_seed, in_position) < chance) {
			target[in_index] = cell_id;
		}
	});
}

void WorldScatterPass::register_members() {
	ClassRegistry::bind_method(D_METHOD("set_source_layer", "layer"), &WorldScatterPass::set_source_layer);
	ClassRegistry::bind_method(D_METHOD("get_source_layer"), &WorldScatterPass::get_source_layer);
	ClassRegistry::bind_method(D_METHOD("set_source_id", "id"), &WorldScatterPass::set_source_id);
	ClassRegistry::bind_method(D_METHOD("get_source_id"), &WorldScatterPass::get_source_id);
	ClassRegistry::bind_method(D_METHOD("set_layer", "layer"), &WorldScatterPass::set_layer);
	ClassRegistry::bind_method(D_METHOD("get_layer"), &WorldScatterPass::get_layer);
	ClassRegistry::bind_method(D_METHOD("set_cell_id", "id"), &WorldScatterPass::set_cell_id);
	ClassRegistry::bind_method(D_METHOD("get_cell_id"), &WorldScatterPass::get_cell_id);
	ClassRegistry::bind_method(D_METHOD("set_chance", "chance"), &WorldScatterPass::set_chance);
	ClassRegistry::bind_method(D_METHOD("get_chance"), &WorldScatterPass::get_chance);

	ADD_GROUP("Source", "source_");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "source_layer", PROPERTY_HINT_RANGE, "0,7,1"), "set_source_layer", "get_source_layer");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "source_id", PROPERTY_HINT_RANGE, "-1,1000,1,or_greater"), "set_source_id", "get_source_id");
	ADD_GROUP("", "");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "layer", PROPERTY_HINT_RANGE, "0,7,1"), "set_layer", "get_layer");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "cell_id", PROPERTY_HINT_RANGE, "-1,1000,1,or_greater"), "set_cell_id", "get_cell_id");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "chance", PROPERTY_HINT_RANGE, "0,1,0.01"), "set_chance", "get_chance");
}
