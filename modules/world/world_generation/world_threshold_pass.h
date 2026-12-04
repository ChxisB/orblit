/**************************************************************************/
/*  world_threshold_pass.h                                                */

#pragma once

#include "world_pass.h"

// Sets a cell id on every cell whose value lies in a range.
class WorldThresholdPass : public WorldPass {
	ORBLIT_CLASS(WorldThresholdPass, WorldPass);

	int layer = 0;
	float minimum = 0.5f;
	float maximum = 1.0f;
	int cell_id = 0;

protected:
	static void register_members();

	void run(WorldGrid &in_grid, int) const override;

public:
	void set_layer(int in_layer) { layer = CLAMP(in_layer, 0, WorldGrid::MAX_LAYERS - 1); }
	int get_layer() const { return layer; }
	void set_minimum(float in_minimum) { minimum = in_minimum; }
	float get_minimum() const { return minimum; }
	void set_maximum(float in_maximum) { maximum = in_maximum; }
	float get_maximum() const { return maximum; }
	void set_cell_id(int in_id_arg) { cell_id = MAX(WorldGrid::EMPTY, in_id_arg); }
	int get_cell_id() const { return cell_id; }
};
