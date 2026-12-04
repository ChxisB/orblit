/**************************************************************************/
/*  world_grid.cpp                                                        */

#include "world_grid.h"

#include "core/object/class_registry.h"

namespace {
bool has_cells(const Vector3i &p_size) {
	return p_size.x > 0 && p_size.y > 0 && p_size.z > 0;
}

int64_t cell_total(const Vector3i &p_size) {
	// The plane is capped first, so a huge size cannot wrap into a small total.
	const int64_t plane = MIN(int64_t(p_size.x) * p_size.y, int64_t(WorldGrid::MAX_CELLS) + 1);
	return plane * p_size.z;
}
} //namespace

int WorldGrid::index_of(const Vector3i &p_position) const {
	// 64-bit so a position far from the grid cannot wrap into it.
	const int64_t x = int64_t(p_position.x) - origin.x;
	const int64_t y = int64_t(p_position.y) - origin.y;
	const int64_t z = int64_t(p_position.z) - origin.z;
	if (x < 0 || y < 0 || z < 0 || x >= size.x || y >= size.y || z >= size.z) {
		return -1;
	}
	return int((z * size.y + y) * size.x + x);
}

Ref<WorldGrid> WorldGrid::create(const Vector3i &p_origin, const Vector3i &p_size, const Vector3i &p_world_size, int p_layers) {
	ERR_FAIL_COND_V_MSG(!has_cells(p_size), Ref<WorldGrid>(), "A world grid needs at least one cell on each axis.");
	ERR_FAIL_COND_V_MSG(!has_cells(p_world_size), Ref<WorldGrid>(), "The world size needs at least one cell on each axis.");
	ERR_FAIL_COND_V_MSG(p_layers < 1 || p_layers > MAX_LAYERS, Ref<WorldGrid>(), vformat("A world grid has 1 to %d layers.", MAX_LAYERS));
	const int64_t total = cell_total(p_size);
	ERR_FAIL_COND_V_MSG(total > MAX_CELLS, Ref<WorldGrid>(), vformat("A world grid has at most %d cells. Generate a large world in chunks.", MAX_CELLS));

	Ref<WorldGrid> grid;
	grid.instantiate();
	grid->origin = p_origin;
	grid->size = p_size;
	grid->world_size = p_world_size;
	grid->layer_count = p_layers;
	grid->values.resize(total);
	grid->values.fill(0.0f);
	grid->cells.resize(total * p_layers);
	grid->cells.fill(EMPTY);
	return grid;
}

bool WorldGrid::has_cell(const Vector3i &p_position) const {
	return index_of(p_position) >= 0;
}

float WorldGrid::get_value(const Vector3i &p_position) const {
	const int index = index_of(p_position);
	ERR_FAIL_COND_V_MSG(index < 0, 0.0f, "The position is outside the grid.");
	return values[index];
}

void WorldGrid::set_value(const Vector3i &p_position, float p_value) {
	const int index = index_of(p_position);
	ERR_FAIL_COND_MSG(index < 0, "The position is outside the grid.");
	values.set(index, p_value);
}

int WorldGrid::get_cell(const Vector3i &p_position, int p_layer) const {
	const int index = index_of(p_position);
	ERR_FAIL_COND_V_MSG(index < 0, EMPTY, "The position is outside the grid.");
	ERR_FAIL_INDEX_V(p_layer, layer_count, EMPTY);
	return get_layer_ptr(p_layer)[index];
}

void WorldGrid::set_cell(const Vector3i &p_position, int p_layer, int p_id) {
	const int index = index_of(p_position);
	ERR_FAIL_COND_MSG(index < 0, "The position is outside the grid.");
	ERR_FAIL_INDEX(p_layer, layer_count);
	get_layer_ptrw(p_layer)[index] = MAX(EMPTY, p_id);
}

PackedInt32Array WorldGrid::get_cells(int p_layer) const {
	ERR_FAIL_INDEX_V(p_layer, layer_count, PackedInt32Array());
	return cells.slice(p_layer * values.size(), (p_layer + 1) * values.size());
}

int WorldGrid::count_cells(int p_layer) const {
	ERR_FAIL_INDEX_V(p_layer, layer_count, 0);
	const int *ids = get_layer_ptr(p_layer);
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
