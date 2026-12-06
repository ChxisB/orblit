/**************************************************************************/
/*  test_volumetric_fog_fallback.cpp                                      */

#include "tests/test_macros.h"

TEST_FORCE_LINK(test_volumetric_fog_fallback)

#include "systems/rendering/environment/volumetric_fog_fallback.h"

namespace TestVolumetricFogFallback {

static VolumetricFogFallback::Inputs white(float in_density, float in_length_arg) {
	VolumetricFogFallback::Inputs inputs;
	inputs.density = in_density;
	inputs.length = in_length_arg;
	inputs.albedo = Color(1, 1, 1);
	inputs.emission = Color(0, 0, 0);
	inputs.sun = Color(0, 0, 0);
	inputs.ambient = Color(0, 0, 0);
	return inputs;
}

TEST_CASE("[VolumetricFogFallback] No density draws no fog") {
	const VolumetricFogFallback fog(white(0.0f, 64.0f));
	CHECK_EQ(fog.opacity, 0.0f);
}

TEST_CASE("[VolumetricFogFallback] Opacity at the far end matches the froxel build up") {
	const VolumetricFogFallback fog(white(0.1f, 10.0f));
	CHECK(fog.opacity == doctest::Approx(1.0f - Math::exp(-1.0f)));
	CHECK_EQ(fog.length, 10.0f);
}

TEST_CASE("[VolumetricFogFallback] A negative density and a tiny length are made valid") {
	const VolumetricFogFallback fog(white(-3.0f, 0.0f));
	CHECK_EQ(fog.opacity, 0.0f);
	CHECK_EQ(fog.length, VolumetricFogFallback::MIN_LENGTH);
}

TEST_CASE("[VolumetricFogFallback] Emission adds to the colour and a dark sum stops at black") {
	VolumetricFogFallback::Inputs inputs = white(0.1f, 10.0f);
	inputs.albedo = Color(0.25f, 0.25f, 0.25f);
	inputs.ambient = Color(1, 1, 1);
	inputs.emission = Color(1, 0, 0);
	inputs.emission_energy = 2.0f;
	const VolumetricFogFallback lit(inputs);
	CHECK(lit.color.r == doctest::Approx(2.25f));
	CHECK(lit.color.g == doctest::Approx(0.25f));

	inputs.albedo = Color(0, 0, 0);
	inputs.emission = Color(1, 1, 1);
	inputs.emission_energy = -4.0f;
	const VolumetricFogFallback dark(inputs);
	CHECK_EQ(dark.color.r, 0.0f);
	CHECK_EQ(dark.color.b, 0.0f);
}

TEST_CASE("[VolumetricFogFallback] A scene with no light draws black fog") {
	const VolumetricFogFallback fog(white(0.1f, 10.0f));
	CHECK_EQ(fog.color.r, 0.0f);
	CHECK_EQ(fog.color.g, 0.0f);
	CHECK_EQ(fog.color.b, 0.0f);
}

TEST_CASE("[VolumetricFogFallback] Sun and ambient light tint the albedo, and a strong sun is brighter") {
	VolumetricFogFallback::Inputs inputs = white(0.1f, 10.0f);
	inputs.albedo = Color(1.0f, 0.5f, 0.0f);
	inputs.sun = Color(Math::PI, Math::PI, Math::PI);
	inputs.ambient = Color(0.1f, 0.1f, 0.1f);
	const VolumetricFogFallback fog(inputs);
	const float lit = Math::PI * VolumetricFogFallback::SUN_PHASE + 0.1f;
	CHECK(fog.color.r == doctest::Approx(lit));
	CHECK(fog.color.g == doctest::Approx(lit * 0.5f));
	CHECK_EQ(fog.color.b, 0.0f);

	inputs.sun = Color(2.0f * Math::PI, 2.0f * Math::PI, 2.0f * Math::PI);
	CHECK_GT(VolumetricFogFallback(inputs).color.r, fog.color.r);
}

TEST_CASE("[VolumetricFogFallback] The depth fog ramp reaches the opacity at the end and leads a straight line") {
	// The scene shader draws pow(smoothstep(0, end, distance), curve) * density.
	const VolumetricFogFallback fog(white(0.2f, 8.0f));
	const float at_end = Math::pow(Math::smoothstep(0.0f, fog.length, fog.length), VolumetricFogFallback::DEPTH_CURVE) * fog.opacity;
	const float at_half = Math::pow(Math::smoothstep(0.0f, fog.length, fog.length * 0.5f), VolumetricFogFallback::DEPTH_CURVE) * fog.opacity;
	CHECK(at_end == doctest::Approx(fog.opacity));
	CHECK_GT(at_half, fog.opacity * 0.5f);
	CHECK_LT(at_half, fog.opacity);
}

} // namespace TestVolumetricFogFallback
