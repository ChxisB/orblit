/**************************************************************************/
/*  world_pass.h                                                          */

#pragma once

#include "world_grid.h"

#include "core/io/resource.h"

// One step of world generation. A pass reads and writes a grid. It reads only the world position of a cell and
// the seed it is given, so a chunk of a world gets the same cells as the whole world.
class WorldPass : public Resource {
	ORBLIT_CLASS(WorldPass, Resource);

	bool enabled = true;

protected:
	static void register_members();

	ORBLIT_VIRTUAL2(_apply, Ref<WorldGrid>, int)

	// The native work of a pass. A script that implements _apply replaces it.
	virtual void run(WorldGrid &in_grid, int in_seed) const;

	// A number from 0 up to but not including 1 that depends only on the seed and the key.
	static float hash_unit(int in_seed, const Vector3i &in_key);

public:
	void apply(const Ref<WorldGrid> &in_grid, int in_seed);

	void set_enabled(bool in_enabled) { enabled = in_enabled; }
	bool is_enabled() const { return enabled; }
};
