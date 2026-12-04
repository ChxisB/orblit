/**************************************************************************/
/*  world_grid.h                                                          */

#pragma once

#include "core/math/vector3i.h"
#include "core/object/ref_counted.h"
#include "core/variant/variant.h"

// The cells of a world, or of a chunk of one. A cell holds a float value and one integer id per layer.
// The world spans 0 to world_size on each axis. A chunk sits at an origin inside it, so a pass that reads only
// the world position of a cell gives a chunk the same cells as the whole world.
class WorldGrid : public RefCounted {
	ORBLIT_CLASS(WorldGrid, RefCounted);

	Vector3i origin;
	Vector3i size = Vector3i(1, 1, 1);
	Vector3i world_size = Vector3i(1, 1, 1);
	int layer_count = 1;
	PackedFloat32Array values;
	// One plane of ids per layer, one after the other.
	PackedInt32Array cells;

	int index_of(const Vector3i &in_position) const;

protected:
	static void register_members();

public:
	static constexpr int EMPTY = -1;
	static constexpr int MAX_LAYERS = 8;
	// 2048 by 2048. A larger world is made in chunks.
	static constexpr int MAX_CELLS = 1 << 22;

	// Null with an error when the size, the world size or the layer count is out of range.
	static Ref<WorldGrid> create(const Vector3i &in_origin, const Vector3i &in_size_arg, const Vector3i &in_world_size, int in_layers = 1);

	Vector3i get_origin() const { return origin; }
	Vector3i get_size() const { return size; }
	Vector3i get_world_size() const { return world_size; }
	int get_layer_count() const { return layer_count; }

	bool has_cell(const Vector3i &in_position) const;
	float get_value(const Vector3i &in_position) const;
	void set_value(const Vector3i &in_position, float in_value);
	int get_cell(const Vector3i &in_position, int in_layer) const;
	void set_cell(const Vector3i &in_position, int in_layer, int in_id_arg);
	PackedFloat32Array get_values() const { return values; }
	PackedInt32Array get_cells(int in_layer) const;
	int count_cells(int in_layer) const;

	// Raw access for passes. A pass checks its layer index first.
	const float *get_values_ptr() const { return values.ptr(); }
	float *get_values_ptrw() { return values.ptrw(); }
	const int *get_layer_ptr(int in_layer) const { return cells.ptr() + in_layer * values.size(); }
	int *get_layer_ptrw(int in_layer) { return cells.ptrw() + in_layer * values.size(); }

	// Calls in_visit(index, world position) for every cell, x first, then y, then z.
	template <typename Visit>
	void for_each_cell(Visit in_visit) const {
		int index = 0;
		for (int z = 0; z < size.z; z++) {
			for (int y = 0; y < size.y; y++) {
				for (int x = 0; x < size.x; x++) {
					in_visit(index++, origin + Vector3i(x, y, z));
				}
			}
		}
	}
};
