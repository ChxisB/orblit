/**************************************************************************/
/*  test_quality_profile.cpp                                              */
/**************************************************************************/

#include "tests/test_macros.h"

TEST_FORCE_LINK(test_quality_profile)

#include "scene/resources/quality_profile.h"
#include "scene/resources/world_clouds.h"
#include "scene/stage/stage.h"
#include "scene/stage/viewport.h"
#include "scene/stage/window.h"

namespace TestQualityProfile {

#ifndef SPATIAL_DISABLED
TEST_CASE("[Stage][QualityProfile] Each tier sets the viewport") {
	SubViewport *viewport = heap_new(SubViewport);
	Stage::get_singleton()->get_root()->add_child(viewport);

	QualityProfile::for_tier(QualityProfile::TIER_POTATO)->apply(viewport);
	CHECK(viewport->get_scaling_3d_scale() == doctest::Approx(0.67));
	CHECK(viewport->get_msaa_3d() == Viewport::MSAA_DISABLED);
	CHECK(viewport->get_positional_shadow_atlas_size() == 1024);

	QualityProfile::for_tier(QualityProfile::TIER_ULTRA)->apply(viewport);
	CHECK(viewport->get_scaling_3d_scale() == doctest::Approx(1.0));
	CHECK(viewport->get_msaa_3d() == Viewport::MSAA_4X);
	CHECK(viewport->get_anisotropic_filtering_level() == Viewport::ANISOTROPY_16X);
	CHECK(viewport->get_mesh_lod_threshold() == doctest::Approx(0.5));

	heap_delete(viewport);
}

TEST_CASE("[Stage][QualityProfile] Each tier sets its own cloud sample level") {
	SubViewport *viewport = heap_new(SubViewport);
	Stage::get_singleton()->get_root()->add_child(viewport);

	for (int tier = QualityProfile::TIER_POTATO; tier < QualityProfile::TIER_MAX; tier++) {
		QualityProfile::for_tier(QualityProfile::Tier(tier))->apply(viewport);
		CHECK(WorldClouds::get_sample_level() == tier);
	}
	QualityProfile::for_tier(QualityProfile::TIER_MEDIUM)->apply(viewport);
	CHECK(WorldClouds::get_sample_level() == WorldClouds::DEFAULT_SAMPLE_LEVEL);

	heap_delete(viewport);
}
#endif // SPATIAL_DISABLED

TEST_CASE("[QualityProfile] A new profile is the medium tier, and values can change") {
	Ref<QualityProfile> profile;
	profile.instantiate();
	const Ref<QualityProfile> medium = QualityProfile::for_tier(QualityProfile::TIER_MEDIUM);
	for (int i = 0; i < QualityProfile::SETTING_MAX; i++) {
		const QualityProfile::Setting setting = QualityProfile::Setting(i);
		CHECK(profile->get_value(setting) == medium->get_value(setting));
	}

	profile->set_value(QualityProfile::MSAA_3D, Viewport::MSAA_8X);
	CHECK(int(profile->get_value(QualityProfile::MSAA_3D)) == Viewport::MSAA_8X);

	MUTE_ERROR_PRINTING
	profile->set_value(QualityProfile::MSAA_3D, 99);
	profile->set_value(QualityProfile::MSAA_3D, "high");
	profile->set_value(QualityProfile::RENDER_SCALE, 9.0);
	UNMUTE_ERROR_PRINTING
	CHECK(int(profile->get_value(QualityProfile::MSAA_3D)) == Viewport::MSAA_8X);
	CHECK(double(profile->get_value(QualityProfile::RENDER_SCALE)) == doctest::Approx(1.0));
}

struct MachineCase {
	const char *adapter;
	RenderingDeviceEnums::DeviceType type;
	int memory_gib;
	bool mobile;
	bool web;
	QualityProfile::Tier tier;
};

static const MachineCase MACHINES[] = {
	{ "Intel(R) UHD Graphics 620", RenderingDeviceEnums::DEVICE_TYPE_INTEGRATED_GPU, 8, false, false, QualityProfile::TIER_POTATO },
	{ "Intel(R) HD Graphics 520", RenderingDeviceEnums::DEVICE_TYPE_OTHER, 8, false, false, QualityProfile::TIER_POTATO },
	{ "llvmpipe (LLVM 17.0.6, 256 bits)", RenderingDeviceEnums::DEVICE_TYPE_CPU, 32, false, false, QualityProfile::TIER_POTATO },
	{ "AMD Radeon(TM) Graphics", RenderingDeviceEnums::DEVICE_TYPE_INTEGRATED_GPU, 16, false, false, QualityProfile::TIER_LOW },
	{ "Intel(R) Iris(R) Xe Graphics", RenderingDeviceEnums::DEVICE_TYPE_OTHER, 16, false, false, QualityProfile::TIER_LOW },
	{ "Apple M1", RenderingDeviceEnums::DEVICE_TYPE_INTEGRATED_GPU, 8, false, false, QualityProfile::TIER_MEDIUM },
	{ "Apple M4 Pro", RenderingDeviceEnums::DEVICE_TYPE_INTEGRATED_GPU, 24, false, false, QualityProfile::TIER_HIGH },
	{ "NVIDIA GeForce RTX 3070", RenderingDeviceEnums::DEVICE_TYPE_DISCRETE_GPU, 32, false, false, QualityProfile::TIER_HIGH },
	{ "NVIDIA GeForce RTX 3070", RenderingDeviceEnums::DEVICE_TYPE_DISCRETE_GPU, 4, false, false, QualityProfile::TIER_LOW },
	{ "Mali-G57", RenderingDeviceEnums::DEVICE_TYPE_INTEGRATED_GPU, 3, true, false, QualityProfile::TIER_POTATO },
	{ "Adreno (TM) 740", RenderingDeviceEnums::DEVICE_TYPE_INTEGRATED_GPU, 8, true, false, QualityProfile::TIER_LOW },
	{ "", RenderingDeviceEnums::DEVICE_TYPE_OTHER, 0, false, true, QualityProfile::TIER_LOW },
};

TEST_CASE("[QualityProfile] A machine maps to the tier it can run") {
	for (const MachineCase &c : MACHINES) {
		QualityProfile::Machine machine;
		machine.web = c.web;
		machine.mobile = c.mobile;
		machine.device_type = c.type;
		machine.adapter_name = c.adapter;
		machine.memory_bytes = uint64_t(c.memory_gib) << 30;
		CHECK_MESSAGE(QualityProfile::pick_tier(machine) == c.tier, c.adapter);
	}
}

TEST_CASE("[Stage][QualityProfile] The project setting is off, automatic or one tier") {
	CHECK(QualityProfile::from_project_setting(0).is_null());
	CHECK(QualityProfile::from_project_setting(1).is_valid());
	const Ref<QualityProfile> potato = QualityProfile::from_project_setting(2);
	CHECK(double(potato->get_value(QualityProfile::RENDER_SCALE)) == doctest::Approx(0.67));
}

} // namespace TestQualityProfile
