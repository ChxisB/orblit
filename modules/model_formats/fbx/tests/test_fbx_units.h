/**************************************************************************/
/*  test_fbx_units.h                                                      */

#pragma once

#include "../fbx_math.h"
#include "../fbx_names.h"

#include "tests/test_macros.h"

namespace TestFBXUnits {

TEST_CASE("[FBXMath] A vertex index survives the trip through a position") {
	const uint32_t indices[] = { 0, 1, 65535, 65536, 1234567, 0xffffffffu };
	for (const uint32_t index : indices) {
		CHECK(FBXMath::unpack_vertex_index(FBXMath::pack_vertex_index(index)) == index);
	}
}

TEST_CASE("[FBXMath] UVs flip on the vertical axis only") {
	Vector<Vector2> uvs = { Vector2(0.25, 0.0), Vector2(1.0, 0.75) };
	FBXMath::flip_uvs(uvs);
	CHECK(uvs[0].is_equal_approx(Vector2(0.25, 1.0)));
	CHECK(uvs[1].is_equal_approx(Vector2(1.0, 0.25)));
}

TEST_CASE("[FBXMath] A UV pair takes two or four floats per vertex") {
	const Vector<Vector2> first = { Vector2(1, 2), Vector2(3, 4) };
	const Vector<Vector2> second = { Vector2(5, 6) };

	CHECK(FBXMath::pack_uv_pair(first, Vector<Vector2>(), 2) == Vector<float>({ 1, 2, 3, 4 }));
	CHECK(FBXMath::pack_uv_pair(first, second, 2) == Vector<float>({ 1, 2, 5, 6, 3, 4, 0, 0 }));
	CHECK(FBXMath::pack_uv_pair(Vector<Vector2>(), second, 1) == Vector<float>({ 0, 0, 5, 6 }));
}

TEST_CASE("[FBXMath] Weights sum to one and spare slots clear") {
	float weights[4] = { 1.0f, 3.0f, 9.0f, 9.0f };
	int32_t bones[4] = { 7, 8, 9, 9 };
	FBXMath::normalize_weights(weights, bones, 2, 4);
	CHECK(weights[0] == doctest::Approx(0.25f));
	CHECK(weights[1] == doctest::Approx(0.75f));
	CHECK(weights[2] == 0.0f);
	CHECK(bones[1] == 8);
	CHECK(bones[3] == 0);

	float none[2] = { 0.0f, 0.0f };
	FBXMath::normalize_weights(none, bones, 2, 2);
	CHECK(none[0] == 0.0f);
}

TEST_CASE("[FBXMath] The bitangent sign follows the authored side") {
	const Vector3 normal(0, 0, 1);
	const Vector3 tangent(1, 0, 0);
	CHECK(FBXMath::bitangent_sign(normal, tangent, Vector3(0, 1, 0)) == 1.0f);
	CHECK(FBXMath::bitangent_sign(normal, tangent, Vector3(0, -1, 0)) == -1.0f);
}

TEST_CASE("[FBXMath] A matching rest pose differs less than a moved one") {
	const Transform3D rest(Basis(), Vector3(1, 2, 3));
	const Transform3D moved(Basis(), Vector3(2, 2, 3));
	CHECK(FBXMath::rest_pose_difference(rest, rest) == doctest::Approx(0.0));
	CHECK(FBXMath::rest_pose_difference(rest, moved) > 0.0);
}

TEST_CASE("[FBXMath] A wider soft cone gives a gentler spot falloff") {
	CHECK(FBXMath::spot_attenuation(0.0f, 45.0f) == doctest::Approx(0.1f));
	CHECK(FBXMath::spot_attenuation(22.5f, 45.0f) == doctest::Approx(0.3f));
}

TEST_CASE("[FBXMath] The opacity red channel scales the albedo alpha") {
	Ref<Image> albedo = Image::create_empty(4, 4, false, Image::FORMAT_RGB8);
	albedo->fill(Color(1, 0, 0));
	Ref<Image> opacity = Image::create_empty(2, 2, false, Image::FORMAT_L8);
	opacity->fill(Color(0.5, 0.5, 0.5));

	FBXMath::multiply_alpha(albedo, opacity, Size2i(4, 4));

	CHECK(albedo->get_format() == Image::FORMAT_RGBA8);
	CHECK(albedo->has_mipmaps());
	CHECK(albedo->get_pixel(3, 3).a == doctest::Approx(0.5).epsilon(0.01));
	CHECK(albedo->get_pixel(3, 3).r == doctest::Approx(1.0));
}

TEST_CASE("[FBXNames] A taken name gets a number") {
	HashSet<String> entities;
	CHECK(FBXNames::claim_entity_name(entities, "Arm") == "Arm");
	CHECK(FBXNames::claim_entity_name(entities, "Arm") == "Arm2");
	CHECK(FBXNames::claim_entity_name(entities, "Arm") == "Arm3");

	HashSet<String> clips;
	const String first = FBXNames::claim_animation_name(clips, "Walk");
	CHECK(first == "Walk");
	CHECK(FBXNames::claim_animation_name(clips, "Walk") != first);
}

TEST_CASE("[FBXNames] A loop or cycle suffix marks a looping clip") {
	CHECK(FBXNames::is_looping_clip_name("walk_loop"));
	CHECK(FBXNames::is_looping_clip_name("RunCycle"));
	CHECK_FALSE(FBXNames::is_looping_clip_name("jump"));
}

} // namespace TestFBXUnits
