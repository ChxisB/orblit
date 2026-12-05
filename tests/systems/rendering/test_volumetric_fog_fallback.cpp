/**************************************************************************/
/*  test_volumetric_fog_fallback.cpp                                      */

#include "tests/test_macros.h"

TEST_FORCE_LINK(test_volumetric_fog_fallback)

#include "systems/rendering/environment/volumetric_fog_fallback.h"

namespace TestVolumetricFogFallback {

TEST_CASE("[VolumetricFogFallback] No density draws no fog") {
	const VolumetricFogFallback fog(0.0f, 64.0f, Color(1, 1, 1), Color(0, 0, 0), 0.0f);
	CHECK_EQ(fog.opacity, 0.0f);
}

TEST_CASE("[VolumetricFogFallback] Opacity at the far end matches the froxel build up") {
	const VolumetricFogFallback fog(0.1f, 10.0f, Color(1, 1, 1), Color(0, 0, 0), 0.0f);
	CHECK(fog.opacity == doctest::Approx(1.0f - Math::exp(-1.0f)));
	CHECK_EQ(fog.length, 10.0f);
}

TEST_CASE("[VolumetricFogFallback] A negative density and a tiny length are made valid") {
	const VolumetricFogFallback fog(-3.0f, 0.0f, Color(1, 1, 1), Color(0, 0, 0), 0.0f);
	CHECK_EQ(fog.opacity, 0.0f);
	CHECK_EQ(fog.length, VolumetricFogFallback::MIN_LENGTH);
}

TEST_CASE("[VolumetricFogFallback] Emission adds to the colour and a dark sum stops at black") {
	const VolumetricFogFallback lit(0.1f, 10.0f, Color(0.25f, 0.25f, 0.25f), Color(1, 0, 0), 2.0f);
	CHECK(lit.color.r == doctest::Approx(2.25f));
	CHECK(lit.color.g == doctest::Approx(0.25f));

	const VolumetricFogFallback dark(0.1f, 10.0f, Color(0, 0, 0), Color(1, 1, 1), -4.0f);
	CHECK_EQ(dark.color.r, 0.0f);
	CHECK_EQ(dark.color.b, 0.0f);
}

TEST_CASE("[VolumetricFogFallback] The depth fog ramp reaches the opacity at the end and leads a straight line") {
	// The scene shader draws pow(smoothstep(0, end, distance), curve) * density.
	const VolumetricFogFallback fog(0.2f, 8.0f, Color(1, 1, 1), Color(0, 0, 0), 0.0f);
	const float at_end = Math::pow(Math::smoothstep(0.0f, fog.length, fog.length), VolumetricFogFallback::DEPTH_CURVE) * fog.opacity;
	const float at_half = Math::pow(Math::smoothstep(0.0f, fog.length, fog.length * 0.5f), VolumetricFogFallback::DEPTH_CURVE) * fog.opacity;
	CHECK(at_end == doctest::Approx(fog.opacity));
	CHECK_GT(at_half, fog.opacity * 0.5f);
	CHECK_LT(at_half, fog.opacity);
}

} // namespace TestVolumetricFogFallback
