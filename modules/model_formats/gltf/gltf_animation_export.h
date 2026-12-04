/**************************************************************************/
/*  gltf_animation_export.h                                               */

#pragma once

#include "gltf_state.h"
#include "structures/gltf_animation.h"

#include "scene/resources/animation.h"

class AnimationPlayer;
class Entity;

// Turns the animations of the state's players into glTF `animations`. Node
// transforms and blend shapes become node tracks. Anything else that the glTF
// Object Model names becomes a KHR_animation_pointer track.
class GLTFAnimationExport final {
public:
	static Error serialize(const Ref<GLTFState> &in_state);

private:
	// One engine track being converted.
	struct Source {
		Ref<GLTFState> state;
		Ref<Animation> animation;
		Ref<GLTFAnimation> output;
		int track = -1;
		EntityPath path;
		const Entity *root = nullptr;
		const Entity *node = nullptr;
		GLTFNodeIndex node_index = -1;
		GLTFAnimation::Interpolation interpolation = GLTFAnimation::INTERP_LINEAR;
		Vector<double> times = {};
	};

	// The channels and samplers of one glTF animation, paired by position.
	struct Output {
		Ref<GLTFState> state;
		Array channels;
		Array samplers;
	};

	static void _convert_animation(const Ref<GLTFState> &in_state, AnimationPlayer *in_player, const String &in_name);
	static void _convert_track(Source &io_source, AnimationPlayer *in_player);
	static void _convert_blend_shapes(const Source &in_source);
	static GLTFNodeIndex _find_node_index(const Ref<GLTFState> &in_state, const Vector<StringName> &in_subnames, const Entity *in_node);

	// The `_try_` methods return false when the track is not a transform, and
	// then it is exported as an animation pointer.
	static bool _try_convert_node_track(const Source &in_source, GLTFAnimation::NodeTrack &io_track);
	static bool _try_convert_value_track(const Source &in_source, GLTFAnimation::NodeTrack &io_track);
	static bool _try_convert_bezier_track(const Source &in_source, GLTFAnimation::NodeTrack &io_track);
	static void _convert_transform_values(const Source &in_source, GLTFAnimation::NodeTrack &io_track);
	static void _convert_pointer_track(const Source &in_source);

	static void _write_node_tracks(const Ref<GLTFAnimation> &in_animation, Output &io_output);
	template <typename T>
	static void _write_node_channel(const char *in_path, GLTFNodeIndex in_node, const GLTFAnimation::Channel<T> &in_channel, Output &io_output);
	static void _write_weight_channel(GLTFNodeIndex in_node, const Vector<GLTFAnimation::Channel<real_t>> &in_weights, Output &io_output);
	static void _write_pointer_tracks(const Ref<GLTFAnimation> &in_animation, Output &io_output);
};
