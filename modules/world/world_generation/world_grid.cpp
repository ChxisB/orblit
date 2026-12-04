/**************************************************************************/
/*  world_grid.cpp                                                        */

#include "world_grid.h"

#include "core/object/class_registry.h"

namespace {
bool has_cells(const Vector3i &in_size_arg) {
	return in_size_arg.x > 0 && in_size_arg.y > 0 && in_size_arg.z > 0;
}

int64_t cell_total(const Vector3i &in_size_arg) {
	// The plane is capped first, so a huge size cannot wrap into a small total.
	const int64_t plane = MIN(int64_t(in_size_arg.x) * in_size_arg.y, int64_t(WorldGrid::MAX_CELLS) + 1);
	return plane * in_size_arg.z;
}
} //namespace

int WorldGrid::index_of(const Vector3i &in_position) const {
	// 64-bit so a position far from the grid cannot wrap into it.
	const int64_t x = int64_t(in_position.x) - origin.x;
	const int64_t y = int64_t(in_position.y) - origin.y;
	const int64_t z = int64_t(in_position.z) - origin.z;
	if (x < 0 || y < 0 || z < 0 || x >= size.x || y >= size.y || z >= size.z) {
		return -1;
	}
	return int((z * size.y + y) * size.x + x);
}

Ref<WorldGrid> WorldGrid::create(const Vector3i &in_origin, const Vector3i &in_size_arg, const Vector3i &in_world_size, int in_layers) {
	RETURN_VALUE_IF_MSG(!has_cells(in_size_arg), Ref<WorldGrid>(), "A world grid needs at least one cell on each axis.");
	RETURN_VALUE_IF_MSG(!has_cells(in_world_size), Ref<WorldGrid>(), "The world size needs at least one cell on each axis.");
	RETURN_VALUE_IF_MSG(in_layers < 1 || in_layers > MAX_LAYERS, Ref<WorldGrid>(), vformat("A world grid has 1 to %d layers.", MAX_LAYERS));
	const int64_t total = cell_total(in_size_arg);
	RETURN_VALUE_IF_MSG(total > MAX_CELLS, Ref<WorldGrid>(), vformat("A world grid has at most %d cells. Generate a large world in chunks.", MAX_CELLS));

	Ref<WorldGrid> grid;
	grid.instantiate();
	grid->origin = in_origin;
	grid->size = in_size_arg;
	grid->world_size = in_world_size;
	grid->layer_count = in_layers;
	grid->values.resize(total);
	grid->values.fill(0.0f);
	grid->cells.resize(total * in_layers);
	grid->cells.fill(EMPTY);
	return grid;
}

bool WorldGrid::has_cell(const Vector3i &in_position) const {
	return index_of(in_position) >= 0;
}

float WorldGrid::get_value(const Vector3i &in_position) const {
	const int index = index_of(in_position);
	RETURN_VALUE_IF_MSG(index < 0, 0.0f, "The position is outside the grid.");
	return values[index];
}

void WorldGrid::set_value(const Vector3i &in_position, float in_value) {
	const int index = index_of(in_position);
	RETURN_IF_MSG(index < 0, "The position is outside the grid.");
	values.set(index, in_value);
}

int WorldGrid::get_cell(const Vector3i &in_position, int in_layer) const {
	const int index = index_of(in_position);
	RETURN_VALUE_IF_MSG(index < 0, EMPTY, "The position is outside the grid.");
	RETURN_VALUE_IF_BAD_INDEX(in_layer, layer_count, EMPTY);
	return get_layer_ptr(in_layer)[index];
}

void WorldGrid::set_cell(const Vector3i &in_position, int in_layer, int in_id_arg) {
	const int index = index_of(in_position);
	RETURN_IF_MSG(index < 0, "The position is outside the grid.");
	RETURN_IF_BAD_INDEX(in_layer, layer_count);
	get_layer_ptrw(in_layer)[index] = MAX(EMPTY, in_id_arg);
}

PackedInt32Array WorldGrid::get_cells(int in_layer) const {
	RETURN_VALUE_IF_BAD_INDEX(in_layer, layer_count, PackedInt32Array());
	return cells.slice(in_layer * values.size(), (in_layer + 1) * values.size());
}

int WorldGrid::count_cells(int in_layer) const {
	RETURN_VALUE_IF_BAD_INDEX(in_layer, layer_count, 0);
	const int *ids = get_layer_ptr(in_layer);
	int count = 0;
	for (int i = 0; i < values.size(); i++) {
		count += ids[i] != EMPTY ? 1 : 0;
	}
	return count;
}

void WorldGrid::register_members() {
	ClassRegistry::bind_static_method("WorldGrid", D_METHOD("create", "origin", "size", "world_size", "layers"), &WorldGrid::create, DEFVAL(1));

	ClassRegistry::bind_method(D_METHOD("get_origin"), &WorldGrid::get_origin);
	ClassRegistry::bind_method(D_METHOD("get_size"), &WorldGrid::get_size);
	ClassRegistry::bind_method(D_METHOD("get_world_size"), &WorldGrid::get_world_size);
	ClassRegistry::bind_method(D_METHOD("get_layer_count"), &WorldGrid::get_layer_count);
	ClassRegistry::bind_method(D_METHOD("has_cell", "position"), &WorldGrid::has_cell);
	ClassRegistry::bind_method(D_METHOD("get_value", "position"), &WorldGrid::get_value);
	ClassRegistry::bind_method(D_METHOD("set_value", "position", "value"), &WorldGrid::set_value);
	ClassRegistry::bind_method(D_METHOD("get_cell", "position", "layer"), &WorldGrid::get_cell);
	ClassRegistry::bind_method(D_METHOD("set_cell", "position", "layer", "id"), &WorldGrid::set_cell);
	ClassRegistry::bind_method(D_METHOD("get_values"), &WorldGrid::get_values);
	ClassRegistry::bind_method(D_METHOD("get_cells", "layer"), &WorldGrid::get_cells);
	ClassRegistry::bind_method(D_METHOD("count_cells", "layer"), &WorldGrid::count_cells);

	BIND_CONSTANT(EMPTY);
	BIND_CONSTANT(MAX_LAYERS);
	BIND_CONSTANT(MAX_CELLS);
}
