/**************************************************************************/
/*  world_generator.h                                                     */

#pragma once

#include "world_grid.h"
#include "world_pass.h"

#include "core/io/resource.h"
#include "core/variant/typed_array.h"

// Runs a chain of passes over a grid. The same seed and passes give the same world, and a chunk of the world
// matches the same cells of the whole.
class WorldGenerator : public Resource {
	ORBLIT_CLASS(WorldGenerator, Resource);

	int seed = 0;
	Vector3i world_size = Vector3i(64, 64, 1);
	int layer_count = 1;
	TypedArray<WorldPass> passes;

protected:
	static void register_members();

public:
	Ref<WorldGrid> generate() const;
	Ref<WorldGrid> generate_area(const Vector3i &in_origin, const Vector3i &in_size_arg) const;

	void set_seed(int in_seed) { seed = in_seed; }
	int get_seed() const { return seed; }
	void set_world_size(const Vector3i &in_size_arg) { world_size = in_size_arg.max(Vector3i(1, 1, 1)); }
	Vector3i get_world_size() const { return world_size; }
	void set_layer_count(int in_count) { layer_count = CLAMP(in_count, 1, WorldGrid::MAX_LAYERS); }
	int get_layer_count() const { return layer_count; }
	void set_passes(const TypedArray<WorldPass> &in_passes) { passes = in_passes; }
	TypedArray<WorldPass> get_passes() const { return passes; }
};
