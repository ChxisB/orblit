/**************************************************************************/
/*  world_noise_pass.h                                                    */

#pragma once

#include "world_pass.h"

#include "modules/world/noise/noise.h"

// Writes noise from 0 to 1 into the values of the grid.
class WorldNoisePass : public WorldPass {
	ORBLIT_CLASS(WorldNoisePass, WorldPass);

	Ref<Noise> noise;
	bool sample_3d = false;

protected:
	static void register_members();

	void run(WorldGrid &in_grid, int in_seed) const override;

public:
	void set_noise(const Ref<Noise> &in_noise) { noise = in_noise; }
	Ref<Noise> get_noise() const { return noise; }
	void set_sample_3d(bool in_sample_3d) { sample_3d = in_sample_3d; }
	bool is_sample_3d() const { return sample_3d; }
};
