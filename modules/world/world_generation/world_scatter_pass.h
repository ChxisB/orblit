/**************************************************************************/
/*  world_scatter_pass.h                                                  */

#pragma once

#include "world_pass.h"

// Sets a cell id on a random share of the cells that hold a given id in another layer, such as trees on grass.
class WorldScatterPass : public WorldPass {
	ORBLIT_CLASS(WorldScatterPass, WorldPass);

	int source_layer = 0;
	int source_id = 0;
	int layer = 1;
	int cell_id = 1;
	float chance = 0.1f;

protected:
	static void register_members();

	void run(WorldGrid &p_grid, int p_seed) const override;

public:
	void set_source_layer(int p_layer) { source_layer = CLAMP(p_layer, 0, WorldGrid::MAX_LAYERS - 1); }
	int get_source_layer() const { return source_layer; }
	void set_source_id(int p_id) { source_id = MAX(WorldGrid::EMPTY, p_id); }
	int get_source_id() const { return source_id; }
	void set_layer(int p_layer) { layer = CLAMP(p_layer, 0, WorldGrid::MAX_LAYERS - 1); }
	int get_layer() const { return layer; }
	void set_cell_id(int p_id) { cell_id = MAX(WorldGrid::EMPTY, p_id); }
	int get_cell_id() const { return cell_id; }
	void set_chance(float p_chance) { chance = CLAMP(p_chance, 0.0f, 1.0f); }
	float get_chance() const { return chance; }
};
