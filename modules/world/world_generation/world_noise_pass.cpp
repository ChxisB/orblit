/**************************************************************************/
/*  world_noise_pass.cpp                                                  */

#include "world_noise_pass.h"

#include "core/object/class_registry.h"

namespace {
// Far enough from the origin that two seeds sample unrelated parts of the same noise.
constexpr float SEED_SPAN = 10000.0f;
} //namespace

void WorldNoisePass::run(WorldGrid &in_grid, int in_seed) const {
	RETURN_IF_MSG(noise.is_null(), "WorldNoisePass needs a noise.");
	const Vector3 offset = Vector3(hash_unit(in_seed, Vector3i(1, 0, 0)), hash_unit(in_seed, Vector3i(0, 1, 0)), hash_unit(in_seed, Vector3i(0, 0, 1))) * SEED_SPAN;
	float *values = in_grid.get_values_ptrw();
	in_grid.for_each_cell([&](int in_index, const Vector3i &in_position) {
		const Vector3 at = Vector3(in_position) + offset;
		const real_t sample = sample_3d ? noise->get_noise_3dv(at) : noise->get_noise_2d(at.x, at.y);
		values[in_index] = CLAMP((float(sample) + 1.0f) * 0.5f, 0.0f, 1.0f);
	});
}

void WorldNoisePass::register_members() {
	ClassRegistry::bind_method(D_METHOD("set_noise", "noise"), &WorldNoisePass::set_noise);
	ClassRegistry::bind_method(D_METHOD("get_noise"), &WorldNoisePass::get_noise);
	ClassRegistry::bind_method(D_METHOD("set_sample_3d", "sample_3d"), &WorldNoisePass::set_sample_3d);
	ClassRegistry::bind_method(D_METHOD("is_sample_3d"), &WorldNoisePass::is_sample_3d);

	ADD_PROPERTY(PropertyInfo(Variant::OBJECT, "noise", PROPERTY_HINT_RESOURCE_TYPE, "Noise"), "set_noise", "get_noise");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "sample_3d"), "set_sample_3d", "is_sample_3d");
}
