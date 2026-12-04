/**************************************************************************/
/*  gltf_animation_import.h                                               */

#pragma once

#include "gltf_state.h"
#include "structures/gltf_animation.h"
#include "structures/gltf_node.h"

class AnimationPlayer;

// Reads the `animations` of a glTF file and adds them to an AnimationPlayer.
class GLTFAnimationImport final {
public:
	struct Options {
		// Starts each animation at its first key instead of at zero.
		bool trimming = false;
		// Drops transform tracks that never leave the node's rest value.
		bool remove_immutable_tracks = false;
	};

	static Error parse(const Ref<GLTFState> &in_state);
	static void add_to_player(const Ref<GLTFState> &in_state, AnimationPlayer *in_player, GLTFAnimationIndex in_index, const Options &in_options);

private:
	struct Sampler {
		GLTFAnimation::Interpolation interpolation = GLTFAnimation::INTERP_LINEAR;
		Vector<double> times;
		GLTFAccessorIndex output = -1;
		// Splines list tangents beside each value.
		int values_per_key = 1;
	};

	struct Target {
		Ref<GLTFState> state;
		AnimationPlayer *player = nullptr;
		Entity *root = nullptr;
		Ref<Animation> animation;
		Options options;
		double start = 0.0;
		double end = 0.0;
	};

	static String _unique_name(const Ref<GLTFState> &in_state, const String &in_name);
	static Error _parse_animation(const Ref<GLTFState> &in_state, const Dictionary &in_animation);
	static Error _parse_channel(const Ref<GLTFState> &in_state, const Dictionary &in_channel, const Array &in_samplers, const Ref<GLTFAnimation> &in_animation);
	static Error _parse_node_channel(const Ref<GLTFState> &in_state, const Dictionary &in_target, const Sampler &in_sampler, const Ref<GLTFAnimation> &in_animation);
	static Error _parse_node_weights(const Ref<GLTFState> &in_state, GLTFNodeIndex in_node, const Sampler &in_sampler, GLTFAnimation::NodeTrack &io_track);
	static void _parse_pointer_channel(const Ref<GLTFState> &in_state, const String &in_json_pointer, const Sampler &in_sampler, const Ref<GLTFAnimation> &in_animation);
	static void _parse_pointer_weights(const Ref<GLTFState> &in_state, GLTFNodeIndex in_node, const Sampler &in_sampler, GLTFAnimation::NodeTrack &io_track);
	// Returns false when `in_property` is not a translation, rotation or scale.
	static bool _try_read_transform_part(const Ref<GLTFState> &in_state, const String &in_property, const Sampler &in_sampler, GLTFAnimation::NodeTrack &io_track);
	static void _read_matrices(const Ref<GLTFState> &in_state, const Sampler &in_sampler, GLTFAnimation::NodeTrack &io_track);
	static void _split_weights(const Vector<float> &in_weights, const Sampler &in_sampler, GLTFAnimation::NodeTrack &io_track);

	// The `_try_` methods return false when the whole animation must be given up.
	static bool _try_add_node_track(Target &io_target, GLTFNodeIndex in_node, const GLTFAnimation::NodeTrack &in_track);
	static bool _try_add_transform_tracks(Target &io_target, const Ref<GLTFNode> &in_node, const GLTFAnimation::NodeTrack &in_track, const EntityPath &in_path);
	static void _add_weight_tracks(Target &io_target, const Ref<GLTFNode> &in_node, const GLTFAnimation::NodeTrack &in_track, const EntityPath &in_path);
	static bool _try_add_pointer_track(Target &io_target, const String &in_json_pointer, const GLTFAnimation::Channel<Variant> &in_channel);
};
