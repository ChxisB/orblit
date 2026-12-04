/**************************************************************************/
/*  test_gltf_animation.h                                                 */

#pragma once

#include "../gltf_animation_import.h"
#include "../gltf_animation_sampling.h"

#include "scene/animation/animation_player.h"
#include "scene/spatial/entity_spatial.h"
#include "tests/test_macros.h"

namespace TestGltfAnimation {

TEST_CASE("[GLTF] A Catmull-Rom channel with one value per key reads only its own values") {
	const Vector<double> times = { 0.5, 1.0 };
	const Vector<real_t> values = { 2.0, 4.0 };
	const GLTFAnimation::Interpolation spline = GLTFAnimation::INTERP_CATMULLROMSPLINE;
	CHECK(gltf_sampling::sample(times, values, 0.0f, spline) == doctest::Approx(4.0));
	CHECK(gltf_sampling::sample(times, values, 2.0f, spline) == doctest::Approx(4.0));
}

TEST_CASE("[GLTF][Stage] An animation of a node that the file lacks is still imported") {
	Ref<GLTFState> state;
	state.instantiate();
	Ref<GLTFAnimation> animation;
	animation.instantiate();
	animation->set_name("Clip");
	animation->get_node_tracks()[7] = GLTFAnimation::NodeTrack();
	state->set_animations({ animation });

	Entity3D *root = heap_new(Entity3D);
	AnimationPlayer *player = heap_new(AnimationPlayer);
	root->add_child(player);
	MUTE_ERROR_PRINTING
	GLTFAnimationImport::add_to_player(state, player, 0, {});
	UNMUTE_ERROR_PRINTING
	CHECK(player->has_animation("Clip"));
	heap_delete(root);
}

} // namespace TestGltfAnimation
