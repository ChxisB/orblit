/**************************************************************************/
/*  test_quality_profile.cpp                                              */
/**************************************************************************/

#include "tests/test_macros.h"

TEST_FORCE_LINK(test_quality_profile)

#include "scene/resources/quality_profile.h"
#include "scene/stage/stage.h"
#include "scene/stage/viewport.h"
#include "scene/stage/window.h"

namespace TestQualityProfile {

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
}

} // namespace TestQualityProfile
