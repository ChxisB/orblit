/**************************************************************************/
/*  gltf_animation_import.cpp                                             */

#include "gltf_animation_import.h"

#include "gltf_animation_sampling.h"
#include "gltf_document.h"
#include "gltf_template_convert.h"
#include "structures/gltf_accessor.h"
#include "structures/gltf_mesh.h"
#include "structures/gltf_object_model_property.h"
#include "structures/gltf_skeleton.h"

#include "scene/animation/animation_player.h"
#include "scene/spatial/importer_mesh_instance_spatial.h"
#include "scene/spatial/skeleton_spatial.h"

namespace gltf_animation_import_detail {

static Ref<GLTFAccessor> _accessor(const Ref<GLTFState> &in_state, GLTFAccessorIndex in_index) {
	const Vector<Ref<GLTFAccessor>> &accessors = in_state->get_accessors();
	RETURN_VALUE_IF_BAD_INDEX(in_index, accessors.size(), Ref<GLTFAccessor>());
	return accessors[in_index];
}

static Vector<Vector3> _decode_vector3s(const Ref<GLTFState> &in_state, GLTFAccessorIndex in_index) {
	const Ref<GLTFAccessor> accessor = _accessor(in_state, in_index);
	return accessor.is_valid() ? accessor->decode_as_vector3s(in_state) : PackedVector3Array();
}

static Vector<Quaternion> _decode_quaternions(const Ref<GLTFState> &in_state, GLTFAccessorIndex in_index) {
	const Ref<GLTFAccessor> accessor = _accessor(in_state, in_index);
	return accessor.is_valid() ? accessor->decode_as_quaternions(in_state) : Vector<Quaternion>();
}

static Vector<float> _decode_floats(const Ref<GLTFState> &in_state, GLTFAccessorIndex in_index) {
	const Ref<GLTFAccessor> accessor = _accessor(in_state, in_index);
	return accessor.is_valid() ? accessor->decode_as_float32s(in_state) : PackedFloat32Array();
}

static Array _decode_variants(const Ref<GLTFState> &in_state, GLTFAccessorIndex in_index, Variant::Type in_type) {
	const Ref<GLTFAccessor> accessor = _accessor(in_state, in_index);
	return accessor.is_valid() ? accessor->decode_as_variants(in_state, in_type) : Array();
}

template <typename T>
static void _set_channel(GLTFAnimation::Channel<T> &out_channel, GLTFAnimation::Interpolation in_interpolation, const Vector<double> &in_times, const Vector<T> &in_values) {
	out_channel.interpolation = in_interpolation;
	out_channel.times = in_times;
	out_channel.values = in_values;
}

static bool _is_loop_name(const String &in_name) {
	const String name = in_name.to_lower();
	return name.begins_with("loop") || name.ends_with("loop") || name.begins_with("cycle") || name.ends_with("cycle");
}

static GLTFAnimation::Interpolation _interpolation_from_name(const String &in_name) {
	int index = 0;
	for (const char *name : gltf_sampling::INTERPOLATION_NAMES) {
		if (in_name == name) {
			return GLTFAnimation::Interpolation(index);
		}
		index++;
	}
	return GLTFAnimation::INTERP_LINEAR;
}

static Vector3 _comparable(const Vector3 &in_value) {
	return in_value;
}

static Quaternion _comparable(const Quaternion &in_value) {
	return in_value.normalized();
}

// Whether every key holds `in_rest`. Returns false when the channel has fewer
// values than keys and cannot be judged.
template <typename T>
static bool _try_check_rest(const GLTFAnimation::Channel<T> &in_channel, const T &in_rest, bool &out_is_rest) {
	out_is_rest = true;
	for (int i = 0; i < in_channel.times.size() && out_is_rest; i++) {
		const int value_index = in_channel.interpolation == GLTFAnimation::INTERP_CUBIC_SPLINE ? 1 + i * 3 : i;
		RETURN_VALUE_IF_MSG(value_index >= in_channel.values.size(), false, "Animation sampler output accessor with 'CUBICSPLINE' interpolation doesn't have enough elements.");
		out_is_rest = _comparable(in_channel.values[value_index]).is_equal_approx(in_rest);
	}
	return true;
}

// Adds the 3D track for a channel and sets `out_track` to its index, or to -1
// when the channel needs no track.
template <typename T>
static bool _try_add_3d_track(const Ref<Animation> &in_animation, Animation::TrackType in_type, const GLTFAnimation::Channel<T> &in_channel, const T *in_removable_rest, int &out_track) {
	out_track = -1;
	if (in_channel.values.is_empty()) {
		return true;
	}
	if (in_removable_rest) {
		bool is_rest = true;
		if (!_try_check_rest(in_channel, *in_removable_rest, is_rest)) {
			return false;
		}
		if (is_rest) {
			return true;
		}
	}
	out_track = in_animation->add_track(in_type);
	// Imported tracks are merged with the user's own on reimport.
	in_animation->track_set_imported(out_track, true);
	if (in_channel.interpolation == GLTFAnimation::INTERP_STEP) {
		in_animation->track_set_interpolation_type(out_track, Animation::INTERPOLATION_NEAREST);
	}
	return true;
}

// Stretches the animation over `in_times`. Its start only moves when trimming.
static void _include_times(const Vector<double> &in_times, bool in_trimming, double &io_start, double &io_end) {
	for (const double time : in_times) {
		if (in_trimming) {
			io_start = MIN(io_start, time);
		}
		io_end = MAX(io_end, time);
	}
}

} // namespace gltf_animation_import_detail

using namespace gltf_animation_import_detail;

String GLTFAnimationImport::_unique_name(const Ref<GLTFState> &in_state, const String &in_name) {
	const String base = AnimationLibrary::validate_library_name(in_name.validate_node_name());
	String name = base;
	for (int number = 2; in_state->unique_animation_names.has(name); number++) {
		name = base + itos(number);
	}
	in_state->unique_animation_names.insert(name);
	return name;
}

bool GLTFAnimationImport::_try_read_transform_part(const Ref<GLTFState> &in_state, const String &in_property, const Sampler &in_sampler, GLTFAnimation::NodeTrack &io_track) {
	if (in_property == "translation") {
		const Vector<Vector3> positions = _decode_vector3s(in_state, in_sampler.output);
		_set_channel(io_track.position_track, in_sampler.interpolation, in_sampler.times, positions);
		return true;
	}
	if (in_property == "rotation") {
		const Vector<Quaternion> rotations = _decode_quaternions(in_state, in_sampler.output);
		_set_channel(io_track.rotation_track, in_sampler.interpolation, in_sampler.times, rotations);
		return true;
	}
	if (in_property == "scale") {
		const Vector<Vector3> scales = _decode_vector3s(in_state, in_sampler.output);
		_set_channel(io_track.scale_track, in_sampler.interpolation, in_sampler.times, scales);
		return true;
	}
	return false;
}

void GLTFAnimationImport::_read_matrices(const Ref<GLTFState> &in_state, const Sampler &in_sampler, GLTFAnimation::NodeTrack &io_track) {
	const Array transforms = _decode_variants(in_state, in_sampler.output, Variant::TRANSFORM3D);
	Vector<Vector3> positions;
	Vector<Quaternion> rotations;
	Vector<Vector3> scales;
	for (int i = 0; i < transforms.size(); i++) {
		const Transform3D transform = transforms[i];
		positions.push_back(transform.get_origin());
		rotations.push_back(transform.basis.get_rotation_quaternion());
		scales.push_back(transform.basis.get_scale());
	}
	_set_channel(io_track.position_track, in_sampler.interpolation, in_sampler.times, positions);
	_set_channel(io_track.rotation_track, in_sampler.interpolation, in_sampler.times, rotations);
	_set_channel(io_track.scale_track, in_sampler.interpolation, in_sampler.times, scales);
}

// The accessor interleaves the blend shapes frame by frame. Each shape gets a
// track of its own, so `io_track.weight_tracks` must already be sized.
void GLTFAnimationImport::_split_weights(const Vector<float> &in_weights, const Sampler &in_sampler, GLTFAnimation::NodeTrack &io_track) {
	const int shape_count = io_track.weight_tracks.size();
	const int frame_count = in_weights.size() / shape_count;
	for (int shape = 0; shape < shape_count; shape++) {
		GLTFAnimation::Channel<real_t> channel;
		channel.interpolation = in_sampler.interpolation;
		channel.times = in_sampler.times;
		channel.values.resize(frame_count);
		real_t *values = channel.values.ptrw();
		for (int frame = 0; frame < frame_count; frame++) {
			values[frame] = in_weights[frame * shape_count + shape];
		}
		io_track.weight_tracks.write[shape] = channel;
	}
}

Error GLTFAnimationImport::_parse_node_weights(const Ref<GLTFState> &in_state, GLTFNodeIndex in_node, const Sampler &in_sampler, GLTFAnimation::NodeTrack &io_track) {
	const Vector<float> weights = _decode_floats(in_state, in_sampler.output);
	const GLTFMeshIndex mesh_index = in_state->nodes[in_node]->mesh;
	RETURN_VALUE_IF_BAD_INDEX(mesh_index, in_state->meshes.size(), ERR_PARSE_ERROR);
	const int shape_count = in_state->meshes[mesh_index]->get_blend_weights().size();
	RETURN_VALUE_IF_MSG(shape_count == 0, OK, "glTF: Animation tried to animate weights, but mesh has no weights.");
	io_track.weight_tracks.resize(shape_count);
	const int expected = in_sampler.times.size() * in_sampler.values_per_key * shape_count;
	RETURN_VALUE_IF_MSG(weights.size() != expected, OK, "Invalid weight data, expected " + itos(expected) + " weight values, got " + itos(weights.size()) + " instead.");
	_split_weights(weights, in_sampler, io_track);
	return OK;
}

Error GLTFAnimationImport::_parse_node_channel(const Ref<GLTFState> &in_state, const Dictionary &in_target, const Sampler &in_sampler, const Ref<GLTFAnimation> &in_animation) {
	if (!in_target.has("node")) {
		PRINT_WARNING("glTF: Animation channel target missing 'node' property. Ignoring this channel.");
		return OK;
	}
	const GLTFNodeIndex node = in_target["node"];
	RETURN_VALUE_IF_BAD_INDEX(node, in_state->nodes.size(), ERR_PARSE_ERROR);
	HashMap<int, GLTFAnimation::NodeTrack> &node_tracks = in_animation->get_node_tracks();
	if (!node_tracks.has(node)) {
		node_tracks[node] = GLTFAnimation::NodeTrack();
	}
	const String path = in_target["path"];
	if (_try_read_transform_part(in_state, path, in_sampler, node_tracks[node])) {
		return OK;
	}
	if (path == "weights") {
		return _parse_node_weights(in_state, node, in_sampler, node_tracks[node]);
	}
	PRINT_WARNING("Invalid path '" + path + "'.");
	return OK;
}

void GLTFAnimationImport::_parse_pointer_weights(const Ref<GLTFState> &in_state, GLTFNodeIndex in_node, const Sampler &in_sampler, GLTFAnimation::NodeTrack &io_track) {
	const Vector<float> weights = _decode_floats(in_state, in_sampler.output);
	RETURN_IF_BAD_INDEX(in_node, in_state->nodes.size());
	const GLTFMeshIndex mesh_index = in_state->nodes[in_node]->mesh;
	RETURN_IF_BAD_INDEX(mesh_index, in_state->meshes.size());
	const int shape_count = in_state->meshes[mesh_index]->get_blend_weights().size();
	RETURN_IF_MSG(shape_count == 0 || weights.size() % shape_count != 0, "glTF: Cannot apply " + itos(weights.size()) + " weights to a mesh with " + itos(shape_count) + " blend weights.");
	io_track.weight_tracks.resize(shape_count);
	_split_weights(weights, in_sampler, io_track);
}

void GLTFAnimationImport::_parse_pointer_channel(const Ref<GLTFState> &in_state, const String &in_json_pointer, const Sampler &in_sampler, const Ref<GLTFAnimation> &in_animation) {
	// Node transforms and weights become ordinary node tracks, which is what
	// skeleton bones need.
	const PackedStringArray split = in_json_pointer.split("/", false, 3);
	if (split.size() == 3 && split[0] == "nodes" && (split[2] == "translation" || split[2] == "rotation" || split[2] == "scale" || split[2] == "matrix" || split[2] == "weights")) {
		const GLTFNodeIndex node = split[1].to_int();
		HashMap<int, GLTFAnimation::NodeTrack> &node_tracks = in_animation->get_node_tracks();
		if (!node_tracks.has(node)) {
			node_tracks[node] = GLTFAnimation::NodeTrack();
		}
		if (split[2] == "matrix") {
			_read_matrices(in_state, in_sampler, node_tracks[node]);
		} else if (split[2] == "weights") {
			_parse_pointer_weights(in_state, node, in_sampler, node_tracks[node]);
		} else {
			_try_read_transform_part(in_state, split[2], in_sampler, node_tracks[node]);
		}
		return;
	}
	const Ref<GLTFObjectModelProperty> property = GLTFDocument::import_object_model_property(in_state, in_json_pointer);
	// The import already warns about a pointer that it cannot resolve.
	if (property.is_null() || !property->has_node_paths()) {
		return;
	}
	GLTFAnimation::Channel<Variant> channel;
	channel.interpolation = in_sampler.interpolation;
	channel.times = in_sampler.times;
	GLTFTemplateConvert::set_from_array(channel.values, _decode_variants(in_state, in_sampler.output, property->get_variant_type()));
	in_animation->get_pointer_tracks()[in_json_pointer] = channel;
}

Error GLTFAnimationImport::_parse_channel(const Ref<GLTFState> &in_state, const Dictionary &in_channel, const Array &in_samplers, const Ref<GLTFAnimation> &in_animation) {
	RETURN_VALUE_IF_MSG(!in_channel.has("sampler"), ERR_PARSE_ERROR, "glTF: Animation channel missing required 'sampler' property.");
	RETURN_VALUE_IF_MSG(!in_channel.has("target"), ERR_PARSE_ERROR, "glTF: Animation channel missing required 'target' property.");
	const int sampler_index = in_channel["sampler"];
	RETURN_VALUE_IF_BAD_INDEX(sampler_index, in_samplers.size(), ERR_PARSE_ERROR);
	const Dictionary &source = in_samplers[sampler_index];
	RETURN_VALUE_IF(!source.has("input"), ERR_PARSE_ERROR);
	RETURN_VALUE_IF(!source.has("output"), ERR_PARSE_ERROR);
	const GLTFAccessorIndex input = source["input"];
	Sampler sampler;
	sampler.output = source["output"];
	if (source.has("interpolation")) {
		sampler.interpolation = _interpolation_from_name(source["interpolation"]);
	}
	const bool is_spline = sampler.interpolation == GLTFAnimation::INTERP_CUBIC_SPLINE || sampler.interpolation == GLTFAnimation::INTERP_CATMULLROMSPLINE;
	sampler.values_per_key = is_spline ? 3 : 1;
	const Ref<GLTFAccessor> times = _accessor(in_state, input);
	if (times.is_valid()) {
		sampler.times = times->decode_as_float64s(in_state);
	}
	const Dictionary &target = in_channel["target"];
	RETURN_VALUE_IF_MSG(!target.has("path"), ERR_PARSE_ERROR, "glTF: Animation channel target missing required 'path' property.");
	if (String(target["path"]) != "pointer") {
		return _parse_node_channel(in_state, target, sampler, in_animation);
	}
	RETURN_VALUE_IF(!target.has("extensions"), ERR_PARSE_ERROR);
	const Dictionary extensions = target["extensions"];
	RETURN_VALUE_IF(!extensions.has("KHR_animation_pointer"), ERR_PARSE_ERROR);
	const Dictionary animation_pointer = extensions["KHR_animation_pointer"];
	RETURN_VALUE_IF(!animation_pointer.has("pointer"), ERR_PARSE_ERROR);
	_parse_pointer_channel(in_state, animation_pointer["pointer"], sampler, in_animation);
	return OK;
}

Error GLTFAnimationImport::_parse_animation(const Ref<GLTFState> &in_state, const Dictionary &in_animation) {
	if (!in_animation.has("channels") || !in_animation.has("samplers")) {
		return OK;
	}
	const Array channels = in_animation["channels"];
	const Array samplers = in_animation["samplers"];
	Ref<GLTFAnimation> animation;
	animation.instantiate();
	if (in_animation.has("name")) {
		const String name = in_animation["name"];
		if (_is_loop_name(name)) {
			animation->set_loop(true);
		}
		animation->set_original_name(name);
		animation->set_name(_unique_name(in_state, name));
	}
	for (int i = 0; i < channels.size(); i++) {
		const Error error = _parse_channel(in_state, channels[i], samplers, animation);
		if (error != OK) {
			return error;
		}
	}
	in_state->animations.push_back(animation);
	return OK;
}

Error GLTFAnimationImport::parse(const Ref<GLTFState> &in_state) {
	if (!in_state->json.has("animations")) {
		return OK;
	}
	const Array &animations = in_state->json["animations"];
	for (GLTFAnimationIndex i = 0; i < animations.size(); i++) {
		const Error error = _parse_animation(in_state, animations[i]);
		if (error != OK) {
			return error;
		}
	}
	print_verbose("glTF: Total animations '" + itos(in_state->animations.size()) + "'.");
	return OK;
}

bool GLTFAnimationImport::_try_add_transform_tracks(Target &io_target, const Ref<GLTFNode> &in_node, const GLTFAnimation::NodeTrack &in_track, const EntityPath &in_path) {
	const Ref<Animation> &animation = io_target.animation;
	const bool remove = io_target.options.remove_immutable_tracks;
	const Vector3 rest_position = in_node->get_position();
	const Quaternion rest_rotation = in_node->get_rotation();
	const Vector3 rest_scale = in_node->get_scale();
	int position = -1;
	int rotation = -1;
	int scale = -1;
	if (!_try_add_3d_track(animation, Animation::TYPE_POSITION_3D, in_track.position_track, remove ? &rest_position : nullptr, position)) {
		return false;
	}
	if (position >= 0) {
		animation->track_set_path(position, in_path);
	}
	if (!_try_add_3d_track(animation, Animation::TYPE_ROTATION_3D, in_track.rotation_track, remove ? &rest_rotation : nullptr, rotation)) {
		return false;
	}
	if (rotation >= 0) {
		animation->track_set_path(rotation, in_path);
	}
	if (!_try_add_3d_track(animation, Animation::TYPE_SCALE_3D, in_track.scale_track, remove ? &rest_scale : nullptr, scale)) {
		return false;
	}
	if (scale >= 0) {
		animation->track_set_path(scale, in_path);
	}
	const double step = 1.0 / io_target.state->get_bake_fps();
	gltf_sampling::for_each_step(io_target.start, io_target.end, step, [&](double in_time) {
		const double key_time = in_time - io_target.start;
		if (position >= 0) {
			const GLTFAnimation::Channel<Vector3> &channel = in_track.position_track;
			animation->position_track_insert_key(position, key_time, gltf_sampling::sample(channel.times, channel.values, in_time, channel.interpolation));
		}
		if (rotation >= 0) {
			const GLTFAnimation::Channel<Quaternion> &channel = in_track.rotation_track;
			animation->rotation_track_insert_key(rotation, key_time, gltf_sampling::sample(channel.times, channel.values, in_time, channel.interpolation));
		}
		if (scale >= 0) {
			const GLTFAnimation::Channel<Vector3> &channel = in_track.scale_track;
			animation->scale_track_insert_key(scale, key_time, gltf_sampling::sample(channel.times, channel.values, in_time, channel.interpolation));
		}
	});
	return true;
}

void GLTFAnimationImport::_add_weight_tracks(Target &io_target, const Ref<GLTFNode> &in_node, const GLTFAnimation::NodeTrack &in_track, const EntityPath &in_path) {
	const Ref<GLTFState> &state = io_target.state;
	const Ref<Animation> &animation = io_target.animation;
	for (int i = 0; i < in_track.weight_tracks.size(); i++) {
		CONTINUE_IF(in_node->mesh < 0 || in_node->mesh >= state->meshes.size());
		const Ref<GLTFMesh> mesh = state->meshes[in_node->mesh];
		CONTINUE_IF(mesh.is_null());
		CONTINUE_IF(mesh->get_mesh().is_null());
		CONTINUE_IF(mesh->get_mesh()->get_mesh().is_null());
		const int track = animation->add_track(Animation::TYPE_BLEND_SHAPE);
		animation->track_set_path(track, String(in_path) + ":" + String(mesh->get_mesh()->get_blend_shape_name(i)));
		animation->track_set_imported(track, true);
		const GLTFAnimation::Channel<real_t> &channel = in_track.weight_tracks[i];
		// The engine can only play linear and stepped curves as keyed. Splines
		// are baked.
		if (channel.interpolation == GLTFAnimation::INTERP_LINEAR || channel.interpolation == GLTFAnimation::INTERP_STEP) {
			animation->track_set_interpolation_type(track, channel.interpolation == GLTFAnimation::INTERP_STEP ? Animation::INTERPOLATION_NEAREST : Animation::INTERPOLATION_LINEAR);
			for (int key = 0; key < MIN(channel.times.size(), channel.values.size()); key++) {
				animation->blend_shape_track_insert_key(track, float(channel.times[key] - io_target.start), float(channel.values[key]));
			}
			continue;
		}
		gltf_sampling::for_each_step(0.0, io_target.end, 1.0 / state->get_bake_fps(), [&](double in_time) {
			animation->blend_shape_track_insert_key(track, in_time - io_target.start, gltf_sampling::sample(channel.times, channel.values, in_time, channel.interpolation));
		});
	}
}

bool GLTFAnimationImport::_try_add_node_track(Target &io_target, GLTFNodeIndex in_node, const GLTFAnimation::NodeTrack &in_track) {
	const Ref<GLTFState> &state = io_target.state;
	// An animation pointer can name a node that the file does not have.
	RETURN_VALUE_IF_BAD_INDEX(in_node, state->nodes.size(), true);
	const Ref<GLTFNode> node = state->nodes[in_node];
	const HashMap<GLTFNodeIndex, Entity *>::Iterator entity = state->scene_nodes.find(in_node);
	RETURN_VALUE_IF_MSG(!entity, true, vformat("Unable to find node %d for animation.", in_node));
	const EntityPath node_path = io_target.root->get_path_to(entity->value);
	// A mesh can sit in a child of the node, and skinned meshes often do.
	const HashMap<GLTFNodeIndex, ImporterMeshInstance3D *>::Iterator mesh_instance = state->scene_mesh_instances.find(in_node);
	const EntityPath mesh_path = mesh_instance ? io_target.root->get_path_to(mesh_instance->value) : node_path;
	// A skeleton's transform tracks move its bones.
	EntityPath transform_path = node_path;
	if (node->skeleton >= 0) {
		const Skeleton3D *skeleton = state->skeletons[node->skeleton]->orblit_skeleton;
		RETURN_VALUE_IF_NULL(skeleton, false);
		transform_path = String(io_target.root->get_path_to(skeleton)) + ":" + String(node->get_name());
	}
	const bool trimming = io_target.options.trimming;
	_include_times(in_track.rotation_track.times, trimming, io_target.start, io_target.end);
	_include_times(in_track.position_track.times, trimming, io_target.start, io_target.end);
	_include_times(in_track.scale_track.times, trimming, io_target.start, io_target.end);
	for (const GLTFAnimation::Channel<real_t> &weights : in_track.weight_tracks) {
		_include_times(weights.times, trimming, io_target.start, io_target.end);
	}
	// Moving the node of a skinned mesh does not move the mesh.
	const bool is_skinned_mesh = node->skeleton < 0 && node->skin >= 0;
	const bool has_transform = !in_track.position_track.values.is_empty() || !in_track.rotation_track.values.is_empty() || !in_track.scale_track.values.is_empty();
	if (has_transform && !is_skinned_mesh && !_try_add_transform_tracks(io_target, node, in_track, transform_path)) {
		return false;
	}
	_add_weight_tracks(io_target, node, in_track, mesh_path);
	return true;
}

bool GLTFAnimationImport::_try_add_pointer_track(Target &io_target, const String &in_json_pointer, const GLTFAnimation::Channel<Variant> &in_channel) {
	const Ref<GLTFObjectModelProperty> property = GLTFDocument::import_object_model_property(io_target.state, in_json_pointer);
	RETURN_VALUE_IF(property.is_null(), false);
	RETURN_VALUE_IF_MSG(in_channel.times.size() != in_channel.values.size(), true, vformat("glTF: Animation pointer '%s' has mismatched keyframe times and values.", in_json_pointer));
	_include_times(in_channel.times, io_target.options.trimming, io_target.start, io_target.end);
	const Ref<Expression> expression = property->get_gltf_to_orblit_expression();
	const Ref<Animation> &animation = io_target.animation;
	for (const EntityPath path : property->get_node_paths()) {
		// The expression may read other properties of the animated object.
		Object *base = nullptr;
		if (expression.is_valid()) {
			Ref<Resource> resource;
			Vector<StringName> leftover;
			base = io_target.root->get_entity_and_resource(path, resource, leftover);
			if (resource.is_valid()) {
				base = resource.ptr();
			}
		}
		const int track = animation->add_track(Animation::TYPE_VALUE);
		animation->track_set_interpolation_type(track, GLTFAnimation::gltf_to_orblit_interpolation(in_channel.interpolation));
		animation->track_set_path(track, path);
		for (int key = 0; key < in_channel.times.size(); key++) {
			Variant value = in_channel.values[key];
			if (expression.is_valid()) {
				value = expression->execute({ value }, base);
			}
			animation->track_insert_key(track, in_channel.times[key], value);
		}
	}
	return true;
}

void GLTFAnimationImport::add_to_player(const Ref<GLTFState> &in_state, AnimationPlayer *in_player, GLTFAnimationIndex in_index, const Options &in_options) {
	RETURN_IF(in_state.is_null());
	Entity *root = in_player->get_parent();
	RETURN_IF_NULL(root);
	const Ref<GLTFAnimation> source = in_state->animations[in_index];
	String name = source->get_name();
	if (name.is_empty()) {
		name = GLTFDocument::_gen_unique_name_static(in_state->unique_names, "Animation");
	}
	Ref<Animation> animation;
	animation.instantiate();
	animation->set_name(name);
	animation->set_step(1.0 / in_state->get_bake_fps());
	if (source->get_loop()) {
		animation->set_loop_mode(Animation::LOOP_LINEAR);
	}
	Target target{ in_state, in_player, root, animation, in_options, in_options.trimming ? Math::INF : 0.0, 0.0 };
	for (const KeyValue<int, GLTFAnimation::NodeTrack> &track : source->get_node_tracks()) {
		if (!_try_add_node_track(target, track.key, track.value)) {
			return;
		}
	}
	for (const KeyValue<String, GLTFAnimation::Channel<Variant>> &track : source->get_pointer_tracks()) {
		if (!_try_add_pointer_track(target, track.key, track.value)) {
			return;
		}
	}
	animation->set_length(target.end - target.start);
	Ref<AnimationLibrary> library;
	if (in_player->has_animation_library("")) {
		library = in_player->get_animation_library("");
	} else {
		library.instantiate();
		in_player->add_animation_library("", library);
	}
	library->add_animation(name, animation);
}
