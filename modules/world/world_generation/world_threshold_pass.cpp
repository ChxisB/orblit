/**************************************************************************/
/*  world_threshold_pass.cpp                                              */

#include "world_threshold_pass.h"

#include "core/object/class_registry.h"

void WorldThresholdPass::run(WorldGrid &in_grid, int) const {
	RETURN_IF_BAD_INDEX_MSG(layer, in_grid.get_layer_count(), "The layer is not in the grid.");
	int *ids = in_grid.get_layer_ptrw(layer);
	const float *values = in_grid.get_values_ptr();
	const float low = MIN(minimum, maximum);
	const float high = MAX(minimum, maximum);
	in_grid.for_each_cell([&](int in_index, const Vector3i &) {
		if (values[in_index] >= low && values[in_index] <= high) {
			ids[in_index] = cell_id;
		}
	});
}

void WorldThresholdPass::register_members() {
	ClassRegistry::bind_method(D_METHOD("set_layer", "layer"), &WorldThresholdPass::set_layer);
	ClassRegistry::bind_method(D_METHOD("get_layer"), &WorldThresholdPass::get_layer);
	ClassRegistry::bind_method(D_METHOD("set_minimum", "minimum"), &WorldThresholdPass::set_minimum);
	ClassRegistry::bind_method(D_METHOD("get_minimum"), &WorldThresholdPass::get_minimum);
	ClassRegistry::bind_method(D_METHOD("set_maximum", "maximum"), &WorldThresholdPass::set_maximum);
	ClassRegistry::bind_method(D_METHOD("get_maximum"), &WorldThresholdPass::get_maximum);
	ClassRegistry::bind_method(D_METHOD("set_cell_id", "id"), &WorldThresholdPass::set_cell_id);
	ClassRegistry::bind_method(D_METHOD("get_cell_id"), &WorldThresholdPass::get_cell_id);

	ADD_PROPERTY(PropertyInfo(Variant::INT, "layer", PROPERTY_HINT_RANGE, "0,7,1"), "set_layer", "get_layer");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "minimum"), "set_minimum", "get_minimum");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "maximum"), "set_maximum", "get_maximum");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "cell_id", PROPERTY_HINT_RANGE, "-1,1000,1,or_greater"), "set_cell_id", "get_cell_id");
}
